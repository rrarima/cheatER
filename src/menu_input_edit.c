/*
 * Button handling for the sub-menus (ext_menu 1-4).
 */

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
#include "plugin.h"
#include "search.h"
#include "usb.h"


// Sub-menu 1: editing the selected cheat's address/value lines
void menu_input_edit_cheat(unsigned int pad_buttons) {
    if (pad.Buttons & PSP_CTRL_SELECT) {
        copy_menu = 1;
        menu_draw();
        menu_key_delay(150000);
    }
    if (pad.Buttons & PSP_CTRL_CROSS) {
        ext_selected[3] = !ext_selected[3];
        menu_draw();
        menu_key_delay(150000);
    }
    if (pad.Buttons & PSP_CTRL_SQUARE) {
        //Don't allow the user to cause a dword/byte misalignment!!!
        if (!(block[ext_selected[0]].address % 4)) {
            switch (block[ext_selected[0]].flags & FLAG_DWORD) {
                case FLAG_BYTE:
                    block[ext_selected[0]].flags =
                            (block[ext_selected[0]].flags & ~FLAG_DWORD) | FLAG_WORD;
                    break;
                case FLAG_WORD:
                    block[ext_selected[0]].flags =
                            (block[ext_selected[0]].flags & ~FLAG_DWORD) | FLAG_DWORD;
                    break;
                case FLAG_DWORD:
                    block[ext_selected[0]].flags =
                            (block[ext_selected[0]].flags & ~FLAG_DWORD) | FLAG_BYTE;
                    break;
            }
        }
        menu_draw();
        menu_key_delay(150000);
    }

    if (ext_selected[3]) {
        if (pad.Buttons & PSP_CTRL_UP) {
            switch (ext_selected[1]) {
                case 0:
                    if (block[ext_selected[0]].flags & FLAG_DMA) {
                        //Do nothing =o
                        break;
                    } else if (((block[ext_selected[0]].flags & FLAG_DWORD) == FLAG_DWORD) &&
                               (ext_selected[2] == 7))//Prevent user from misaligned dwords/bytes
                    {
                        block[ext_selected[0]].address += 4;
                    } else if (((block[ext_selected[0]].flags & FLAG_DWORD) == FLAG_WORD) &&
                               (ext_selected[2] == 7))//Prevent user from misaligned dwords/bytes
                    {
                        block[ext_selected[0]].address += 2;
                    } else {
                        block[ext_selected[0]].address += (1 << (4 * (7 - ext_selected[2])));
                    }
                    if (block[ext_selected[0]].address < USER_MEM_BASE) {
                        block[ext_selected[0]].address = USER_MEM_BASE;
                    }
                    if (block[ext_selected[0]].address > 0x09FFFFFF) {
                        block[ext_selected[0]].address = 0x09FFFFFC;
                    }
                    if (cheat_saved)//Re-Update the std_val
                    {
                        switch (block[ext_selected[0]].flags & FLAG_DWORD) {
                            case FLAG_BYTE:
                                block[ext_selected[0]].std_val = *((unsigned char *) (block[ext_selected[0]].address));
                                break;
                            case FLAG_WORD:
                                block[ext_selected[0]].std_val = *((unsigned short *) (block[ext_selected[0]].address));
                                break;
                            case FLAG_DWORD:
                                block[ext_selected[0]].std_val = *((unsigned int *) (block[ext_selected[0]].address));
                                break;
                            default:
                                block[block_total].flags |= FLAG_UWORD;
                        }
                    }
                    break;
                case 1:
                    if (block[ext_selected[0]].flags & FLAG_FREEZE) {
                        //Do nothing =o
                        break;
                    }
                    block[ext_selected[0]].hak_val += (1 << (4 * (7 - ext_selected[2])));
                    break;
                case 2:
                    block[ext_selected[0]].hak_val += dec_delta[ext_selected[2]];
                    break;
                case 3:
                    block[ext_selected[0]].hak_val += (1 << (8 * (ext_selected[2])));
                    break;
            }
            menu_draw();
            if (cheat_button_age_y < 12) cheat_button_age_y++;
            menu_key_delay(150000 - (10000 * cheat_button_age_y));
        } else if (pad.Buttons & PSP_CTRL_DOWN) {
            switch (ext_selected[1]) {
                case 0:
                    if (block[ext_selected[0]].flags & FLAG_DMA) {
                        //Do nothing =o
                        break;
                    } else if (((block[ext_selected[0]].flags & FLAG_DWORD) == FLAG_DWORD) &&
                               (ext_selected[2] == 7))//Prevent user from misaligned dwords/bytes
                    {
                        block[ext_selected[0]].address -= 4;
                    } else if (((block[ext_selected[0]].flags & FLAG_DWORD) == FLAG_WORD) &&
                               (ext_selected[2] == 7))//Prevent user from misaligned dwords/bytes
                    {
                        block[ext_selected[0]].address -= 2;
                    } else {
                        block[ext_selected[0]].address -= (1 << (4 * (7 - ext_selected[2])));
                    }
                    if (block[ext_selected[0]].address < USER_MEM_BASE) {
                        block[ext_selected[0]].address = USER_MEM_BASE;
                    }
                    if (block[ext_selected[0]].address > 0x09FFFFFF) {
                        block[ext_selected[0]].address = 0x09FFFFFC;
                    }
                    if (cheat_saved)//Re-Update the std_val
                    {
                        switch (block[ext_selected[0]].flags & FLAG_DWORD) {
                            case FLAG_BYTE:
                                block[ext_selected[0]].std_val = *((unsigned char *) (block[ext_selected[0]].address));
                                break;
                            case FLAG_WORD:
                                block[ext_selected[0]].std_val = *((unsigned short *) (block[ext_selected[0]].address));
                                break;
                            case FLAG_DWORD:
                                block[ext_selected[0]].std_val = *((unsigned int *) (block[ext_selected[0]].address));
                                break;
                            default:
                                block[block_total].flags |= FLAG_UWORD;
                        }
                    }
                    break;
                case 1:
                    if (block[ext_selected[0]].flags & FLAG_FREEZE) {
                        //Do nothing =o
                        break;
                    }
                    block[ext_selected[0]].hak_val -= (1 << (4 * (7 - ext_selected[2])));
                    break;
                case 2:
                    block[ext_selected[0]].hak_val -= dec_delta[ext_selected[2]];
                    break;
                case 3:
                    block[ext_selected[0]].hak_val -= (1 << (8 * (ext_selected[2])));
                    break;
            }
            menu_draw();
            if (cheat_button_age_y < 12) cheat_button_age_y++;
            menu_key_delay(150000 - (10000 * cheat_button_age_y));
        } else {
            cheat_button_age_y = 0;
        }
    } else {
        if (pad.Buttons & PSP_CTRL_UP) {
            if (ext_selected[0] > cheat[cheat_selected].block) {
                ext_selected[0]--;
            } else if (ext_selected[0] == cheat[cheat_selected].block) {
                ext_selected[0] = (cheat[cheat_selected].block + cheat[cheat_selected].len) - 1;
            }
            menu_draw();
            if (cheat_button_age_y < 12) cheat_button_age_y++;
            menu_key_delay(150000 - (10000 * cheat_button_age_y));
        } else if (pad.Buttons & PSP_CTRL_DOWN) {
            if (ext_selected[0] < ((cheat[cheat_selected].block + cheat[cheat_selected].len) - 1)) {
                ext_selected[0]++;
            } else if (ext_selected[0] ==
                       ((cheat[cheat_selected].block + cheat[cheat_selected].len) - 1)) {
                ext_selected[0] = cheat[cheat_selected].block;
            }
            menu_draw();
            if (cheat_button_age_y < 12) cheat_button_age_y++;
            menu_key_delay(150000 - (10000 * cheat_button_age_y));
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
                    ext_selected[2] = 7;
                    ext_selected[1]--;
                }
                break;
            case 2:
                if ((signed) ext_selected[2] == -1) {
                    ext_selected[2] = 7;
                    ext_selected[1]--;
                }
                break;
            case 3:
                if ((signed) ext_selected[2] == -1) {
                    ext_selected[2] = 9;
                    ext_selected[1]--;
                }
                break;
        }
        menu_draw();
        if (cheat_button_age_x < 12) cheat_button_age_x++;
        menu_key_delay(150000 - (10000 * cheat_button_age_x));
    } else if (pad.Buttons & PSP_CTRL_RIGHT) {
        ext_selected[2]++;
        switch (ext_selected[1]) {
            case 0:
                if (ext_selected[2] > 7) {
                    ext_selected[2] = 0;
                    ext_selected[1]++;
                }
                break;
            case 1:
                if (ext_selected[2] > 7) {
                    ext_selected[2] = 0;
                    ext_selected[1]++;
                }
                break;
            case 2:
                if (ext_selected[2] > 9) {
                    ext_selected[2] = 0;
                    ext_selected[1]++;
                }
                break;
            case 3:
                if (ext_selected[2] > 3) { ext_selected[2] = 3; }
                break;
        }
        menu_draw();
        if (cheat_button_age_x < 12) cheat_button_age_x++;
        menu_key_delay(150000 - (10000 * cheat_button_age_x));
    } else {
        cheat_button_age_x = 0;
    }

    if ((pad_buttons & PSP_CTRL_CIRCLE) && !(pad.Buttons & PSP_CTRL_CIRCLE)) {
        if (ext_selected[3]) {
            ext_selected[3] = 0;
            menu_draw();
            menu_key_delay(150000);
        } else {
            menu_clear_screen();
            ext_selected[0] = ext_selected[1] = ext_selected[2] = ext_selected[3] = 0;
            ext_menu = EXT_NONE;
            if (ext_opt == EDITOR_RETURN_SETTINGS) {
                cheat_selected = 1;//Back on the "Add Empty Cheat?" row
            } else if (ext_opt) {
                ext_selected[0] = ext_opt_arg;
                menu_clear_screen();
                ext_selected[1] = ext_selected[2] = ext_selected[3] = 0;
                ext_menu = EXT_EDIT_CHEAT + ext_opt;//EDITOR_RETURN_SEARCH -> EXT_SEARCH, EDITOR_RETURN_DIFF_SEARCH -> EXT_DIFF_SEARCH
                cheat_search = 1;
            }
            ext_opt = 0;
            menu_draw();
            menu_key_delay(150000);
            return;
        }
    }
}

