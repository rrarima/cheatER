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
#include "pointer.h"
#include "search.h"
#include "usb.h"
#include "watch.h"
#include "writers.h"


#define STICK_SCROLL_DELAY_US 18750
#define MESSAGE_DISPLAY_US 3000000
#define USB_MESSAGE_DISPLAY_US 2000000


#define STICK_CENTER 127
#define STICK_DEADZONE 40

#define RAM_DUMP_SIZE (USER_MEM_END - USER_MEM_BASE)
#define SEARCH_RAM_PATH "ms0:/search.ram"

#define ADDRESS_LAST_DIGIT 7
#define LAST_VISIBLE_ROW (VISIBLE_ROWS - 1)
#define DECODE_ADDRESS_MAX 0x49FFFFA8
#define WORD_SIZE 4

#define NEW_CHEAT_SIZE_BYTES 4
#define NEW_CHEAT_DEFAULT_OFFSET (USER_MEM_START - USER_MEM_BASE)
#define CHEAT_HZ_STEP_US 15625
#define TOOLS_WRITER_OFFSETS 8
#define WATCH_REDRAW_US 250000
#define UNDO_MAX 64


enum {
    BROWSE_COLUMN_ADDRESS = 0,
    BROWSE_COLUMN_HEX,
    BROWSE_COLUMN_TEXT
};

enum {
    DECODE_COLUMN_ADDRESS = 0,
    DECODE_COLUMN_VALUE
};

enum {
    FRESH_SEARCH_EXACT = 0,
    FRESH_SEARCH_DUMP_8BIT,
    FRESH_SEARCH_DUMP_16BIT,
    FRESH_SEARCH_DUMP_32BIT,
    FRESH_SEARCH_TEXT
};

enum {
    ACTIVE_SEARCH_EXACT = 0,
    ACTIVE_SEARCH_DIFF,
    ACTIVE_SEARCH_RESULTS,
    ACTIVE_SEARCH_RESET
};

enum {
    SETTING_PAUSE_GAME = 0,
    SETTING_ADD_EMPTY_CHEAT,
    SETTING_RESET_CODES,
    SETTING_DUMP_RAM,
    SETTING_BROWSER_LINE_BYTES,
    SETTING_BROWSER_REAL_ADDRESSES,
    SETTING_DECODER_REAL_ADDRESSES,
    SETTING_NEW_CHEAT_REAL_ADDRESSES,
    SETTING_CHEAT_HZ,
    SETTING_SAVE_CHEATS,
    SETTING_USB,
    SETTING_RELOAD_CHEATS,
    SETTING_IMPORT_CWCHEAT,
    SETTING_LAST = SETTING_IMPORT_CWCHEAT
};

static const unsigned int tools_ranges[] = {0x100, 0x400, 0x1000, 0x4000, 0x10000, 0x40000};
#define TOOLS_RANGE_COUNT (sizeof(tools_ranges) / sizeof(tools_ranges[0]))


static void menu_key_repeat(unsigned char *age) {
    if (*age < KEY_REPEAT_MAX_AGE) (*age)++;
    menu_key_delay(KEY_TAP_DELAY_US - (KEY_REPEAT_SPEEDUP_US * (*age)));
}

static void menu_draw_and_repeat(unsigned char *age) {
    menu_draw();
    menu_key_repeat(age);
}

static void menu_slow_action_delay(void) {
    menu_key_delay(KEY_TAP_DELAY_US);
}

static void select_previous_row(unsigned int last_row) {
    if (cheat_selected > 0) {
        cheat_selected--;
    } else {
        cheat_selected = last_row;
    }
}

static void select_next_row(unsigned int last_row) {
    if (cheat_selected < last_row) {
        cheat_selected++;
    } else if (cheat_selected == last_row) {
        cheat_selected = 0;
    }
}

static void navigate_rows(unsigned int last_row) {
    if (pad.Buttons & PSP_CTRL_UP) {
        select_previous_row(last_row);
        menu_draw_and_repeat(&cheat_button_age_y);
    } else if (pad.Buttons & PSP_CTRL_DOWN) {
        select_next_row(last_row);
        menu_draw_and_repeat(&cheat_button_age_y);
    } else {
        cheat_button_age_y = 0;
    }
}

static void show_message(unsigned int color, const char *text) {
    LINE_CLEAR(HELP_LINE);
    pspDebugScreenSetTextColor(color);
    pspDebugScreenPuts(text);
    sceKernelDelayThread(MESSAGE_DISPLAY_US);
}

static void open_ext_menu(unsigned char menu, unsigned int first_selected) {
    menu_clear_screen();
    ext_selected[0] = first_selected;
    ext_selected[1] = ext_selected[2] = ext_selected[3] = 0;
    ext_menu = menu;
    ext_opt = 0;
    menu_draw();
}

static int is_editing(void) {
    return ext_selected[3];
}

static void toggle_editing(void) {
    ext_selected[3] = !ext_selected[3];
}

static unsigned int hex_digit_weight(unsigned int digit) {
    return 1u << (4 * (ADDRESS_LAST_DIGIT - digit));
}

static int cursor_underflowed(unsigned int cursor) {
    return (signed) cursor == -1;
}

static int stick_offset_y(void) {
    return (signed) (pad.Ly - STICK_CENTER);
}

static int stick_pushed_y(void) {
    return (abs(stick_offset_y()) - STICK_DEADZONE) > 0;
}

static void flush_caches(void *address, unsigned int size) {
    sceKernelDcacheWritebackInvalidateRange(address, size);
    sceKernelIcacheInvalidateRange(address, size);
}

static void clamp_browse_address(void) {
    if (browse_address < START_ADDRESS) {
        browse_address = START_ADDRESS;
    }
    if (browse_address > (END_ADDRESS - (VISIBLE_ROWS * browse_lines))) {
        browse_address = (END_ADDRESS - (VISIBLE_ROWS * browse_lines));
    }
}

static void clamp_decode_address(void) {
    if (decode_address < START_ADDRESS) {
        decode_address = START_ADDRESS;
    }
    if (decode_address > DECODE_ADDRESS_MAX) {
        decode_address = DECODE_ADDRESS_MAX;
    }
}

static unsigned int cheats_marked_count(void) {
    unsigned int counter;
    unsigned int marked = 0;
    for (counter = 0; counter < cheat_total; counter++) {
        if (cheat[counter].flags & FLAG_MARKED_FOR_DELETE) marked++;
    }
    return marked;
}

