#include <pspctrl.h>
#include <pspdebug.h>
#include <pspdisplay_kernel.h>
#include <pspkernel.h>
#include <stdio.h>

#include "cheat.h"
#include "common.h"
#include "menu.h"
#include "menu_draw.h"
#include "menu_input.h"
#include "menu_style.h"
#include "pointer.h"
#include "search.h"
#include "watch.h"


#define KEY_DELAY_POLL_US 5000

#define WORD_ALIGN_MASK 0xFFFFFFFC
#define DECODE_ROW_BYTES 4
#define MEM_VIEW_HEX_COLUMN 1
#define MEM_VIEW_TEXT_COLUMN 2

#define NOTE_ERROR_SCREEN_US 1000000

#define LOOP_SLEEP_RUNNING_US 15625
#define LOOP_SLEEP_PAUSED_US 5000
#define WELCOME_SLEEP_PAUSED_US 20000


void menu_key_delay(unsigned int us) {
    SceCtrlData now;
    unsigned int held = pad.Buttons;

    while (us > 0) {
        unsigned int step = us < KEY_DELAY_POLL_US ? us : KEY_DELAY_POLL_US;
        sceKernelDelayThread(step);
        us -= step;
        sceCtrlPeekBufferPositive(&now, 1);
        if (now.Buttons != held) break;
    }
}

int menu_circle_released(unsigned int pad_buttons) {
    return (pad_buttons & PSP_CTRL_CIRCLE) && !(pad.Buttons & PSP_CTRL_CIRCLE);
}

static unsigned int mem_view_bytes_from_row_start_to_cursor(void) {
    if (browse_c == MEM_VIEW_HEX_COLUMN) return browse_x / 2;
    if (browse_c == MEM_VIEW_TEXT_COLUMN) return browse_x;
    return 0;
}

static int find_address_under_cursor(unsigned int *address, unsigned char *width) {
    *width = FLAG_DWORD;
    if (ext_menu == EXT_EDIT_CHEAT) {
        Block *b = &block[ext_selected[0]];
        if (LINE_HAS_NO_ADDRESS(b)) return 0;
        *address = b->address;
        *width = b->flags & FLAG_DWORD;
    } else if ((ext_menu == EXT_SEARCH) || (ext_menu == EXT_DIFF_SEARCH)) {
        if (ext_selected[0] <= 2) return 0;
        *address = search_address[ext_selected[0] - 3] & ~UNCACHED;
        *width = search_history[0].flags & FLAG_DWORD;
    } else if (ext_menu == EXT_TEXT_SEARCH) {
        if (ext_selected[0] <= 1) return 0;
        *address = search_address[ext_selected[0] - 2] & ~UNCACHED;
        *width = FLAG_BYTE;
    } else if (ext_menu) {
        return 0;
    } else if (tab_selected == TAB_MEM_VIEW) {
        *address = (browse_address + (browse_y * browse_lines) + mem_view_bytes_from_row_start_to_cursor()) & ~UNCACHED;
    } else if (tab_selected == TAB_DECODER) {
        *address = (decode_address + (decode_y * DECODE_ROW_BYTES)) & ~UNCACHED;
    } else if (tab_selected == TAB_TOOLS) {
        *address = ptr_origin & ~UNCACHED;
    } else if ((tab_selected == TAB_WATCH) && (cheat_selected < watch_count)) {
        *address = watch_list[cheat_selected].cached_address;
        *width = watch_list[cheat_selected].width_flags;
    } else {
        return 0;
    }
    return 1;
}

static void copy_address_from_screen(void) {
    unsigned int address;
    unsigned char width;

    if (!find_address_under_cursor(&address, &width)) return;
    copy_data = address & WORD_ALIGN_MASK;
    if (copy_data < USER_MEM_START) {
        copy_data = USER_MEM_START;
    }
}

