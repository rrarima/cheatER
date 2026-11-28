#include <pspctrl.h>
#include <pspdebug.h>
#include <pspiofilemgr.h>
#include <pspiofilemgr_fcntl.h>
#include <pspkernel.h>
#include <stdio.h>
#include <string.h>

#include "cheat.h"
#include "common.h"
#include "menu.h"
#include "search.h"


/*
 * Search engine.
 *
 * Every step writes a file ms0:/search<N>.dat:
 *   byte 0      value width as ASCII: '1' (byte), '2' (word), '4' (dword)
 *   then, per hit, 4 bytes address + `width` bytes value (little-endian, uncached RAM address)
 *
 * Step 1 scans RAM (or the ms0:/search.ram dump for "unknown value" searches).
 * Later steps read the previous file sequentially and re-check each address in live RAM.
 * Reads and writes go through one small buffer each, so the file is touched in large chunks.
 */

#define SEARCH_IO_BUF 8192                 // Size of the read and write buffers
#define SEARCH_SCAN_CHECK 0x10000          // RAM bytes between progress/abort checks during a scan
#define SEARCH_REFINE_CHECK 0x1000         // Records between progress/abort checks during a refine


typedef struct SearchIn {
    int fd;
    unsigned int pos;
    unsigned int len;
    unsigned char buf[SEARCH_IO_BUF];
} SearchIn;

typedef struct SearchOut {
    int fd;
    unsigned int used;
    unsigned int count;
    unsigned char buf[SEARCH_IO_BUF];
} SearchOut;

static SearchIn rd;
static SearchOut wr;
static unsigned char search_win_buf[SEARCH_WINDOW * 8];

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

static void search_file_name(char *out, unsigned int no) {
    snprintf(out, 32, "ms0:/search%d.dat", no);
}

// Read n bytes from the buffered input. Returns how many were actually read.
static unsigned int in_read(unsigned char *dst, unsigned int n) {
    unsigned int got = 0;
    while (got < n) {
        if (rd.pos == rd.len) {
            int r = sceIoRead(rd.fd, rd.buf, SEARCH_IO_BUF);
            if (r <= 0) break;
            rd.len = (unsigned int) r;
            rd.pos = 0;
        }
        unsigned int take = rd.len - rd.pos;
        if (take > n - got) take = n - got;
        memcpy(dst + got, rd.buf + rd.pos, take);
        rd.pos += take;
        got += take;
    }
    return got;
}

static int out_flush(void) {
    if (wr.used == 0) return 1;
    int ok = (sceIoWrite(wr.fd, wr.buf, wr.used) == (int) wr.used);
    wr.used = 0;
    return ok;
}

// Queue one hit. Returns 0 if the file could not be written.
static int out_put(unsigned int addr, unsigned int value, unsigned int width) {
    if (wr.used + 4 + width > SEARCH_IO_BUF) {
        if (!out_flush()) return 0;
    }
    memcpy(&wr.buf[wr.used], &addr, 4);
    memcpy(&wr.buf[wr.used + 4], &value, width);
    wr.used += 4 + width;
    wr.count++;
    return 1;
}