static void cheats_clear_marks(void) {
    unsigned int counter;
    for (counter = 0; counter < cheat_total; counter++) cheat[counter].flags &= ~FLAG_MARKED_FOR_DELETE;
}

static void delete_marked_or_selected_cheats(void) {
    int deleted;

    if (!cheats_marked_count()) cheat[cheat_selected].flags |= FLAG_MARKED_FOR_DELETE;
    deleted = cheat_delete_marked();
    if (deleted == CHEAT_FILE_NOT_REWRITTEN) {
        cheats_clear_marks();
        show_message(COLOR_ERROR, "ERROR: Couldn't rewrite the cheat file. Nothing deleted");
    }
    if (cheat_selected >= cheat_total) {
        cheat_selected = (cheat_total > 0) ? (cheat_total - 1) : 0;
    }
    menu_clear_screen();
    menu_draw();
    menu_key_delay(KEY_TAP_DELAY_US);
}

static void toggle_mark_and_move_down(void) {
    cheat[cheat_selected].flags ^= FLAG_MARKED_FOR_DELETE;
    if (cheat_selected + 1 < cheat_total) cheat_selected++;
    menu_draw_and_repeat(&cheat_button_age_y);
}

static void wait_until_select_released(void) {
    while (pad.Buttons & PSP_CTRL_SELECT) {
        sceKernelDelayThread(10000);
        sceCtrlPeekBufferPositive(&pad, 1);
    }
}

static void toggle_selected_cheat(unsigned char flag_to_toggle, unsigned char flag_to_clear) {
    cheat[cheat_selected].flags ^= flag_to_toggle;
    cheat[cheat_selected].flags &= ~flag_to_clear;
    cheat[cheat_selected].flags |= FLAG_FRESH;

    menu_draw();
    cheat_apply(0);

    menu_key_delay(KEY_TAP_DELAY_US);
}

void menu_input_cheats_tab(void) {
    if (cheat_delete_armed) {
        if (pad.Buttons & PSP_CTRL_CROSS) {
            cheat_delete_armed = 0;
            delete_marked_or_selected_cheats();
        } else if (pad.Buttons & PLAYER_BUTTONS & ~PSP_CTRL_SELECT) {
            cheat_delete_armed = 0;
            menu_draw();
            menu_key_delay(KEY_TAP_DELAY_US);
        }
        return;
    }

    if (!cheat_total) return;

    navigate_rows(cheat_total - 1);

    if (pad.Buttons & PSP_CTRL_CROSS) {
        toggle_selected_cheat(FLAG_SELECTED, FLAG_CONSTANT);
    } else if (pad.Buttons & PSP_CTRL_SQUARE) {
        toggle_selected_cheat(FLAG_CONSTANT, FLAG_SELECTED);
    } else if (pad.Buttons & PSP_CTRL_TRIANGLE) {
        open_ext_menu(EXT_EDIT_CHEAT, cheat[cheat_selected].block);

        menu_key_delay(KEY_TAP_DELAY_US);
    } else if (pad.Buttons & PSP_CTRL_START) {
        toggle_mark_and_move_down();
    } else if (pad.Buttons & PSP_CTRL_SELECT) {
        cheat_delete_armed = 1;
        menu_draw();
        wait_until_select_released();
    }
}

static void set_search_size_flag(unsigned char size_flag) {
    search_history[0].flags = (search_history[0].flags & (~FLAG_DWORD)) | size_flag;
}

static void searcher_dump_ram_and_start(void) {
    int fd = sceIoOpen(SEARCH_RAM_PATH, PSP_O_WRONLY | PSP_O_CREAT, 0777);
    if (fd <= 0) return;

    if (sceIoWrite(fd, (void *) USER_MEM_BASE, RAM_DUMP_SIZE) == RAM_DUMP_SIZE) {
        sceIoClose(fd);

        cheat_search = 1;
        switch (cheat_selected) {
            case FRESH_SEARCH_DUMP_8BIT:
                set_search_size_flag(FLAG_BYTE);
                break;
            case FRESH_SEARCH_DUMP_16BIT:
                set_search_size_flag(FLAG_WORD);
                break;
            case FRESH_SEARCH_DUMP_32BIT:
                set_search_size_flag(FLAG_DWORD);
                break;
        }

        menu_clear_screen();
        tab_selected = TAB_SEARCHER;
        cheat_selected = ACTIVE_SEARCH_DIFF;
        menu_draw();
        show_message(COLOR_HELP, "Now, resume the game!");
    } else {
        sceIoClose(fd);

        sceIoRemove(SEARCH_RAM_PATH);

        show_message(COLOR_ERROR, "ERROR: MemoryStick out of Space!");
    }
}

static void searcher_press_fresh_row(void) {
    if (cheat_selected == FRESH_SEARCH_EXACT) {
        open_ext_menu(EXT_SEARCH, 0);
        cheat_search = 1;
    } else if (cheat_selected == FRESH_SEARCH_TEXT) {
        search_result_counter = 0;
        memset(file_buffer, 0, 50);
        file_buffer[0] = 'A';
        open_ext_menu(EXT_TEXT_SEARCH, 0);
    } else {
        searcher_dump_ram_and_start();
    }
}

static void searcher_delete_search_files(void) {
    sceIoRemove(SEARCH_RAM_PATH);

    while (search_max > 0) {
        snprintf(buffer, sizeof(buffer), "ms0:/search%d.dat", search_max);
        sceIoRemove(buffer);
        search_max--;
    }

    search_no = 0;
    cheat_search = 0;
    cheat_selected = 0;
    search_result_counter = 0;
    search_marks_clear();
    search_window_load(0);
}

static void searcher_press_active_row(void) {
    if (cheat_selected == ACTIVE_SEARCH_EXACT) {
        open_ext_menu(EXT_SEARCH, 0);
    } else if (cheat_selected == ACTIVE_SEARCH_DIFF) {
        open_ext_menu(EXT_DIFF_SEARCH, 0);
    } else if (cheat_selected == ACTIVE_SEARCH_RESULTS) {
        unsigned int first_result_cursor = (search_no && search_window_count) ? 3 : 0;
        unsigned char results_menu = (search_no && search_mode_compares_with_last_step(search_history[1].std_val)) ? EXT_DIFF_SEARCH
                                                                                                    : EXT_SEARCH;
        open_ext_menu(results_menu, first_result_cursor);
    } else if (cheat_selected == ACTIVE_SEARCH_RESET) {
        searcher_delete_search_files();
    }
}