static void watch_address_under_cursor(void) {
    unsigned int address;
    unsigned char width;
    int index;

    if (!find_address_under_cursor(&address, &width)) return;
    index = watch_add(address, width);
    LINE_CLEAR(HELP_LINE);
    pspDebugScreenSetTextColor(index < 0 ? COLOR_ERROR : COLOR_WHITE);
    if (index == WATCH_NOT_GAME_RAM) {
        pspDebugScreenPuts("That address isn't in the game's RAM");
    } else if (index == WATCH_LIST_FULL) {
        pspDebugScreenPuts("The Watch list is full (16)");
    } else {
        snprintf((char *) buffer, sizeof(buffer), "Watching 0x%08X - see the Watch tab", watch_list[index].cached_address);
        pspDebugScreenPuts((char *) buffer);
    }
    sceKernelDelayThread(NOTE_ERROR_SCREEN_US);
}

static void paste_address_to_screen(void) {
    if (ext_menu) {
        if (ext_menu == EXT_EDIT_CHEAT) {
            if (!LINE_HAS_NO_ADDRESS(&block[ext_selected[0]])) block[ext_selected[0]].address = copy_data;
        }
    } else {
        if (tab_selected == TAB_MEM_VIEW) {
            browse_address = copy_data | UNCACHED;
            if (browse_address > (END_ADDRESS - (VISIBLE_ROWS * browse_lines))) {
                browse_address = (END_ADDRESS - (VISIBLE_ROWS * browse_lines));
            }
        } else if (tab_selected == TAB_DECODER) {
            unsigned int last_decode_address = END_ADDRESS - (VISIBLE_ROWS * DECODE_ROW_BYTES);

            decode_address = copy_data | UNCACHED;
            if (decode_address > last_decode_address) {
                decode_address = last_decode_address;
            }
        } else if (tab_selected == TAB_TOOLS) {
            ptr_origin = copy_data;
            if (!ptr_depth) ptr_target = ptr_origin;
        } else if (tab_selected == TAB_WATCH) {
            int index = watch_add(copy_data, FLAG_DWORD);
            if (index >= 0) cheat_selected = (unsigned int) index;
        }
    }
}

static void hide_copy_menu(void) {
    menu_clear_screen();
    copy_menu = 0;
    menu_draw();
    menu_key_delay(KEY_TAP_DELAY_US);
}

void menu_input_copy_menu(unsigned int pad_buttons) {
    if (pad.Buttons & PSP_CTRL_UP) {
        if (copy_menu > COPY_CHOICE_COPY) copy_menu--;
        menu_draw();
        menu_key_delay(KEY_TAP_DELAY_US);
    } else if (pad.Buttons & PSP_CTRL_DOWN) {
        if (copy_menu < COPY_CHOICE_WATCH) copy_menu++;
        menu_draw();
        menu_key_delay(KEY_TAP_DELAY_US);
    }
    if (pad.Buttons & PSP_CTRL_CROSS) {
        if (copy_menu == COPY_CHOICE_COPY) {
            copy_address_from_screen();
        } else if (copy_menu == COPY_CHOICE_PASTE) {
            paste_address_to_screen();
        } else {
            watch_address_under_cursor();
        }
        hide_copy_menu();
        return;
    }
    if (menu_circle_released(pad_buttons)) {
        hide_copy_menu();
    }
}

static int framebuffer_is_gone(void) {
    unsigned int address = 0;
    unsigned int buffer_width = 0;
    unsigned int pixel_format = 0;
    unsigned int sync;

    sceDisplayGetFrameBufferInternal(0, (void **) &address, &buffer_width, &pixel_format, &sync);
    return address == 0;
}

static void switch_tab(int direction_is_left) {
    menu_clear_screen();
    cheat_delete_armed = 0;
    cheat_selected = 0;
    ext_selected[0] = ext_selected[1] = ext_selected[2] = ext_selected[3] = 0;
    ext_opt = 0;
    if (direction_is_left) {
        if (tab_selected > TAB_CHEATS) {
            tab_selected--;
        } else if (tab_selected == TAB_CHEATS) {
            tab_selected = TAB_LAST;
        }
    } else {
        if (tab_selected < TAB_LAST) {
            tab_selected++;
        } else if (tab_selected == TAB_LAST) {
            tab_selected = TAB_CHEATS;
        }
    }

    menu_draw();
    menu_key_delay(KEY_TAP_DELAY_US);
}

