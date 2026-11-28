// Settings -> Import CWCheat codes. Which code types convert and which are skipped: docs/03-code-formats.md

#include <pspiofilemgr.h>
#include <pspkernel.h>
#include <pspsysmem.h>
#include <stdio.h>
#include <string.h>

#include "cheat.h"
#include "cheat_file.h"

#define CW_READ_CHUNK_BYTES 0x4000
#define CW_LINE_MAX 160
#define CW_CODE_LINES_MAX 128
#define CW_CHEAT_LINES_MAX 160
#define CW_MULTI_WRITE_MAX 64
#define POINTER_LINE_END 0xFFFFFFFF

#define CW_GAME_LINE 'S'
#define CW_CODE_NAME_LINE 'C'
#define CW_CODE_LINE 'L'

#define CW_TYPE_WRITE_8 0x0
#define CW_TYPE_WRITE_16 0x1
#define CW_TYPE_WRITE_32 0x2
#define CW_TYPE_MULTI_WRITE 0x4
#define CW_TYPE_POINTER 0x6
#define CW_TYPE_CODE_STOPPER 0xC
#define CW_TYPE_JOKER_OR_TEST 0xD
#define CW_TYPE_MULTI_LINE_TEST 0xE

#define CW_D_TEST_16BIT 0x0
#define CW_D_JOKER 0x1
#define CW_D_TEST_8BIT 0x2
#define CW_D_JOKER_NOT 0x3

static const char *cw_database_paths[] = {"ms0:/seplugins/cheatER/cheat.db", "ms0:/seplugins/cwcheat/cheat.db"};

typedef struct CwReader {
    int fd;
    unsigned char *chunk;
    int chunk_length;
    int next;
} CwReader;

typedef struct CwCodeLine {
    unsigned int address_word;
    unsigned int value_word;
} CwCodeLine;

static CwCodeLine cw_code[CW_CODE_LINES_MAX];
static unsigned int cw_code_length;
static unsigned char cw_code_too_long;
static char cw_code_name[32];
static unsigned char cw_code_starts_on;

static Block cw_cheat_lines[CW_CHEAT_LINES_MAX];
static unsigned int cw_cheat_length;

static int cw_read_line(CwReader *r, char *line) {
    unsigned int length = 0;
    int read_anything = 0;

    while (1) {
        unsigned char c;
        if (r->next >= r->chunk_length) {
            r->chunk_length = sceIoRead(r->fd, r->chunk, CW_READ_CHUNK_BYTES);
            r->next = 0;
            if (r->chunk_length <= 0) break;
        }
        c = r->chunk[r->next++];
        read_anything = 1;
        if (c == '\n') break;
        if ((c != '\r') && (length < CW_LINE_MAX - 1)) line[length++] = (char) c;
    }
    line[length] = 0;
    return read_anything;
}

static const char *cw_skip_spaces(const char *s) {
    while ((*s == ' ') || (*s == '\t')) s++;
    return s;
}

static char cw_upper(char c) {
    return ((c >= 'a') && (c <= 'z')) ? (char) (c - ('a' - 'A')) : c;
}

static int cw_is_our_game_ignoring_dashes(const char *id) {
    const unsigned char *ours = game_id;

    id = cw_skip_spaces(id);
    while (*ours || *id) {
        if (*ours == '-') {
            ours++;
            continue;
        }
        if (*id == '-') {
            id++;
            continue;
        }
        if ((*id == ' ') || (*id == 0)) return *ours == 0;
        if (cw_upper((char) *ours) != cw_upper(*id)) return 0;
        ours++;
        id++;
    }
    return 1;
}

static int cw_read_hex(const char **text, unsigned int *out) {
    unsigned int value = 0;
    int digits = 0;
    const char *p = cw_skip_spaces(*text);

    if ((p[0] == '0') && ((p[1] == 'x') || (p[1] == 'X'))) p += 2;
    while (digits < 8) {
        char c = cw_upper(*p);
        if ((c >= '0') && (c <= '9')) {
            value = (value << 4) | (unsigned int) (c - '0');
        } else if ((c >= 'A') && (c <= 'F')) {
            value = (value << 4) | (unsigned int) (c - 'A' + 10);
        } else {
            break;
        }
        p++;
        digits++;
    }
    *text = p;
    *out = value;
    return digits > 0;
}

