#include <pspdebug.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cheat.h"
#include "common.h"
#include "file_buffer.h"
#include "float_format.h"
#include "menu.h"
#include "menu_draw.h"
#include "menu_style.h"
#include "pointer.h"
#include "search.h"

#define CHEAT_ROWS_EITHER_SIDE 10
#define SEARCH_MODE_NUMBER_WIDTH 4
#define RESULT_ROWS_EITHER_SIDE 7

#define SEARCH_FIRST_RESULT_ROW 3
#define TEXT_SEARCH_FIRST_RESULT_ROW 2

#define TEXT_PREVIEW_LENGTH 16
#define TEXT_SEARCH_RESULTS_SHOWN 100

#define SKIP_ADDRESS_COLUMN "            "
#define SKIP_MODE_COLUMN "              "
#define SKIP_HEX_COLUMN "          "
#define SKIP_DEC_COLUMN "            "

static void menu_draw_help(const char *text) {
    pspDebugScreenSetXY(0, HELP_LINE);
    pspDebugScreenSetTextColor(COLOR_HELP);
    pspDebugScreenPuts(text);
}

static void menu_draw_edit_caret(unsigned char digit_offset) {
    unsigned int editing_digit = ext_selected[3];
    while (digit_offset) {
        pspDebugScreenPuts(" ");
        digit_offset--;
    }
    const unsigned int red = COLOR_RED;
    const unsigned int blue = COLOR_BLUE;
    pspDebugScreenSetTextColor(editing_digit ? red : blue);
    pspDebugScreenPuts("^");
}

static unsigned int result_address_shown(unsigned int uncached_address) {
    return cheat_real_default ? (uncached_address & ~UNCACHED) : (uncached_address - USER_MEM_UNCACHED);
}

// An S in front means the address is in the game's own memory (static),
// so a code for it works every boot without a pointer.
static void menu_draw_result_address(unsigned int address, int selected, int marked) {
    if (pointer_is_static(address)) {
        pspDebugScreenSetTextColor(COLOR_GREEN);
        pspDebugScreenPuts("S");
    } else {
        pspDebugScreenPuts(" ");
    }
    pspDebugScreenSetTextColor(COLOR_YELLOW);
    pspDebugScreenPuts(marked ? "*" : " ");
    menu_set_row_colour(selected);
    snprintf(buffer, sizeof(buffer), "0x%08lX  ", result_address_shown(address));
    pspDebugScreenPuts(buffer);
}

static void menu_draw_search_actions(void) {
    unsigned int selected_row = ext_selected[0];
    pspDebugScreenSetTextColor(selected_row == 1 ? COLOR_RED : COLOR_GREY);
    pspDebugScreenPuts("  Search\n");
    if (search_no) {
        pspDebugScreenSetTextColor(selected_row == 2 ? COLOR_RED : COLOR_GREY);
        pspDebugScreenPuts("  Undo Search\n");
    }
}

static void menu_draw_search_results(void) {
    unsigned int selected_result = ext_selected[0] - SEARCH_FIRST_RESULT_ROW;
    unsigned int counter;
    unsigned int result_total = search_window_count;

    pspDebugScreenSetTextColor(COLOR_WHITE);
    pspDebugScreenPuts("\n[Search Results: ");
    snprintf(buffer, sizeof(buffer), "%d Found - Showing %d-%d]", search_result_counter,
             (search_window_count ? (search_window_start + 1) : 0), (search_window_start + search_window_count));
    pspDebugScreenPuts(buffer);
    if (search_mark_count) {
        pspDebugScreenSetTextColor(COLOR_YELLOW);
        snprintf(buffer, sizeof(buffer), " %u marked", search_mark_count);
        pspDebugScreenPuts(buffer);
    }
    pspDebugScreenSetTextColor(COLOR_GREY);
    pspDebugScreenPuts("\n--------------------------------------------------------------------");
    pspDebugScreenSetTextColor(COLOR_GREY);
    pspDebugScreenPuts("  Address     Value.Hex   Value.Dec   Value.ASCII  Value.Float\n");

    counter = 0;
    while (counter < result_total) {
        if (menu_row_hidden((int) counter, (int) selected_result, RESULT_ROWS_EITHER_SIDE, (int) result_total)) {
            counter++;
            continue;
        }

        menu_draw_result_address(search_address[counter], counter == selected_result,
                                 search_result_is_marked(search_window_start + counter));
        menu_draw_memory_columns(search_address[counter], search_history[0].flags);
        pspDebugScreenPuts("\n");
        counter++;
    }
}