// Show an error from a search step (aborts and successes need no message)
static void search_report_error(int status) {
    if ((status == SEARCH_ERR_SPACE) || (status == SEARCH_ERR_OPEN)) {
        LINE_CLEAR(33);
        pspDebugScreenSetTextColor(0xFF0000FF);
        if (status == SEARCH_ERR_SPACE) {
            pspDebugScreenPuts("ERROR: MemoryStick out of Space!");
        } else {
            pspDebugScreenPuts("ERROR: Search file missing or unreadable!");
        }
        sceKernelDelayThread(3000000);
    }
}

// LEFT/RIGHT on a result row turns the results page (100 at a time)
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
    ext_selected[0] = 3;
    menu_draw();
    menu_key_delay(150000);
}

// Sub-menu 2: exact value search
void menu_input_edit_search(unsigned int pad_buttons) {
    if (pad.Buttons & PSP_CTRL_SELECT) {
        copy_menu = 1;
        menu_draw();
        menu_key_delay(150000);
    }
    if (pad.Buttons & PSP_CTRL_SQUARE) {
        if (search_no == 0)//Don't allow the user to change type later on!!!
        {
            switch (search_history[0].flags & FLAG_DWORD) {
                case FLAG_BYTE:
                    search_history[0].flags = (search_history[0].flags & ~FLAG_DWORD) | FLAG_WORD;
                    break;
                case FLAG_WORD:
                    search_history[0].flags = (search_history[0].flags & ~FLAG_DWORD) | FLAG_DWORD;
                    break;
                case FLAG_DWORD:
                    search_history[0].flags = (search_history[0].flags & ~FLAG_DWORD) | FLAG_BYTE;
                    break;
            }
        }
        menu_draw();
        menu_key_delay(150000);
    }
    if (pad.Buttons & PSP_CTRL_CROSS) {
        if (ext_selected[0] == 0) {
            ext_selected[3] = !ext_selected[3];
        } else if (ext_selected[0] == 1) {
            //Record the step, then run it (first step scans RAM, later steps refine the last file)
            search_history_push(SEARCH_MODE_EXACT);
            ext_selected[0] = 0;
            search_report_error(search_step(SEARCH_MODE_EXACT, search_history[0].flags,
                                            search_history[0].hak_val, 0));
            search_window_load(0);
        } else if (ext_selected[0] == 2) {
            //Undo the last step
            if (search_no > 0) search_no--;
            ext_selected[0] = 0;
            search_window_load(0);
        } else {
            //Add the single cheat
            switch (search_history[0].flags & FLAG_DWORD) {
                case FLAG_DWORD:
                    cheat_new(4, search_address[ext_selected[0] - 3] - USER_MEM_UNCACHED,
                             *((unsigned int *) (search_address[ext_selected[0] - 3] & ~UNCACHED)));
                    break;
                case FLAG_WORD:
                    cheat_new(2, search_address[ext_selected[0] - 3] - USER_MEM_UNCACHED,
                             *((unsigned short *) (search_address[ext_selected[0] - 3] & ~UNCACHED)));
                    break;
                case FLAG_BYTE:
                    cheat_new(1, search_address[ext_selected[0] - 3] - USER_MEM_UNCACHED,
                             *((unsigned char *) (search_address[ext_selected[0] - 3] & ~UNCACHED)));
                    break;
                default:
                    break;
            }

            //Switch to the cheat editor
            ext_opt_arg = ext_selected[0];
            menu_clear_screen();
            ext_selected[1] = ext_selected[2] = ext_selected[3] = 0;
            ext_selected[0] = cheat[cheat_total - 1].block;
            cheat_selected = cheat_total - 1;
            ext_menu = EXT_EDIT_CHEAT;
            ext_opt = EDITOR_RETURN_SEARCH;
            menu_draw();
            menu_key_delay(150000);
        }

        menu_clear_screen();
        menu_draw();
        menu_key_delay(150000);
    }

    if (ext_selected[3]) {
        if (pad.Buttons & PSP_CTRL_UP) {
            switch (ext_selected[1]) {
                case 0:
                    search_history[0].hak_val += (1 << (4 * (7 - ext_selected[2])));
                    break;
                case 1:
                    search_history[0].hak_val += dec_delta[ext_selected[2]];
                    break;
                case 2:
                    search_history[0].hak_val += (1 << (8 * (ext_selected[2])));
                    break;
            }
            menu_draw();
            if (cheat_button_age_y < 12) cheat_button_age_y++;
            menu_key_delay(150000 - (10000 * cheat_button_age_y));
        } else if (pad.Buttons & PSP_CTRL_DOWN) {
            switch (ext_selected[1]) {
                case 0:
                    search_history[0].hak_val -= (1 << (4 * (7 - ext_selected[2])));
                    break;
                case 1:
                    search_history[0].hak_val -= dec_delta[ext_selected[2]];
                    break;
                case 2:
                    search_history[0].hak_val -= (1 << (8 * (ext_selected[2])));
                    break;
            }
            menu_draw();
            if (cheat_button_age_y < 12) cheat_button_age_y++;
            menu_key_delay(150000 - (10000 * cheat_button_age_y));
        } else {
            cheat_button_age_y = 0;
        }
    } else {
        if (pad.Buttons & PSP_CTRL_UP) {
            if (ext_selected[0] > 0) {
                ext_selected[0]--;
            }
            menu_draw();
            if (cheat_button_age_y < 12) cheat_button_age_y++;
            menu_key_delay(150000 - (10000 * cheat_button_age_y));
        } else if (pad.Buttons & PSP_CTRL_DOWN) {
            if (ext_selected[0] < (1 + (!!search_no) + search_window_count)) {
                ext_selected[0]++;
            }
            menu_draw();
            if (cheat_button_age_y < 12) cheat_button_age_y++;
            menu_key_delay(150000 - (10000 * cheat_button_age_y));
        } else {
            cheat_button_age_y = 0;
        }
    }

    if (ext_selected[0] == 0) {
        if (pad.Buttons & PSP_CTRL_LEFT) {
            ext_selected[2]--;
            switch (ext_selected[1]) {
                case 0:
                    if ((signed) ext_selected[2] == -1) { ext_selected[2] = 0; }
                    break;
                case 1:
                    if ((signed) ext_selected[2] == -1) {
                        ext_selected[2] = 7;
                        ext_selected[1]--;
                    }
                    break;
                case 2:
                    if ((signed) ext_selected[2] == -1) {
                        ext_selected[2] = 9;
                        ext_selected[1]--;
                    }
                    break;
            }
            menu_draw();
            if (cheat_button_age_x < 12) cheat_button_age_x++;
            menu_key_delay(150000 - (10000 * cheat_button_age_x));
        } else if (pad.Buttons & PSP_CTRL_RIGHT) {
            ext_selected[2]++;
            switch (ext_selected[1]) {
                case 0:
                    if (ext_selected[2] > 7) {
                        ext_selected[2] = 0;
                        ext_selected[1]++;
                    }
                    break;
                case 1:
                    if (ext_selected[2] > 9) {
                        ext_selected[2] = 0;
                        ext_selected[1]++;
                    }
                    break;
                case 2:
                    if (ext_selected[2] > 3) { ext_selected[2] = 3; }
                    break;
            }
            menu_draw();
            if (cheat_button_age_x < 12) cheat_button_age_x++;
            menu_key_delay(150000 - (10000 * cheat_button_age_x));
        } else {
            cheat_button_age_x = 0;
        }
    } else if (ext_selected[0] >= 3) {
        search_page_keys();
    }

    if ((pad_buttons & PSP_CTRL_CIRCLE) && !(pad.Buttons & PSP_CTRL_CIRCLE)) {
        if (ext_selected[3]) {
            ext_selected[3] = 0;
            menu_draw();
            menu_key_delay(150000);
        } else//Search has been aborted!
        {
            //Do we need to act like the search didn't even happen???
            if (search_no == 0) {
                cheat_search = 0;
            }

            //Go back
            cheat_selected = 0;
            menu_clear_screen();
            ext_selected[0] = ext_selected[1] = ext_selected[2] = ext_selected[3] = 0;
            ext_menu = EXT_NONE;
            ext_opt = 0;
            menu_draw();
            menu_key_delay(150000);
            return;
        }
    }
}