static Block *cw_new_cheat_line(void) {
    Block *b;
    if (cw_cheat_length >= CW_CHEAT_LINES_MAX) return NULL;
    b = &cw_cheat_lines[cw_cheat_length++];
    memset(b, 0, sizeof(*b));
    return b;
}

static unsigned char cw_width_flag(unsigned int bytes) {
    return (bytes == 1) ? FLAG_BYTE : ((bytes == 2) ? FLAG_WORD : FLAG_DWORD);
}

static unsigned int cw_width_mask(unsigned int bytes) {
    return (bytes == 1) ? 0xFF : ((bytes == 2) ? 0xFFFF : 0xFFFFFFFF);
}

static int cw_add_write_or_if_line(unsigned char line_kind, unsigned int cheat_address, unsigned int bytes,
                                   unsigned int value) {
    Block *b = cw_new_cheat_line();
    if (b == NULL) return 0;
    b->flags = line_kind | cw_width_flag(bytes);
    b->address = (cheat_address & 0x0FFFFFFF) + USER_MEM_BASE;
    b->hak_val = value & cw_width_mask(bytes);
    return 1;
}

static int cw_add_joker_or_end_if_line(unsigned int line_address, unsigned char line_kind, unsigned int buttons) {
    Block *b = cw_new_cheat_line();
    if (b == NULL) return 0;
    b->flags = line_kind | FLAG_DWORD;
    b->address = line_address;
    b->hak_val = buttons;
    return 1;
}

static int cw_add_pointer_line(unsigned int pointer_address) {
    Block *b = cw_new_cheat_line();
    if (b == NULL) return 0;
    b->flags = FLAG_DMA | FLAG_DWORD;
    b->address = 0xFFFFFFFF;
    b->hak_val = pointer_address;
    b->std_val = 0xFFFFFFFF;
    return 1;
}

static int cw_test_to_if_line(unsigned int test, unsigned char *line_kind) {
    switch (test) {
        case 0:
            *line_kind = LINE_IF_EQUAL;
            return 1;
        case 1:
            *line_kind = LINE_IF_NOT_EQUAL;
            return 1;
        case 2:
            *line_kind = LINE_IF_LESS;
            return 1;
        case 3:
            *line_kind = LINE_IF_GREATER;
            return 1;
    }
    return 0;
}