static const char *search_mode_name_without_number(unsigned int mode) {
    return (const char *) search_mode_name[mode] + SEARCH_MODE_NUMBER_WIDTH;
}

static void menu_draw_search_mode_explained(unsigned int mode) {
    unsigned int other = search_history[0].std_val;
    const char *showing = search_showing_range_end_b ? "B" : "A";

    LINE_CLEAR(32);
    pspDebugScreenSetTextColor(COLOR_WHITE);
    switch (mode) {
        case SEARCH_MODE_SAME:
            snprintf(buffer, sizeof(buffer), "Same as at the last search");
            break;
        case SEARCH_MODE_DIFFERENT:
            snprintf(buffer, sizeof(buffer), "Changed since the last search");
            break;
        case SEARCH_MODE_GREATER:
            snprintf(buffer, sizeof(buffer), "Went up since the last search");
            break;
        case SEARCH_MODE_LESS:
            snprintf(buffer, sizeof(buffer), "Went down since the last search");
            break;
        case SEARCH_MODE_INC_BY:
            snprintf(buffer, sizeof(buffer), "Went up by exactly this much");
            break;
        case SEARCH_MODE_DEC_BY:
            snprintf(buffer, sizeof(buffer), "Went down by exactly this much");
            break;
        case SEARCH_MODE_EXACT:
            snprintf(buffer, sizeof(buffer), "Is exactly this value");
            break;
        case SEARCH_MODE_BETWEEN:
            snprintf(buffer, sizeof(buffer), "From A to B. Showing %s, START = other end (%u)", showing, other);
            break;
        case SEARCH_MODE_GREATER_SIGNED:
            snprintf(buffer, sizeof(buffer), "Went up, with negatives (0xFF..FF = -1)");
            break;
        case SEARCH_MODE_LESS_SIGNED:
            snprintf(buffer, sizeof(buffer), "Went down, with negatives (0xFF..FF = -1)");
            break;
        case SEARCH_MODE_CHANGED_BY_AT_LEAST:
            snprintf(buffer, sizeof(buffer), "Moved up or down by at least this much");
            break;
        case SEARCH_MODE_FLOAT_ROUNDS_TO:
            snprintf(buffer, sizeof(buffer), "Float near %d (%d.5 to %d.5). Use Value.Dec",
                     (int) search_history[0].hak_val, (int) search_history[0].hak_val - 1,
                     (int) search_history[0].hak_val);
            break;
        case SEARCH_MODE_FLOAT_BETWEEN:
            snprintf(buffer, sizeof(buffer), "Float from A to B. Showing %s=%d, START = other end (%d)", showing,
                     (int) search_history[0].hak_val, (int) other);
            break;
        case SEARCH_MODE_FLOAT_GREATER:
            snprintf(buffer, sizeof(buffer), "Float went up since the last search");
            break;
        default:
            snprintf(buffer, sizeof(buffer), "Float went down since the last search");
            break;
    }
    pspDebugScreenPuts(buffer);
}

static void menu_draw_results_help(void) {
    LINE_CLEAR(32);
    pspDebugScreenSetTextColor(COLOR_HELP);
    pspDebugScreenPuts("START = Mark; R = Mark to here; L = All/None; /\\ = Add Marked");
    menu_draw_help(">< = Add+Edit; [] = Marked as 1 Cheat; <- -> = Page; () = Back");
}

static void menu_fill_text_preview(unsigned int address) {
    unsigned int index;

    memset(buffer, 0, TEXT_PREVIEW_LENGTH + 1);
    for (index = 0; index < TEXT_PREVIEW_LENGTH; index++) {
        if ((address + index) >= END_ADDRESS) break;
        buffer[index] = *((unsigned char *) ((address + index) & ~UNCACHED));
        if ((buffer[index] <= 0x20) || (buffer[index] == 0xFF)) buffer[index] = '.';
    }
}

