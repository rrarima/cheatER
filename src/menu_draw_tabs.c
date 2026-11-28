#include <pspdebug.h>
#include <pspusb.h>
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
#include "mips.h"
#include "pointer.h"
#include "search.h"

#define CHEAT_ROWS_EITHER_SIDE 11
#define SEARCH_OPTION_ROWS_EITHER_SIDE 12
#define SETTINGS_OPTION_COUNT 12

#define TOOLS_RESULT_ROWS_EITHER_SIDE 6

#define SKIP_BROWSER_ADDRESS "          "
#define SKIP_BROWSER_BYTES "                                  "
#define SKIP_DECODER_ADDRESS "          "

static void menu_draw_caret(void) {
    unsigned int editing_digit = ext_selected[3];
    pspDebugScreenSetTextColor(editing_digit ? COLOR_RED : COLOR_BLUE);
    pspDebugScreenPuts("^");
}

static void menu_draw_true_false(int value) {
    pspDebugScreenPuts(value ? "True\n" : "False\n");
}

static void menu_draw_cheat_state_tag(unsigned int flags) {
    if (flags & FLAG_SELECTED) {
        pspDebugScreenPuts("  [ON]     ");
    } else if (flags & FLAG_CONSTANT) {
        pspDebugScreenPuts("  [ALWAYS] ");
    } else {
        pspDebugScreenPuts("           ");
    }
}

static unsigned int menu_cheat_name_colour(unsigned int flags, int is_selected_row) {
    if (is_selected_row) {
        if (flags & FLAG_SELECTED) return COLOR_RED;
        if (flags & FLAG_CONSTANT) return COLOR_PINK;
        return COLOR_DARK_RED;
    }
    if (flags & FLAG_SELECTED) return COLOR_WHITE;
    if (flags & FLAG_CONSTANT) return COLOR_BLUE;
    return COLOR_GREY;
}

static void menu_draw_delete_confirmation(void) {
    LINE_CLEAR(31);
    pspDebugScreenSetTextColor(COLOR_RED);
    pspDebugScreenPuts("Delete '");
    pspDebugScreenPuts((const char *) cheat[cheat_selected].name);
    pspDebugScreenPuts("'?  X = Yes  Other = No");
}

void menu_draw_cheats_tab(void) {
    unsigned int counter;

    counter = 0;
    while (counter < cheat_total) {
        if (menu_row_hidden((int) counter, (int) cheat_selected, CHEAT_ROWS_EITHER_SIDE, (int) cheat_total)) {
            counter++;
            continue;
        }

        menu_draw_cheat_state_tag(cheat[counter].flags);
        pspDebugScreenSetTextColor(menu_cheat_name_colour(cheat[counter].flags, cheat_selected == counter));
        pspDebugScreenPuts(cheat[counter].name);
        pspDebugScreenPuts("\n");
        counter++;
    }

    pspDebugScreenSetTextColor(COLOR_HELP);
    pspDebugScreenSetXY(0, 31);
    pspDebugScreenPuts(">< = Toggle On/Off; [] = Always On; /\\ = Edit Cheat");
    pspDebugScreenSetXY(0, 32);
    pspDebugScreenPuts("[ON] = Turns on with the Music button  [ALWAYS] = Stays on");
    pspDebugScreenSetXY(0, HELP_LINE);
    pspDebugScreenPuts("() = Cancel/Return to Game   SELECT = Delete Cheat");

    if ((cheat_delete_armed) && (cheat_total)) menu_draw_delete_confirmation();
}

static void menu_draw_search_options(void) {
    unsigned int counter;
    unsigned int option_count = 4 + (!cheat_search);

    counter = 0;
    while (counter < option_count) {
        if (menu_row_hidden((int) counter, (int) cheat_selected, SEARCH_OPTION_ROWS_EITHER_SIDE, (int) cheat_total)) {
            counter++;
            continue;
        }

        pspDebugScreenSetTextColor(cheat_selected == counter ? COLOR_RED : COLOR_GREY);
        if (!cheat_search) {
            switch (counter) {
                case 0:
                    pspDebugScreenPuts("  Find Exact Value\n");
                    break;
                case 1:
                    pspDebugScreenPuts("  Find Unknown Value - 8bit\n");
                    break;
                case 2:
                    pspDebugScreenPuts("  Find Unknown Value - 16bit\n");
                    break;
                case 3:
                    pspDebugScreenPuts("  Find Unknown Value - 32bit\n");
                    break;
                case 4:
                    pspDebugScreenPuts("  Find Text\n");
                    break;
            }
        } else {
            switch (counter) {
                case 0:
                    pspDebugScreenPuts("  Continue to find Exact Value\n");
                    break;
                case 1:
                    pspDebugScreenPuts("  Continue to find Unknown Value\n");
                    break;
                case 2:
                    snprintf(buffer, sizeof(buffer), "  View Results (%u found)\n", search_result_counter);
                    pspDebugScreenPuts(buffer);
                    break;
                case 3:
                    pspDebugScreenPuts("  Reset search\n");
                    break;
            }
        }
        counter++;
    }
}