// A test inside a test can't convert: cheatER's end-if line ends every test at once
static int cw_convert_code_to_cheat_lines(void) {
    unsigned int i;
    unsigned int open_test_ends_before = 0;

    cw_cheat_length = 0;
    for (i = 0; i < cw_code_length; i++) {
        unsigned int address_word = cw_code[i].address_word;
        unsigned int value_word = cw_code[i].value_word;
        unsigned int code_type = address_word >> 28;
        unsigned int lines_tested = 0;
        unsigned char line_kind;

        if (open_test_ends_before && (i >= open_test_ends_before)) {
            if (!cw_add_joker_or_end_if_line(END_IF_LINE_ADDRESS, LINE_END_IF, 0)) return 0;
            open_test_ends_before = 0;
        }

        switch (code_type) {
            case CW_TYPE_WRITE_8:
            case CW_TYPE_WRITE_16:
            case CW_TYPE_WRITE_32:
                if (!cw_add_write_or_if_line(LINE_WRITE, address_word, 1u << code_type, value_word)) return 0;
                break;

            case CW_TYPE_MULTI_WRITE: {
                unsigned int writes = value_word >> 16;
                unsigned int address_step = (value_word & 0xFFFF) * 4;
                unsigned int value;
                unsigned int value_step;
                unsigned int k;
                if ((i + 1 >= cw_code_length) || (writes == 0) || (writes > CW_MULTI_WRITE_MAX)) return 0;
                value = cw_code[i + 1].address_word;
                value_step = cw_code[i + 1].value_word;
                for (k = 0; k < writes; k++) {
                    if (!cw_add_write_or_if_line(LINE_WRITE, address_word + (k * address_step), 4, value)) return 0;
                    value += value_step;
                }
                i++;
                break;
            }

            case CW_TYPE_POINTER: {
                unsigned int write_type;
                unsigned int levels;
                if (i + 1 >= cw_code_length) return 0;
                write_type = (cw_code[i + 1].address_word >> 16) & 0xF;
                levels = cw_code[i + 1].address_word & 0xFFFF;
                if ((levels != 1) || (write_type > CW_TYPE_WRITE_32)) return 0;
                if (!cw_add_pointer_line(address_word & 0x0FFFFFFF)) return 0;
                if (!cw_add_write_or_if_line(LINE_WRITE, cw_code[i + 1].value_word, 1u << write_type, value_word)) {
                    return 0;
                }
                if (!cw_add_pointer_line(POINTER_LINE_END)) return 0;
                i++;
                break;
            }

            case CW_TYPE_CODE_STOPPER:
                if (open_test_ends_before) return 0;
                if (!cw_add_write_or_if_line(LINE_IF_EQUAL, address_word, 4, value_word)) return 0;
                break;

            case CW_TYPE_JOKER_OR_TEST: {
                unsigned int d_type = value_word >> 28;
                if (open_test_ends_before) return 0;
                if ((d_type == CW_D_JOKER) || (d_type == CW_D_JOKER_NOT)) {
                    // Not checked on a device: whether "dd" in 0xD00000dd means dd or dd + 1 lines (docs/03)
                    lines_tested = (address_word & 0xFF) + 1;
                    if (!cw_add_joker_or_end_if_line((d_type == CW_D_JOKER) ? JOKER_LINE_ADDRESS : JOKER_NOT_LINE_ADDRESS,
                                                     (d_type == CW_D_JOKER) ? LINE_JOKER : LINE_JOKER_NOT,
                                                     value_word & 0x0FFFFFFF)) {
                        return 0;
                    }
                } else if ((d_type == CW_D_TEST_16BIT) || (d_type == CW_D_TEST_8BIT)) {
                    unsigned int bytes = (d_type == CW_D_TEST_8BIT) ? 1 : 2;
                    if (!cw_test_to_if_line((value_word >> 20) & 0xF, &line_kind)) return 0;
                    lines_tested = 1;
                    if (!cw_add_write_or_if_line(line_kind, address_word, bytes, value_word)) return 0;
                } else {
                    return 0;
                }
                break;
            }

            case CW_TYPE_MULTI_LINE_TEST: {
                unsigned int bytes = (((address_word >> 24) & 0xF) == 1) ? 1 : 2;
                if (open_test_ends_before) return 0;
                if (!cw_test_to_if_line(value_word >> 28, &line_kind)) return 0;
                lines_tested = (address_word >> 16) & 0xFF;
                if (!cw_add_write_or_if_line(line_kind, value_word, bytes, address_word)) return 0;
                break;
            }

            default:
                return 0;
        }

        if (lines_tested) open_test_ends_before = i + 1 + lines_tested;
    }
    return cw_cheat_length > 0;
}

static int cw_cheat_name_already_listed(void) {
    unsigned int i;
    for (i = 0; i < cheat_total; i++) {
        if (strcmp((const char *) cheat[i].name, cw_code_name) == 0) return 1;
    }
    return 0;
}

static void cw_read_off_values_if_already_captured(unsigned int first_line, unsigned int line_count) {
    CheatPtr p;
    unsigned int i;

    if (!cheat_saved) return;
    cheat_ptr_start(&p);
    for (i = first_line; i < first_line + line_count; i++) {
        Block *b = &block[i];
        unsigned int address;
        if (b->flags & FLAG_DMA) {
            cheat_ptr_line(&p, b, -1);
            continue;
        }
        if (LINE_HAS_NO_ADDRESS(b) || LINE_IS_IF(b)) continue;
        address = cheat_line_address(&p, b);
        if (!address) continue;
        switch (b->flags & FLAG_DWORD) {
            case FLAG_BYTE:
                b->std_val = *((unsigned char *) address);
                break;
            case FLAG_WORD:
                b->std_val = *((unsigned short *) address);
                break;
            default:
                b->std_val = *((unsigned int *) address);
                break;
        }
    }
}

