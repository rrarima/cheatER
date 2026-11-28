#include <pspctrl.h>
#include <pspdebug.h>
#include <pspdisplay.h>
#include <pspdisplay_kernel.h>
#include <pspiofilemgr.h>
#include <pspkernel.h>
#include <pspusb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cheat.h"
#include "cheat_file.h"
#include "common.h"
#include "file_buffer.h"
#include "game_pause.h"
#include "menu.h"
#include "menu_draw.h"
#include "menu_input.h"
#include "menu_style.h"
#include "plugin.h"
#include "search.h"
#include "usb.h"




#define LAST_HEX_DIGIT 7
#define LAST_DECIMAL_DIGIT 9
#define LAST_BYTE_INDEX 3

#define ADD_EMPTY_CHEAT_ROW 1

#define SEARCH_ROW_VALUE 0
#define SEARCH_ROW_RUN 1
#define SEARCH_ROW_UNDO 2
#define SEARCH_ROW_FIRST_RESULT 3

#define TEXT_ROW_VALUE 0
#define TEXT_ROW_RUN 1
#define TEXT_ROW_FIRST_RESULT 2
#define TEXT_SEARCH_MAX_LENGTH 50
#define TEXT_SEARCH_PROGRESS_MASK 0xFFFF
#define TEXT_SEARCH_PROGRESS_PAUSE_US 1500
#define TEXT_SEARCH_ABORT_POLL_US 150000
#define ERROR_SCREEN_US 3000000
#define NOTE_SCREEN_US 1500000

enum ValueField {
    FIELD_HEX,
    FIELD_DECIMAL,
    FIELD_BYTES
};


static void redraw_and_wait(void) {
    menu_draw();
    menu_key_delay(KEY_TAP_DELAY_US);
}

static void redraw_and_repeat_vertical(void) {
    menu_draw();
    if (cheat_button_age_y < KEY_REPEAT_MAX_AGE) cheat_button_age_y++;
    menu_key_delay(KEY_TAP_DELAY_US - (KEY_REPEAT_SPEEDUP_US * cheat_button_age_y));
}

static void redraw_and_repeat_horizontal(void) {
    menu_draw();
    if (cheat_button_age_x < KEY_REPEAT_MAX_AGE) cheat_button_age_x++;
    menu_key_delay(KEY_TAP_DELAY_US - (KEY_REPEAT_SPEEDUP_US * cheat_button_age_x));
}

static void open_copy_menu(void) {
    copy_menu = 1;
    redraw_and_wait();
}

static void close_ext_menu(void) {
    menu_clear_screen();
    ext_selected[0] = ext_selected[1] = ext_selected[2] = ext_selected[3] = 0;
    ext_menu = EXT_NONE;
    ext_opt = 0;
    redraw_and_wait();
}

static unsigned int apply_step(unsigned int value, int direction, unsigned int step) {
    return (direction > 0) ? (value + step) : (value - step);
}

static unsigned int hex_digit_step(void) {
    return 1 << (4 * (LAST_HEX_DIGIT - ext_selected[2]));
}

static unsigned int decimal_digit_step(void) {
    return dec_delta[ext_selected[2]];
}

static unsigned int byte_step(void) {
    return 1 << (8 * (ext_selected[2]));
}

static void step_hak_val(Block *target, enum ValueField field, int direction) {
    switch (field) {
        case FIELD_HEX:
            target->hak_val = apply_step(target->hak_val, direction, hex_digit_step());
            break;
        case FIELD_DECIMAL:
            target->hak_val = apply_step(target->hak_val, direction, decimal_digit_step());
            break;
        case FIELD_BYTES:
            target->hak_val = apply_step(target->hak_val, direction, byte_step());
            break;
    }
}

static unsigned int cycle_value_width(unsigned int flags) {
    switch (flags & FLAG_DWORD) {
        case FLAG_BYTE:
            return (flags & ~FLAG_DWORD) | FLAG_WORD;
        case FLAG_WORD:
            return (flags & ~FLAG_DWORD) | FLAG_DWORD;
        case FLAG_DWORD:
            return (flags & ~FLAG_DWORD) | FLAG_BYTE;
    }
    return flags;
}

static void refresh_std_val(Block *target) {
    switch (target->flags & FLAG_DWORD) {
        case FLAG_BYTE:
            target->std_val = *((unsigned char *) (target->address));
            break;
        case FLAG_WORD:
            target->std_val = *((unsigned short *) (target->address));
            break;
        case FLAG_DWORD:
            target->std_val = *((unsigned int *) (target->address));
            break;
        default:
            block[block_total].flags |= FLAG_UWORD;
    }
}