void menu_input_searcher_tab(void) {
    navigate_rows(cheat_search ? ACTIVE_SEARCH_RESET : FRESH_SEARCH_TEXT);

    if (pad.Buttons & PSP_CTRL_CROSS) {
        if (!cheat_search) {
            searcher_press_fresh_row();
        } else {
            searcher_press_active_row();
        }

        menu_draw();
        menu_key_delay(KEY_TAP_DELAY_US);
    }
}

static void browse_cursor_left(void) {
    browse_x--;
    switch (browse_c) {
        case BROWSE_COLUMN_ADDRESS:
            if (cursor_underflowed(browse_x)) { browse_x = 0; }
            break;
        case BROWSE_COLUMN_HEX:
            if (cursor_underflowed(browse_x)) {
                browse_x = ADDRESS_LAST_DIGIT;
                browse_c--;
            }
            break;
        case BROWSE_COLUMN_TEXT:
            if (cursor_underflowed(browse_x)) {
                browse_x = (2 * browse_lines) - 1;
                browse_c--;
            }
            break;
    }
}

static void browse_cursor_right(void) {
    browse_x++;
    switch (browse_c) {
        case BROWSE_COLUMN_ADDRESS:
            if (browse_x > ADDRESS_LAST_DIGIT) {
                browse_x = 0;
                browse_c++;
            }
            break;
        case BROWSE_COLUMN_HEX:
            if (browse_x > ((2 * browse_lines) - 1)) {
                browse_x = 0;
                browse_c++;
            }
            break;
        case BROWSE_COLUMN_TEXT:
            if (browse_x > (browse_lines - 1)) { browse_x = browse_lines - 1; }
            break;
    }
}

static void browse_switch_hex_text_column(void) {
    if (browse_c == BROWSE_COLUMN_HEX) {
        browse_c = BROWSE_COLUMN_TEXT;
        browse_x = browse_x / 2;
    } else if (browse_c == BROWSE_COLUMN_TEXT) {
        browse_c = BROWSE_COLUMN_HEX;
        browse_x = 2 * browse_x + 1;
    }
}

typedef struct UndoEdit {
    unsigned int address;
    unsigned int value_before;
    unsigned char size;
} UndoEdit;

static UndoEdit undo_list[UNDO_MAX];
static unsigned int undo_count = 0;
static unsigned int undo_next = 0;

static void remember_value_before_edit(unsigned int address, unsigned char size) {
    UndoEdit *e;

    if (undo_count) {
        UndoEdit *previous_edit = &undo_list[(undo_next + UNDO_MAX - 1) % UNDO_MAX];
        // Holding up/down steps the same byte many times; undo should go back past all of them
        if ((previous_edit->address == address) && (previous_edit->size == size)) return;
    }
    e = &undo_list[undo_next];
    e->address = address;
    e->size = size;
    e->value_before = (size == 1) ? *((unsigned char *) address) : *((unsigned int *) address);
    undo_next = (undo_next + 1) % UNDO_MAX;
    if (undo_count < UNDO_MAX) undo_count++;
}

static void undo_last_edit(void) {
    UndoEdit *e;

    if (!undo_count) {
        show_message(COLOR_HELP, "Nothing to undo");
        return;
    }
    undo_next = (undo_next + UNDO_MAX - 1) % UNDO_MAX;
    undo_count--;
    e = &undo_list[undo_next];
    if (e->size == 1) {
        *((unsigned char *) e->address) = (unsigned char) e->value_before;
    } else {
        *((unsigned int *) e->address) = e->value_before;
    }
    flush_caches((void *) e->address, e->size);

    menu_draw();
    LINE_CLEAR(HELP_LINE);
    pspDebugScreenSetTextColor(COLOR_WHITE);
    snprintf(buffer, sizeof(buffer), "Undone: 0x%08X is back to 0x%0*X (%u more to undo)", e->address & ~UNCACHED,
             e->size * 2, e->value_before, undo_count);
    pspDebugScreenPuts(buffer);
    sceKernelDelayThread(MESSAGE_DISPLAY_US / 3);
}

static void poke_byte(unsigned int address, int delta) {
    unsigned char *target = (unsigned char *) address;
    remember_value_before_edit(address, 1);
    *target += delta;
    flush_caches(target, 1);
}

// direction is +1 to step the digit or byte up, -1 to step it down
static void browse_edit_value(int direction) {
    unsigned int byte_address = (browse_address + (browse_y * browse_lines));

    switch (browse_c) {
        case BROWSE_COLUMN_ADDRESS:
            browse_address += (unsigned int) direction * hex_digit_weight(browse_x);
            clamp_browse_address();
            break;
        case BROWSE_COLUMN_HEX:
            poke_byte(byte_address + (browse_x / 2), direction * ((browse_x & 1) ? 0x01 : 0x10));
            break;
        case BROWSE_COLUMN_TEXT:
            poke_byte(byte_address + browse_x, direction);
            break;
    }
    menu_draw_and_repeat(&cheat_button_age_y);
}

static void browse_scroll_line(int direction) {
    browse_address += (unsigned int) direction * browse_lines;
    clamp_browse_address();
    menu_draw_and_repeat(&cheat_button_age_y);
}

