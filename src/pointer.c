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
#include "pointer.h"

#define PTR_REGIONS 32
#define PTR_CHECK_BYTES 0x100000 // RAM scanned between progress/abort checks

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

static unsigned int region_lo[PTR_REGIONS];
static unsigned int region_hi[PTR_REGIONS];
static unsigned int region_count = 0;

static void region_add(unsigned int lo, unsigned int size) {
    lo &= ~UNCACHED;
    if ((size == 0) || (region_count >= PTR_REGIONS)) return;
    if ((lo < USER_MEM_START) || (lo >= USER_MEM_END)) return;//Kernel modules don't count
    region_lo[region_count] = lo;
    region_hi[region_count] = lo + size;
    region_count++;
}

void pointer_regions_refresh(void) {
    SceUID ids[64];
    int n = 0;
    int i;
    int s;

    region_count = 0;
    if (sceKernelGetModuleIdList(ids, sizeof(ids), &n) < 0) return;
    if (n > 64) n = 64;

    for (i = 0; i < n; i++) {
        SceKernelModuleInfo info;
        memset(&info, 0, sizeof(info));
        info.size = sizeof(info);
        if (sceKernelQueryModuleInfo(ids[i], &info) < 0) continue;

        //Code + data + bss sit together after text_addr; the segments cover any odd layout
        region_add(info.text_addr, info.text_size + info.data_size + info.bss_size);
        for (s = 0; (s < info.nsegment) && (s < 4); s++) {
            region_add((unsigned int) info.segmentaddr[s], (unsigned int) info.segmentsize[s]);
        }
    }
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

// Keep the best PTR_MAX candidates. ptr_worst is the index of the worst kept one once the list is full.
static unsigned int ptr_worst = 0;

static void ptr_find_worst(void) {
    unsigned int i;
    ptr_worst = 0;
    for (i = 1; i < ptr_count; i++) {
        if (ptr_list[i].score > ptr_list[ptr_worst].score) ptr_worst = i;
    }
}

static void ptr_keep(unsigned int at, unsigned int offset) {
    unsigned int score = (pointer_is_static(at) ? 0 : 0x80000000) | offset;

    if (ptr_count < PTR_MAX) {
        ptr_list[ptr_count].at = at;
        ptr_list[ptr_count].offset = offset;
        ptr_list[ptr_count].score = score;
        ptr_count++;
        if (ptr_count == PTR_MAX) ptr_find_worst();
        return;
    }
    if (score >= ptr_list[ptr_worst].score) return;
    ptr_list[ptr_worst].at = at;
    ptr_list[ptr_worst].offset = offset;
    ptr_list[ptr_worst].score = score;
    ptr_find_worst();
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

// Progress line and abort check. Returns 1 if the player held () to abort.
static int ptr_check(unsigned int percent) {
    if (!cheat_pause) sceKernelDelayThread(1500);

    LINE_CLEAR(33);
    pspDebugScreenSetTextColor(0xFFFF8000);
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

    if (lo < USER_MEM_START) {
        lo = USER_MEM_START;
        range = target - lo;
    }

    ptr_count = 0;
    ptr_found = 0;
    ptr_scanned = 1;

    //See what the game just wrote, and run at full speed for the scan
    sceKernelDcacheWritebackInvalidateAll();
    cpu_freq = scePowerGetCpuClockFrequencyInt();
    bus_freq = scePowerGetBusClockFrequencyInt();
    if (cpu_freq < 333) scePowerSetClockFrequency(333, 333, 166);

    for (chunk = USER_MEM_START; chunk < USER_MEM_END; chunk += PTR_CHECK_BYTES) {
        const unsigned int *w = (const unsigned int *) chunk;
        const unsigned int *end = (const unsigned int *) (chunk + PTR_CHECK_BYTES);
        if (end > (const unsigned int *) USER_MEM_END) end = (const unsigned int *) USER_MEM_END;

        if (ptr_check(((chunk - USER_MEM_START) * 100) / (USER_MEM_END - USER_MEM_START))) {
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

    if (cpu_freq < 333) scePowerSetClockFrequency(cpu_freq, cpu_freq, bus_freq);
    ptr_sort();
    return !aborted;
}

unsigned int pointer_resolve(unsigned int index) {
    unsigned int x;
    unsigned int v;
    unsigned int i;

    if (index >= ptr_count) return 0;
    v = ptr_read(ptr_list[index].at) & ~UNCACHED;
    if (!cheat_ram_valid(v)) return 0;
    x = v + ptr_list[index].offset;

    //Walk back down the levels above this one
    for (i = ptr_depth; i > 0; i--) {
        if (!cheat_ram_valid(x) || (x & 3)) return 0;
        v = ptr_read(x) & ~UNCACHED;
        if (!cheat_ram_valid(v)) return 0;
        x = v + ptr_chain[i - 1];
    }
    return x;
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
    unsigned int seq[PTR_DEPTH + 1];
    unsigned int len = 0;
    unsigned int i;
    char name[32];

    if (index >= ptr_count) return 0;

    //Offsets from the base pointer down to the value: this candidate's, then each level above
    seq[len++] = ptr_list[index].offset;
    for (i = ptr_depth; i > 0; i--) seq[len++] = ptr_chain[i - 1];

    snprintf(name, sizeof(name), "PTR %08X L%u", ptr_origin & ~UNCACHED, ptr_depth + 1);
    return cheat_new_pointer(name, ptr_list[index].at, seq, len - 1, seq[len - 1], ptr_read(ptr_origin));
}

void pointer_reset(void) {
    ptr_count = 0;
    ptr_found = 0;
    ptr_depth = 0;
    ptr_scanned = 0;
    ptr_target = ptr_origin;
}