// Live read of game RAM at an uncached address. volatile so every call really hits memory.
static unsigned int ram_read(unsigned int addr, unsigned int width) {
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
 */
static int search_match(unsigned int mode, unsigned int mask, unsigned int old, unsigned int now,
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

// Progress line plus abort check. Returns 1 if the player held () to abort.
static int search_check(unsigned int percent) {
    if (!cheat_pause) sceKernelDelayThread(1500);

    LINE_CLEAR(33);
    pspDebugScreenSetTextColor(0xFFFF8000);
    snprintf((char *) buffer, sizeof(buffer), "Searching = %02u%%; Hold () to Abort", percent);
    pspDebugScreenPuts((char *) buffer);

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

/*
 * Scan all of game RAM one aligned word at a time, so each uncached load covers 1, 2 or 4
 * candidate values. For unknown-value searches `use_dump` is set and the "before" value
 * comes from the dump file, which is already positioned at START_ADDRESS.
 */
static int search_scan(unsigned int width, unsigned int mode, unsigned int target, int use_dump) {
    unsigned int mask = search_mask(width);
    unsigned int addr;
    unsigned int now_word;
    unsigned int old_word;
    unsigned int shift;
    unsigned int k;

    for (addr = START_ADDRESS; addr < END_ADDRESS; addr += 4) {
        if (!(addr & (SEARCH_SCAN_CHECK - 1))) {
            if (search_check((addr - START_ADDRESS) / ((END_ADDRESS - START_ADDRESS) / 100))) {
                return SEARCH_ABORTED;
            }
        }

        now_word = *((volatile unsigned int *) addr);
        old_word = 0;
        if (use_dump) {
            if (in_read((unsigned char *) &old_word, 4) != 4) return SEARCH_ERR_OPEN;
        }

        for (k = 0; k < 4; k += width) {
            shift = 8 * k;
            if (search_match(mode, mask, (old_word >> shift) & mask, (now_word >> shift) & mask, target)) {
                if (!out_put(addr + k, (now_word >> shift) & mask, width)) return SEARCH_ERR_SPACE;
            }
        }
    }
    return SEARCH_OK;
}

// Re-check every address in the previous step's file against live RAM.
static int search_refine(unsigned int width, unsigned int mode, unsigned int target, unsigned int count) {
    unsigned int mask = search_mask(width);
    unsigned int i;
    unsigned int addr;
    unsigned int old;
    unsigned int now;
    unsigned char rec[8];

    for (i = 0; i < count; i++) {
        if (!(i & (SEARCH_REFINE_CHECK - 1))) {
            if (search_check((i * 100) / count)) {
                return SEARCH_ABORTED;
            }
        }

        if (in_read(rec, 4 + width) != 4 + width) return SEARCH_ERR_OPEN;
        memcpy(&addr, rec, 4);
        old = 0;
        memcpy(&old, rec + 4, width);

        now = ram_read(addr, width);
        if (search_match(mode, mask, old, now, target)) {
            if (!out_put(addr, now, width)) return SEARCH_ERR_SPACE;
        }
    }
    return SEARCH_OK;
}

int search_step(unsigned int mode, unsigned int flags, unsigned int target, unsigned char unknown) {
    unsigned int width = search_width(flags);
    unsigned int new_no = search_no + 1;
    char name[32];
    char prev[32];
    int status = SEARCH_OK;
    unsigned char header;

    search_file_name(name, new_no);

    wr.fd = sceIoOpen(name, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (wr.fd < 0) return SEARCH_ERR_OPEN;
    wr.used = 0;
    wr.count = 0;

    //Header: value width
    header = (unsigned char) ('0' + width);
    wr.buf[0] = header;
    wr.used = 1;

    if (search_no == 0) {
        if (unknown) {
            //Unknown value: compare the RAM dump (taken from the Searcher tab) with live RAM
            rd.fd = sceIoOpen("ms0:/search.ram", PSP_O_RDONLY, 0777);
            if (rd.fd < 0) {
                sceIoClose(wr.fd);
                sceIoRemove(name);
                return SEARCH_ERR_OPEN;
            }
            rd.pos = rd.len = 0;
            sceIoLseek(rd.fd, 0x4000, SEEK_SET);  // The dump starts at USER_MEM_BASE; skip to START_ADDRESS
            status = search_scan(width, mode, target, 1);
            sceIoClose(rd.fd);
        } else {
            status = search_scan(width, mode, target, 0);
        }
    } else {
        //Refine the previous step's results
        search_file_name(prev, search_no);
        rd.fd = sceIoOpen(prev, PSP_O_RDONLY, 0777);
        if (rd.fd < 0) {
            sceIoClose(wr.fd);
            sceIoRemove(name);
            return SEARCH_ERR_OPEN;
        }
        rd.pos = rd.len = 0;

        unsigned char prev_header = 0;
        unsigned int size = (unsigned int) sceIoLseek(rd.fd, 0, SEEK_END);
        sceIoLseek(rd.fd, 0, SEEK_SET);
        in_read(&prev_header, 1);
        unsigned int prev_width = (prev_header == '1') ? 1 : (prev_header == '2') ? 2 : 4;
        unsigned int count = (size > 1) ? (size - 1) / (4 + prev_width) : 0;

        status = search_refine(prev_width, mode, target, count);
        sceIoClose(rd.fd);
    }

    if (status != SEARCH_ERR_SPACE && !out_flush()) status = SEARCH_ERR_SPACE;
    sceIoClose(wr.fd);

    if (status == SEARCH_ERR_SPACE || status == SEARCH_ERR_OPEN) {
        sceIoRemove(name);
        return status;
    }

    //OK and ABORTED both keep their results (an aborted step keeps the hits found so far)
    search_no = new_no;
    if (search_max < search_no) search_max = search_no;
    search_result_counter = wr.count;
    return status;
}

void search_window_load(unsigned int start) {
    char name[32];
    unsigned char header = 0;
    unsigned int width;
    unsigned int rec;
    unsigned int count;
    unsigned int size;
    unsigned int n;
    unsigned int i;
    int fd;

    search_window_start = 0;
    search_window_count = 0;
    search_result_counter = 0;
    if (search_no == 0) return;

    search_file_name(name, search_no);
    fd = sceIoOpen(name, PSP_O_RDONLY, 0777);
    if (fd < 0) return;

    sceIoRead(fd, &header, 1);
    switch (header) {
        case '1':
            width = 1;
            search_history[0].flags = (search_history[0].flags & ~FLAG_DWORD) | FLAG_BYTE;
            break;
        case '2':
            width = 2;
            search_history[0].flags = (search_history[0].flags & ~FLAG_DWORD) | FLAG_WORD;
            break;
        case '4':
            width = 4;
            search_history[0].flags = (search_history[0].flags & ~FLAG_DWORD) | FLAG_DWORD;
            break;
        default:
            sceIoClose(fd);
            return;
    }

    rec = 4 + width;
    size = (unsigned int) sceIoLseek(fd, 0, SEEK_END);
    count = (size > 1) ? (size - 1) / rec : 0;
    search_result_counter = count;

    //Keep the window on a page boundary and inside the results
    if (count == 0) {
        start = 0;
    } else if (start >= count) {
        start = ((count - 1) / SEARCH_WINDOW) * SEARCH_WINDOW;
    }

    n = count - start;
    if (n > SEARCH_WINDOW) n = SEARCH_WINDOW;

    if (n > 0) {
        sceIoLseek(fd, 1 + (start * rec), SEEK_SET);
        sceIoRead(fd, search_win_buf, n * rec);
        for (i = 0; i < n; i++) {
            memcpy(&search_address[i], &search_win_buf[i * rec], 4);
        }
    }

    search_window_start = start;
    search_window_count = n;
    sceIoClose(fd);
}
