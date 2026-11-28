#include <pspctrl.h>
#include <pspiofilemgr.h>
#include <pspkernel.h>
#include <stdio.h>
#include <string.h>

#include "cheat.h"
#include "menu.h"

#define FREEZE_MARK '_'
#define POINTER_MARK 0xFFFFFFFF
#define POINTER_NOT_SEEN_YET 0xFFFFFFFF
#define WRITES_AFTER_TOGGLE_WITHOUT_HZ 2

unsigned int block_total = 0;
unsigned int cheat_total = 0;
Block block[BLOCK_MAX];
Cheat cheat[BLOCK_MAX];
unsigned char cheat_status = 0;
unsigned char cheat_saved = 0;
unsigned int cheat_hz = 0;
unsigned char cheat_flash = 0;
unsigned int cheat_no = 0;
unsigned char cheat_real_default = 1;

unsigned int char2hex(unsigned char *data, unsigned int *digit_count) {
    unsigned int dword = 0;
    unsigned int power = 0;

    while (power < 8) {
        switch (data[power]) {
            case FREEZE_MARK:
                break;
            case '0':
                dword |= 0 * (1 << (4 * (7 - power)));
                break;
            case '1':
                dword |= 1 * (1 << (4 * (7 - power)));
                break;
            case '2':
                dword |= 2 * (1 << (4 * (7 - power)));
                break;
            case '3':
                dword |= 3 * (1 << (4 * (7 - power)));
                break;
            case '4':
                dword |= 4 * (1 << (4 * (7 - power)));
                break;
            case '5':
                dword |= 5 * (1 << (4 * (7 - power)));
                break;
            case '6':
                dword |= 6 * (1 << (4 * (7 - power)));
                break;
            case '7':
                dword |= 7 * (1 << (4 * (7 - power)));
                break;
            case '8':
                dword |= 8 * (1 << (4 * (7 - power)));
                break;
            case '9':
                dword |= 9 * (1 << (4 * (7 - power)));
                break;
            case 'a':
            case 'A':
                dword |= 0xA * (1 << (4 * (7 - power)));
                break;
            case 'b':
            case 'B':
                dword |= 0xB * (1 << (4 * (7 - power)));
                break;
            case 'c':
            case 'C':
                dword |= 0xC * (1 << (4 * (7 - power)));
                break;
            case 'd':
            case 'D':
                dword |= 0xD * (1 << (4 * (7 - power)));
                break;
            case 'e':
            case 'E':
                dword |= 0xE * (1 << (4 * (7 - power)));
                break;
            case 'f':
            case 'F':
                dword |= 0xF * (1 << (4 * (7 - power)));
                break;
            default:
                dword >>= 4 * (8 - power);
                *digit_count = power;
                return dword;
        }

        power++;
    }

    *digit_count = 8;
    return dword;
}

// Turn an address column from the cheat file into a real address.
// Real addresses (0x08800000 and up, with or without the 0x4 uncached bit) are kept as they are.
// Cheat-format addresses are offsets from USER_MEM_BASE. The two never overlap, because cheat
// format stops at 0x01800000, so one file can mix both.
static unsigned int cheat_address_in(unsigned int raw, unsigned char *flags) {
    raw &= 0x0FFFFFFF;
    if (raw >= USER_MEM_BASE) {
        *flags |= FLAG_REAL;
        return raw;
    }
    return raw + USER_MEM_BASE;
}

static void fill_write_line(Block *b, unsigned char size, unsigned int cheat_address, unsigned int value) {
    b->address = (cheat_address & 0x0FFFFFFF) + USER_MEM_BASE;
    b->flags = cheat_real_default ? FLAG_REAL : 0;
    b->hak_val = value;
    b->std_val = 0;

    switch (size) {
        case 1:
            b->flags |= FLAG_BYTE;
            if (cheat_saved) b->std_val = *((unsigned char *) (b->address));
            break;
        case 2:
            b->flags |= FLAG_WORD;
            if (cheat_saved) b->std_val = *((unsigned short *) (b->address));
            break;
        case 4:
            b->flags |= FLAG_DWORD;
            if (cheat_saved) b->std_val = *((unsigned int *) (b->address));
            break;
        default:
            b->flags |= FLAG_UWORD;
    }
}