static void step_selected_address(int direction) {
    Block *target = &block[ext_selected[0]];
    unsigned int width = target->flags & FLAG_DWORD;
    int on_last_digit = (ext_selected[2] == LAST_HEX_DIGIT);
    unsigned int step;

    if (LINE_HAS_NO_ADDRESS(target)) return;

    if ((width == FLAG_DWORD) && on_last_digit) {
        step = 4;
    } else if ((width == FLAG_WORD) && on_last_digit) {
        step = 2;
    } else {
        step = hex_digit_step();
    }
    target->address = apply_step(target->address, direction, step);

    if (target->address < USER_MEM_BASE) {
        target->address = USER_MEM_BASE;
    }
    if (target->address > (USER_MEM_END - 1)) {
        target->address = USER_MEM_END - 4;
    }
    if (cheat_saved) {
        refresh_std_val(target);
    }
}

static void step_cheat_column(int direction) {
    Block *target = &block[ext_selected[0]];

    switch (ext_selected[1]) {
        case 0:
            step_selected_address(direction);
            break;
        case 1:
            if (!(target->flags & FLAG_FREEZE)) {
                step_hak_val(target, FIELD_HEX, direction);
            }
            break;
        case 2:
            step_hak_val(target, FIELD_DECIMAL, direction);
            break;
        case 3:
            step_hak_val(target, FIELD_BYTES, direction);
            break;
    }
}

static int ext_menu_for_editor_return(unsigned char editor_return) {
    return (editor_return == EDITOR_RETURN_DIFF_SEARCH) ? EXT_DIFF_SEARCH : EXT_SEARCH;
}

void menu_input_edit_cheat(unsigned int pad_buttons) {
    if (pad.Buttons & PSP_CTRL_SELECT) {
        open_copy_menu();
    }
    if (pad.Buttons & PSP_CTRL_CROSS) {
        ext_selected[3] = !ext_selected[3];
        redraw_and_wait();
    }
    if (pad.Buttons & PSP_CTRL_SQUARE) {
        int address_is_word_aligned = !(block[ext_selected[0]].address % 4);

        if (address_is_word_aligned) {
            block[ext_selected[0]].flags = cycle_value_width(block[ext_selected[0]].flags);
        }
        redraw_and_wait();
    }

    if (ext_selected[3]) {
        if (pad.Buttons & PSP_CTRL_UP) {
            step_cheat_column(1);
            redraw_and_repeat_vertical();
        } else if (pad.Buttons & PSP_CTRL_DOWN) {
            step_cheat_column(-1);
            redraw_and_repeat_vertical();
        } else {
            cheat_button_age_y = 0;
        }
    } else {
        unsigned int first_line = cheat[cheat_selected].block;
        unsigned int last_line = (cheat[cheat_selected].block + cheat[cheat_selected].len) - 1;

        if (pad.Buttons & PSP_CTRL_UP) {
            if (ext_selected[0] > first_line) {
                ext_selected[0]--;
            } else if (ext_selected[0] == first_line) {
                ext_selected[0] = last_line;
            }
            redraw_and_repeat_vertical();
        } else if (pad.Buttons & PSP_CTRL_DOWN) {
            if (ext_selected[0] < last_line) {
                ext_selected[0]++;
            } else if (ext_selected[0] == last_line) {
                ext_selected[0] = first_line;
            }
            redraw_and_repeat_vertical();
        } else {
            cheat_button_age_y = 0;
        }
    }

    if (pad.Buttons & PSP_CTRL_LEFT) {
        ext_selected[2]--;
        switch (ext_selected[1]) {
            case 0:
                if ((signed) ext_selected[2] == -1) { ext_selected[2] = 0; }
                break;
            case 1:
                if ((signed) ext_selected[2] == -1) {
                    ext_selected[2] = LAST_HEX_DIGIT;
                    ext_selected[1]--;
                }
                break;
            case 2:
                if ((signed) ext_selected[2] == -1) {
                    ext_selected[2] = LAST_HEX_DIGIT;
                    ext_selected[1]--;
                }
                break;
            case 3:
                if ((signed) ext_selected[2] == -1) {
                    ext_selected[2] = LAST_DECIMAL_DIGIT;
                    ext_selected[1]--;
                }
                break;
        }
        redraw_and_repeat_horizontal();
    } else if (pad.Buttons & PSP_CTRL_RIGHT) {
        ext_selected[2]++;
        switch (ext_selected[1]) {
            case 0:
                if (ext_selected[2] > LAST_HEX_DIGIT) {
                    ext_selected[2] = 0;
                    ext_selected[1]++;
                }
                break;
            case 1:
                if (ext_selected[2] > LAST_HEX_DIGIT) {
                    ext_selected[2] = 0;
                    ext_selected[1]++;
                }
                break;
            case 2:
                if (ext_selected[2] > LAST_DECIMAL_DIGIT) {
                    ext_selected[2] = 0;
                    ext_selected[1]++;
                }
                break;
            case 3:
                if (ext_selected[2] > LAST_BYTE_INDEX) { ext_selected[2] = LAST_BYTE_INDEX; }
                break;
        }
        redraw_and_repeat_horizontal();
    } else {
        cheat_button_age_x = 0;
    }

    if (menu_circle_released(pad_buttons)) {
        if (ext_selected[3]) {
            ext_selected[3] = 0;
            redraw_and_wait();
        } else {
            menu_clear_screen();
            ext_selected[0] = ext_selected[1] = ext_selected[2] = ext_selected[3] = 0;
            ext_menu = EXT_NONE;
            if (ext_opt == EDITOR_RETURN_SETTINGS) {
                cheat_selected = ADD_EMPTY_CHEAT_ROW;
            } else if (ext_opt) {
                ext_selected[0] = ext_opt_arg;
                menu_clear_screen();
                ext_selected[1] = ext_selected[2] = ext_selected[3] = 0;
                ext_menu = ext_menu_for_editor_return(ext_opt);
                cheat_search = 1;
            }
            ext_opt = 0;
            redraw_and_wait();
            return;
        }
    }
}

