/*
 * Pointer Finder (Tools tab). See include/pointer.h for how it works.
 */

#include <pspctrl.h>
#include <pspdebug.h>
#include <pspkernel.h>
#include <pspmodulemgr.h>
#include <psppower.h>
#include <stdio.h>
#include <string.h>

#include "cheat.h"
#include "common.h"
#include "menu.h"
#include "menu_style.h"
#include "pointer.h"

#define PTR_REGIONS 32
#define PTR_CHECK_BYTES 0x100000 // RAM scanned between progress/abort checks
#define MODULE_ID_MAX 64
#define MODULE_SEGMENTS_MAX 4
#define MAX_CPU_MHZ 333
#define MAX_BUS_MHZ 166

PtrCandidate ptr_list[PTR_MAX];
unsigned int ptr_count = 0;
unsigned int ptr_found = 0;
unsigned int ptr_origin = USER_MEM_START;
unsigned int ptr_target = USER_MEM_START;
unsigned int ptr_range = 0x1000;
unsigned int ptr_depth = 0;
unsigned int ptr_chain[PTR_DEPTH];
unsigned char ptr_scanned = 0;
char ptr_status[64] = "";
unsigned char tools_list = TOOLS_LIST_POINTERS;

static unsigned int region_lo[PTR_REGIONS];
static unsigned int region_hi[PTR_REGIONS];
static unsigned int region_count = 0;

static unsigned int module_code_start[PTR_REGIONS];
static unsigned int module_code_end[PTR_REGIONS];
static unsigned int module_gp[PTR_REGIONS];
static unsigned int module_code_count = 0;

static int is_user_ram_address(unsigned int address) {
    return (address >= USER_MEM_START) && (address < USER_MEM_END);
}

static void region_add(unsigned int lo, unsigned int size) {
    lo &= ~UNCACHED;
    if ((size == 0) || (region_count >= PTR_REGIONS)) return;
    if (!is_user_ram_address(lo)) return;
    region_lo[region_count] = lo;
    region_hi[region_count] = lo + size;
    region_count++;
}

void pointer_regions_refresh(void) {
    SceUID module_ids[MODULE_ID_MAX];
    int module_total = 0;
    int module_index;
    int segment;

    region_count = 0;
    module_code_count = 0;
    if (sceKernelGetModuleIdList(module_ids, sizeof(module_ids), &module_total) < 0) return;
    if (module_total > MODULE_ID_MAX) module_total = MODULE_ID_MAX;

    for (module_index = 0; module_index < module_total; module_index++) {
        SceKernelModuleInfo info;
        memset(&info, 0, sizeof(info));
        info.size = sizeof(info);
        if (sceKernelQueryModuleInfo(module_ids[module_index], &info) < 0) continue;

        //Code + data + bss sit together after text_addr; the segments cover any odd layout
        region_add(info.text_addr, info.text_size + info.data_size + info.bss_size);
        if ((module_code_count < PTR_REGIONS) && info.text_size && is_user_ram_address(info.text_addr & ~UNCACHED)) {
            module_code_start[module_code_count] = info.text_addr & ~UNCACHED;
            module_code_end[module_code_count] = module_code_start[module_code_count] + info.text_size;
            module_gp[module_code_count] = info.gp_value;
            module_code_count++;
        }
        for (segment = 0; (segment < info.nsegment) && (segment < MODULE_SEGMENTS_MAX); segment++) {
            region_add((unsigned int) info.segmentaddr[segment], (unsigned int) info.segmentsize[segment]);
        }
    }
}

int pointer_module_code(unsigned int index, unsigned int *lo, unsigned int *hi, unsigned int *gp) {
    if (index >= module_code_count) return 0;
    *lo = module_code_start[index];
    *hi = module_code_end[index];
    *gp = module_gp[index];
    return 1;
}

int pointer_is_static(unsigned int real) {
    unsigned int i;
    real &= ~UNCACHED;
    for (i = 0; i < region_count; i++) {
        if ((real >= region_lo[i]) && (real < region_hi[i])) return 1;
    }
    return 0;
}

static unsigned int ptr_read(unsigned int real) {
    return *((volatile unsigned int *) (real & ~UNCACHED));
}

static unsigned int worst_kept_index = 0;

static void find_worst_kept(void) {
    unsigned int i;
    worst_kept_index = 0;
    for (i = 1; i < ptr_count; i++) {
        if (ptr_list[i].score > ptr_list[worst_kept_index].score) worst_kept_index = i;
    }
}

static void ptr_keep(unsigned int at, unsigned int offset) {
    unsigned int score = (pointer_is_static(at) ? 0 : PTR_SCORE_HEAP) | offset;

    if (ptr_count < PTR_MAX) {
        ptr_list[ptr_count].at = at;
        ptr_list[ptr_count].offset = offset;
        ptr_list[ptr_count].score = score;
        ptr_count++;
        if (ptr_count == PTR_MAX) find_worst_kept();
        return;
    }
    if (score >= ptr_list[worst_kept_index].score) return;
    ptr_list[worst_kept_index].at = at;
    ptr_list[worst_kept_index].offset = offset;
    ptr_list[worst_kept_index].score = score;
    find_worst_kept();
}

