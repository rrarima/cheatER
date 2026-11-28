#include <pspiofilemgr.h>
#include <pspkernel.h>
#include <string.h>

#include "common.h"
#include "hooks.h"
#include "module.h"

#define PSID_FILE "ms0:/seplugins/cheatER/cheatERimportant.bin"
#define PSID_SIZE 16
#define JUMP_PATCH_SIZE 16

unsigned char cfg[] = {'C', 'F', 'G', 0x88, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00, 0x00, 0x80, 0x00, 0x00,
                       0x00, 0x30, 0x00, 0x00, 0x40, 0x80, 0x00, 0x00};

unsigned int hook_mac(unsigned char *mac) {
    memcpy(mac, cfg + 5, 6);
    return 0;
}

Hook hook_a[1] =
        {
                {{0, NULL}, "sceWlan_Driver", "sceWlanDrv", 0x0c622081, hook_mac},
};

static void wait_for_module(const char *modname) {
    while (1) {
        SceModule *mod = sceKernelFindModuleByName(modname);
        if (mod == NULL) {
            sceKernelDelayThread(100);
            continue;
        }
        break;
    }
}

void mac_hook_install(void) {
    if (cfg[4]) {
        wait_for_module(hook_a[0].modname);
        module_hook_func(&hook_a[0].modfunc, sceKernelSearchModuleByName(hook_a[0].modname), hook_a[0].libname, hook_a[0].nid,
                       hook_a[0].func);
    }
}

Hook hook_b[1] =
        {
                {{0, NULL}, "sceOpenPSID_Service", "sceOpenPSID_driver", 0xc69bebce, NULL},
};

char psid[PSID_SIZE];

int sceOpenPSIDGetOpenPSID(char *openpsid) {
    memcpy(openpsid, psid, PSID_SIZE);
    return 0;
}

// Jumps to our sceOpenPSIDGetOpenPSID. The address halves of the first two instructions are filled in at run time.
static unsigned char psid_jump_patch[JUMP_PATCH_SIZE] = {0x21, 0x88, 0x02, 0x3c,//lui v0, $8822
                                                         0x21, 0x10, 0x42, 0x34,//ori v0, v0, $0008
                                                         0x08, 0x00, 0x40, 0x00,//jr v0
                                                         0x00, 0x00, 0x00, 0x00};//nop (jr delay slot)

static void psid_jump_patch_set_target(void) {
    *((unsigned short *) (&psid_jump_patch[0])) = (unsigned short) (((unsigned int) sceOpenPSIDGetOpenPSID) >> 16);
    *((unsigned short *) (&psid_jump_patch[4])) = (unsigned short) ((unsigned int) &sceOpenPSIDGetOpenPSID);
}

static void flush_caches_after_patch(void) {
    sceKernelDcacheWritebackAll();
    sceKernelIcacheInvalidateAll();
}

// Fills psid from the saved file, or saves the console's real PSID the first time. Returns 0 if neither is possible.
static int psid_load_or_save(unsigned int original_function) {
    signed int fd = sceIoOpen(PSID_FILE, PSP_O_RDONLY, 0777);

    if (fd > 0) {
        sceIoRead(fd, psid, PSID_SIZE);
        sceIoClose(fd);
        return 1;
    }

    fd = sceIoOpen(PSID_FILE, PSP_O_WRONLY | PSP_O_CREAT, 0777);
    if (fd > 0) {
        ((int (*)(char *)) original_function)(psid);
        sceIoWrite(fd, psid, PSID_SIZE);
        sceIoClose(fd);
        return 1;
    }
    return 0;
}

void psid_patch_apply(void) {
    psid_jump_patch_set_target();

    wait_for_module(hook_b[0].modname);
    u32 *original_function_slot = module_find_func(
            module_find_library(sceKernelSearchModuleByName(hook_b[0].modname), hook_b[0].libname), hook_b[0].nid);
    unsigned int original_function = *original_function_slot;

    if (!psid_load_or_save(original_function)) {
        return;
    }

    flush_caches_after_patch();

    memcpy((void *) original_function, psid_jump_patch, JUMP_PATCH_SIZE);

    flush_caches_after_patch();
}
