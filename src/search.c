#include <pspctrl.h>
#include <pspdebug.h>
#include <pspiofilemgr.h>
#include <pspiofilemgr_fcntl.h>
#include <pspkernel.h>
#include <psppower.h>
#include <pspsysmem.h>
#include <psputils.h>
#include <stdio.h>
#include <string.h>

#include "cheat.h"
#include "common.h"
#include "menu.h"
#include "search.h"


/*
 * Search engine.
 *
 * Every step writes a file ms0:/search<N>.dat. It starts with an 8-byte header:
 *   byte 0      format: 'B' (bitmap) or 'L' (list)
 *   byte 1      value width as ASCII: '1' (byte), '2' (word), '4' (dword)
 *   bytes 2-3   zero
 *   bytes 4-7   number of hits (little-endian)
 *
 * Bitmap format, used while there are many hits. RAM from START_ADDRESS is cut into groups of
 * 32 slots, and a slot is `width` bytes. Each group is stored in address order as:
 *   4 bytes mask (bit j set = slot j is a hit), then the value of each hit slot, in slot order.
 * A group with no hits costs 4 bytes, so a file never grows past the size of RAM plus the masks.
 *
 * List format, used once the hits are few. Per hit: 4 bytes address + `width` bytes value.
 * Addresses are uncached RAM addresses (0x48......), the same as search_address[].
 *
 * Step 1 always writes the bitmap format. A later step writes the list format when the list is
 * smaller than the masks alone, otherwise the bitmap format again. A list never turns back.
 *
 * Before a step, the D-cache is written back and invalidated, then RAM is read through the cached
 * address. Uncached reads would miss values the game wrote that are still in the cache.
 */

#define SEARCH_HEADER 8
#define SEARCH_GROUP 32                    // Slots per bitmap group (one mask word)
#define SEARCH_SLACK 128                   // Room before the read buffer for a carried-over tail (max group bytes)
#define SEARCH_CHECK_BYTES 0x100000        // RAM bytes between progress/abort checks
#define SEARCH_CHECK_RECORDS 0x4000        // List records between progress/abort checks
#define SEARCH_CHECKPOINTS 32              // Saved places in a bitmap file, for fast paging
#define SEARCH_RAM_SPAN (END_ADDRESS - START_ADDRESS)

static const unsigned int search_buf_sizes[] = {0x10000, 0x4000, 0x1000};

typedef struct SearchIn {
    int fd;
    unsigned char *data;                   // Aligned start of the read area (SEARCH_SLACK bytes of room before it)
    unsigned int cap;
    unsigned char *pos;
    unsigned char *end;
} SearchIn;

typedef struct SearchOut {
    int fd;
    unsigned char *data;
    unsigned int cap;
    unsigned int used;
    unsigned int count;
} SearchOut;

typedef struct SearchCheckpoint {
    unsigned int hits;                     // Hits before this group
    unsigned int group;
    unsigned int offset;                   // File offset of the group's mask
} SearchCheckpoint;

static SearchIn rd;
static SearchOut wr;
static SceUID search_mem_block = -1;
static unsigned char search_win_buf[SEARCH_WINDOW * 8];
static unsigned int search_last_percent;

static SearchCheckpoint search_cp[SEARCH_CHECKPOINTS];
static unsigned int search_cp_count;
static unsigned int search_cp_step;
static unsigned int search_cp_no;

unsigned char cheat_search = 0;
unsigned char search_mode = 0;
unsigned int search_no = 0;
unsigned int search_max = 0;
unsigned int search_history_counter = 0;
Block search_history[16];
unsigned int search_result_counter = 0;
unsigned int search_window_start = 0;
unsigned int search_window_count = 0;
unsigned int search_address[SEARCH_WINDOW];
unsigned char *search_mode_name[] = {
        "  0=Same                                                        ",
        "  1=Different                                                   ",
        "  2=Greater                                                     ",
        "  3=Less                                                        ",
        "  4=Inc by    ",
        "  5=Dec by    ",
        "  6=Equal to  "};