static const struct {
    unsigned int bit;
    const char *name;
} joker_buttons[] = {
        {0x000001, "SELECT"}, {0x000008, "START"}, {0x000010, "UP"}, {0x000020, "RIGHT"},
        {0x000040, "DOWN"}, {0x000080, "LEFT"}, {0x000100, "L"}, {0x000200, "R"},
        {0x001000, "/\\"}, {0x002000, "()"}, {0x004000, "><"}, {0x008000, "[]"},
        {0x010000, "HOME"}, {0x100000, "VOL+"}, {0x200000, "VOL-"}, {0x400000, "SCREEN"},
        {0x800000, "NOTE"},
};

static void menu_put_joker_buttons(unsigned int buttons) {
    unsigned int i;
    int first = 1;
    for (i = 0; i < sizeof(joker_buttons) / sizeof(joker_buttons[0]); i++) {
        if (!(buttons & joker_buttons[i].bit)) continue;
        if (!first) pspDebugScreenPuts("+");
        pspDebugScreenPuts(joker_buttons[i].name);
        first = 0;
    }
    if (first) pspDebugScreenPuts("(no buttons)");
}

static void menu_draw_cheat_line_explained(const Block *b) {
    LINE_CLEAR(31);
    LINE_CLEAR(32);
    pspDebugScreenSetXY(0, 31);
    pspDebugScreenSetTextColor(COLOR_WHITE);
    if (b->flags & FLAG_DMA) {
        pspDebugScreenPuts("Pointer line: read the pointer, the lines below are offsets");
        return;
    }
    switch (LINE_KIND(b)) {
        case LINE_JOKER:
            pspDebugScreenPuts("Joker: the lines below only run while holding ");
            menu_put_joker_buttons(b->hak_val);
            break;
        case LINE_JOKER_NOT:
            pspDebugScreenPuts("Joker: the lines below run unless holding ");
            menu_put_joker_buttons(b->hak_val);
            break;
        case LINE_END_IF:
            pspDebugScreenPuts("End if: the lines below always run again");
            break;
        case LINE_IF_EQUAL:
            pspDebugScreenPuts("If: the lines below only run if the value there = this value");
            break;
        case LINE_IF_NOT_EQUAL:
            pspDebugScreenPuts("If: the lines below only run if the value there isn't this");
            break;
        case LINE_IF_LESS:
            pspDebugScreenPuts("If: the lines below only run if the value there < this value");
            break;
        case LINE_IF_GREATER:
            pspDebugScreenPuts("If: the lines below only run if the value there > this value");
            break;
        default:
            return;
    }
    pspDebugScreenSetXY(0, 32);
    pspDebugScreenSetTextColor(COLOR_GREY);
    pspDebugScreenPuts("Lines under a joker/if aren't put back when the cheat turns off");
}

