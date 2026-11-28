#include <pspctrl.h>
#include <pspctrl_kernel.h>
#include <pspdebug.h>
#include <pspdisplay.h>
#include <pspdisplay_kernel.h>
#include <pspiofilemgr.h>
#include <pspkernel.h>
#include <pspmoduleinfo.h>
#include <pspmodulemgr.h>
#include <pspsdk.h>
#include <pspthreadman.h>
#include <pspusb.h>
#include <stdio.h>
#include <string.h>

#include "cheat.h"
#include "cheat_file.h"
#include "common.h"
#include "game_pause.h"
#include "hooks.h"
#include "hotkeys.h"
#include "menu.h"
#include "menu_draw.h"
#include "menu_style.h"
#include "plugin.h"
#include "pointer.h"
#include "screenshot.h"
#include "search.h"
#include "settings.h"
#include "watch.h"

#define CFG_TRIGGER_KEY_OFFSET 11
#define CFG_MENU_KEY_OFFSET 15
#define CFG_SCREEN_KEY_OFFSET 20

#define FRAMEBUFFER_BASE 0x44000000
#define UNCACHED_ADDRESS_BASE 0xA0000000
#define GAME_DIR_ID_OFFSET 23
#define GAME_ID_LENGTH 10

#define HOME_BUTTON_MASK 0x10000
#define PAD_BUTTONS_MASK 0xFFFF
#define CTRL_MASK_OFF 0
#define CTRL_MASK_HIDE_BUTTONS 1
#define CTRL_MASK_FORCE_BUTTONS 2

#define MENU_FRAMEBUFFER_WIDTH 512
#define BUTTON_CALLBACK_SLOT 3

#define BOOT_POLL_US 100000
#define DISC_POLL_US 1000
#define VRAM_POLL_US 1500
#define IDLE_WAIT_US 500000
#define ONE_FRAME_US 16000
#define WAIT_STEP_US 10000

PSP_MODULE_INFO("cheatER", 0x3007, 1, 0);
PSP_MAIN_THREAD_ATTR(0);

unsigned char running = 0;
SceUID thid;

int module_start(SceSize args, void *argp) __attribute__((alias("_start")));

int module_stop(SceSize args, void *argp) __attribute__((alias("_stop")));

static void main_loop_wait(unsigned int us) {
    while (us > 0 && !menu_drawn && !screen_time) {
        unsigned int step = us < WAIT_STEP_US ? us : WAIT_STEP_US;
        sceKernelDelayThread(step);
        us -= step;
    }
}

static void wait_for_kernel_boot(void) {
    sceKernelDelayThread(BOOT_POLL_US);
    while (!sceKernelFindModuleByName("sceKernelLibrary"))
        sceKernelDelayThread(BOOT_POLL_US);
    sceKernelDelayThread(BOOT_POLL_US);
}

static void read_game_id(void) {
    signed int fd;

    do {
        fd = sceIoOpen("disc0:/UMD_DATA.BIN", PSP_O_RDONLY, 0777);
        sceKernelDelayThread(DISC_POLL_US);
    } while (fd <= 0);
    sceIoRead(fd, game_id, GAME_ID_LENGTH);
    sceIoClose(fd);
    memcpy(&game_dir[GAME_DIR_ID_OFFSET], game_id, GAME_ID_LENGTH);
}

static void wait_for_vram(void) {
    unsigned int address = 0;
    unsigned int buffer_width = 0;
    unsigned int pixel_format = 0;
    unsigned int sync;

    sceDisplayGetFrameBufferInternal(0, (void **) &address, &buffer_width, &pixel_format, &sync);

    if (address) {
        vram = (void *) (UNCACHED_ADDRESS_BASE | address);
    } else {
        pspDebugScreenSetColorMode(PSP_DISPLAY_PIXEL_FORMAT_565);
        pspDebugScreenSetXY(0, 0);
        pspDebugScreenSetTextColor(COLOR_WHITE);
        pspDebugScreenPuts("cheatER: Double tap the home button and press vol + & vol - to open menu\n");
    }

    sceKernelDelayThread(VRAM_POLL_US);
}

static void block_game_input(void) {
    sceCtrlSetButtonMasks(PAD_BUTTONS_MASK, CTRL_MASK_HIDE_BUTTONS);
    sceCtrlSetButtonMasks(HOME_BUTTON_MASK, CTRL_MASK_FORCE_BUTTONS);// the HOME key stays readable so the game still sees it
}

static void allow_game_input(void) {
    sceCtrlSetButtonMasks(HOME_BUTTON_MASK, CTRL_MASK_OFF);
    sceCtrlSetButtonMasks(PAD_BUTTONS_MASK, CTRL_MASK_OFF);
}

static void run_menu(void) {
    block_game_input();

    sceDisplaySetFrameBufferInternal(0, vram, MENU_FRAMEBUFFER_WIDTH, 0, 1);
    pspDebugScreenInitEx(vram, 0, 0);

    if (cheat_pause) game_pause(thid);
    menu_back_buffer_open();
    pointer_regions_refresh();// modules can load and unload between levels
    menu_input();
    menu_back_buffer_close();
    // Writing to the Memory Stick while a PC has it over USB can break its files
    if (!(sceUsbGetState() & PSP_USB_ACTIVATED)) {
        settings_save_if_changed();
        watch_save_if_changed();
    }
    game_resume(thid);

    sceDisplaySetFrameBufferInternal(0, 0, MENU_FRAMEBUFFER_WIDTH, 0, 1);

    allow_game_input();
}

int main_thread() {
    running = 1;

    search_history_reset();

    wait_for_kernel_boot();
    screenshot_path_init();
    psid_patch_apply();
    read_game_id();
    settings_load();
    cheat_load();
    watch_load_for_this_game();

    pspDebugScreenInitEx((void *) FRAMEBUFFER_BASE, 0, 0);
    vram = NULL;

    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
    sceCtrlRegisterButtonCallback(BUTTON_CALLBACK_SLOT, trigger_key | menu_key | screen_key, button_callback, NULL);

    while (running) {
        if (vram == NULL) {
            wait_for_vram();
            continue;
        }

        unsigned int wait_us = !cheat_hz ? IDLE_WAIT_US : cheat_hz;

        if (menu_drawn) {
            run_menu();
        } else {
            if ((cheat_hz != 0) || (cheat_flash)) {
                cheat_apply(-1);
                if (cheat_flash > 0) cheat_flash--;
            }
            if (cheat_reapply_conditional_cheats() && (wait_us > ONE_FRAME_US)) wait_us = ONE_FRAME_US;
        }

        screenshot_handle_request();

        main_loop_wait(wait_us);
    }
    return 0;
}

int _start(SceSize args, void *argp) {
    mac_hook_install();
    memcpy(&trigger_key, cfg + CFG_TRIGGER_KEY_OFFSET, 4);
    memcpy(&menu_key, cfg + CFG_MENU_KEY_OFFSET, 4);
    memcpy(&screen_key, cfg + CFG_SCREEN_KEY_OFFSET, 4);

    game_threads_snapshot();
    thid = sceKernelCreateThread("cheatERThread", &main_thread, 0x18, 0x1000, 0, NULL);

    if (thid >= 0) sceKernelStartThread(thid, 0, NULL);

    return 0;
}

int _stop(SceSize args, void *argp) {
    running = 0;
    sceKernelTerminateThread(thid);
    return 0;
}