void search_history_reset(void) {
    //Clear the search history to 0
    memset(&search_history, 0, sizeof(search_history));
    search_history[0].flags |= FLAG_DWORD;
    search_history[1].flags |= FLAG_DWORD;
    search_history[2].flags |= FLAG_DWORD;
    search_history[3].flags |= FLAG_DWORD;
    search_history[4].flags |= FLAG_DWORD;
    search_history[5].flags |= FLAG_DWORD;
    search_history[6].flags |= FLAG_DWORD;
    search_history[7].flags |= FLAG_DWORD;
    search_history[8].flags |= FLAG_DWORD;
    search_history[9].flags |= FLAG_DWORD;
    search_history[10].flags |= FLAG_DWORD;
    search_history[11].flags |= FLAG_DWORD;
    search_history[12].flags |= FLAG_DWORD;
    search_history[13].flags |= FLAG_DWORD;
    search_history[14].flags |= FLAG_DWORD;
    search_history[15].flags |= FLAG_DWORD;
}

void search_history_push(unsigned char std_val) {
    //Shift the history down one row and record the new step's mode
    if (search_history_counter < 15) {
        search_history_counter++;
    }
    memmove(&search_history[1], &search_history[0], sizeof(Block) * 15);
    search_history[1].std_val = std_val;
}

// Width in bytes of a Block's value (1, 2 or 4)
static unsigned int search_width(unsigned char flags) {
    switch (flags & FLAG_DWORD) {
        case FLAG_BYTE:
            return 1;
        case FLAG_WORD:
            return 2;
        default:
            return 4;
    }
}

static unsigned int search_mask(unsigned int width) {
    return (width == 4) ? 0xFFFFFFFF : ((1u << (8 * width)) - 1);
}

static unsigned int search_groups(unsigned int width) {
    return SEARCH_RAM_SPAN / (SEARCH_GROUP * width);
}

static unsigned int search_popcount(unsigned int m) {
    m = m - ((m >> 1) & 0x55555555);
    m = (m & 0x33333333) + ((m >> 2) & 0x33333333);
    m = (m + (m >> 4)) & 0x0F0F0F0F;
    return (m * 0x01010101) >> 24;
}

// Index of the lowest set bit. Allegrex has clz, so this stays inline.
static inline unsigned int search_low_bit(unsigned int m) {
    return 31 - __builtin_clz(m & -m);
}

static void search_file_name(char *out, unsigned int no) {
    snprintf(out, 32, "ms0:/search%d.dat", no);
}

/*
 * I/O buffers. They come from kernel memory only while a step runs, so they cost nothing the rest
 * of the time. The biggest size that fits is used; the Memory Stick is much faster with big chunks.
 */
static int search_mem_open(void) {
    unsigned int i;
    for (i = 0; i < sizeof(search_buf_sizes) / sizeof(search_buf_sizes[0]); i++) {
        unsigned int cap = search_buf_sizes[i];
        search_mem_block = sceKernelAllocPartitionMemory(1, "cheatERsearch", PSP_SMEM_Low,
                                                         SEARCH_SLACK + (2 * cap) + 64, NULL);
        if (search_mem_block >= 0) {
            unsigned int base = (unsigned int) sceKernelGetBlockHeadAddr(search_mem_block);
            base = (base + SEARCH_SLACK + 63) & ~63u;
            rd.data = (unsigned char *) base;
            rd.cap = cap;
            wr.data = (unsigned char *) (base + cap);
            wr.cap = cap;
            return 1;
        }
    }
    return 0;
}

static void search_mem_close(void) {
    if (search_mem_block >= 0) sceKernelFreePartitionMemory(search_mem_block);
    search_mem_block = -1;
}

static void in_start(int fd) {
    rd.fd = fd;
    rd.pos = rd.end = rd.data;
}