static void search_report_error(int status) {
    if ((status == SEARCH_ERR_SPACE) || (status == SEARCH_ERR_OPEN) || (status == SEARCH_ERR_FLOAT_NEEDS_32BIT)) {
        LINE_CLEAR(HELP_LINE);
        pspDebugScreenSetTextColor(COLOR_ERROR);
        if (status == SEARCH_ERR_SPACE) {
            pspDebugScreenPuts("ERROR: MemoryStick out of Space!");
        } else if (status == SEARCH_ERR_FLOAT_NEEDS_32BIT) {
            pspDebugScreenPuts("ERROR: Float modes need a 32-bit search");
        } else {
            pspDebugScreenPuts("ERROR: Search file missing or unreadable!");
        }
        sceKernelDelayThread(ERROR_SCREEN_US);
    }
}

static void search_show_note(const char *text) {
    LINE_CLEAR(HELP_LINE);
    pspDebugScreenSetTextColor(COLOR_WHITE);
    pspDebugScreenPuts(text);
    sceKernelDelayThread(NOTE_SCREEN_US);
}

static void search_page_keys(void) {
    unsigned int start = search_window_start;

    if (pad.Buttons & PSP_CTRL_LEFT) {
        if (start == 0) return;
        search_window_load(start - SEARCH_WINDOW);
    } else if (pad.Buttons & PSP_CTRL_RIGHT) {
        if ((start + search_window_count) >= search_result_counter) return;
        search_window_load(start + SEARCH_WINDOW);
    } else {
        return;
    }
    ext_selected[0] = SEARCH_ROW_FIRST_RESULT;
    redraw_and_wait();
}

static void move_row_cursor(unsigned int last_row) {
    if (pad.Buttons & PSP_CTRL_UP) {
        if (ext_selected[0] > 0) {
            ext_selected[0]--;
        }
        redraw_and_repeat_vertical();
    } else if (pad.Buttons & PSP_CTRL_DOWN) {
        if (ext_selected[0] < last_row) {
            ext_selected[0]++;
        }
        redraw_and_repeat_vertical();
    } else {
        cheat_button_age_y = 0;
    }
}

static unsigned int search_last_row(void) {
    int has_undo_row = !!search_no;

    return 1 + has_undo_row + search_window_count;
}

static void search_undo_last_step(void) {
    if (search_no > 0) search_no--;
    search_marks_clear();
    ext_selected[0] = SEARCH_ROW_VALUE;
    search_window_load(0);
}

static unsigned char search_result_size(void) {
    switch (search_history[0].flags & FLAG_DWORD) {
        case FLAG_WORD:
            return 2;
        case FLAG_BYTE:
            return 1;
    }
    return 4;
}

static unsigned int search_result_value(unsigned int result, unsigned char size) {
    unsigned int cached = result & ~UNCACHED;
    switch (size) {
        case 1:
            return *((unsigned char *) cached);
        case 2:
            return *((unsigned short *) cached);
    }
    return *((unsigned int *) cached);
}