int cheat_new(unsigned char size, unsigned int address, unsigned int value) {
    if ((cheat_total + 1 >= BLOCK_MAX) || (block_total + 1 >= BLOCK_MAX)) return 0;

    cheat[cheat_total].block = block_total;
    cheat[cheat_total].flags = 0;
    cheat[cheat_total].len = 1;
    fill_write_line(&block[block_total], size, address, value);

    snprintf((char *) cheat[cheat_total].name, sizeof(cheat[cheat_total].name), "NEW CHEAT %d", cheat_no);
    cheat_no++;
    cheat_total++;
    block_total++;
    return 1;
}

int cheat_add_line_to_last_cheat(unsigned char size, unsigned int address, unsigned int value) {
    Cheat *last;

    if ((cheat_total == 0) || (block_total + 1 >= BLOCK_MAX)) return 0;
    last = &cheat[cheat_total - 1];
    if ((unsigned int) (last->block + last->len) != block_total) return 0;

    fill_write_line(&block[block_total], size, address, value);
    last->len++;
    block_total++;
    return 1;
}

static void add_pointer_line(unsigned int pointer_value) {
    block[block_total].flags = FLAG_DMA | FLAG_DWORD;
    block[block_total].address = POINTER_MARK;
    block[block_total].hak_val = pointer_value;
    block[block_total].std_val = POINTER_NOT_SEEN_YET;
    block_total++;
}

int cheat_new_pointer(const char *name, unsigned int base, const unsigned int *chain, unsigned int chain_len,
                      unsigned int last, unsigned int value) {
    unsigned int i;
    unsigned int value_line_address = last + USER_MEM_BASE;

    if ((cheat_total + 1 >= BLOCK_MAX) || (block_total + chain_len + 2 >= BLOCK_MAX)) return 0;

    cheat[cheat_total].block = block_total;
    cheat[cheat_total].flags = 0;
    cheat[cheat_total].len = chain_len + 2;
    snprintf((char *) cheat[cheat_total].name, sizeof(cheat[cheat_total].name), "%s", name);

    add_pointer_line(cheat_real_default ? base : (base - USER_MEM_BASE));

    for (i = 0; i < chain_len; i++) {
        add_pointer_line(chain[i]);
    }

    block[block_total].flags = FLAG_DWORD;
    block[block_total].address = value_line_address;
    block[block_total].hak_val = value;
    block[block_total].std_val = value;
    block_total++;

    cheat_total++;
    return 1;
}

static unsigned char if_line_kind_from_type_digit(unsigned int type_digit) {
    switch (type_digit) {
        case 0xD:
            return LINE_IF_EQUAL;
        case 0xE:
            return LINE_IF_NOT_EQUAL;
        case 0xB:
            return LINE_IF_LESS;
        case 0xC:
            return LINE_IF_GREATER;
    }
    return LINE_WRITE;
}

static unsigned int type_digit_from_if_line_kind(unsigned int line_kind) {
    switch (line_kind) {
        case LINE_IF_EQUAL:
            return 0xD;
        case LINE_IF_NOT_EQUAL:
            return 0xE;
        case LINE_IF_LESS:
            return 0xB;
        default:
            return 0xC;
    }
}

static void set_line_kind_from_address_column(Block *b) {
    unsigned int column = b->address;

    if (column == POINTER_MARK) {
        //Pointer line. Its value stays as written (real or cheat format); cheat_ptr_line reads both.
        b->flags |= FLAG_DMA;
        b->std_val = POINTER_NOT_SEEN_YET;
    } else if (column == JOKER_LINE_ADDRESS) {
        b->flags |= LINE_JOKER;
    } else if (column == JOKER_NOT_LINE_ADDRESS) {
        b->flags |= LINE_JOKER_NOT;
    } else if (column == END_IF_LINE_ADDRESS) {
        b->flags |= LINE_END_IF;
    } else {
        b->flags |= if_line_kind_from_type_digit(column >> 28);
        b->address = cheat_address_in(column, &b->flags);
    }
}