void menu_input_browser_tab(void) {
    if (pad.Buttons & PSP_CTRL_SELECT) {
        copy_menu = 1;
        menu_draw();
        menu_key_delay(KEY_TAP_DELAY_US);
    }
    if (pad.Buttons & PSP_CTRL_START) {
        undo_last_edit();
        menu_draw();
        menu_key_delay(KEY_TAP_DELAY_US);
    }
    if (pad.Buttons & PSP_CTRL_CROSS) {
        toggle_editing();
        menu_draw();
        menu_key_delay(KEY_TAP_DELAY_US);
    }

    if (pad.Buttons & PSP_CTRL_LEFT) {
        browse_cursor_left();
        menu_draw_and_repeat(&cheat_button_age_x);
    } else if (pad.Buttons & PSP_CTRL_RIGHT) {
        browse_cursor_right();
        menu_draw_and_repeat(&cheat_button_age_x);
    } else {
        cheat_button_age_x = 0;
    }

    if (is_editing()) {
        if (pad.Buttons & PSP_CTRL_SQUARE) {
            browse_switch_hex_text_column();
            menu_draw();
            menu_key_delay(KEY_TAP_DELAY_US);
        }
        if (pad.Buttons & PSP_CTRL_UP) {
            browse_edit_value(1);
        } else if (pad.Buttons & PSP_CTRL_DOWN) {
            browse_edit_value(-1);
        } else {
            cheat_button_age_y = 0;
        }
    } else if (pad.Buttons & PSP_CTRL_SQUARE) {
        if (pad.Buttons & PSP_CTRL_UP) {
            browse_scroll_line(-1);
        } else if (pad.Buttons & PSP_CTRL_DOWN) {
            browse_scroll_line(1);
        } else {
            cheat_button_age_y = 0;
        }
        if (stick_pushed_y()) {
            browse_address += (stick_offset_y() / browse_lines) * 64;
            clamp_browse_address();
            menu_draw();
            sceKernelDelayThread(STICK_SCROLL_DELAY_US);
        }
    } else {
        if (pad.Buttons & PSP_CTRL_UP) {
            if (browse_y > 0) {
                browse_y--;
            } else if (browse_y == 0) {
                browse_address -= browse_lines;
                clamp_browse_address();
            }
            menu_draw_and_repeat(&cheat_button_age_y);
        } else if (pad.Buttons & PSP_CTRL_DOWN) {
            if (browse_y < LAST_VISIBLE_ROW) {
                browse_y++;
            } else if (browse_y == LAST_VISIBLE_ROW) {
                browse_address += browse_lines;
                clamp_browse_address();
            }
            menu_draw_and_repeat(&cheat_button_age_y);
        } else {
            cheat_button_age_y = 0;
        }
    }
}

static void decode_cursor_left(void) {
    decode_x--;
    switch (decode_c) {
        case DECODE_COLUMN_ADDRESS:
            if (cursor_underflowed(decode_x)) { decode_x = 0; }
            break;
        case DECODE_COLUMN_VALUE:
            if (cursor_underflowed(decode_x)) {
                decode_x = ADDRESS_LAST_DIGIT;
                decode_c--;
            }
            break;
    }
}

static void decode_cursor_right(void) {
    decode_x++;
    switch (decode_c) {
        case DECODE_COLUMN_ADDRESS:
            if (decode_x > ADDRESS_LAST_DIGIT) {
                decode_x = 0;
                decode_c++;
            }
            break;
        case DECODE_COLUMN_VALUE:
            if (decode_x > ADDRESS_LAST_DIGIT) { decode_x = ADDRESS_LAST_DIGIT; }
            break;
    }
}

// direction is +1 to step the digit up, -1 to step it down
static void decode_edit_value(int direction) {
    switch (decode_c) {
        case DECODE_COLUMN_ADDRESS:
            if (decode_x == ADDRESS_LAST_DIGIT) {
                decode_address += (unsigned int) direction * WORD_SIZE;
            } else {
                decode_address += (unsigned int) direction * hex_digit_weight(decode_x);
            }
            clamp_decode_address();
            break;
        case DECODE_COLUMN_VALUE: {
            unsigned int *word = (unsigned int *) (decode_address + (decode_y * WORD_SIZE));
            remember_value_before_edit((unsigned int) word, WORD_SIZE);
            *word += (unsigned int) direction * hex_digit_weight(decode_x);
            flush_caches(word, WORD_SIZE);
            break;
        }
    }
    menu_draw_and_repeat(&cheat_button_age_y);
}

void menu_input_decoder_tab(void) {
    if (pad.Buttons & PSP_CTRL_SELECT) {
        copy_menu = 1;
        menu_draw();
        menu_key_delay(KEY_TAP_DELAY_US);
    }
    if (pad.Buttons & PSP_CTRL_START) {
        undo_last_edit();
        menu_draw();
        menu_key_delay(KEY_TAP_DELAY_US);
    }
    if (pad.Buttons & PSP_CTRL_CROSS) {
        toggle_editing();
        menu_draw();
        menu_key_delay(KEY_TAP_DELAY_US);
    }

    if (pad.Buttons & PSP_CTRL_LEFT) {
        decode_cursor_left();
        menu_draw_and_repeat(&cheat_button_age_x);
    } else if (pad.Buttons & PSP_CTRL_RIGHT) {
        decode_cursor_right();
        menu_draw_and_repeat(&cheat_button_age_x);
    } else {
        cheat_button_age_x = 0;
    }

    if (is_editing()) {
        if (pad.Buttons & PSP_CTRL_UP) {
            decode_edit_value(1);
        } else if (pad.Buttons & PSP_CTRL_DOWN) {
            decode_edit_value(-1);
        } else {
            cheat_button_age_y = 0;
        }
    } else if (pad.Buttons & PSP_CTRL_SQUARE) {
        if (pad.Buttons & PSP_CTRL_UP) {
            if (decode_address > START_ADDRESS) {
                decode_address -= WORD_SIZE;
            }
            menu_draw_and_repeat(&cheat_button_age_y);
        } else if (pad.Buttons & PSP_CTRL_DOWN) {
            if (decode_address < DECODE_ADDRESS_MAX) {
                decode_address += WORD_SIZE;
            }
            menu_draw_and_repeat(&cheat_button_age_y);
        } else {
            cheat_button_age_y = 0;
        }
        if (stick_pushed_y()) {
            decode_address += (stick_offset_y() / browse_lines) * browse_lines;
            clamp_decode_address();
            menu_draw();
            sceKernelDelayThread(STICK_SCROLL_DELAY_US);
        }
    } else {
        if (pad.Buttons & PSP_CTRL_UP) {
            if (decode_y > 0) {
                decode_y--;
            } else if (decode_y == 0) {
                if (decode_address > START_ADDRESS) {
                    decode_address -= WORD_SIZE;
                }
            }
            menu_draw_and_repeat(&cheat_button_age_y);
        } else if (pad.Buttons & PSP_CTRL_DOWN) {
            if (decode_y < LAST_VISIBLE_ROW) {
                decode_y++;
            } else if (decode_y == LAST_VISIBLE_ROW) {
                if (decode_address < DECODE_ADDRESS_MAX) {
                    decode_address += WORD_SIZE;
                }
            }
            menu_draw_and_repeat(&cheat_button_age_y);
        } else {
            cheat_button_age_y = 0;
        }
    }
}