static int search_add_result(unsigned int result, int add_to_last_cheat) {
    unsigned char size = search_result_size();
    unsigned int value = search_result_value(result, size);
    if (add_to_last_cheat) return cheat_add_line_to_last_cheat(size, result - USER_MEM_UNCACHED, value);
    return cheat_new(size, result - USER_MEM_UNCACHED, value);
}

static int search_add_selected_result_as_cheat(void) {
    return search_add_result(search_address[ext_selected[0] - SEARCH_ROW_FIRST_RESULT], 0);
}

static unsigned int search_cursor_result(void) {
    return search_window_start + (ext_selected[0] - SEARCH_ROW_FIRST_RESULT);
}

static unsigned int search_add_marked_results(int as_one_cheat) {
    unsigned int page_was = search_window_start;
    unsigned int added = 0;
    unsigned int index;

    for (index = 0; (index < search_result_counter) && (index < SEARCH_MARK_MAX); index++) {
        unsigned int page = (index / SEARCH_WINDOW) * SEARCH_WINDOW;
        if (!search_result_is_marked(index)) continue;
        if (page != search_window_start) search_window_load(page);
        if ((index - search_window_start) >= search_window_count) break;
        if (!search_add_result(search_address[index - search_window_start], as_one_cheat && added)) break;
        added++;
    }

    if (as_one_cheat && added) {
        snprintf((char *) cheat[cheat_total - 1].name, sizeof(cheat[0].name), "%u SEARCH RESULTS", added);
    }
    if (search_window_start != page_was) search_window_load(page_was);
    search_marks_clear();
    return added;
}

static void search_mark_all_or_none(void) {
    unsigned int index;
    if (search_mark_count) {
        search_marks_clear();
        return;
    }
    for (index = 0; (index < search_result_counter) && (index < SEARCH_MARK_MAX); index++) {
        search_mark_result(index, 1);
    }
}

static void search_mark_run_to_cursor(void) {
    unsigned int from = search_mark_run_start;
    unsigned int to = search_cursor_result();
    unsigned int index;

    if (from > to) {
        index = from;
        from = to;
        to = index;
    }
    for (index = from; index <= to; index++) {
        if (!search_mark_result(index, 1)) break;
    }
}

static void search_report_added(unsigned int added, int as_one_cheat) {
    char note[64];
    if (!added) {
        snprintf(note, sizeof(note), "Nothing added. Mark results with START first (or no room left)");
    } else if (as_one_cheat) {
        snprintf(note, sizeof(note), "Added %u results as one cheat (Cheats List)", added);
    } else {
        snprintf(note, sizeof(note), "Added %u cheats to the Cheats List", added);
    }
    search_show_note(note);
}

static int search_handle_result_row_buttons(void) {
    unsigned int index = search_cursor_result();

    if (pad.Buttons & PSP_CTRL_START) {
        if (!search_mark_result(index, !search_result_is_marked(index))) {
            search_show_note("Only the first 2048 results can be marked");
        } else {
            search_mark_run_start = index;
            if (ext_selected[0] < search_last_row()) ext_selected[0]++;
        }
        redraw_and_repeat_vertical();
        return 1;
    }
    if (pad.Buttons & PSP_CTRL_RTRIGGER) {
        search_mark_run_to_cursor();
        redraw_and_wait();
        return 1;
    }
    if (pad.Buttons & PSP_CTRL_LTRIGGER) {
        search_mark_all_or_none();
        redraw_and_wait();
        return 1;
    }
    if (pad.Buttons & (PSP_CTRL_TRIANGLE | PSP_CTRL_SQUARE)) {
        int as_one_cheat = !!(pad.Buttons & PSP_CTRL_SQUARE);
        search_report_added(search_add_marked_results(as_one_cheat), as_one_cheat);
        menu_clear_screen();
        redraw_and_wait();
        return 1;
    }
    return 0;
}

static void search_open_new_cheat_in_editor(unsigned char editor_return) {
    ext_opt_arg = ext_selected[0];
    menu_clear_screen();
    ext_selected[1] = ext_selected[2] = ext_selected[3] = 0;
    ext_selected[0] = cheat[cheat_total - 1].block;
    cheat_selected = cheat_total - 1;
    ext_menu = EXT_EDIT_CHEAT;
    ext_opt = editor_return;
    redraw_and_wait();
}

static void search_add_result_and_edit(unsigned char editor_return) {
    if (search_add_selected_result_as_cheat()) {
        search_open_new_cheat_in_editor(editor_return);
    } else {
        search_show_note("No room for more cheats");
    }
}