unsigned int cheat_line_file_address(const Block *b) {
    unsigned int column;

    if (b->flags & FLAG_DMA) return POINTER_MARK;
    if (LINE_HAS_NO_ADDRESS(b)) return b->address;

    column = (b->flags & FLAG_REAL) ? b->address : (b->address - USER_MEM_BASE);
    if (LINE_IS_IF(b)) column = (column & 0x0FFFFFFF) | (type_digit_from_if_line_kind(LINE_KIND(b)) << 28);
    return column;
}

unsigned int block_add(int fd, unsigned char *data) {
    unsigned int digit_count;
    unsigned int value_start;
    unsigned char hex[8];

    if (block_total != BLOCK_MAX) {
        block[block_total].flags = 0;

        sceIoLseek(fd, 1, SEEK_CUR);
        sceIoRead(fd, hex, 8);

        block[block_total].address = char2hex(hex, &digit_count);
        set_line_kind_from_address_column(&block[block_total]);

        value_start = sceIoLseek(fd, 3, SEEK_CUR);
        sceIoRead(fd, hex, 8);

        block[block_total].hak_val = char2hex(hex, &digit_count);

        if (hex[0] == FREEZE_MARK) {
            block[block_total].flags |= FLAG_FREEZE;
        }

        switch (digit_count) {
            case 2:
                block[block_total].flags |= FLAG_BYTE;
                break;
            case 4:
                block[block_total].flags |= FLAG_WORD;
                break;
            case 8:
                block[block_total].flags |= FLAG_DWORD;
                break;
            default:
                block[block_total].flags |= FLAG_UWORD;
        }

        sceIoLseek(fd, value_start + digit_count, SEEK_SET);

        block_total++;

        return 1;
    }
    return 0;
}

int cheat_ram_valid(unsigned int real) {
    real &= ~UNCACHED;
    return (real >= USER_MEM_START) && (real < USER_MEM_END);
}

unsigned int cheat_read_word(int fd, unsigned int real) {
    unsigned int word = 0;
    real &= ~UNCACHED;
    if (fd < 0) return *((volatile unsigned int *) real);
    sceIoLseek(fd, real - USER_MEM_BASE, SEEK_SET);
    sceIoRead(fd, &word, 4);
    return word;
}

void cheat_ptr_start(CheatPtr *p) {
    p->ptr = 0;
    p->chain = 0;
    p->bad = 0;
    p->moved = 0;
}

/*
 * A pointer line. "0xFFFFFFFF 0xAAAAAAAA" reads the pointer stored at address AAAAAAAA (real or
 * cheat format). A pointer line straight after another one is a chained line: its value is an
 * offset, and it reads the pointer stored at (last pointer + offset). That is one level deeper.
 * "0xFFFFFFFF 0xFFFFFFFF" ends the pointer, so the lines after it are plain addresses again.
 * A pointer that is 0 or outside game RAM (menus, loading screens) marks the lines after it bad.
 */
void cheat_ptr_line(CheatPtr *p, Block *b, int fd) {
    unsigned int at;
    unsigned int value;
    int starts_chain = !p->chain;

    if (b->hak_val == POINTER_MARK) {
        cheat_ptr_start(p);
        return;
    }

    if (starts_chain) {
        p->bad = 0;
        p->moved = 0;
        at = b->hak_val & 0x0FFFFFFF;
        if (at < USER_MEM_BASE) at = USER_MEM_BASE + (b->hak_val & 0x1FFFFFF);
    } else {
        at = p->ptr + b->hak_val;
    }
    p->chain = 1;
    if (p->bad) return;

    if (!cheat_ram_valid(at) || (at & 3)) {
        p->bad = 1;
        return;
    }
    value = cheat_read_word(fd, at) & ~UNCACHED;
    if (!cheat_ram_valid(value)) {
        p->bad = 1;
        return;
    }

    if (b->std_val != value) {
        p->moved = 1;
        b->std_val = value;
    }
    p->ptr = value;
}

unsigned int cheat_line_address(CheatPtr *p, Block *b) {
    unsigned int address;

    p->chain = 0;
    if (p->bad) return 0;

    address = p->ptr ? (p->ptr + (b->address - USER_MEM_BASE)) : b->address;
    if ((address < USER_MEM_BASE) || (address >= USER_MEM_END)) return 0;
    switch (b->flags & FLAG_DWORD) {
        case FLAG_DWORD:
            if (address & 3) return 0;
            break;
        case FLAG_WORD:
            if (address & 1) return 0;
            break;
    }
    return address;
}