// Sub-menu 3: unknown value (difference) search and its results
void menu_input_edit_diff_search(unsigned int pad_buttons) {
    if (pad.Buttons & PSP_CTRL_SELECT) {
        copy_menu = 1;
        menu_draw();
        menu_key_delay(150000);
    }
    if (pad.Buttons & PSP_CTRL_CROSS) {
        if (ext_selected[0] == 0) {
            ext_selected[3] = !ext_selected[3];
        } else if (ext_selected[0] == 1) {
            //Record the step, then run it (first step compares the RAM dump, later steps refine)
            search_history_push(search_mode);
            ext_selected[0] = 0;
            search_report_error(search_step(search_mode, search_history[0].flags,
                                            search_history[0].hak_val, 1));
            search_window_load(0);
        } else if (ext_selected[0] == 2) {
            //Undo the last step
            if (search_no > 0) search_no--;
            ext_selected[0] = 0;
            search_window_load(0);
        } else {
            //Add the single cheat
            switch (search_history[0].flags & FLAG_DWORD) {
                case FLAG_DWORD:
                    cheat_new(4, search_address[ext_selected[0] - 3] - USER_MEM_UNCACHED,
                             *((unsigned int *) (search_address[ext_selected[0] - 3] & ~UNCACHED)));
                    break;
                case FLAG_WORD:
                    cheat_new(2, search_address[ext_selected[0] - 3] - USER_MEM_UNCACHED,
                             *((unsigned short *) (search_address[ext_selected[0] - 3] & ~UNCACHED)));
                    break;
                case FLAG_BYTE:
                    cheat_new(1, search_address[ext_selected[0] - 3] - USER_MEM_UNCACHED,
                             *((unsigned char *) (search_address[ext_selected[0] - 3] & ~UNCACHED)));
                    break;
                default:
                    break;
            }

            //Switch to the cheat editor
            ext_opt_arg = ext_selected[0];
            menu_clear_screen();
            ext_selected[1] = ext_selected[2] = ext_selected[3] = 0;
            ext_selected[0] = cheat[cheat_total - 1].block;
            cheat_selected = cheat_total - 1;
            ext_menu = EXT_EDIT_CHEAT;
            ext_opt = EDITOR_RETURN_DIFF_SEARCH;
            menu_draw();
            menu_key_delay(150000);
        }

        menu_clear_screen();
        menu_draw();
        menu_key_delay(150000);
    }

    if (ext_selected[3]) {
        if (pad.Buttons & PSP_CTRL_UP) {
            switch (ext_selected[1]) {
                case 0:
                    if (search_mode < 5) search_mode++;
                    break;
                case 1:
                    search_history[0].hak_val += (1 << (4 * (7 - ext_selected[2])));
                    break;
                case 2:
                    search_history[0].hak_val += dec_delta[ext_selected[2]];
                    break;
                case 3:
                    search_history[0].hak_val += (1 << (8 * (ext_selected[2])));
                    break;
            }
            menu_draw();
            if (cheat_button_age_y < 12) cheat_button_age_y++;
            menu_key_delay(150000 - (10000 * cheat_button_age_y));
        } else if (pad.Buttons & PSP_CTRL_DOWN) {
            switch (ext_selected[1]) {
                case 0:
                    if (search_mode > 0) search_mode--;
                    break;
                case 1:
                    search_history[0].hak_val -= (1 << (4 * (7 - ext_selected[2])));
                    break;
                case 2:
                    search_history[0].hak_val -= dec_delta[ext_selected[2]];
                    break;
                case 3:
                    search_history[0].hak_val -= (1 << (8 * (ext_selected[2])));
                    break;
            }
            menu_draw();
            if (cheat_button_age_y < 12) cheat_button_age_y++;
            menu_key_delay(150000 - (10000 * cheat_button_age_y));
        } else {
            cheat_button_age_y = 0;
        }
    } else {
        if (pad.Buttons & PSP_CTRL_UP) {
            if (ext_selected[0] > 0) {
                ext_selected[0]--;
            }
            menu_draw();
            if (cheat_button_age_y < 12) cheat_button_age_y++;
            menu_key_delay(150000 - (10000 * cheat_button_age_y));
        } else if (pad.Buttons & PSP_CTRL_DOWN) {
            if (ext_selected[0] < (1 + (!!search_no) + search_window_count)) {
                ext_selected[0]++;
            }
            menu_draw();
            if (cheat_button_age_y < 12) cheat_button_age_y++;
            menu_key_delay(150000 - (10000 * cheat_button_age_y));
        } else {
            cheat_button_age_y = 0;
        }
    }

    if (ext_selected[0] == 0) {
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
                        ext_selected[2] = 7;
                        ext_selected[1]--;
                    }
                    break;
                case 3:
                    if ((signed) ext_selected[2] == -1) {
                        ext_selected[2] = 9;
                        ext_selected[1]--;
                    }
                    break;
            }
            menu_draw();
            if (cheat_button_age_x < 12) cheat_button_age_x++;
            menu_key_delay(150000 - (10000 * cheat_button_age_x));
        } else if (pad.Buttons & PSP_CTRL_RIGHT) {
            ext_selected[2]++;
            if (search_mode < 4) {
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
                        if (ext_selected[2] > 7) {
                            ext_selected[2] = 0;
                            ext_selected[1]++;
                        }
                        break;
                    case 2:
                        if (ext_selected[2] > 9) {
                            ext_selected[2] = 0;
                            ext_selected[1]++;
                        }
                        break;
                    case 3:
                        if (ext_selected[2] > 3) { ext_selected[2] = 3; }
                        break;
                }
            }
            menu_draw();
            if (cheat_button_age_x < 12) cheat_button_age_x++;
            menu_key_delay(150000 - (10000 * cheat_button_age_x));
        } else {
            cheat_button_age_x = 0;
        }
    } else if (ext_selected[0] >= 3) {
        search_page_keys();
    }

    if ((pad_buttons & PSP_CTRL_CIRCLE) && !(pad.Buttons & PSP_CTRL_CIRCLE)) {
        if (ext_selected[3]) {
            ext_selected[3] = 0;
            menu_draw();
            menu_key_delay(150000);
        } else {
            //Go back
            menu_clear_screen();
            ext_selected[0] = ext_selected[1] = ext_selected[2] = ext_selected[3] = 0;
            ext_menu = EXT_NONE;
            ext_opt = 0;
            menu_draw();
            menu_key_delay(150000);
            return;
        }
    }
}


