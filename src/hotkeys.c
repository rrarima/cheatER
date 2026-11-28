#include <pspctrl.h>
#include <pspkernel.h>

#include "cheat.h"
#include "hotkeys.h"
#include "menu.h"
#include "screenshot.h"


unsigned int menu_key = PSP_CTRL_VOLUP | PSP_CTRL_VOLDOWN;
unsigned int trigger_key = PSP_CTRL_NOTE;
unsigned int screen_key = PSP_CTRL_LTRIGGER | PSP_CTRL_SQUARE;

void button_callback(u32 curr, u32 last, void *arg) {
    unsigned int counter;
    unsigned int scounter;
    unsigned int address;

    if (vram == NULL) return;

    if (((curr & menu_key) == menu_key) && (!menu_drawn)) {
        menu_drawn = 1;
        if (cheat_selected >= cheat_total) cheat_selected = 0;
        tab_selected = TAB_CHEATS;
    } else if (((curr & screen_key) == screen_key) && (!menu_drawn)) {
        screen_time = 1;
    } else if (((curr & trigger_key) == trigger_key) && (!menu_drawn)) {
        //Backup all the cheat "blocks"
        if (!cheat_saved) {
            CheatPtr p;
            counter = 0;
            scounter = 0;
            cheat_ptr_start(&p);
            while (counter < block_total) {
                while ((scounter < cheat_total) && (cheat[scounter].block <= counter)) {
                    cheat_ptr_start(&p);//Every cheat starts with no pointer
                    scounter++;
                }

                if (block[counter].flags & FLAG_DMA) {
                    cheat_ptr_line(&p, &block[counter], -1);
                } else {
                    address = cheat_line_address(&p, &block[counter]);
                    if (address) {
                        switch (block[counter].flags & FLAG_DWORD) {
                            case FLAG_DWORD:
                                block[counter].std_val = *((unsigned int *) (address));
                                break;
                            case FLAG_WORD:
                                block[counter].std_val = *((unsigned short *) (address));
                                break;
                            case FLAG_BYTE:
                                block[counter].std_val = *((unsigned char *) (address));
                                break;
                        }
                    }
                }
                counter++;
            }
        }

        //Turn on/off cheats
        cheat_status = !cheat_status;

        //Apply the cheats accordingly (make em fresh)
        counter = 0;
        while (counter < cheat_total) {
            if ((cheat[counter].flags & FLAG_CONSTANT) && (!cheat_saved)) {
                cheat[counter].flags |= FLAG_FRESH;
                cheat_enable(counter);
                cheat[counter].flags &= ~FLAG_FRESH;
            }
            if (cheat[counter].flags & FLAG_SELECTED) {
                cheat[counter].flags |= FLAG_FRESH;
                if (cheat_status) {
                    cheat_enable(counter);
                } else {
                    cheat_disable(counter);
                }
                cheat[counter].flags &= ~FLAG_FRESH;
            }
            counter++;
        }
        cheat_saved = 1;

        //Wait 0.5 seconds
        sceKernelDelayThread(500000);
    }
}