static void menu_tools_scan_done(int finished) {
    if (!finished) {
        snprintf(ptr_status, sizeof(ptr_status), "Scan aborted: %u found so far", ptr_found);
    } else if (ptr_count == 0) {
        snprintf(ptr_status, sizeof(ptr_status), "No pointers found. Try a bigger Max offset");
    } else {
        snprintf(ptr_status, sizeof(ptr_status), "%u pointers found. Change level, then Re-check", ptr_found);
    }
    cheat_selected = ptr_count ? TOOLS_ROWS : TOOLS_ROW_SCAN;
}

// The last digit steps by a whole word so the address stays word aligned
static void tools_step_origin_address(void) {
    unsigned int step = (track_x == ADDRESS_LAST_DIGIT) ? WORD_SIZE : hex_digit_weight(track_x);
    unsigned int origin = ptr_origin & ~UNCACHED;
    if (pad.Buttons & PSP_CTRL_UP) {
        origin = ((USER_MEM_END - WORD_SIZE - origin) < step) ? (USER_MEM_END - WORD_SIZE) : (origin + step);
    } else {
        origin = ((origin - USER_MEM_START) < step) ? USER_MEM_START : (origin - step);
    }
    ptr_origin = origin & ~(WORD_SIZE - 1u);
    if (!ptr_depth) ptr_target = ptr_origin;
    menu_draw();
    menu_key_repeat(&cheat_button_age_y);
}

static void tools_edit_origin_address(void) {
    if (pad.Buttons & PSP_CTRL_CROSS) {
        toggle_editing();
        menu_draw();
        menu_key_delay(KEY_TAP_DELAY_US);
    } else if (pad.Buttons & PSP_CTRL_LEFT) {
        if (track_x > 0) track_x--;
        menu_draw_and_repeat(&cheat_button_age_x);
    } else if (pad.Buttons & PSP_CTRL_RIGHT) {
        if (track_x < ADDRESS_LAST_DIGIT) track_x++;
        menu_draw_and_repeat(&cheat_button_age_x);
    } else if (pad.Buttons & (PSP_CTRL_UP | PSP_CTRL_DOWN)) {
        tools_step_origin_address();
    } else {
        cheat_button_age_x = 0;
        cheat_button_age_y = 0;
    }
}

static void tools_change_max_offset(void) {
    unsigned int i;

    for (i = 0; (i < TOOLS_RANGE_COUNT - 1) && (tools_ranges[i] < ptr_range); i++) {}
    if ((pad.Buttons & PSP_CTRL_LEFT) && (i > 0)) i--;
    if ((pad.Buttons & PSP_CTRL_RIGHT) && (i < TOOLS_RANGE_COUNT - 1)) i++;
    ptr_range = tools_ranges[i];
    menu_draw();
    menu_key_delay(KEY_TAP_DELAY_US);
}

static void tools_add_origin_as_cheat(void) {
    unsigned int before = cheat_total;
    unsigned int origin = ptr_origin & ~UNCACHED;
    cheat_new(NEW_CHEAT_SIZE_BYTES, origin - USER_MEM_BASE, *((volatile unsigned int *) origin));
    snprintf(ptr_status, sizeof(ptr_status), (cheat_total > before) ? "Added '%s' to the Cheats List"
                                                                     : "No room for more cheats",
             (cheat_total > before) ? (char *) cheat[cheat_total - 1].name : "");
}

static void tools_add_pointer_as_cheat(void) {
    if (pointer_add_cheat(cheat_selected - TOOLS_ROWS)) {
        snprintf(ptr_status, sizeof(ptr_status), "Added '%s' to the Cheats List",
                 (char *) cheat[cheat_total - 1].name);
    } else {
        snprintf(ptr_status, sizeof(ptr_status), "No room for more cheats");
    }
}

static unsigned int tools_list_count(void) {
    return (tools_list == TOOLS_LIST_WRITERS) ? writer_count : ptr_count;
}

// Stores using the same struct offset as a pointer to the value are the "maybe" writers of a heap value
static unsigned int pointer_offsets_into_struct(unsigned int *offsets, unsigned int max) {
    unsigned int count = 0;
    unsigned int i;
    unsigned int j;

    if (ptr_depth || !ptr_scanned) return 0;
    for (i = 0; (i < ptr_count) && (count < max); i++) {
        unsigned int offset = ptr_list[i].offset;
        int seen = 0;
        if (offset >= 0x8000) continue;
        for (j = 0; j < count; j++) seen |= (offsets[j] == offset);
        if (!seen) offsets[count++] = offset;
    }
    return count;
}

static void tools_find_writers(void) {
    unsigned int offsets[TOOLS_WRITER_OFFSETS];
    unsigned int offset_count = pointer_offsets_into_struct(offsets, TOOLS_WRITER_OFFSETS);

    LINE_CLEAR(HELP_LINE);
    pspDebugScreenSetTextColor(COLOR_HELP);
    pspDebugScreenPuts("Reading the game's code...");
    writer_scan(ptr_origin & ~UNCACHED, offsets, offset_count);
    tools_list = TOOLS_LIST_WRITERS;

    if (writer_count) {
        snprintf(ptr_status, sizeof(ptr_status), "%u found. X on one adds a cheat that NOPs it", writer_found);
        cheat_selected = TOOLS_ROWS;
    } else if (!pointer_is_static(ptr_origin) && !offset_count) {
        snprintf(ptr_status, sizeof(ptr_status), "None. Heap value: Scan for pointers first, then retry");
    } else {
        snprintf(ptr_status, sizeof(ptr_status), "No code found that writes there");
    }
}

static void tools_add_cheat_that_nops_writer(unsigned int index) {
    unsigned int pc = writer_list[index].pc;
    if (cheat_new(NEW_CHEAT_SIZE_BYTES, pc - USER_MEM_BASE, 0)) {
        snprintf((char *) cheat[cheat_total - 1].name, sizeof(cheat[0].name), "NOP 0x%08X", pc);
        snprintf(ptr_status, sizeof(ptr_status), "Added '%s'. Turn it on to test it", (char *) cheat[cheat_total - 1].name);
    } else {
        snprintf(ptr_status, sizeof(ptr_status), "No room for more cheats");
    }
}