static void menu_draw_search_history(void) {
    unsigned int scounter;

    pspDebugScreenSetTextColor(COLOR_WHITE);
    pspDebugScreenPuts("\n[Search History]");
    pspDebugScreenSetTextColor(COLOR_GREY);
    pspDebugScreenPuts("\n--------------------------------------------------------------------");
    pspDebugScreenSetTextColor(COLOR_GREY);
    pspDebugScreenPuts("  Mode          Value.Hex   Value.Dec   Value.ASCII  Value.Float\n");
    scounter = 0;
    while (scounter < search_history_counter) {
        unsigned int older_search_fade = scounter * 0x00080808;
        pspDebugScreenSetTextColor(COLOR_ROW_CURSOR - older_search_fade);

        pspDebugScreenPuts(search_mode_name[search_history[scounter + 1].std_val]);
        if (search_history[scounter + 1].std_val > 3) {
            menu_draw_value_columns(&search_history[scounter + 1].hak_val, search_history[scounter + 1].flags, 1);
        }

        pspDebugScreenPuts("\n");
        scounter++;
    }
}

void menu_draw_searcher_tab(void) {
    menu_draw_search_options();
    menu_draw_search_history();

    pspDebugScreenSetTextColor(COLOR_HELP);
    pspDebugScreenSetXY(0, HELP_LINE);
    pspDebugScreenPuts(">< = Select; () = Cancel/Return to Game");
}

void menu_draw_browser_tab(void) {
    unsigned int counter;
    unsigned int scounter;
    const unsigned int ascii_after_hex_digits = 3;

    pspDebugScreenSetTextColor(COLOR_GREY);
    if (browse_lines == 8) {
        pspDebugScreenPuts("  Address     00  01  02  03  04  05  06  07    ASCII\n");
    } else {
        pspDebugScreenPuts("  Address     000102030405060708090A0B0C0D0E0F  ASCII\n");
    }

    counter = 0;
    while (counter < VISIBLE_ROWS) {
        unsigned int row_address = browse_address + (counter * browse_lines);
        int is_selected_row = (counter == browse_y);

        menu_set_row_colour(is_selected_row);

        snprintf(buffer, sizeof(buffer), "  0x%08lX  ", row_address - browse_format);
        pspDebugScreenPuts(buffer);

        scounter = 0;
        while (scounter < browse_lines) {
            int byte_highlighted = (scounter & 1) || is_selected_row;
            menu_set_row_colour(byte_highlighted);

            snprintf(buffer, sizeof(buffer), "%02hX", *((unsigned char *) (row_address + scounter)));
            pspDebugScreenPuts(buffer);
            if (browse_lines == 8) pspDebugScreenPuts("  ");

            buffer[ascii_after_hex_digits + scounter] = *((unsigned char *) (row_address + scounter));
            if ((buffer[ascii_after_hex_digits + scounter] <= 0x20) || (buffer[ascii_after_hex_digits + scounter] == 0xFF))
                buffer[ascii_after_hex_digits + scounter] = '.';

            scounter++;
        }

        menu_set_row_colour(is_selected_row);

        buffer[ascii_after_hex_digits + browse_lines] = 0;
        pspDebugScreenPuts("  ");
        pspDebugScreenPuts(&buffer[ascii_after_hex_digits]);

        if (is_selected_row) {
            pspDebugScreenPuts("\n");

            pspDebugScreenPuts("    ");
            if (browse_c != 0) {
                pspDebugScreenPuts(SKIP_BROWSER_ADDRESS);
                if (browse_c != 1) {
                    pspDebugScreenPuts(SKIP_BROWSER_BYTES);
                }
            }

            unsigned char temp_counter = browse_x;
            while (temp_counter) {
                if ((temp_counter != 0) && ((temp_counter % 2) == 0) && (browse_lines == 8) && (browse_c == 1)) {
                    pspDebugScreenPuts("   ");
                } else {
                    pspDebugScreenPuts(" ");
                }
                temp_counter--;
            }

            menu_draw_caret();
        }

        pspDebugScreenPuts("\n");
        counter++;
    }

    pspDebugScreenSetTextColor(COLOR_HELP);
    pspDebugScreenSetXY(0, 32);
    pspDebugScreenPuts(">< = Edit On/Off; \\|/ /|\\ <- -> = Cycle/Scroll; [] = Teleport Cursor");
    pspDebugScreenSetXY(0, HELP_LINE);
    pspDebugScreenPuts("[] + Analog/Digital = Scroll; () = Cancel/Return to Game");
}