/*
 * Return a pointer to the next n bytes (n <= SEARCH_SLACK) and move past them, or NULL at the end
 * of the file. A tail left in the buffer is copied in front of the data area, so every read
 * still lands on the aligned buffer.
 */
static unsigned char *in_take(unsigned int n) {
    unsigned char *p;
    if ((unsigned int) (rd.end - rd.pos) < n) {
        unsigned int left = (unsigned int) (rd.end - rd.pos);
        memmove(rd.data - left, rd.pos, left);
        rd.pos = rd.data - left;
        rd.end = rd.data;
        //A read can return less than asked, so keep reading until n bytes are there or the file ends
        while ((unsigned int) (rd.end - rd.pos) < n) {
            int r = sceIoRead(rd.fd, rd.end, rd.cap - (unsigned int) (rd.end - rd.data));
            if (r <= 0) return NULL;
            rd.end += r;
        }
    }
    p = rd.pos;
    rd.pos += n;
    return p;
}

static int out_flush(void) {
    if (wr.used == 0) return 1;
    int ok = (sceIoWrite(wr.fd, wr.data, wr.used) == (int) wr.used);
    wr.used = 0;
    return ok;
}

// Queue n bytes. Returns 0 if the file could not be written.
static int out_write(const void *src, unsigned int n) {
    if (wr.used + n > wr.cap) {
        if (!out_flush()) return 0;
    }
    memcpy(wr.data + wr.used, src, n);
    wr.used += n;
    return 1;
}

// Queue one list record.
static int out_record(unsigned int addr, const unsigned char *value, unsigned int width) {
    if (wr.used + 4 + width > wr.cap) {
        if (!out_flush()) return 0;
    }
    memcpy(wr.data + wr.used, &addr, 4);
    memcpy(wr.data + wr.used + 4, value, width);
    wr.used += 4 + width;
    wr.count++;
    return 1;
}

// Live read of game RAM. Takes an uncached address and reads it through the cache.
static unsigned int ram_read(unsigned int addr, unsigned int width) {
    addr &= ~UNCACHED;
    switch (width) {
        case 1:
            return *((volatile unsigned char *) addr);
        case 2:
            return *((volatile unsigned short *) addr);
        default:
            return *((volatile unsigned int *) addr);
    }
}

/*
 * The one comparison used by every kind of search.
 *   mode 0 Same, 1 Different, 2 Greater, 3 Less, 4 Inc by target, 5 Dec by target, 6 Equal to target
 * `old` is the value stored at the last step (ignored for exact searches), `now` is the live value.
 * Always inlined, so a constant `mode` turns into one compare with no switch.
 */
static inline __attribute__((always_inline)) int search_match(unsigned int mode, unsigned int mask,
                                                              unsigned int old, unsigned int now,
                                                              unsigned int target) {
    switch (mode) {
        case 0:
            return now == old;
        case 1:
            return now != old;
        case 2:
            return now > old;
        case 3:
            return now < old;
        case 4:
            return now == ((old + target) & mask);
        case 5:
            return now == ((old - target) & mask);
        default:
            return now == (target & mask);
    }
}

static inline __attribute__((always_inline)) unsigned int load_slot(const unsigned char *p, unsigned int j,
                                                                    unsigned int width) {
    switch (width) {
        case 1:
            return p[j];
        case 2:
            return ((const unsigned short *) p)[j];
        default:
            return ((const unsigned int *) p)[j];
    }
}

static inline __attribute__((always_inline)) void store_slot(unsigned char *p, unsigned int j, unsigned int width,
                                                             unsigned int v) {
    switch (width) {
        case 1:
            p[j] = (unsigned char) v;
            break;
        case 2:
            ((unsigned short *) p)[j] = (unsigned short) v;
            break;
        default:
            ((unsigned int *) p)[j] = v;
            break;
    }
}