static void tools_show_writer_in_decoder(unsigned int index) {
    unsigned int pc = writer_list[index].pc | UNCACHED;
    unsigned int rows_above = LAST_VISIBLE_ROW / 2;

    decode_address = pc - (rows_above * WORD_SIZE);
    clamp_decode_address();
    decode_y = (pc - decode_address) / WORD_SIZE;
    if (decode_y > LAST_VISIBLE_ROW) decode_y = LAST_VISIBLE_ROW;
    decode_c = DECODE_COLUMN_VALUE;
    decode_x = 0;
    menu_clear_screen();
    cheat_selected = 0;
    tab_selected = TAB_DECODER;
}

static void tools_press_row(void) {
    ptr_status[0] = 0;
    if (cheat_selected == TOOLS_ROW_ADDRESS) {
        toggle_editing();
    } else if (cheat_selected == TOOLS_ROW_FIND_WRITERS) {
        tools_find_writers();
    } else if ((cheat_selected >= TOOLS_ROWS) && (tools_list == TOOLS_LIST_WRITERS)) {
        tools_add_cheat_that_nops_writer(cheat_selected - TOOLS_ROWS);
    } else if (cheat_selected == TOOLS_ROW_SCAN) {
        tools_list = TOOLS_LIST_POINTERS;
        menu_draw();
        menu_tools_scan_done(pointer_scan());
    } else if (cheat_selected == TOOLS_ROW_RECHECK) {
        tools_list = TOOLS_LIST_POINTERS;
        if (!ptr_scanned) {
            snprintf(ptr_status, sizeof(ptr_status), "Scan for pointers first");
        } else {
            pointer_recheck();
            snprintf(ptr_status, sizeof(ptr_status), "%u pointers still lead to 0x%08X", ptr_count,
                     ptr_origin & ~UNCACHED);
        }
    } else if (cheat_selected == TOOLS_ROW_ADD_ORIGIN_CHEAT) {
        tools_add_origin_as_cheat();
    } else if (cheat_selected == TOOLS_ROW_RESET) {
        tools_list = TOOLS_LIST_POINTERS;
        pointer_reset();
        snprintf(ptr_status, sizeof(ptr_status), "Cleared. Back to level 1");
    } else if (cheat_selected >= TOOLS_ROWS) {
        tools_add_pointer_as_cheat();
    }
    menu_draw();
    menu_key_delay(KEY_TAP_DELAY_US);
}

static void tools_find_what_points_here(void) {
    ptr_status[0] = 0;
    if (ptr_depth >= PTR_DEPTH) {
        snprintf(ptr_status, sizeof(ptr_status), "Already %u levels deep, that's the most", PTR_DEPTH + 1);
    } else if (!(ptr_list[cheat_selected - TOOLS_ROWS].score & PTR_SCORE_HEAP)) {
        snprintf(ptr_status, sizeof(ptr_status), "This one is static already. X adds it as a cheat");
    } else {
        menu_draw();
        menu_tools_scan_done(pointer_deeper(cheat_selected - TOOLS_ROWS));
    }
    menu_draw();
    menu_key_delay(KEY_TAP_DELAY_US);
}

void menu_input_tools_tab(void) {
    unsigned int rows = TOOLS_ROWS + tools_list_count();

    if (pad.Buttons & PSP_CTRL_SELECT) {
        copy_menu = 1;
        menu_draw();
        menu_key_delay(KEY_TAP_DELAY_US);
        return;
    }

    if (is_editing()) {
        tools_edit_origin_address();
        return;
    }

    if (pad.Buttons & PSP_CTRL_UP) {
        cheat_selected = (cheat_selected > 0) ? (cheat_selected - 1) : (rows - 1);
        menu_draw_and_repeat(&cheat_button_age_y);
    } else if (pad.Buttons & PSP_CTRL_DOWN) {
        cheat_selected = (cheat_selected < (rows - 1)) ? (cheat_selected + 1) : 0;
        menu_draw_and_repeat(&cheat_button_age_y);
    } else {
        cheat_button_age_y = 0;
    }

    if ((cheat_selected == TOOLS_ROW_MAX_OFFSET) && (pad.Buttons & (PSP_CTRL_LEFT | PSP_CTRL_RIGHT))) {
        tools_change_max_offset();
    }

    if (pad.Buttons & PSP_CTRL_CROSS) {
        tools_press_row();
    } else if ((pad.Buttons & PSP_CTRL_TRIANGLE) && (cheat_selected >= TOOLS_ROWS)) {
        if (tools_list == TOOLS_LIST_WRITERS) {
            tools_show_writer_in_decoder(cheat_selected - TOOLS_ROWS);
            menu_draw();
            menu_key_delay(KEY_TAP_DELAY_US);
            return;
        }
        tools_find_what_points_here();
    }

    // A re-check can shrink the pointer list under the cursor
    rows = TOOLS_ROWS + tools_list_count();
    if (cheat_selected >= rows) cheat_selected = rows - 1;
}

static unsigned int watch_redrawn_at = 0;

static unsigned int watch_size_bytes(unsigned char flags) {
    switch (flags & FLAG_DWORD) {
        case FLAG_BYTE:
            return 1;
        case FLAG_WORD:
            return 2;
    }
    return 4;
}

static void watch_cycle_size_aligning_address(WatchEntry *w) {
    switch (w->width_flags & FLAG_DWORD) {
        case FLAG_BYTE:
            w->width_flags = FLAG_WORD;
            w->cached_address &= ~1u;
            break;
        case FLAG_WORD:
            w->width_flags = FLAG_DWORD;
            w->cached_address &= ~3u;
            break;
        default:
            w->width_flags = FLAG_BYTE;
            break;
    }
    watch_mark_unsaved();
}

static void watch_add_as_cheat(const WatchEntry *w) {
    unsigned int size = watch_size_bytes(w->width_flags);
    unsigned int value = (size == 1) ? *((volatile unsigned char *) w->cached_address)
                                     : ((size == 2) ? *((volatile unsigned short *) w->cached_address)
                                                    : *((volatile unsigned int *) w->cached_address));
    if (!cheat_new((unsigned char) size, w->cached_address - USER_MEM_BASE, value)) {
        show_message(COLOR_ERROR, "No room for more cheats");
        return;
    }
    if (w->name[0]) snprintf((char *) cheat[cheat_total - 1].name, sizeof(cheat[0].name), "%s", w->name);
    LINE_CLEAR(HELP_LINE);
    pspDebugScreenSetTextColor(COLOR_WHITE);
    snprintf(buffer, sizeof(buffer), "Added '%s' to the Cheats List", (char *) cheat[cheat_total - 1].name);
    pspDebugScreenPuts(buffer);
    sceKernelDelayThread(MESSAGE_DISPLAY_US / 2);
}