void menu_draw_decoder_tab(void) {
    unsigned int counter;

    pspDebugScreenSetTextColor(COLOR_GREY);
    pspDebugScreenPuts("  Address     Hex       Opcode   Args\n");

    counter = 0;
    while (counter < VISIBLE_ROWS) {
        unsigned int instruction_address = decode_address + (counter * 4);
        int is_selected_row = (counter == decode_y);

        menu_set_row_colour(is_selected_row);

        snprintf(buffer, sizeof(buffer), "  0x%08lX  ", instruction_address - decode_format);
        pspDebugScreenPuts(buffer);

        snprintf(buffer, sizeof(buffer), "%08lX  ", *((unsigned int *) instruction_address));
        pspDebugScreenPuts(buffer);

        mips_decode(*((unsigned int *) instruction_address));
        pspDebugScreenPuts(buffer);

        if (is_selected_row) {
            pspDebugScreenPuts("\n");

            pspDebugScreenPuts("    ");
            if (decode_c != 0) {
                pspDebugScreenPuts(SKIP_DECODER_ADDRESS);
            }

            unsigned char temp_counter = decode_x;
            while (temp_counter) {
                pspDebugScreenPuts(" ");
                temp_counter--;
            }

            menu_draw_caret();
        }

        pspDebugScreenPuts("\n");
        counter++;
    }

    pspDebugScreenSetTextColor(COLOR_HELP);
    pspDebugScreenSetXY(0, 32);
    pspDebugScreenPuts(">< = Edit On/Off; \\|/ /|\\ <- -> = Cycle/Scroll;");
    pspDebugScreenSetXY(0, HELP_LINE);
    pspDebugScreenPuts("[] + Analog/Digital = Scroll; () = Cancel/Return to Game");
}

static void menu_draw_address_digit_cursor(void) {
    unsigned int x;
    pspDebugScreenPuts("                ");
    for (x = 0; x < track_x; x++) pspDebugScreenPuts(" ");
    pspDebugScreenSetTextColor(COLOR_RED);
    pspDebugScreenPuts("^\n");
}

static void menu_draw_tools_options(unsigned int origin) {
    unsigned int counter;

    for (counter = 0; counter < TOOLS_ROWS; counter++) {
        pspDebugScreenSetTextColor((cheat_selected == counter) ? COLOR_RED : COLOR_GREY);
        switch (counter) {
            case 0:
                snprintf(buffer, sizeof(buffer), "  Address:    0x%08X  (cheat 0x%08X)\n", origin, origin - USER_MEM_BASE);
                pspDebugScreenPuts(buffer);
                if ((cheat_selected == TOOLS_ROW_ADDRESS) && ext_selected[3]) menu_draw_address_digit_cursor();
                break;
            case 1:
                snprintf(buffer, sizeof(buffer), "  Max offset: 0x%X\n", ptr_range);
                pspDebugScreenPuts(buffer);
                break;
            case 2:
                if (ptr_depth) {
                    snprintf(buffer, sizeof(buffer), "  Scan for pointers (level %u, to 0x%08X)\n", ptr_depth + 1, ptr_target);
                    pspDebugScreenPuts(buffer);
                } else {
                    pspDebugScreenPuts("  Scan for pointers\n");
                }
                break;
            case 3:
                pspDebugScreenPuts("  Re-check (after a level change, set Address to the new one)\n");
                break;
            case 4:
                pspDebugScreenPuts("  Add Address as a plain cheat\n");
                break;
            case 5:
                pspDebugScreenPuts("  Start over\n");
                break;
        }
    }
}