static const unsigned char modes_without_ram_dump[] = {SEARCH_MODE_EXACT, SEARCH_MODE_BETWEEN, SEARCH_MODE_FLOAT_ROUNDS_TO,
                                                   SEARCH_MODE_FLOAT_BETWEEN};
#define MODES_WITHOUT_RAM_DUMP_COUNT (sizeof(modes_without_ram_dump) / sizeof(modes_without_ram_dump[0]))

static int search_is_32bit(void) {
    return (search_history[0].flags & FLAG_DWORD) == FLAG_DWORD;
}

static int search_can_use_float_mode(int switch_to_32bit_before_first_step) {
    if (search_is_32bit()) return 1;
    if (switch_to_32bit_before_first_step && (search_no == 0)) {
        search_history[0].flags = (search_history[0].flags & ~FLAG_DWORD) | FLAG_DWORD;
        return 1;
    }
    return 0;
}

static void search_cycle_exact_mode(void) {
    unsigned int i = 0;
    unsigned int tries;

    while ((i < MODES_WITHOUT_RAM_DUMP_COUNT) && (modes_without_ram_dump[i] != search_exact_mode)) i++;
    for (tries = 0; tries < MODES_WITHOUT_RAM_DUMP_COUNT; tries++) {
        unsigned char mode;
        i = (i + 1) % MODES_WITHOUT_RAM_DUMP_COUNT;
        mode = modes_without_ram_dump[i];
        if (!search_mode_is_float(mode) || search_can_use_float_mode(1)) {
            search_exact_mode = mode;
            break;
        }
    }
    search_showing_range_end_b = 0;
}

static void search_swap_range_ends(void) {
    unsigned int other = search_history[0].std_val;
    search_history[0].std_val = search_history[0].hak_val;
    search_history[0].hak_val = other;
    search_showing_range_end_b = !search_showing_range_end_b;
}

static void search_run_step(unsigned char mode, unsigned char unknown) {
    unsigned int typed = search_history[0].hak_val;
    unsigned int range_end = search_history[0].std_val;

    if (search_showing_range_end_b) {
        typed = search_history[0].std_val;
        range_end = search_history[0].hak_val;
    }
    search_history_push(mode);
    ext_selected[0] = SEARCH_ROW_VALUE;
    search_report_error(search_step(mode, search_history[0].flags, typed, range_end, unknown));
    search_window_load(0);
}