void menu_draw_edit_cheat(void) {
    unsigned int counter;
    unsigned int cheat_first_line = cheat[cheat_selected].block;
    unsigned int cheat_line_total = cheat[cheat_selected].len;
    unsigned int selected_line = ext_selected[0];
    unsigned int selected_column = ext_selected[1];

    pspDebugScreenSetTextColor(COLOR_WHITE);
    pspDebugScreenPuts("[Editing Cheat: '");
    pspDebugScreenPuts(cheat[cheat_selected].name);
    pspDebugScreenPuts("'] ");
    pspDebugScreenSetTextColor(COLOR_GREY);
    pspDebugScreenPuts("\n--------------------------------------------------------------------");
    pspDebugScreenSetTextColor(COLOR_GREY);
    pspDebugScreenPuts("  Address     Value.Hex   Value.Dec   Value.ASCII  Value.Float\n");

    counter = cheat_first_line;
    while (counter < (cheat[cheat_selected].block + cheat[cheat_selected].len)) {
        if (menu_row_hidden((int) (counter - cheat_first_line), (int) (selected_line - cheat_first_line),
                            CHEAT_ROWS_EITHER_SIDE, (int) cheat_line_total)) {
            counter++;
            continue;
        }

        menu_set_row_colour(counter == selected_line);

        snprintf(buffer, sizeof(buffer), "  0x%08lX  ", cheat_line_file_address(&block[counter]));
        pspDebugScreenPuts(buffer);

        menu_draw_value_columns(&block[counter].hak_val, block[counter].flags, 0);

        if (counter == selected_line) {
            pspDebugScreenPuts("\n");

            pspDebugScreenPuts("    ");
            if (selected_column != 0) {
                pspDebugScreenPuts(SKIP_ADDRESS_COLUMN);
                if (selected_column != 1) {
                    pspDebugScreenPuts(SKIP_HEX_COLUMN);
                    if (selected_column != 2) {
                        pspDebugScreenPuts(SKIP_DEC_COLUMN);
                    }
                }
            }

            menu_draw_edit_caret(ext_selected[2]);
        }

        pspDebugScreenPuts("\n");
        counter++;
    }

    menu_draw_cheat_line_explained(&block[selected_line]);
    menu_draw_help(">< = Edit On/Off; \\|/ /|\\ <- -> = Cycle; [] = Alt-Type; () = Close");
}

void menu_draw_edit_search(void) {
    unsigned int selected_row = ext_selected[0];
    unsigned int selected_column = ext_selected[1];

    pspDebugScreenSetTextColor(COLOR_WHITE);
    pspDebugScreenPuts("[Editing Search] Mode: ");
    pspDebugScreenSetTextColor(COLOR_YELLOW);
    pspDebugScreenPuts(search_mode_name_without_number(search_exact_mode));
    pspDebugScreenSetTextColor(COLOR_GREY);
    pspDebugScreenPuts("\n--------------------------------------------------------------------");
    pspDebugScreenSetTextColor(COLOR_GREY);
    pspDebugScreenPuts("  Value.Hex   Value.Dec   Value.ASCII  Value.Float\n");

    menu_set_row_colour(selected_row == 0);

    menu_draw_value_columns(&search_history[0].hak_val, search_history[0].flags, 1);

    pspDebugScreenPuts("\n");
    if (selected_row == 0) {
        pspDebugScreenPuts("    ");
        if (selected_column != 0) {
            pspDebugScreenPuts(SKIP_HEX_COLUMN);
            if (selected_column != 1) {
                pspDebugScreenPuts(SKIP_DEC_COLUMN);
            }
        }

        menu_draw_edit_caret(ext_selected[2]);
    }
    pspDebugScreenPuts("\n");

    menu_draw_search_actions();
    menu_draw_search_results();

    if (selected_row == 0) {
        menu_draw_search_mode_explained(search_exact_mode);
        if (search_no == 0) {
            menu_draw_help(">< = Edit; \\|/ /|\\ <- -> = Cycle; [] = Size; /\\ = Mode; () = Back");
        } else {
            menu_draw_help(">< = Edit; \\|/ /|\\ <- -> = Cycle; /\\ = Mode; () = Back          ");
        }
    } else if ((selected_row == 1) || (selected_row == 2)) {
        menu_draw_help(">< = Select; () = Cancel                                           ");
    } else {
        menu_draw_results_help();
    }
}