static void menu_draw_tools_address_kind(unsigned int value, unsigned char is_static) {
    snprintf(buffer, sizeof(buffer), "\n  Value now: 0x%08X (%u)\n", value, value);
    pspDebugScreenSetTextColor(COLOR_GREY);
    pspDebugScreenPuts(buffer);
    if (is_static) {
        pspDebugScreenSetTextColor(COLOR_GREEN);
        pspDebugScreenPuts("  STATIC: game's own memory, never moves. No pointer needed.\n");
    } else {
        pspDebugScreenSetTextColor(COLOR_YELLOW);
        pspDebugScreenPuts("  HEAP: made at run time, so it can move. Scan for pointers.\n");
    }
}

static void menu_draw_tools_pointer_list(void) {
    unsigned int counter;

    pspDebugScreenSetTextColor(COLOR_GREY);
    pspDebugScreenPuts("--------------------------------------------------------------------");
    if (!ptr_scanned) {
        pspDebugScreenPuts("  No scan yet. S = static pointer (best), H = heap pointer.\n");
    } else {
        snprintf(buffer, sizeof(buffer), "  %u found, best %u shown. S = static (best), H = heap\n", ptr_found, ptr_count);
        pspDebugScreenPuts(buffer);
    }

    for (counter = 0; counter < ptr_count; counter++) {
        unsigned int row = TOOLS_ROWS + counter;
        unsigned int at = ptr_list[counter].at;
        unsigned int now;
        int selected_pointer = (cheat_selected >= TOOLS_ROWS) ? (int) (cheat_selected - TOOLS_ROWS) : 0;

        if (menu_row_hidden((int) counter, selected_pointer, TOOLS_RESULT_ROWS_EITHER_SIDE, (int) ptr_count)) {
            continue;
        }

        now = *((volatile unsigned int *) at);
        if (ptr_list[counter].score & PTR_SCORE_HEAP) {
            pspDebugScreenSetTextColor((cheat_selected == row) ? COLOR_RED : COLOR_GREY);
            pspDebugScreenPuts("  H ");
        } else {
            pspDebugScreenSetTextColor((cheat_selected == row) ? COLOR_RED : COLOR_GREEN);
            pspDebugScreenPuts("  S ");
        }
        snprintf(buffer, sizeof(buffer), "0x%08X (0x%08X) -> 0x%08X  +0x%X\n", at, at - USER_MEM_BASE, now,
                 ptr_list[counter].offset);
        pspDebugScreenPuts(buffer);
    }
}

static void menu_draw_tools_help(void) {
    LINE_CLEAR(HELP_LINE);
    pspDebugScreenSetTextColor(COLOR_HELP);
    if (cheat_selected == TOOLS_ROW_ADDRESS) {
        pspDebugScreenPuts(ext_selected[3] ? "<- -> = Digit; \\|/ /|\\ = Change; >< = Done"
                                           : ">< = Edit; SELECT = Copy/Paste; () = Return to Game");
    } else if (cheat_selected == TOOLS_ROW_MAX_OFFSET) {
        pspDebugScreenPuts("<- -> = Smaller/Bigger; () = Return to Game");
    } else if (cheat_selected < TOOLS_ROWS) {
        pspDebugScreenPuts(">< = Select; () = Return to Game");
    } else {
        pspDebugScreenPuts(">< = Add as Cheat; /\\ = Go a Level Deeper; () = Return to Game");
    }
}

void menu_draw_tools_tab(void) {
    unsigned int origin = ptr_origin & ~UNCACHED;
    unsigned int value = *((volatile unsigned int *) origin);
    unsigned char is_static = pointer_is_static(origin);

    pspDebugScreenSetTextColor(COLOR_WHITE);
    pspDebugScreenPuts("[Pointer Finder]\n");

    menu_draw_tools_options(origin);
    menu_draw_tools_address_kind(value, is_static);
    menu_draw_tools_pointer_list();

    if (ptr_status[0]) {
        LINE_CLEAR(32);
        pspDebugScreenSetTextColor(COLOR_WHITE);
        pspDebugScreenPuts(ptr_status);
    }

    menu_draw_tools_help();
}