void menu_input_edit_search(unsigned int pad_buttons) {
    if (pad.Buttons & PSP_CTRL_SELECT) {
        open_copy_menu();
    }
    if ((ext_selected[0] >= SEARCH_ROW_FIRST_RESULT) && search_handle_result_row_buttons()) return;

    if ((pad.Buttons & PSP_CTRL_SQUARE) && (ext_selected[0] == SEARCH_ROW_VALUE)) {
        int value_type_locked = (search_no != 0);

        if (!value_type_locked) {
            search_history[0].flags = cycle_value_width(search_history[0].flags);
            if (search_mode_is_float(search_exact_mode) && !search_is_32bit()) search_exact_mode = SEARCH_MODE_EXACT;
        }
        redraw_and_wait();
    }
    if ((pad.Buttons & PSP_CTRL_TRIANGLE) && (ext_selected[0] == SEARCH_ROW_VALUE)) {
        search_cycle_exact_mode();
        menu_clear_screen();
        redraw_and_wait();
    }
    if ((pad.Buttons & PSP_CTRL_START) && (ext_selected[0] == SEARCH_ROW_VALUE) &&
        search_mode_is_range(search_exact_mode)) {
        search_swap_range_ends();
        redraw_and_wait();
    }
    if (pad.Buttons & PSP_CTRL_CROSS) {
        if (ext_selected[0] == SEARCH_ROW_VALUE) {
            ext_selected[3] = !ext_selected[3];
        } else if (ext_selected[0] == SEARCH_ROW_RUN) {
            search_run_step(search_exact_mode, 0);
        } else if (ext_selected[0] == SEARCH_ROW_UNDO) {
            search_undo_last_step();
        } else {
            search_add_result_and_edit(EDITOR_RETURN_SEARCH);
        }

        menu_clear_screen();
        redraw_and_wait();
    }

    if (ext_selected[3]) {
        if (pad.Buttons & PSP_CTRL_UP) {
            step_hak_val(&search_history[0], (enum ValueField) ext_selected[1], 1);
            redraw_and_repeat_vertical();
        } else if (pad.Buttons & PSP_CTRL_DOWN) {
            step_hak_val(&search_history[0], (enum ValueField) ext_selected[1], -1);
            redraw_and_repeat_vertical();
        } else {
            cheat_button_age_y = 0;
        }
    } else {
        move_row_cursor(search_last_row());
    }

    if (ext_selected[0] == SEARCH_ROW_VALUE) {
        if (pad.Buttons & PSP_CTRL_LEFT) {
            ext_selected[2]--;
            switch (ext_selected[1]) {
                case 0:
                    if ((signed) ext_selected[2] == -1) { ext_selected[2] = 0; }
                    break;
                case 1:
                    if ((signed) ext_selected[2] == -1) {
                        ext_selected[2] = LAST_HEX_DIGIT;
                        ext_selected[1]--;
                    }
                    break;
                case 2:
                    if ((signed) ext_selected[2] == -1) {
                        ext_selected[2] = LAST_DECIMAL_DIGIT;
                        ext_selected[1]--;
                    }
                    break;
            }
            redraw_and_repeat_horizontal();
        } else if (pad.Buttons & PSP_CTRL_RIGHT) {
            ext_selected[2]++;
            switch (ext_selected[1]) {
                case 0:
                    if (ext_selected[2] > LAST_HEX_DIGIT) {
                        ext_selected[2] = 0;
                        ext_selected[1]++;
                    }
                    break;
                case 1:
                    if (ext_selected[2] > LAST_DECIMAL_DIGIT) {
                        ext_selected[2] = 0;
                        ext_selected[1]++;
                    }
                    break;
                case 2:
                    if (ext_selected[2] > LAST_BYTE_INDEX) { ext_selected[2] = LAST_BYTE_INDEX; }
                    break;
            }
            redraw_and_repeat_horizontal();
        } else {
            cheat_button_age_x = 0;
        }
    } else if (ext_selected[0] >= SEARCH_ROW_FIRST_RESULT) {
        search_page_keys();
    }

    if (menu_circle_released(pad_buttons)) {
        if (ext_selected[3]) {
            ext_selected[3] = 0;
            redraw_and_wait();
        } else {
            int no_step_run_yet = (search_no == 0);

            if (no_step_run_yet) {
                cheat_search = 0;
            }

            cheat_selected = 0;
            close_ext_menu();
            return;
        }
    }
}

static int search_mode_uses_value(void) {
    return search_mode_uses_typed_value(search_mode);
}

static void step_diff_search_mode(int direction) {
    int mode = search_mode;
    unsigned int tries;

    for (tries = 0; tries < SEARCH_MODE_COUNT; tries++) {
        mode += direction;
        if ((mode < 0) || (mode >= SEARCH_MODE_COUNT)) return;
        if (!search_mode_is_float((unsigned int) mode) || search_can_use_float_mode(0)) break;
    }
    search_mode = (unsigned char) mode;
    search_showing_range_end_b = 0;
    if (!search_mode_uses_value()) ext_selected[2] = 0;
}

static void step_diff_search_column(int direction) {
    if (ext_selected[1] == 0) {
        step_diff_search_mode(direction);
        return;
    }
    step_hak_val(&search_history[0], (enum ValueField) (ext_selected[1] - 1), direction);
}