/*
 * Compare the slots of one group whose bits are set in `in_mask`.
 *   now   live RAM for the whole group (cached address)
 *   old   the old values: packed (one per set bit) when `packed`, else one per slot (the RAM dump)
 *   vals  receives the live value of each hit, packed
 * Returns the mask of hits. `n_out` gets how many.
 */
static inline __attribute__((always_inline)) unsigned int group_match(
        unsigned int mode, unsigned int width, unsigned int in_mask, const unsigned char *now,
        const unsigned char *old, int packed, unsigned int target, unsigned char *vals, unsigned int *n_out) {
    unsigned int mask = search_mask(width);
    unsigned int out = 0;
    unsigned int n = 0;
    unsigned int k = 0;
    unsigned int m = in_mask;

    while (m) {
        unsigned int j = search_low_bit(m);
        unsigned int v = load_slot(now, j, width);
        unsigned int o = (mode == 6) ? 0 : load_slot(old, packed ? k : j, width);
        m &= m - 1;
        k++;
        if (search_match(mode, mask, o, v, target)) {
            out |= 1u << j;
            store_slot(vals, n, width, v);
            n++;
        }
    }
    *n_out = n;
    return out;
}

// Compare every slot of a group (step 1). No bit walking, the whole group is checked in order.
static inline __attribute__((always_inline)) unsigned int group_scan(
        unsigned int mode, unsigned int width, const unsigned char *now, const unsigned char *old,
        unsigned int target, unsigned char *vals, unsigned int *n_out) {
    unsigned int mask = search_mask(width);
    unsigned int out = 0;
    unsigned int n = 0;
    unsigned int j;

    for (j = 0; j < SEARCH_GROUP; j++) {
        unsigned int v = load_slot(now, j, width);
        unsigned int o = (mode == 6) ? 0 : load_slot(old, j, width);
        if (search_match(mode, mask, o, v, target)) {
            out |= 1u << j;
            store_slot(vals, n, width, v);
            n++;
        }
    }
    *n_out = n;
    return out;
}

// Pick a copy of the group loops made for this mode and width, so the inner loop has no switches.
#define SEARCH_KEY(width, mode) (((width) << 3) | (mode))
#define SEARCH_CASES(CALL)                                                                          \
    CALL(1, 0) CALL(1, 1) CALL(1, 2) CALL(1, 3) CALL(1, 4) CALL(1, 5) CALL(1, 6)                     \
    CALL(2, 0) CALL(2, 1) CALL(2, 2) CALL(2, 3) CALL(2, 4) CALL(2, 5) CALL(2, 6)                     \
    CALL(4, 0) CALL(4, 1) CALL(4, 2) CALL(4, 3) CALL(4, 4) CALL(4, 5) CALL(4, 6)

static unsigned int group_scan_any(unsigned int mode, unsigned int width, const unsigned char *now,
                                   const unsigned char *old, unsigned int target, unsigned char *vals,
                                   unsigned int *n_out) {
    switch (SEARCH_KEY(width, mode)) {
#define SCAN_CASE(w, md) \
        case SEARCH_KEY(w, md): return group_scan(md, w, now, old, target, vals, n_out);
        SEARCH_CASES(SCAN_CASE)
#undef SCAN_CASE
        default:
            *n_out = 0;
            return 0;
    }
}

static unsigned int group_match_any(unsigned int mode, unsigned int width, unsigned int in_mask,
                                    const unsigned char *now, const unsigned char *old, unsigned int target,
                                    unsigned char *vals, unsigned int *n_out) {
    switch (SEARCH_KEY(width, mode)) {
#define MATCH_CASE(w, md) \
        case SEARCH_KEY(w, md): return group_match(md, w, in_mask, now, old, 1, target, vals, n_out);
        SEARCH_CASES(MATCH_CASE)
#undef MATCH_CASE
        default:
            *n_out = 0;
            return 0;
    }
}