static int cw_add_code_read_so_far(unsigned int *skipped) {
    int can_add;

    if (!cw_code_name[0] && !cw_code_length) return 0;
    can_add = !cw_code_too_long && cw_convert_code_to_cheat_lines() && !cw_cheat_name_already_listed() &&
              (cheat_total + 1 < BLOCK_MAX) && (block_total + cw_cheat_length < BLOCK_MAX);

    if (can_add) {
        memcpy(&block[block_total], cw_cheat_lines, cw_cheat_length * sizeof(Block));
        cheat[cheat_total].block = (unsigned short) block_total;
        cheat[cheat_total].len = (unsigned short) cw_cheat_length;
        cheat[cheat_total].flags = cw_code_starts_on ? FLAG_SELECTED : 0;
        snprintf((char *) cheat[cheat_total].name, sizeof(cheat[0].name), "%s", cw_code_name);
        cw_read_off_values_if_already_captured(block_total, cw_cheat_length);
        block_total += cw_cheat_length;
        cheat_total++;
    } else if (cw_code_length) {
        (*skipped)++;
    }

    cw_code_name[0] = 0;
    cw_code_length = 0;
    cw_code_too_long = 0;
    return can_add;
}

static void cw_start_code(const char *name_line) {
    cw_code_starts_on = (name_line[2] == '1');
    snprintf(cw_code_name, sizeof(cw_code_name), "%s", cw_skip_spaces(name_line + 3));
    cw_code_length = 0;
    cw_code_too_long = 0;
}

static void cw_add_code_line(const char *code_line) {
    const char *p = code_line + 2;
    unsigned int address_word;
    unsigned int value_word;

    if (!cw_read_hex(&p, &address_word) || !cw_read_hex(&p, &value_word)) return;
    if (cw_code_length >= CW_CODE_LINES_MAX) {
        cw_code_too_long = 1;
        return;
    }
    cw_code[cw_code_length].address_word = address_word;
    cw_code[cw_code_length].value_word = value_word;
    cw_code_length++;
}

static int cw_open_database(void) {
    unsigned int i;
    int fd = -1;
    for (i = 0; (i < sizeof(cw_database_paths) / sizeof(cw_database_paths[0])) && (fd < 0); i++) {
        fd = sceIoOpen(cw_database_paths[i], PSP_O_RDONLY, 0777);
    }
    return fd;
}

enum CwcheatImportResult cwcheat_import(unsigned int *added, unsigned int *skipped) {
    char line[CW_LINE_MAX];
    CwReader r;
    SceUID chunk_memory;
    int in_our_game = 0;

    *added = 0;
    *skipped = 0;

    r.fd = cw_open_database();
    if (r.fd < 0) return CWCHEAT_NO_DATABASE;

    chunk_memory = sceKernelAllocPartitionMemory(1, "cheatERcwc", PSP_SMEM_Low, CW_READ_CHUNK_BYTES, NULL);
    if (chunk_memory < 0) {
        sceIoClose(r.fd);
        return CWCHEAT_NO_DATABASE;
    }
    r.chunk = (unsigned char *) sceKernelGetBlockHeadAddr(chunk_memory);
    r.chunk_length = 0;
    r.next = 0;
    cw_code_name[0] = 0;
    cw_code_length = 0;

    while (cw_read_line(&r, line)) {
        const char *s = cw_skip_spaces(line);
        if ((s[0] != '_') || (s[1] == 0)) continue;

        if (s[1] == CW_GAME_LINE) {
            if (in_our_game) break;
            in_our_game = cw_is_our_game_ignoring_dashes(s + 2);
        } else if (!in_our_game) {
            continue;
        } else if (s[1] == CW_CODE_NAME_LINE) {
            if (cw_add_code_read_so_far(skipped)) (*added)++;
            cw_start_code(s);
        } else if (s[1] == CW_CODE_LINE) {
            cw_add_code_line(s);
        }
    }
    if (in_our_game && cw_add_code_read_so_far(skipped)) (*added)++;

    sceIoClose(r.fd);
    sceKernelFreePartitionMemory(chunk_memory);
    return in_our_game ? CWCHEAT_IMPORTED : CWCHEAT_GAME_NOT_IN_DATABASE;
}