void menu_draw_settings_tab(void) {
    unsigned int counter;
    unsigned char adjusts_with_left_right = (cheat_selected == 2) || (cheat_selected == 3) || (cheat_selected == 8);

    counter = 0;
    while (counter < SETTINGS_OPTION_COUNT) {
        pspDebugScreenSetTextColor(cheat_selected == counter ? COLOR_RED : COLOR_GREY);
        switch (counter) {
            case 0:
                pspDebugScreenPuts("  Pause Game? ");
                menu_draw_true_false(cheat_pause);
                break;
            case 1:
                pspDebugScreenPuts("  Add Empty Cheat?\n");
                break;
            case 2:
                snprintf(buffer, sizeof(buffer), "  Reset Codes? Slot #%d\n", dump_no);
                pspDebugScreenPuts(buffer);
                break;
            case 3:
                snprintf(buffer, sizeof(buffer), "  Dump RAM? Slot #%d\n", dump_no);
                pspDebugScreenPuts(buffer);
                break;
            case 4:
                snprintf(buffer, sizeof(buffer), "  Bytes per Line in Browser? %d\n", browse_lines);
                pspDebugScreenPuts(buffer);
                break;
            case 5:
                pspDebugScreenPuts("  Real Addressing in Browser? ");
                menu_draw_true_false(browse_format == UNCACHED);
                break;
            case 6:
                pspDebugScreenPuts("  Real Addressing in Decoder? ");
                menu_draw_true_false(decode_format == UNCACHED);
                break;
            case 7:
                pspDebugScreenPuts("  Real Addressing in New Cheats? ");
                menu_draw_true_false(cheat_real_default);
                break;
            case 8:
                snprintf(buffer, sizeof(buffer), "  Cheat Hz? %d/1000 seconds\n", (cheat_hz / 1000));
                pspDebugScreenPuts(buffer);
                break;
            case 9:
                pspDebugScreenPuts("  Save cheats\n");
                break;
            case 10:
                pspDebugScreenPuts("  Enable USB?  ");
                menu_draw_true_false(sceUsbGetState() & PSP_USB_ACTIVATED);
                break;
            case 11:
                pspDebugScreenPuts("  Reload cheats\n");
                break;
        }
        counter++;
    }

    pspDebugScreenSetTextColor(COLOR_HELP);
    LINE_CLEAR(31);
    LINE_CLEAR(32);
    switch (cheat_selected) {
        case 0:
            pspDebugScreenPuts("Pauses the game while cheatER's menu is showing");
            break;
        case 1:
            pspDebugScreenPuts("Adds an empty cheat to the Cheater for you to edit");
            break;
        case 2:
            pspDebugScreenPuts("Uses the selected 'RAM dump' to regenerate OFF codes");
            break;
        case 3:
            pspDebugScreenPuts("Saves the Game's RAM to MemoryStick");
            break;
        case 4:
            pspDebugScreenPuts("Alters the number of bytes displayed in the Browser");
            break;
        case 5:
            pspDebugScreenPuts("If enabled, REAL PSP hardware addresses will be used in Browser");
            break;
        case 6:
            pspDebugScreenPuts("If enabled, REAL PSP hardware addresses will be used in Decoder");
            break;
        case 7:
            pspDebugScreenPuts("New cheats are saved with real 0x08...... addresses (like PS2DIS)");
            break;
        case 8:
            LINE_CLEAR(31);
            pspDebugScreenPuts("cheatER only applies a cheat once - set this to anything other");
            LINE_CLEAR(32);
            pspDebugScreenPuts("than 0 to make it apply the same cheat every X amount of seconds");
            break;
        case 9:
            pspDebugScreenPuts("Save your cheats");
            break;
        case 10:
            pspDebugScreenPuts("Enable USB");
            break;
        case 11:
            pspDebugScreenPuts("Reload the cheat file (turns cheats OFF first)");
            break;
    }
    LINE_CLEAR(HELP_LINE);
    if (!adjusts_with_left_right) {
        pspDebugScreenPuts(">< = Toggle; () = Cancel/Return to Game");
    } else {
        pspDebugScreenPuts("<- -> = Decrement/Increment; () = Cancel/Return to Game");
    }
}