// Progress line plus abort check. Redraws only when the % changes. Returns 1 if the player held () to abort.
static int search_check(unsigned int percent) {
    if (!cheat_pause) sceKernelDelayThread(1500);

    if (percent != search_last_percent) {
        search_last_percent = percent;
        LINE_CLEAR(33);
        pspDebugScreenSetTextColor(0xFFFF8000);
        snprintf((char *) buffer, sizeof(buffer), "Searching = %02u%%; Hold () to Abort", percent);
        pspDebugScreenPuts((char *) buffer);
    }

    sceCtrlPeekBufferPositive(&pad, 1);

    if (pad.Buttons & PSP_CTRL_CIRCLE) {
        LINE_CLEAR(33);
        pspDebugScreenSetTextColor(0xFFFF8000);
        pspDebugScreenPuts("Search Aborted");

        do {
            sceKernelDelayThread(150000);
            sceCtrlPeekBufferPositive(&pad, 1);
        } while (pad.Buttons & PSP_CTRL_CIRCLE);
        return 1;
    }
    return 0;
}

// Write one bitmap group: its mask, then its packed values.
static int out_group(unsigned int mask, const unsigned char *vals, unsigned int n, unsigned int width) {
    if (!out_write(&mask, 4)) return 0;
    if (n && !out_write(vals, n * width)) return 0;
    wr.count += n;
    return 1;
}

// Write the hits of one group as list records.
static int out_group_list(unsigned int base, unsigned int mask, const unsigned char *vals, unsigned int width) {
    unsigned int k = 0;
    while (mask) {
        unsigned int j = search_low_bit(mask);
        mask &= mask - 1;
        if (!out_record(base + (j * width), vals + (k * width), width)) return 0;
        k++;
    }
    return 1;
}

/*
 * Step 1: check every slot of game RAM, one group at a time, and write a bitmap file.
 * For unknown-value searches `use_dump` is set and the "before" values come from the dump file,
 * which is already positioned at START_ADDRESS.
 */
static int search_scan(unsigned int width, unsigned int mode, unsigned int target, int use_dump) {
    unsigned int groups = search_groups(width);
    unsigned int group_bytes = SEARCH_GROUP * width;
    unsigned int check_every = SEARCH_CHECK_BYTES / group_bytes;
    unsigned int vals[SEARCH_GROUP];
    unsigned int oldv[SEARCH_GROUP];
    unsigned int g;

    for (g = 0; g < groups; g++) {
        const unsigned char *now = (const unsigned char *) ((START_ADDRESS & ~UNCACHED) + (g * group_bytes));
        const unsigned char *old = now;
        unsigned int n;
        unsigned int hits;

        if (!(g % check_every)) {
            if (search_check((g * 100) / groups)) return SEARCH_ABORTED;
        }

        if (use_dump) {
            old = in_take(group_bytes);
            if (old == NULL) return SEARCH_ERR_OPEN;
            //Reads normally keep the dump aligned. If a short read ever shifts it, copy so loads stay aligned.
            if ((unsigned int) old & 3) {
                memcpy(oldv, old, group_bytes);
                old = (const unsigned char *) oldv;
            }
        }

        hits = group_scan_any(mode, width, now, old, target, (unsigned char *) vals, &n);
        if (!out_group(hits, (unsigned char *) vals, n, width)) return SEARCH_ERR_SPACE;
    }
    return SEARCH_OK;
}