void menu_input_edit_diff_search(unsigned int pad_buttons) {
    if (pad.Buttons & PSP_CTRL_SELECT) {
        open_copy_menu();
    }
    if ((ext_selected[0] >= SEARCH_ROW_FIRST_RESULT) && search_handle_result_row_buttons()) return;

    if ((pad.Buttons & PSP_CTRL_START) && (ext_selected[0] == SEARCH_ROW_VALUE) && search_mode_is_range(search_mode)) {
        search_swap_range_ends();
        redraw_and_wait();
    }
    if (pad.Buttons & PSP_CTRL_CROSS) {
        if (ext_selected[0] == SEARCH_ROW_VALUE) {
            ext_selected[3] = !ext_selected[3];
        } else if (ext_selected[0] == SEARCH_ROW_RUN) {
            search_run_step(search_mode, 1);
        } else if (ext_selected[0] == SEARCH_ROW_UNDO) {
            search_undo_last_step();
        } else {
            search_add_result_and_edit(EDITOR_RETURN_DIFF_SEARCH);
        }

        menu_clear_screen();
        redraw_and_wait();
    }

    if (ext_selected[3]) {
        if (pad.Buttons & PSP_CTRL_UP) {
            step_diff_search_column(1);
            redraw_and_repeat_vertical();
        } else if (pad.Buttons & PSP_CTRL_DOWN) {
            step_diff_search_column(-1);
            redraw_and_repeat_vertical();
        } else {
            cheat_button_age_y = 0;
        }
    } else {
        move_row_cursor(search_last_row());
    }

    if (ext_selected[0] == SEARCH_ROW_VALUE) {
        if (pad.Buttons & PSP_CTRL_LEFT) {
            ext_selected[2]--;
            switch (ext_selected[1]) {
                case 0:
                    if ((signed) ext_selected[2] == -1) { ext_selected[2] = 0; }
                    break;
                case 1:
                    if ((signed) ext_selected[2] == -1) {
                        ext_selected[2] = 0;
                        ext_selected[1]--;
                    }
                    break;
                case 2:
                    if ((signed) ext_selected[2] == -1) {
                        ext_selected[2] = LAST_HEX_DIGIT;
                        ext_selected[1]--;
                    }
                    break;
                case 3:
                    if ((signed) ext_selected[2] == -1) {
                        ext_selected[2] = LAST_DECIMAL_DIGIT;
                        ext_selected[1]--;
                    }
                    break;
            }
            redraw_and_repeat_horizontal();
        } else if (pad.Buttons & PSP_CTRL_RIGHT) {
            ext_selected[2]++;
            if (!search_mode_uses_value()) {
                ext_selected[2] = 0;
            } else {
                switch (ext_selected[1]) {
                    case 0:
                        if (ext_selected[2] > 0) {
                            ext_selected[2] = 0;
                            ext_selected[1]++;
                        }
                        break;
                    case 1:
                        if (ext_selected[2] > LAST_HEX_DIGIT) {
                            ext_selected[2] = 0;
                            ext_selected[1]++;
                        }
                        break;
                    case 2:
                        if (ext_selected[2] > LAST_DECIMAL_DIGIT) {
                            ext_selected[2] = 0;
                            ext_selected[1]++;
                        }
                        break;
                    case 3:
                        if (ext_selected[2] > LAST_BYTE_INDEX) { ext_selected[2] = LAST_BYTE_INDEX; }
                        break;
                }
            }
            redraw_and_repeat_horizontal();
        } else {
            cheat_button_age_x = 0;
        }
    } else if (ext_selected[0] >= SEARCH_ROW_FIRST_RESULT) {
        search_page_keys();
    }

    if (menu_circle_released(pad_buttons)) {
        if (ext_selected[3]) {
            ext_selected[3] = 0;
            redraw_and_wait();
        } else {
            close_ext_menu();
            return;
        }
    }
}


// Lowercase letters are skipped: the text search upper-cases memory before comparing.
unsigned char next_search_char(unsigned char letter) {
    letter++;
    switch (letter) {
        case 0x01:
            return ' ';
        case '!':
            return 'A';
        case '[':
            return '0';
        case ':':
            return '!';
        case '0':
            return ':';
        case 'A':
            return '[';
        case 'a':
            return '{';
        case 0x7F:
            return ' ';
    }
    return letter;
}

unsigned char previous_search_char(unsigned char letter) {
    letter--;
    switch (letter) {
        case 0xFF:
            return '~';
        case 'z':
            return '`';
        case 'Z':
            return '@';
        case '9':
            return '/';
        case ' ':
            return '9';
        case '/':
            return 'Z';
        case '@':
            return ' ';
        case 0x1F:
            return '~';
    }
    return letter;
}

static int text_search_aborted(unsigned int address) {
    if (!cheat_pause) sceKernelDelayThread(TEXT_SEARCH_PROGRESS_PAUSE_US);

    LINE_CLEAR(HELP_LINE);
    pspDebugScreenSetTextColor(COLOR_HELP);
    snprintf(buffer, sizeof(buffer), "Searching = %02d%%; Hold () to Abort",
            (address - START_ADDRESS) / ((END_ADDRESS - START_ADDRESS) / 100));
    pspDebugScreenPuts(buffer);

    sceCtrlPeekBufferPositive(&pad, 1);

    if (pad.Buttons & PSP_CTRL_CIRCLE) {
        LINE_CLEAR(HELP_LINE);
        pspDebugScreenSetTextColor(COLOR_HELP);
        pspDebugScreenPuts("Search Aborted");

        do {
            sceKernelDelayThread(TEXT_SEARCH_ABORT_POLL_US);
            sceCtrlPeekBufferPositive(&pad, 1);
        } while (pad.Buttons & PSP_CTRL_CIRCLE);
        return 1;
    }
    return 0;
}

