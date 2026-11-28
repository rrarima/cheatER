// File line: "0x08AEE3C4 32 Player HP" (address, bits, name)

#include <pspiofilemgr.h>
#include <stdio.h>
#include <string.h>

#include "cheat.h"
#include "cheat_file.h"
#include "watch.h"

#define WATCH_FILE_MAX 1024
#define WATCH_PATH_MAX 64

WatchEntry watch_list[WATCH_MAX];
unsigned int watch_count = 0;
static unsigned char watch_unsaved = 0;

static void watch_file_path_next_to_cheat_file(char *out) {
    unsigned int length;
    snprintf(out, WATCH_PATH_MAX, "%s", (const char *) game_dir);
    length = strlen(out);
    if (length > 4) memcpy(&out[length - 4], ".wch", 4);
}

static unsigned int align_to_width(unsigned int real, unsigned char width_flags) {
    switch (width_flags & FLAG_DWORD) {
        case FLAG_WORD:
            return real & ~1u;
        case FLAG_BYTE:
            return real;
    }
    return real & ~3u;
}

int watch_add(unsigned int real, unsigned char width_flags) {
    unsigned int i;

    real = align_to_width(real & ~UNCACHED, width_flags);
    if (!cheat_ram_valid(real)) return WATCH_NOT_GAME_RAM;
    for (i = 0; i < watch_count; i++) {
        if (watch_list[i].cached_address == real) return (int) i;
    }
    if (watch_count >= WATCH_MAX) return WATCH_LIST_FULL;

    watch_list[watch_count].cached_address = real;
    watch_list[watch_count].width_flags = width_flags & FLAG_DWORD;
    watch_list[watch_count].name[0] = 0;
    watch_unsaved = 1;
    return (int) watch_count++;
}

void watch_remove(unsigned int index) {
    if (index >= watch_count) return;
    memmove(&watch_list[index], &watch_list[index + 1], (watch_count - index - 1) * sizeof(WatchEntry));
    watch_count--;
    watch_unsaved = 1;
}

void watch_mark_unsaved(void) {
    watch_unsaved = 1;
}

int watch_find_in_range(unsigned int lo, unsigned int hi) {
    unsigned int i;
    lo &= ~UNCACHED;
    hi &= ~UNCACHED;
    for (i = 0; i < watch_count; i++) {
        if ((watch_list[i].cached_address >= lo) && (watch_list[i].cached_address < hi)) return (int) i;
    }
    return WATCH_NOT_FOUND;
}

static const char *read_number(const char *s, unsigned int *out, int hex) {
    unsigned int n = 0;
    while (*s == ' ') s++;
    if (hex && (s[0] == '0') && ((s[1] == 'x') || (s[1] == 'X'))) s += 2;
    while (1) {
        char c = *s;
        if ((c >= '0') && (c <= '9')) {
            n = (n * (hex ? 16 : 10)) + (unsigned int) (c - '0');
        } else if (hex && (c >= 'a') && (c <= 'f')) {
            n = (n * 16) + (unsigned int) (c - 'a' + 10);
        } else if (hex && (c >= 'A') && (c <= 'F')) {
            n = (n * 16) + (unsigned int) (c - 'A' + 10);
        } else {
            break;
        }
        s++;
    }
    *out = n;
    return s;
}

static void watch_add_from_file_line(const char *line) {
    unsigned int address;
    unsigned int bits;
    unsigned char flags;
    int index;

    line = read_number(line, &address, 1);
    line = read_number(line, &bits, 0);
    flags = (bits == 8) ? FLAG_BYTE : ((bits == 16) ? FLAG_WORD : FLAG_DWORD);
    index = watch_add(address, flags);
    if (index < 0) return;
    while (*line == ' ') line++;
    snprintf(watch_list[index].name, sizeof(watch_list[0].name), "%s", line);
}

void watch_load_for_this_game(void) {
    char path[WATCH_PATH_MAX];
    char text[WATCH_FILE_MAX + 1];
    char *line;
    int length;
    int fd;

    watch_count = 0;
    watch_file_path_next_to_cheat_file(path);
    fd = sceIoOpen(path, PSP_O_RDONLY, 0777);
    if (fd >= 0) {
        length = sceIoRead(fd, text, WATCH_FILE_MAX);
        sceIoClose(fd);
        if (length > 0) {
            text[length] = 0;
            line = text;
            while (*line) {
                char *end = line;
                while (*end && (*end != '\r') && (*end != '\n')) end++;
                if (*end) *end++ = 0;
                if (*line) watch_add_from_file_line(line);
                line = end;
            }
        }
    }
    watch_unsaved = 0;
}

void watch_save_if_changed(void) {
    char path[WATCH_PATH_MAX];
    char line[WATCH_NAME_MAX + 24];
    unsigned int i;
    int fd;

    if (!watch_unsaved) return;
    watch_file_path_next_to_cheat_file(path);
    if (watch_count == 0) {
        sceIoRemove(path);
        watch_unsaved = 0;
        return;
    }

    fd = sceIoOpen(path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (fd < 0) return;
    for (i = 0; i < watch_count; i++) {
        unsigned int bits = ((watch_list[i].width_flags & FLAG_DWORD) == FLAG_BYTE)
                                    ? 8
                                    : (((watch_list[i].width_flags & FLAG_DWORD) == FLAG_WORD) ? 16 : 32);
        int length = snprintf(line, sizeof(line), "0x%08X %u %s\r\n", watch_list[i].cached_address, bits,
                              watch_list[i].name);
        sceIoWrite(fd, line, length);
    }
    sceIoClose(fd);
    watch_unsaved = 0;
}