// Re-check a bitmap file against live RAM. Writes a bitmap file, or a list file when `to_list` is set.
static int search_refine_bitmap(unsigned int width, unsigned int mode, unsigned int target, int to_list) {
    unsigned int groups = search_groups(width);
    unsigned int group_bytes = SEARCH_GROUP * width;
    unsigned int check_every = SEARCH_CHECK_BYTES / group_bytes;
    unsigned int vals[SEARCH_GROUP];
    unsigned int oldv[SEARCH_GROUP];
    unsigned int g;

    for (g = 0; g < groups; g++) {
        unsigned int base = START_ADDRESS + (g * group_bytes);
        unsigned char *p;
        unsigned int in_mask;
        unsigned int n_in;
        unsigned int n;
        unsigned int hits;

        if (!(g % check_every)) {
            if (search_check((g * 100) / groups)) return SEARCH_ABORTED;
        }

        //The end of the file before the last group means the previous step was aborted there
        p = in_take(4);
        if (p == NULL) break;
        memcpy(&in_mask, p, 4);

        n_in = search_popcount(in_mask);
        hits = 0;
        n = 0;
        if (n_in) {
            p = in_take(n_in * width);
            if (p == NULL) return SEARCH_ERR_OPEN;
            //Packed values can sit at any byte, and a misaligned 2/4-byte load crashes, so copy them out
            memcpy(oldv, p, n_in * width);
            hits = group_match_any(mode, width, in_mask, (const unsigned char *) (base & ~UNCACHED),
                                   (unsigned char *) oldv, target, (unsigned char *) vals, &n);
        }

        if (to_list) {
            if (!out_group_list(base, hits, (unsigned char *) vals, width)) return SEARCH_ERR_SPACE;
        } else {
            if (!out_group(hits, (unsigned char *) vals, n, width)) return SEARCH_ERR_SPACE;
        }
    }
    return SEARCH_OK;
}

// Re-check every record of a list file against live RAM. Writes a list file.
static int search_refine_list(unsigned int width, unsigned int mode, unsigned int target, unsigned int count) {
    unsigned int mask = search_mask(width);
    unsigned int i;
    unsigned int addr;
    unsigned int old;
    unsigned int now;
    unsigned char *rec;

    for (i = 0; i < count; i++) {
        if (!(i % SEARCH_CHECK_RECORDS)) {
            if (search_check((i * 100) / count)) return SEARCH_ABORTED;
        }

        rec = in_take(4 + width);
        if (rec == NULL) return SEARCH_ERR_OPEN;
        memcpy(&addr, rec, 4);
        old = 0;
        memcpy(&old, rec + 4, width);

        now = ram_read(addr, width);
        if (search_match(mode, mask, old, now, target)) {
            if (!out_record(addr, (unsigned char *) &now, width)) return SEARCH_ERR_SPACE;
        }
    }
    return SEARCH_OK;
}

// Read a file's header. Returns 1 if it is valid.
static int search_read_header(int fd, unsigned char *format, unsigned int *width, unsigned int *count) {
    unsigned char h[SEARCH_HEADER];
    if (sceIoRead(fd, h, SEARCH_HEADER) != SEARCH_HEADER) return 0;
    if ((h[0] != 'B') && (h[0] != 'L')) return 0;
    if ((h[1] != '1') && (h[1] != '2') && (h[1] != '4')) return 0;
    *format = h[0];
    *width = h[1] - '0';
    memcpy(count, &h[4], 4);
    return 1;
}

static int search_write_header(unsigned char format, unsigned int width, unsigned int count) {
    unsigned char h[SEARCH_HEADER];
    memset(h, 0, sizeof(h));
    h[0] = format;
    h[1] = (unsigned char) ('0' + width);
    memcpy(&h[4], &count, 4);
    return out_write(h, SEARCH_HEADER);
}

static int search_open_input(const char *name, unsigned int skip) {
    int fd = sceIoOpen(name, PSP_O_RDONLY, 0777);
    if (fd < 0) return fd;
    if (skip) sceIoLseek(fd, skip, SEEK_SET);
    in_start(fd);
    return fd;
}