static void watch_trim_name(WatchEntry *w) {
    int end = (int) strlen(w->name);
    while ((end > 0) && (w->name[end - 1] == ' ')) w->name[--end] = 0;
}

static void watch_handle_rename_buttons(WatchEntry *w) {
    unsigned char *letter;

    if (pad.Buttons & PSP_CTRL_CROSS) {
        toggle_editing();
        watch_trim_name(w);
        watch_mark_unsaved();
        menu_draw();
        menu_key_delay(KEY_TAP_DELAY_US);
        return;
    }
    if (pad.Buttons & PSP_CTRL_LEFT) {
        if (ext_selected[2] > 0) ext_selected[2]--;
        menu_draw_and_repeat(&cheat_button_age_x);
    } else if (pad.Buttons & PSP_CTRL_RIGHT) {
        if ((ext_selected[2] < WATCH_NAME_MAX - 1) && w->name[ext_selected[2]]) ext_selected[2]++;
        if (!w->name[ext_selected[2]]) {
            w->name[ext_selected[2]] = ' ';
            w->name[ext_selected[2] + 1] = 0;
        }
        menu_draw_and_repeat(&cheat_button_age_x);
    } else {
        cheat_button_age_x = 0;
    }

    letter = (unsigned char *) &w->name[ext_selected[2]];
    if (pad.Buttons & PSP_CTRL_UP) {
        *letter = next_search_char(*letter);
        watch_mark_unsaved();
        menu_draw_and_repeat(&cheat_button_age_y);
    } else if (pad.Buttons & PSP_CTRL_DOWN) {
        *letter = previous_search_char(*letter);
        watch_mark_unsaved();
        menu_draw_and_repeat(&cheat_button_age_y);
    } else {
        cheat_button_age_y = 0;
    }
}

static void watch_redraw_values_while_idle(void) {
    unsigned int now = sceKernelGetSystemTimeLow();
    if (pad.Buttons & PLAYER_BUTTONS) return;
    if ((now - watch_redrawn_at) < WATCH_REDRAW_US) return;
    watch_redrawn_at = now;
    menu_draw();
}

void menu_input_watch_tab(void) {
    WatchEntry *w;

    if (pad.Buttons & PSP_CTRL_SELECT) {
        copy_menu = 1;
        menu_draw();
        menu_key_delay(KEY_TAP_DELAY_US);
        return;
    }
    if (!watch_count) return;
    if (cheat_selected >= watch_count) cheat_selected = watch_count - 1;
    w = &watch_list[cheat_selected];

    if (is_editing()) {
        watch_handle_rename_buttons(w);
        return;
    }

    navigate_rows(watch_count - 1);

    if (pad.Buttons & PSP_CTRL_CROSS) {
        toggle_editing();
        ext_selected[2] = 0;
        if (!w->name[0]) snprintf(w->name, sizeof(w->name), "A");
        menu_draw();
        menu_key_delay(KEY_TAP_DELAY_US);
    } else if (pad.Buttons & PSP_CTRL_SQUARE) {
        watch_cycle_size_aligning_address(w);
        menu_draw();
        menu_key_delay(KEY_TAP_DELAY_US);
    } else if (pad.Buttons & PSP_CTRL_TRIANGLE) {
        watch_remove(cheat_selected);
        if ((cheat_selected >= watch_count) && (cheat_selected > 0)) cheat_selected--;
        menu_clear_screen();
        menu_draw();
        menu_key_delay(KEY_TAP_DELAY_US);
    } else if (pad.Buttons & PSP_CTRL_START) {
        watch_add_as_cheat(w);
        menu_draw();
        menu_key_delay(KEY_TAP_DELAY_US);
    } else {
        watch_redraw_values_while_idle();
    }
}

static void settings_toggle_game_pause(void) {
    cheat_pause = !cheat_pause;
    menu_draw();

    if (cheat_pause) {
        game_pause(thid);
    } else {
        game_resume(thid);
    }
}

static void settings_add_empty_cheat(void) {
    cheat_new(NEW_CHEAT_SIZE_BYTES, NEW_CHEAT_DEFAULT_OFFSET, 0);

    menu_clear_screen();
    ext_selected[1] = ext_selected[2] = ext_selected[3] = 0;
    ext_selected[0] = cheat[cheat_total - 1].block;
    cheat_selected = cheat_total - 1;
    ext_menu = EXT_EDIT_CHEAT;
    ext_opt = EDITOR_RETURN_SETTINGS;
    menu_draw();
    menu_key_delay(KEY_TAP_DELAY_US);
}

static void read_original_values_from_dump(int fd, unsigned int cheat_index) {
    CheatPtr p;
    unsigned int block_index = cheat[cheat_index].block;

    cheat_ptr_start(&p);
    while (block_index < cheat[cheat_index].block + cheat[cheat_index].len) {
        if (block[block_index].flags & FLAG_DMA) {
            cheat_ptr_line(&p, &block[block_index], fd);
        } else {
            unsigned int address = cheat_line_address(&p, &block[block_index]);
            if (address) {
                sceIoLseek(fd, address - USER_MEM_BASE, SEEK_SET);
                switch (block[block_index].flags & FLAG_DWORD) {
                    case FLAG_DWORD:
                        sceIoRead(fd, &block[block_index].std_val, sizeof(unsigned int));
                        break;
                    case FLAG_WORD:
                        block[block_index].std_val = 0;
                        sceIoRead(fd, &block[block_index].std_val, sizeof(unsigned short));
                        break;
                    case FLAG_BYTE:
                        block[block_index].std_val = 0;
                        sceIoRead(fd, &block[block_index].std_val, sizeof(unsigned char));
                        break;
                }
            }
        }

        block_index++;
    }
}

static void settings_reset_codes_from_dump(void) {
    int fd;
    unsigned int cheat_index;

    snprintf(buffer, sizeof(buffer), "ms0:/dump%d.ram", dump_no);

    fd = sceIoOpen(buffer, PSP_O_RDONLY, 0777);
    if (fd > 0) {
        for (cheat_index = 0; cheat_index < cheat_total; cheat_index++) {
            read_original_values_from_dump(fd, cheat_index);
            cheat_disable(cheat_index);
        }
        sceIoClose(fd);

        cheat_status = 0;
    } else {
        show_message(COLOR_ERROR, "ERROR: Selected RAM Dump # does not exist!");
    }

    menu_draw();
}

