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

#define CHEAT_ROWS_EITHER_SIDE 11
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

// An S in front means the address is in the game's own memory (static),
// so a code for it works every boot without a pointer.
static void menu_draw_result_address(unsigned int address, int selected) {
    if (pointer_is_static(address)) {
        pspDebugScreenSetTextColor(COLOR_GREEN);
        pspDebugScreenPuts("S ");
    } else {
        pspDebugScreenPuts("  ");
    }
    menu_set_row_colour(selected);
    snprintf(buffer, sizeof(buffer), "0x%08lX  ", (address - USER_MEM_UNCACHED));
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

        menu_draw_result_address(search_address[counter], counter == selected_result);
        menu_draw_memory_columns(search_address[counter], search_history[0].flags);
        pspDebugScreenPuts("\n");
        counter++;
    }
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

        if (block[counter].flags & FLAG_DMA) {
            pspDebugScreenPuts("  0xFFFFFFFF  ");
        } else {
            unsigned int address_as_in_cheat_file =
                    (block[counter].flags & FLAG_REAL) ? block[counter].address : block[counter].address - USER_MEM_BASE;
            snprintf(buffer, sizeof(buffer), "  0x%08lX  ", address_as_in_cheat_file);
            pspDebugScreenPuts(buffer);
        }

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

    menu_draw_help(">< = Edit On/Off; \\|/ /|\\ <- -> = Cycle; [] = Alt-Type; () = Close");
}

void menu_draw_edit_search(void) {
    unsigned int selected_row = ext_selected[0];
    unsigned int selected_column = ext_selected[1];

    pspDebugScreenSetTextColor(COLOR_WHITE);
    pspDebugScreenPuts("[Editing Search]");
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
        if (search_no == 0) {
            menu_draw_help(">< = Edit On/Off; \\|/ /|\\ <- -> = Cycle; [] = Alt-Type; () = Cancel");
        } else {
            menu_draw_help(">< = Edit On/Off; \\|/ /|\\ <- -> = Cycle; () = Cancel               ");
        }
    } else if ((selected_row == 1) || (selected_row == 2)) {
        menu_draw_help(">< = Select; () = Cancel                                           ");
    } else {
        menu_draw_help(">< = Add Selected Cheat; <- -> = Prev/Next 100; () = Cancel         ");
    }
}

void menu_draw_edit_diff_search(void) {
    unsigned int selected_row = ext_selected[0];
    unsigned int selected_column = ext_selected[1];
    unsigned char mode_has_value = search_mode > 3;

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
        menu_draw_help(">< = Edit On/Off; \\|/ /|\\ <- -> = Cycle; () = Cancel               ");
    } else if ((selected_row == 1) || (selected_row == 2)) {
        menu_draw_help(">< = Select; () = Cancel                                           ");
    } else {
        menu_draw_help(">< = Add Selected Cheat; <- -> = Prev/Next 100; () = Cancel         ");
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

        snprintf(buffer, sizeof(buffer), "  0x%08lX  '", (search_address[counter] - USER_MEM_UNCACHED));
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