static void ptr_sort(void) {
    unsigned int i;
    for (i = 1; i < ptr_count; i++) {
        PtrCandidate c = ptr_list[i];
        unsigned int j = i;
        while ((j > 0) && (ptr_list[j - 1].score > c.score)) {
            ptr_list[j] = ptr_list[j - 1];
            j--;
        }
        ptr_list[j] = c;
    }
}

static int ptr_show_progress_and_check_abort(unsigned int percent) {
    if (!cheat_pause) sceKernelDelayThread(1500);

    LINE_CLEAR(HELP_LINE);
    pspDebugScreenSetTextColor(COLOR_HELP);
    snprintf((char *) buffer, sizeof(buffer), "Scanning for pointers = %02u%%; Hold () to Abort", percent);
    pspDebugScreenPuts((char *) buffer);

    sceCtrlPeekBufferPositive(&pad, 1);
    if (pad.Buttons & PSP_CTRL_CIRCLE) {
        do {
            sceKernelDelayThread(50000);
            sceCtrlPeekBufferPositive(&pad, 1);
        } while (pad.Buttons & PSP_CTRL_CIRCLE);
        return 1;
    }
    return 0;
}

int pointer_scan(void) {
    unsigned int target = ptr_target & ~UNCACHED;
    unsigned int lo = target - ptr_range;
    unsigned int range = ptr_range;
    unsigned int chunk;
    int aborted = 0;
    int cpu_freq;
    int bus_freq;
    int clock_was_raised;

    if (lo < USER_MEM_START) {
        lo = USER_MEM_START;
        range = target - lo;
    }

    ptr_count = 0;
    ptr_found = 0;
    ptr_scanned = 1;

    //See what the game just wrote
    sceKernelDcacheWritebackInvalidateAll();
    cpu_freq = scePowerGetCpuClockFrequencyInt();
    bus_freq = scePowerGetBusClockFrequencyInt();
    clock_was_raised = (cpu_freq < MAX_CPU_MHZ);
    if (clock_was_raised) scePowerSetClockFrequency(MAX_CPU_MHZ, MAX_CPU_MHZ, MAX_BUS_MHZ);

    for (chunk = USER_MEM_START; chunk < USER_MEM_END; chunk += PTR_CHECK_BYTES) {
        const unsigned int *w = (const unsigned int *) chunk;
        const unsigned int *end = (const unsigned int *) (chunk + PTR_CHECK_BYTES);
        if (end > (const unsigned int *) USER_MEM_END) end = (const unsigned int *) USER_MEM_END;

        if (ptr_show_progress_and_check_abort(((chunk - USER_MEM_START) * 100) / (USER_MEM_END - USER_MEM_START))) {
            aborted = 1;
            break;
        }

        for (; w < end; w++) {
            //One subtract and compare per word: is the value in [lo, target]?
            unsigned int v = (*w & ~UNCACHED) - lo;
            if (v > range) continue;
            ptr_found++;
            ptr_keep((unsigned int) w, target - (v + lo));
        }
    }

    if (clock_was_raised) scePowerSetClockFrequency(cpu_freq, cpu_freq, bus_freq);
    ptr_sort();
    return !aborted;
}

unsigned int pointer_resolve(unsigned int index) {
    unsigned int address;
    unsigned int pointer_value;
    unsigned int level;

    if (index >= ptr_count) return 0;
    pointer_value = ptr_read(ptr_list[index].at) & ~UNCACHED;
    if (!cheat_ram_valid(pointer_value)) return 0;
    address = pointer_value + ptr_list[index].offset;

    for (level = ptr_depth; level > 0; level--) {
        if (!cheat_ram_valid(address) || (address & 3)) return 0;
        pointer_value = ptr_read(address) & ~UNCACHED;
        if (!cheat_ram_valid(pointer_value)) return 0;
        address = pointer_value + ptr_chain[level - 1];
    }
    return address;
}

void pointer_recheck(void) {
    unsigned int i;
    unsigned int kept = 0;

    sceKernelDcacheWritebackInvalidateAll();
    for (i = 0; i < ptr_count; i++) {
        if (pointer_resolve(i) == (ptr_origin & ~UNCACHED)) ptr_list[kept++] = ptr_list[i];
    }
    ptr_count = kept;
}

int pointer_deeper(unsigned int index) {
    if ((index >= ptr_count) || (ptr_depth >= PTR_DEPTH)) return 0;
    ptr_chain[ptr_depth] = ptr_list[index].offset;
    ptr_target = ptr_list[index].at;
    ptr_depth++;
    return pointer_scan();
}

int pointer_add_cheat(unsigned int index) {
    unsigned int offsets_from_base[PTR_DEPTH + 1];
    unsigned int len = 0;
    unsigned int level;
    char name[32];

    if (index >= ptr_count) return 0;

    offsets_from_base[len++] = ptr_list[index].offset;
    for (level = ptr_depth; level > 0; level--) offsets_from_base[len++] = ptr_chain[level - 1];

    snprintf(name, sizeof(name), "PTR %08X L%u", ptr_origin & ~UNCACHED, ptr_depth + 1);
    return cheat_new_pointer(name, ptr_list[index].at, offsets_from_base, len - 1, offsets_from_base[len - 1], ptr_read(ptr_origin));
}

void pointer_reset(void) {
    ptr_count = 0;
    ptr_found = 0;
    ptr_depth = 0;
    ptr_scanned = 0;
    ptr_target = ptr_origin;
}