static void settings_dump_ram(void) {
    int fd;

    snprintf(buffer, sizeof(buffer), "ms0:/dump%d.ram", dump_no);

    fd = sceIoOpen(buffer, PSP_O_WRONLY | PSP_O_CREAT, 0777);
    if (fd > 0) {
        if (sceIoWrite(fd, (void *) USER_MEM_BASE, RAM_DUMP_SIZE) == RAM_DUMP_SIZE) {
            sceIoClose(fd);

            dump_no++;
        } else {
            sceIoClose(fd);

            sceIoRemove(buffer);

            show_message(COLOR_ERROR, "ERROR: MemoryStick out of Space!");
        }
    }
    menu_draw();
    menu_slow_action_delay();
}

static void settings_toggle_browser_line_bytes(void) {
    if (browse_lines == 8) {
        browse_lines = 16;
    } else {
        browse_lines = 8;
    }
    browse_c = 0;
    browse_x = 0;
    browse_y = 0;
    clamp_browse_address();
    menu_draw();
}

static void settings_toggle_usb(void) {
    if (sceUsbGetState() & PSP_USB_ACTIVATED) {
        stop_usb();
        menu_draw();
    } else {
        int usb_failed_step = start_usb();
        menu_draw();
        if (usb_failed_step != 0) {
            char usb_msg[48];
            snprintf(usb_msg, sizeof(usb_msg), "USB start failed at step %d", usb_failed_step);
            pspDebugScreenSetXY(0, HELP_LINE);
            pspDebugScreenPuts(usb_msg);
            menu_key_delay(USB_MESSAGE_DISPLAY_US);
        }
    }
}

static void settings_import_cwcheat(void) {
    unsigned int added;
    unsigned int skipped;
    enum CwcheatImportResult result;
    char note[68];

    LINE_CLEAR(HELP_LINE);
    pspDebugScreenSetTextColor(COLOR_HELP);
    pspDebugScreenPuts("Reading cheat.db...");
    result = cwcheat_import(&added, &skipped);

    menu_draw();
    if (result == CWCHEAT_NO_DATABASE) {
        show_message(COLOR_ERROR, "No cheat.db in ms0:/seplugins/cheatER/ or ms0:/seplugins/cwcheat/");
    } else if (result == CWCHEAT_GAME_NOT_IN_DATABASE) {
        snprintf(note, sizeof(note), "%s isn't in cheat.db", (char *) game_id);
        show_message(COLOR_ERROR, note);
    } else {
        snprintf(note, sizeof(note), "Added %u codes, skipped %u. Save cheats to keep them", added, skipped);
        show_message(COLOR_WHITE, note);
    }
    menu_draw();
}

static void settings_press_row(void) {
    if (cheat_selected == SETTING_PAUSE_GAME) {
        settings_toggle_game_pause();
    } else if (cheat_selected == SETTING_ADD_EMPTY_CHEAT) {
        settings_add_empty_cheat();
    } else if (cheat_selected == SETTING_RESET_CODES) {
        settings_reset_codes_from_dump();
    } else if (cheat_selected == SETTING_DUMP_RAM) {
        settings_dump_ram();
    } else if (cheat_selected == SETTING_BROWSER_LINE_BYTES) {
        settings_toggle_browser_line_bytes();
    } else if (cheat_selected == SETTING_BROWSER_REAL_ADDRESSES) {
        browse_format = (browse_format == USER_MEM_UNCACHED) ? UNCACHED : USER_MEM_UNCACHED;
        menu_draw();
    } else if (cheat_selected == SETTING_DECODER_REAL_ADDRESSES) {
        decode_format = (decode_format == USER_MEM_UNCACHED) ? UNCACHED : USER_MEM_UNCACHED;
        menu_draw();
    } else if (cheat_selected == SETTING_NEW_CHEAT_REAL_ADDRESSES) {
        cheat_real_default = !cheat_real_default;
        menu_draw();
    } else if (cheat_selected == SETTING_SAVE_CHEATS) {
        cheat_save();
        menu_draw();
        menu_slow_action_delay();
    } else if (cheat_selected == SETTING_USB) {
        settings_toggle_usb();
    } else if (cheat_selected == SETTING_RELOAD_CHEATS) {
        cheat_reload();
        cheat_selected = 0;
        menu_draw();
    } else if (cheat_selected == SETTING_IMPORT_CWCHEAT) {
        settings_import_cwcheat();
    }
    menu_key_delay(KEY_TAP_DELAY_US);
}

void menu_input_settings_tab(void) {
    if (pad.Buttons & PSP_CTRL_UP) {
        select_previous_row(SETTING_LAST);
        menu_draw();
        if (cheat_button_age_y < KEY_REPEAT_MAX_AGE) cheat_button_age_y++;
        menu_key_delay(KEY_TAP_DELAY_US - (KEY_REPEAT_SPEEDUP_US * cheat_button_age_y));
    } else if (pad.Buttons & PSP_CTRL_DOWN) {
        select_next_row(SETTING_LAST);
        menu_draw_and_repeat(&cheat_button_age_y);
    } else {
        cheat_button_age_y = 0;
    }
    if (pad.Buttons & PSP_CTRL_LEFT) {
        if ((cheat_selected == SETTING_CHEAT_HZ) && (cheat_hz > 0)) {
            cheat_hz -= CHEAT_HZ_STEP_US;
        }
        if (((cheat_selected == SETTING_DUMP_RAM) || (cheat_selected == SETTING_RESET_CODES)) && (dump_no > 0)) {
            dump_no--;
        }
        menu_draw_and_repeat(&cheat_button_age_x);
    } else if (pad.Buttons & PSP_CTRL_RIGHT) {
        if (cheat_selected == SETTING_CHEAT_HZ) {
            cheat_hz += CHEAT_HZ_STEP_US;
        }
        if ((cheat_selected == SETTING_DUMP_RAM) || (cheat_selected == SETTING_RESET_CODES)) {
            dump_no++;
        }
        menu_draw_and_repeat(&cheat_button_age_x);
    } else {
        cheat_button_age_x = 0;
    }
    if (pad.Buttons & PSP_CTRL_CROSS) {
        settings_press_row();
    }
}