static unsigned int cheat_peek(unsigned int address, unsigned char flags) {
    switch (flags & FLAG_DWORD) {
        case FLAG_DWORD:
            return *((unsigned int *) address);
        case FLAG_WORD:
            return *((unsigned short *) address);
        case FLAG_BYTE:
            return *((unsigned char *) address);
    }
    return 0;
}

static int off_value_is_stale(const CheatPtr *p, const Cheat *c, const Block *b) {
    int pointer_moved = p->ptr && p->moved;
    int freeze_just_turned_on = (c->flags & FLAG_FRESH) && (b->flags & FLAG_FREEZE);
    return pointer_moved || freeze_just_turned_on;
}

static void cheat_poke(unsigned int address, unsigned char flags, unsigned int value) {
    unsigned int size;
    switch (flags & FLAG_DWORD) {
        case FLAG_DWORD:
            *((unsigned int *) address) = value;
            size = 4;
            break;
        case FLAG_WORD:
            *((unsigned short *) address) = (unsigned short) value;
            size = 2;
            break;
        case FLAG_BYTE:
            *((unsigned char *) address) = (unsigned char) value;
            size = 1;
            break;
        default:
            return;
    }
    sceKernelDcacheWritebackInvalidateRange((const void *) address, size);
    sceKernelIcacheInvalidateRange((const void *) address, size);
}

static unsigned int buttons_held_for_jokers = 0;

static void read_buttons_for_jokers(void) {
    SceCtrlData now;

    if (menu_drawn) {
        buttons_held_for_jokers = 0;
        return;
    }
    sceCtrlPeekBufferPositive(&now, 1);
    buttons_held_for_jokers = now.Buttons;
}

static int joker_passes(const Block *b) {
    int all_held = ((buttons_held_for_jokers & b->hak_val) == b->hak_val);
    return (LINE_KIND(b) == LINE_JOKER) ? all_held : !all_held;
}

static unsigned int width_mask(unsigned char flags) {
    switch (flags & FLAG_DWORD) {
        case FLAG_BYTE:
            return 0xFF;
        case FLAG_WORD:
            return 0xFFFF;
    }
    return 0xFFFFFFFF;
}

static int if_passes(const Block *b, unsigned int address) {
    unsigned int now = cheat_peek(address, b->flags);
    unsigned int want = b->hak_val & width_mask(b->flags);

    switch (LINE_KIND(b)) {
        case LINE_IF_EQUAL:
            return now == want;
        case LINE_IF_NOT_EQUAL:
            return now != want;
        case LINE_IF_LESS:
            return now < want;
        default:
            return now > want;
    }
}

// Lines under a joker or if aren't put back on turn-off: they only ran some of the time, so their
// saved OFF value could be wrong by now
void cheat_toggle(unsigned int cheat_index, unsigned char enable) {
    unsigned int counter;
    unsigned int address;
    unsigned char skipping_lines = 0;
    unsigned char under_condition = 0;
    CheatPtr p;

    cheat_ptr_start(&p);
    counter = cheat[cheat_index].block;
    while (counter < (cheat[cheat_index].block + cheat[cheat_index].len)) {
        Block *b = &block[counter];
        unsigned int kind = LINE_KIND(b);
        counter++;

        if (b->flags & FLAG_DMA) {
            cheat_ptr_line(&p, b, -1);
            continue;
        }
        if (kind == LINE_END_IF) {
            p.chain = 0;
            skipping_lines = 0;
            under_condition = 0;
            continue;
        }
        if ((kind == LINE_JOKER) || (kind == LINE_JOKER_NOT)) {
            p.chain = 0;
            under_condition = 1;
            if (!skipping_lines && !joker_passes(b)) skipping_lines = 1;
            continue;
        }

        address = cheat_line_address(&p, b);
        if (LINE_IS_IF(b)) {
            under_condition = 1;
            if (!skipping_lines && (!address || !if_passes(b, address))) skipping_lines = 1;
            continue;
        }
        if (!address) continue;//Bad pointer or outside game RAM: writing there could crash the game

        if (enable) {
            if (skipping_lines) continue;
            if (off_value_is_stale(&p, &cheat[cheat_index], b)) {
                b->std_val = cheat_peek(address, b->flags);
                if (b->flags & FLAG_FREEZE) b->hak_val = b->std_val;
            }
            cheat_poke(address, b->flags, b->hak_val);
        } else if (!p.moved && !under_condition) {
            cheat_poke(address, b->flags, b->std_val);
        }
    }
}