static void menu_input_welcome_screen(unsigned int pad_buttons) {
    if ((pad_buttons & PSP_CTRL_START) && !(pad.Buttons & PSP_CTRL_START)) {
        lol_init = 0;
        menu_clear_screen();
        menu_draw();
        return;
    }

    // The prompt is part of the welcome screen, so there's nothing to redraw while waiting
    if (!cheat_pause) menu_present();
    sceKernelDelayThread(cheat_pause ? WELCOME_SLEEP_PAUSED_US : LOOP_SLEEP_RUNNING_US);
}

static void menu_input_current_tab(void) {
    switch (tab_selected) {
        case TAB_CHEATS:
            menu_input_cheats_tab();
            break;
        case TAB_SEARCHER:
            menu_input_searcher_tab();
            break;
        case TAB_MEM_VIEW:
            menu_input_browser_tab();
            break;
        case TAB_DECODER:
            menu_input_decoder_tab();
            break;
        case TAB_TOOLS:
            menu_input_tools_tab();
            break;
        case TAB_WATCH:
            menu_input_watch_tab();
            break;
        case TAB_SETTINGS:
            menu_input_settings_tab();
            break;
    }
}

void menu_input(void) {
    unsigned int pad_buttons;
    pad.Buttons = 0;
    cheat_delete_armed = 0;
    menu_draw();

    while (1) {
        pad_buttons = pad.Buttons;
        sceCtrlPeekBufferPositive(&pad, 1);

        // The HOME button can take the frame buffer away; stop cheatER when it does
        if (framebuffer_is_gone()) {
            menu_drawn = 0;
            return;
        }

        if (copy_menu) {
            menu_input_copy_menu(pad_buttons);
        } else if (ext_menu) {
            switch (ext_menu) {
                case EXT_EDIT_CHEAT:
                    menu_input_edit_cheat(pad_buttons);
                    break;
                case EXT_SEARCH:
                    menu_input_edit_search(pad_buttons);
                    break;
                case EXT_DIFF_SEARCH:
                    menu_input_edit_diff_search(pad_buttons);
                    break;
                case EXT_TEXT_SEARCH:
                    menu_input_edit_text_search(pad_buttons);
                    break;
            }
        } else {
            if (pad.Buttons & PSP_CTRL_LTRIGGER) {
                switch_tab(1);
            }
            if (pad.Buttons & PSP_CTRL_RTRIGGER) {
                switch_tab(0);
            }
            if (menu_circle_released(pad_buttons)) {
                int editing_in_memory_viewer = ext_selected[3];

                if (editing_in_memory_viewer) {
                    ext_selected[3] = 0;
                    menu_draw();
                    menu_key_delay(KEY_TAP_DELAY_US);
                } else {
                    // Unregister the O key so that the user mode game doesn't pick it up
                    menu_drawn = 0;
                    return;
                }
            }
            if ((pad_buttons & PSP_CTRL_NOTE)) {
                LINE_CLEAR(HELP_LINE);
                pspDebugScreenSetTextColor(COLOR_ERROR);
                pspDebugScreenPuts("ERROR: Must press Music Button in game!");
                sceKernelDelayThread(NOTE_ERROR_SCREEN_US);
                LINE_CLEAR(HELP_LINE);
                menu_draw();
                continue;
            }

            if (lol_init) {
                menu_input_welcome_screen(pad_buttons);
                continue;
            }

            menu_input_current_tab();
        }

        // While the game keeps running it can draw over the menu, so repaint it
        if (!cheat_pause) menu_present();

        // Stop the game from freezing up. When it's paused, still sleep a little:
        // polling the buttons non-stop only burns battery.
        sceKernelDelayThread(cheat_pause ? LOOP_SLEEP_PAUSED_US : LOOP_SLEEP_RUNNING_US);
    }
}