void menu_draw_edit_diff_search(void) {
    unsigned int selected_row = ext_selected[0];
    unsigned int selected_column = ext_selected[1];
    unsigned char mode_has_value = search_mode_uses_typed_value(search_mode);

    pspDebugScreenSetTextColor(COLOR_WHITE);
    pspDebugScreenPuts("[Editing Search]");
    pspDebugScreenSetTextColor(COLOR_GREY);
    pspDebugScreenPuts("\n--------------------------------------------------------------------");
    pspDebugScreenSetTextColor(COLOR_GREY);
    if (mode_has_value) {
        pspDebugScreenPuts("  Mode          Value.Hex   Value.Dec   Value.ASCII  Value.Float\n");
    } else {
        pspDebugScreenPuts("  Mode                                                          \n");
    }

    menu_set_row_colour(selected_row == 0);

    pspDebugScreenPuts(search_mode_name[search_mode]);

    if (mode_has_value) {
        menu_draw_value_columns(&search_history[0].hak_val, search_history[0].flags, 1);
    }

    pspDebugScreenPuts("\n");
    if (selected_row == 0) {
        pspDebugScreenPuts("    ");
        if (selected_column != 0) {
            pspDebugScreenPuts(SKIP_MODE_COLUMN);
            if (selected_column != 1) {
                pspDebugScreenPuts(SKIP_HEX_COLUMN);
                if (selected_column != 2) {
                    pspDebugScreenPuts(SKIP_DEC_COLUMN);
                }
            }
        }

        menu_draw_edit_caret(ext_selected[2]);
    }
    pspDebugScreenPuts("\n");

    menu_draw_search_actions();
    menu_draw_search_results();

    if (selected_row == 0) {
        menu_draw_search_mode_explained(search_mode);
        menu_draw_help(">< = Edit On/Off; \\|/ /|\\ <- -> = Cycle; () = Cancel               ");
    } else if ((selected_row == 1) || (selected_row == 2)) {
        menu_draw_help(">< = Select; () = Cancel                                           ");
    } else {
        menu_draw_results_help();
    }
}

void menu_draw_edit_text_search(void) {
    unsigned int counter;
    unsigned int selected_row = ext_selected[0];
    unsigned int selected_result = ext_selected[0] - TEXT_SEARCH_FIRST_RESULT_ROW;
    unsigned int result_total = ((search_result_counter > TEXT_SEARCH_RESULTS_SHOWN) ? TEXT_SEARCH_RESULTS_SHOWN : search_result_counter);

    pspDebugScreenSetTextColor(COLOR_WHITE);
    pspDebugScreenPuts("[Editing Search]");
    pspDebugScreenSetTextColor(COLOR_GREY);
    pspDebugScreenPuts("\n--------------------------------------------------------------------");
    pspDebugScreenSetTextColor(COLOR_GREY);
    pspDebugScreenPuts("  Text                                                          \n");

    menu_set_row_colour(selected_row == 0);

    pspDebugScreenPuts("  '");
    file_buffer[50] = 0;
    pspDebugScreenPuts(file_buffer);

    pspDebugScreenPuts("'\n");
    if (selected_row == 0) {
        pspDebugScreenPuts("   ");
        menu_draw_edit_caret(ext_selected[2]);
    }
    pspDebugScreenPuts("\n");

    pspDebugScreenSetTextColor(selected_row == 1 ? COLOR_RED : COLOR_GREY);
    pspDebugScreenPuts("  Search\n");

    pspDebugScreenSetTextColor(COLOR_WHITE);
    pspDebugScreenPuts("\n[Search Results: Only showing first 100]");
    pspDebugScreenSetTextColor(COLOR_GREY);
    pspDebugScreenPuts("\n--------------------------------------------------------------------");
    pspDebugScreenSetTextColor(COLOR_GREY);
    pspDebugScreenPuts("  Address   Text                                              \n");

    counter = 0;
    while (counter < result_total) {
        if (menu_row_hidden((int) counter, (int) selected_result, RESULT_ROWS_EITHER_SIDE, (int) result_total)) {
            counter++;
            continue;
        }

        menu_set_row_colour(counter == selected_result);

        snprintf(buffer, sizeof(buffer), "  0x%08lX  '", result_address_shown(search_address[counter]));
        pspDebugScreenPuts(buffer);

        menu_fill_text_preview(search_address[counter]);
        pspDebugScreenPuts(buffer);

        pspDebugScreenPuts("'\n");
        counter++;
    }

    if (selected_row == 0) {
        menu_draw_help(">< = Edit On/Off; \\|/ /|\\ <- -> = Cycle; [] = Trim; () = Cancel    ");
    } else if (selected_row == 1) {
        menu_draw_help(">< = Select; () = Cancel                                           ");
    } else {
        menu_draw_help("<- -> = Scroll Address; () = Cancel                                ");
    }
}