int cheat_is_active(unsigned int cheat_index) {
    unsigned char flags = cheat[cheat_index].flags;
    if (!cheat_saved) return 0;
    return (flags & FLAG_CONSTANT) || ((flags & FLAG_SELECTED) && cheat_status);
}

static int cheat_has_conditions(unsigned int cheat_index) {
    unsigned int first = cheat[cheat_index].block;
    unsigned int end = first + cheat[cheat_index].len;
    unsigned int i;

    for (i = first; i < end; i++) {
        if (!(block[i].flags & FLAG_DMA) && (LINE_KIND(&block[i]) != LINE_WRITE)) return 1;
    }
    return 0;
}

int cheat_reapply_conditional_cheats(void) {
    unsigned int counter;
    int any_reapplied = 0;

    if (!cheat_saved) return 0;
    read_buttons_for_jokers();
    for (counter = 0; counter < cheat_total; counter++) {
        if (cheat_is_active(counter) && cheat_has_conditions(counter)) {
            cheat_enable(counter);
            any_reapplied = 1;
        }
    }
    return any_reapplied;
}

unsigned int cheat_remove_marked_from_list(void) {
    unsigned int counter;
    unsigned int kept = 0;
    unsigned int next_block = 0;
    unsigned int removed = 0;

    for (counter = 0; counter < cheat_total; counter++) {
        if ((cheat[counter].flags & FLAG_MARKED_FOR_DELETE) && cheat_is_active(counter)) cheat_disable(counter);
    }

    for (counter = 0; counter < cheat_total; counter++) {
        Cheat c = cheat[counter];
        if (c.flags & FLAG_MARKED_FOR_DELETE) {
            removed++;
            continue;
        }
        if (next_block != c.block) memmove(&block[next_block], &block[c.block], c.len * sizeof(Block));
        c.block = (unsigned short) next_block;
        cheat[kept++] = c;
        next_block += c.len;
    }

    cheat_total = kept;
    block_total = next_block;
    return removed;
}


void cheat_enable(unsigned int cheat_index) {
    cheat_toggle(cheat_index, 1);
}

void cheat_disable(unsigned int cheat_index) {
    cheat_toggle(cheat_index, 0);
}

void cheat_apply(unsigned char type) {
    unsigned int counter;
    int only_fresh = !type;

    if (!cheat_saved) return;
    if (only_fresh) { cheat_flash = WRITES_AFTER_TOGGLE_WITHOUT_HZ; }
    read_buttons_for_jokers();

    if (cheat_status) {
        counter = 0;
        while (counter < cheat_total) {
            if ((cheat[counter].flags & FLAG_SELECTED) || (cheat[counter].flags & FLAG_CONSTANT)) {
                if ((only_fresh && (cheat[counter].flags & FLAG_FRESH)) || !only_fresh) {
                    cheat_enable(counter);
                    cheat[counter].flags &= ~FLAG_FRESH;
                }
            } else if (only_fresh && (cheat[counter].flags & FLAG_FRESH)) {
                cheat_disable(counter);
                cheat[counter].flags &= ~FLAG_FRESH;
            }
            counter++;
        }
    } else {
        counter = 0;
        while (counter < cheat_total) {
            if (cheat[counter].flags & FLAG_CONSTANT) {
                if ((only_fresh && (cheat[counter].flags & FLAG_FRESH)) || !only_fresh) {
                    cheat_enable(counter);
                    cheat[counter].flags &= ~FLAG_FRESH;
                }
            } else if (only_fresh && (cheat[counter].flags & FLAG_FRESH)) {
                cheat_disable(counter);
                cheat[counter].flags &= ~FLAG_FRESH;
            }
            counter++;
        }
    }
}