static void text_search_scan_memory(void) {
    unsigned int address = START_ADDRESS;
    unsigned int matched_length;

    search_result_counter = 0;

    while (address < END_ADDRESS) {
        if (!((address - START_ADDRESS) & TEXT_SEARCH_PROGRESS_MASK)) {
            if (text_search_aborted(address)) break;
        }

        matched_length = 0;
        while (matched_length < TEXT_SEARCH_MAX_LENGTH) {
            if (address + matched_length <= (END_ADDRESS - 1)) {
                unsigned char memory_letter = *((unsigned char *) (address + matched_length));
                if ((memory_letter >= 'a') && (memory_letter <= 'z')) memory_letter -= 'a' - 'A';
                if (memory_letter == (unsigned char) file_buffer[matched_length]) {
                    matched_length++;
                    if (!file_buffer[matched_length + 1]) {
                        search_address[search_result_counter] = address;
                        search_result_counter++;
                        break;
                    }
                } else {
                    if (matched_length == 0) {
                        matched_length = 1;
                    }
                    break;
                }
            } else {
                matched_length++;
                break;
            }
        }

        address += matched_length;

        if (search_result_counter == SEARCH_WINDOW) break;
    }
}

void menu_input_edit_text_search(unsigned int pad_buttons) {
    if (pad.Buttons & PSP_CTRL_SELECT) {
        open_copy_menu();
    }

    if (pad.Buttons & PSP_CTRL_CROSS) {
        if (ext_selected[0] == TEXT_ROW_VALUE) {
            ext_selected[3] = !ext_selected[3];
        } else if (ext_selected[0] == TEXT_ROW_RUN) {
            ext_selected[0] = TEXT_ROW_VALUE;
            text_search_scan_memory();
        }

        search_window_start = 0;
        search_window_count = ((search_result_counter > SEARCH_WINDOW) ? SEARCH_WINDOW : search_result_counter);

        menu_clear_screen();
        redraw_and_wait();
    }

    if (ext_selected[3]) {
        if (pad.Buttons & PSP_CTRL_UP) {
            file_buffer[ext_selected[2]] = next_search_char(file_buffer[ext_selected[2]]);
            redraw_and_repeat_vertical();
        } else if (pad.Buttons & PSP_CTRL_DOWN) {
            file_buffer[ext_selected[2]] = previous_search_char(file_buffer[ext_selected[2]]);
            redraw_and_repeat_vertical();
        } else {
            cheat_button_age_y = 0;
        }
    } else {
        unsigned int shown_results = (search_result_counter > SEARCH_WINDOW) ? SEARCH_WINDOW : search_result_counter;

        move_row_cursor(1 + shown_results);
    }

    if (ext_selected[0] == TEXT_ROW_VALUE) {
        if (pad.Buttons & PSP_CTRL_SQUARE) {
            memset(&file_buffer[ext_selected[2] + 1], 0, (TEXT_SEARCH_MAX_LENGTH - 1) - ext_selected[2]);
            menu_draw();
        }

        if (pad.Buttons & PSP_CTRL_LEFT) {
            ext_selected[2]--;
            if ((signed) ext_selected[2] == -1) { ext_selected[2] = 0; }
            redraw_and_repeat_horizontal();
        } else if (pad.Buttons & PSP_CTRL_RIGHT) {
            ext_selected[2]++;
            if (ext_selected[2] == TEXT_SEARCH_MAX_LENGTH) { ext_selected[2] = TEXT_SEARCH_MAX_LENGTH - 1; }
            if (file_buffer[ext_selected[2]] == 0x00) file_buffer[ext_selected[2]] = 'A';
            redraw_and_repeat_horizontal();
        } else {
            cheat_button_age_x = 0;
        }
    } else if (ext_selected[0] >= TEXT_ROW_FIRST_RESULT) {
        unsigned int *result = &search_address[ext_selected[0] - TEXT_ROW_FIRST_RESULT];

        if (pad.Buttons & PSP_CTRL_LEFT) {
            (*result)--;
            if (*result < START_ADDRESS) {
                *result = START_ADDRESS;
            }

            redraw_and_repeat_horizontal();
        } else if (pad.Buttons & PSP_CTRL_RIGHT) {
            (*result)++;
            if (*result >= END_ADDRESS) {
                *result = END_ADDRESS - 1;
            }

            redraw_and_repeat_horizontal();
        } else {
            cheat_button_age_x = 0;
        }
    }

    if (menu_circle_released(pad_buttons)) {
        if (ext_selected[3]) {
            ext_selected[3] = 0;
            redraw_and_wait();
        } else {
            cheat_selected = 0;
            close_ext_menu();
            return;
        }
    }
}