// Sub-menu 4: text search
void menu_input_edit_text_search(unsigned int pad_buttons) {
    unsigned int counter = 0;
    unsigned int scounter = 0;

    if (pad.Buttons & PSP_CTRL_SELECT) {
        copy_menu = 1;
        menu_draw();
        menu_key_delay(150000);
    }

    if (pad.Buttons & PSP_CTRL_CROSS) {
        if (ext_selected[0] == 0) {
            ext_selected[3] = !ext_selected[3];
        } else if (ext_selected[0] == 1) {
            //Move the cursor back
            ext_selected[0] = 0;

            //Setup the variables
            search_result_counter = 0;

            //Search!
            counter = START_ADDRESS;

            //Helper
            while (counter < END_ADDRESS) {
                //Helper
                if (!((counter - START_ADDRESS) & 0xFFFF)) {
                    if (!cheat_pause) sceKernelDelayThread(1500);

                    LINE_CLEAR(33);
                    pspDebugScreenSetTextColor(0xFFFF8000);
                    snprintf(buffer, sizeof(buffer), "Searching = %02d%%; Hold () to Abort",
                            (counter - START_ADDRESS) / ((END_ADDRESS - START_ADDRESS) / 100));
                    pspDebugScreenPuts(buffer);

                    sceCtrlPeekBufferPositive(&pad, 1);

                    if (pad.Buttons & PSP_CTRL_CIRCLE) {
                        LINE_CLEAR(33);
                        pspDebugScreenSetTextColor(0xFFFF8000);
                        pspDebugScreenPuts("Search Aborted");

                        do {
                            sceKernelDelayThread(150000);
                            sceCtrlPeekBufferPositive(&pad, 1);
                        } while (pad.Buttons & PSP_CTRL_CIRCLE);
                        break;
                    }
                }

                //Check
                scounter = 0;
                while (scounter < 50) {
                    if (counter + scounter <= 0x49FFFFFF) {
                        unsigned char temp_letter = *((unsigned char *) (counter + scounter));
                        if ((temp_letter >= 0x61) && (temp_letter <= 0x7A)) temp_letter -= 0x20;
                        if (temp_letter == (unsigned char) file_buffer[scounter]) {
                            scounter++;
                            if (!file_buffer[scounter + 1]) {
                                //Add it
                                search_address[search_result_counter] = counter;
                                search_result_counter++;
                                break;
                            }
                        } else {
                            if (scounter == 0) {
                                scounter = 1;
                            }
                            break;
                        }
                    } else {
                        scounter++;
                        break;
                    }
                }

                counter += scounter;

                if (search_result_counter == 100) break;
            }
        }

        //Text results are a single page held in search_address[]
        search_window_start = 0;
        search_window_count = ((search_result_counter > SEARCH_WINDOW) ? SEARCH_WINDOW : search_result_counter);

        menu_clear_screen();
        menu_draw();
        menu_key_delay(150000);
    }

    if (ext_selected[3]) {
        if (pad.Buttons & PSP_CTRL_UP) {
            file_buffer[ext_selected[2]]++;
            switch (file_buffer[ext_selected[2]]) {
                case 0x01:
                    file_buffer[ext_selected[2]] = 0x20;
                    break;
                case 0x21:
                    file_buffer[ext_selected[2]] = 0x41;
                    break;
                case 0x5B:
                    file_buffer[ext_selected[2]] = 0x30;
                    break;
                case 0x3A:
                    file_buffer[ext_selected[2]] = 0x21;
                    break;
                case 0x30:
                    file_buffer[ext_selected[2]] = 0x3A;
                    break;
                case 0x41:
                    file_buffer[ext_selected[2]] = 0x5B;
                    break;
                case 0x61:
                    file_buffer[ext_selected[2]] = 0x7B;
                    break;
                case 0x7F:
                    file_buffer[ext_selected[2]] = 0x20;
                    break;
            }

            menu_draw();
            if (cheat_button_age_y < 12) cheat_button_age_y++;
            menu_key_delay(150000 - (10000 * cheat_button_age_y));
        } else if (pad.Buttons & PSP_CTRL_DOWN) {
            file_buffer[ext_selected[2]]--;
            switch (file_buffer[ext_selected[2]]) {
                case 0xFF:
                    file_buffer[ext_selected[2]] = 0x7E;
                    break;
                case 0x7A:
                    file_buffer[ext_selected[2]] = 0x60;
                    break;
                case 0x5A:
                    file_buffer[ext_selected[2]] = 0x40;
                    break;
                case 0x39:
                    file_buffer[ext_selected[2]] = 0x2F;
                    break;
                case 0x20:
                    file_buffer[ext_selected[2]] = 0x39;
                    break;
                case 0x2F:
                    file_buffer[ext_selected[2]] = 0x5A;
                    break;
                case 0x40:
                    file_buffer[ext_selected[2]] = 0x20;
                    break;
                case 0x1F:
                    file_buffer[ext_selected[2]] = 0x7E;
                    break;
            }
            menu_draw();
            if (cheat_button_age_y < 12) cheat_button_age_y++;
            menu_key_delay(150000 - (10000 * cheat_button_age_y));
        } else {
            cheat_button_age_y = 0;
        }
    } else {
        if (pad.Buttons & PSP_CTRL_UP) {
            if (ext_selected[0] > 0) {
                ext_selected[0]--;
            }
            menu_draw();
            if (cheat_button_age_y < 12) cheat_button_age_y++;
            menu_key_delay(150000 - (10000 * cheat_button_age_y));
        } else if (pad.Buttons & PSP_CTRL_DOWN) {
            if (ext_selected[0] < (1 + (search_result_counter > 100 ? 100 : search_result_counter))) {
                ext_selected[0]++;
            }
            menu_draw();
            if (cheat_button_age_y < 12) cheat_button_age_y++;
            menu_key_delay(150000 - (10000 * cheat_button_age_y));
        } else {
            cheat_button_age_y = 0;
        }
    }

    if (ext_selected[0] == 0) {
        if (pad.Buttons & PSP_CTRL_SQUARE) {
            memset(&file_buffer[ext_selected[2] + 1], 0, 49 - ext_selected[2]);
            menu_draw();
        }

        if (pad.Buttons & PSP_CTRL_LEFT) {
            ext_selected[2]--;
            if ((signed) ext_selected[2] == -1) { ext_selected[2] = 0; }
            menu_draw();
            if (cheat_button_age_x < 12) cheat_button_age_x++;
            menu_key_delay(150000 - (10000 * cheat_button_age_x));
        } else if (pad.Buttons & PSP_CTRL_RIGHT) {
            ext_selected[2]++;
            if (ext_selected[2] == 50) { ext_selected[2] = 49; }
            if (file_buffer[ext_selected[2]] == 0x00) file_buffer[ext_selected[2]] = 'A';
            menu_draw();
            if (cheat_button_age_x < 12) cheat_button_age_x++;
            menu_key_delay(150000 - (10000 * cheat_button_age_x));
        } else {
            cheat_button_age_x = 0;
        }
    } else if (ext_selected[0] >= 2) {
        if (pad.Buttons & PSP_CTRL_LEFT) {
            search_address[ext_selected[0] - 2]--;
            if (search_address[ext_selected[0] - 2] < START_ADDRESS) {
                search_address[ext_selected[0] - 2] = START_ADDRESS;
            }

            menu_draw();
            if (cheat_button_age_x < 12) cheat_button_age_x++;
            menu_key_delay(150000 - (10000 * cheat_button_age_x));
        } else if (pad.Buttons & PSP_CTRL_RIGHT) {
            search_address[ext_selected[0] - 2]++;
            if (search_address[ext_selected[0] - 2] >= END_ADDRESS) {
                search_address[ext_selected[0] - 2] = 0x49FFFFFF;
            }

            menu_draw();
            if (cheat_button_age_x < 12) cheat_button_age_x++;
            menu_key_delay(150000 - (10000 * cheat_button_age_x));
        } else {
            cheat_button_age_x = 0;
        }
    }

    if ((pad_buttons & PSP_CTRL_CIRCLE) && !(pad.Buttons & PSP_CTRL_CIRCLE)) {
        if (ext_selected[3]) {
            ext_selected[3] = 0;
            menu_draw();
            menu_key_delay(150000);
        } else//Search has been aborted!
        {
            //Go back
            cheat_selected = 0;
            menu_clear_screen();
            ext_selected[0] = ext_selected[1] = ext_selected[2] = ext_selected[3] = 0;
            ext_menu = EXT_NONE;
            ext_opt = 0;
            menu_draw();
            menu_key_delay(150000);
            return;
        }
    }
}