int search_step(unsigned int mode, unsigned int flags, unsigned int target, unsigned char unknown) {
    unsigned int width = search_width(flags);
    unsigned int new_no = search_no + 1;
    unsigned char format = 'B';
    char name[32];
    char prev[32];
    int status = SEARCH_OK;
    int list_in = 0;
    unsigned int in_count = 0;
    int cpu_freq;
    int bus_freq;

    if (!search_mem_open()) return SEARCH_ERR_OPEN;

    search_file_name(name, new_no);
    wr.fd = sceIoOpen(name, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (wr.fd < 0) {
        search_mem_close();
        return SEARCH_ERR_OPEN;
    }
    wr.used = 0;
    wr.count = 0;
    rd.fd = -1;

    //Open the input, and work out the output format and width
    if (search_no == 0) {
        if (unknown) {
            //Unknown value: compare the RAM dump (taken from the Searcher tab) with live RAM
            //The dump starts at USER_MEM_BASE; skip to START_ADDRESS
            rd.fd = search_open_input("ms0:/search.ram", START_ADDRESS - USER_MEM_UNCACHED);
            if (rd.fd < 0) status = SEARCH_ERR_OPEN;
        }
    } else {
        unsigned char prev_format;
        unsigned int prev_count;

        search_file_name(prev, search_no);
        rd.fd = sceIoOpen(prev, PSP_O_RDONLY, 0777);
        if ((rd.fd < 0) || !search_read_header(rd.fd, &prev_format, &width, &prev_count)) {
            status = SEARCH_ERR_OPEN;
        } else {
            in_start(rd.fd);
            list_in = (prev_format == 'L');
            in_count = prev_count;
            //Switch to a list once a list (4 extra bytes a hit) is smaller than the bitmap's masks
            if (list_in || (prev_count < search_groups(width))) format = 'L';
        }
    }

    if ((status == SEARCH_OK) && !search_write_header(format, width, 0)) status = SEARCH_ERR_SPACE;

    if (status == SEARCH_OK) {
        //Make RAM reads see what the game just wrote, then run at full speed for the step
        sceKernelDcacheWritebackInvalidateAll();
        cpu_freq = scePowerGetCpuClockFrequencyInt();
        bus_freq = scePowerGetBusClockFrequencyInt();
        if (cpu_freq < 333) scePowerSetClockFrequency(333, 333, 166);
        search_last_percent = 0xFFFFFFFF;

        if (search_no == 0) {
            status = search_scan(width, mode, target, unknown);
        } else if (list_in) {
            status = search_refine_list(width, mode, target, in_count);
        } else {
            status = search_refine_bitmap(width, mode, target, format == 'L');
        }

        if (cpu_freq < 333) scePowerSetClockFrequency(cpu_freq, cpu_freq, bus_freq);
    }

    if (rd.fd >= 0) sceIoClose(rd.fd);

    //Flush, then put the real hit count in the header
    if ((status == SEARCH_OK) || (status == SEARCH_ABORTED)) {
        if (!out_flush()) {
            status = SEARCH_ERR_SPACE;
        } else {
            sceIoLseek(wr.fd, 0, SEEK_SET);
            if (!search_write_header(format, width, wr.count) || !out_flush()) status = SEARCH_ERR_SPACE;
        }
    }
    sceIoClose(wr.fd);
    search_mem_close();

    if ((status == SEARCH_ERR_SPACE) || (status == SEARCH_ERR_OPEN)) {
        sceIoRemove(name);
        return status;
    }

    //OK and ABORTED both keep their results (an aborted step keeps the hits found so far)
    search_no = new_no;
    if (search_max < search_no) search_max = search_no;
    search_result_counter = wr.count;
    search_cp_no = 0;
    return status;
}

/*
 * Find the page starting at hit `start` in a bitmap file. Walking a big file from the top every
 * page would be slow, so places passed on the way are saved as checkpoints, spread evenly over
 * the hits. The walk starts from the nearest checkpoint at or before `start`.
 */
static unsigned int search_window_bitmap(int fd, unsigned int width, unsigned int count, unsigned int start) {
    SearchCheckpoint at = {0, 0, SEARCH_HEADER};
    unsigned int groups = search_groups(width);
    unsigned int offset;
    unsigned int hits;
    unsigned int g;
    unsigned int n = 0;
    unsigned int i;

    if (search_cp_no != search_no) {
        search_cp_no = search_no;
        search_cp_count = 0;
        search_cp_step = (count / SEARCH_CHECKPOINTS) + 1;
    }
    for (i = 0; i < search_cp_count; i++) {
        if (search_cp[i].hits <= start) at = search_cp[i];
    }

    sceIoLseek(fd, at.offset, SEEK_SET);
    in_start(fd);
    offset = at.offset;
    hits = at.hits;

    for (g = at.group; (g < groups) && (n < SEARCH_WINDOW); g++) {
        unsigned char *p = in_take(4);
        unsigned int mask;
        unsigned int pc;

        if (p == NULL) break;
        memcpy(&mask, p, 4);
        pc = search_popcount(mask);

        //Save a checkpoint at the first group past the next checkpoint mark
        if ((search_cp_count < SEARCH_CHECKPOINTS) && (hits >= (search_cp_count * search_cp_step)) &&
            ((search_cp_count == 0) || (g > search_cp[search_cp_count - 1].group))) {
            search_cp[search_cp_count].hits = hits;
            search_cp[search_cp_count].group = g;
            search_cp[search_cp_count].offset = offset;
            search_cp_count++;
        }

        if (pc && ((hits + pc) > start)) {
            unsigned int base = START_ADDRESS + (g * SEARCH_GROUP * width);
            unsigned int k = 0;
            while (mask && (n < SEARCH_WINDOW)) {
                unsigned int j = search_low_bit(mask);
                mask &= mask - 1;
                if ((hits + k) >= start) search_address[n++] = base + (j * width);
                k++;
            }
        }

        if (pc && (in_take(pc * width) == NULL)) break;
        hits += pc;
        offset += 4 + (pc * width);
    }
    return n;
}

static unsigned int search_window_list(int fd, unsigned int width, unsigned int count, unsigned int start) {
    unsigned int rec = 4 + width;
    unsigned int n = count - start;
    unsigned int got = 0;
    unsigned int i;

    if (n > SEARCH_WINDOW) n = SEARCH_WINDOW;
    sceIoLseek(fd, SEARCH_HEADER + (start * rec), SEEK_SET);
    while (got < n * rec) {
        int r = sceIoRead(fd, search_win_buf + got, (n * rec) - got);
        if (r <= 0) return 0;
        got += (unsigned int) r;
    }
    for (i = 0; i < n; i++) {
        memcpy(&search_address[i], &search_win_buf[i * rec], 4);
    }
    return n;
}

void search_window_load(unsigned int start) {
    char name[32];
    unsigned char format;
    unsigned int width;
    unsigned int count;
    unsigned int n = 0;
    int fd;

    search_window_start = 0;
    search_window_count = 0;
    search_result_counter = 0;
    if (search_no == 0) return;

    search_file_name(name, search_no);
    fd = sceIoOpen(name, PSP_O_RDONLY, 0777);
    if (fd < 0) return;

    if (!search_read_header(fd, &format, &width, &count)) {
        sceIoClose(fd);
        return;
    }
    switch (width) {
        case 1:
            search_history[0].flags = (search_history[0].flags & ~FLAG_DWORD) | FLAG_BYTE;
            break;
        case 2:
            search_history[0].flags = (search_history[0].flags & ~FLAG_DWORD) | FLAG_WORD;
            break;
        default:
            search_history[0].flags = (search_history[0].flags & ~FLAG_DWORD) | FLAG_DWORD;
            break;
    }
    search_result_counter = count;

    //Keep the window on a page boundary and inside the results
    if (count == 0) {
        start = 0;
    } else if (start >= count) {
        start = ((count - 1) / SEARCH_WINDOW) * SEARCH_WINDOW;
    }

    if (count > 0) {
        if (format == 'L') {
            n = search_window_list(fd, width, count, start);
        } else if (search_mem_open()) {
            n = search_window_bitmap(fd, width, count, start);
            search_mem_close();
        }
    }

    search_window_start = start;
    search_window_count = n;
    sceIoClose(fd);
}
