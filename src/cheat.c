#include <pspiofilemgr.h>
#include <pspkernel.h>
#include <stdio.h>
#include <string.h>

#include "cheat.h"

//Globals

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

//Cheat handler
unsigned int char2hex(unsigned char *data, unsigned int *type) {
    unsigned int dword = 0;
    unsigned int power = 0;

    while (power < 8) {
        switch (data[power]) {
            case '_':
                break;//Freeze cheat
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
                *type = power;
                return dword;
        }

        power++;
    }

    *type = 8;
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

void cheat_new(unsigned char size, unsigned int address, unsigned int value) {
    if ((cheat_total + 1 < BLOCK_MAX) && (block_total + 1 < BLOCK_MAX)) {
        cheat[cheat_total].block = block_total;
        cheat[cheat_total].flags = 0;
        cheat[cheat_total].len = 1;

        block[block_total].address = address;
        block[block_total].address &= 0x0FFFFFFF;
        block[block_total].address += USER_MEM_BASE;

        block[block_total].flags = cheat_real_default ? FLAG_REAL : 0;
        block[block_total].hak_val = value;

        switch (size) {
            case 1:
                block[block_total].flags |= FLAG_BYTE;
                if (cheat_saved) block[block_total].std_val = *((unsigned char *) (block[block_total].address));
                break;
            case 2:
                block[block_total].flags |= FLAG_WORD;
                if (cheat_saved) block[block_total].std_val = *((unsigned short *) (block[block_total].address));
                break;
            case 4:
                block[block_total].flags |= FLAG_DWORD;
                if (cheat_saved) block[block_total].std_val = *((unsigned int *) (block[block_total].address));
                break;
            default:
                block[block_total].flags |= FLAG_UWORD;
        }

        snprintf((char *) cheat[cheat_total].name, sizeof(cheat[cheat_total].name), "NEW CHEAT %d", cheat_no);
        cheat_no++;
        cheat_total++;
        block_total++;
    }
}

int cheat_new_pointer(const char *name, unsigned int base, const unsigned int *chain, unsigned int chain_len,
                      unsigned int last, unsigned int value) {
    unsigned int i;

    if ((cheat_total + 1 >= BLOCK_MAX) || (block_total + chain_len + 2 >= BLOCK_MAX)) return 0;

    cheat[cheat_total].block = block_total;
    cheat[cheat_total].flags = 0;
    cheat[cheat_total].len = chain_len + 2;
    snprintf((char *) cheat[cheat_total].name, sizeof(cheat[cheat_total].name), "%s", name);

    //The base pointer line. std_val 0xFFFFFFFF means "never seen", so the first ON reads the OFF values.
    block[block_total].flags = FLAG_DMA | FLAG_DWORD;
    block[block_total].address = 0xFFFFFFFF;
    block[block_total].hak_val = cheat_real_default ? base : (base - USER_MEM_BASE);
    block[block_total].std_val = 0xFFFFFFFF;
    block_total++;

    //One chained pointer line per extra level
    for (i = 0; i < chain_len; i++) {
        block[block_total].flags = FLAG_DMA | FLAG_DWORD;
        block[block_total].address = 0xFFFFFFFF;
        block[block_total].hak_val = chain[i];
        block[block_total].std_val = 0xFFFFFFFF;
        block_total++;
    }

    //The value line: an offset from the last pointer
    block[block_total].flags = FLAG_DWORD;
    block[block_total].address = last + USER_MEM_BASE;
    block[block_total].hak_val = value;
    block[block_total].std_val = value;
    block_total++;

    cheat_total++;
    return 1;
}

unsigned int block_add(int fd, unsigned char *data) {
    unsigned int type;
    unsigned int offset;
    unsigned char hex[8];

    if (block_total != BLOCK_MAX) {
        block[block_total].flags = 0;

        sceIoLseek(fd, 1, SEEK_CUR);
        sceIoRead(fd, hex, 8);

        block[block_total].address = char2hex(hex, &type);

        if (block[block_total].address == 0xFFFFFFFF) {
            //Pointer line. Its value stays as written (real or cheat format); cheat_ptr_line reads both.
            block[block_total].flags |= FLAG_DMA;
            block[block_total].std_val = 0xFFFFFFFF;
        } else {
            block[block_total].address = cheat_address_in(block[block_total].address, &block[block_total].flags);
        }

        offset = sceIoLseek(fd, 3, SEEK_CUR);
        sceIoRead(fd, hex, 8);

        block[block_total].hak_val = char2hex(hex, &type);

        if (hex[0] == '_') {
            block[block_total].flags |= FLAG_FREEZE;
        }

        switch (type) {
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

        sceIoLseek(fd, offset + type, SEEK_SET);//Reposition the cursor depending on size of Hex value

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

    if (b->hak_val == 0xFFFFFFFF) {
        cheat_ptr_start(p);
        return;
    }

    if (!p->chain) {
        //First line of a chain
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

void cheat_toggle(unsigned int cheat_index, unsigned char enable) {
    unsigned int counter;
    unsigned int address;
    CheatPtr p;

    cheat_ptr_start(&p);
    counter = cheat[cheat_index].block;
    while (counter < (cheat[cheat_index].block + cheat[cheat_index].len)) {
        Block *b = &block[counter];
        counter++;

        if (b->flags & FLAG_DMA) {
            cheat_ptr_line(&p, b, -1);
            continue;
        }

        address = cheat_line_address(&p, b);
        if (!address) continue;//Bad pointer or outside game RAM: writing there could crash the game

        if (enable) {
            //The pointer moved (new level), or a freeze line was just turned on: read the OFF value again
            if ((p.ptr && p.moved) || ((cheat[cheat_index].flags & FLAG_FRESH) && (b->flags & FLAG_FREEZE))) {
                b->std_val = cheat_peek(address, b->flags);
                if (b->flags & FLAG_FREEZE) b->hak_val = b->std_val;
            }
            cheat_poke(address, b->flags, b->hak_val);
        } else if (!p.moved) {
            cheat_poke(address, b->flags, b->std_val);
        }
    }
}


void cheat_enable(unsigned int cheat_index) {
    cheat_toggle(cheat_index, 1);
}

void cheat_disable(unsigned int cheat_index) {
    cheat_toggle(cheat_index, 0);
}


void cheat_apply(unsigned char type)//0=Enable/Disable FLAG_FRESH, -1=Enable only all (Freeze on all)
{
    unsigned int counter;

    if (!cheat_saved) return;
    if (!type) { cheat_flash = 2; }//Write the cheat twice more even if Cheat Hz is off

    if (cheat_status) {
        //Enable cheats
        counter = 0;
        while (counter < cheat_total) {
            if ((cheat[counter].flags & FLAG_SELECTED) || (cheat[counter].flags & FLAG_CONSTANT)) {
                if (((!type) && (cheat[counter].flags & FLAG_FRESH)) || (type)) {
                    cheat_enable(counter);
                    cheat[counter].flags &= ~FLAG_FRESH;
                }
            } else if ((!type) && (cheat[counter].flags & FLAG_FRESH)) {
                cheat_disable(counter);
                cheat[counter].flags &= ~FLAG_FRESH;
            }
            counter++;
        }
    } else {
        //Disable cheats
        counter = 0;
        while (counter < cheat_total) {
            if (cheat[counter].flags & FLAG_CONSTANT) {
                if (((!type) && (cheat[counter].flags & FLAG_FRESH)) || (type)) {
                    cheat_enable(counter);
                    cheat[counter].flags &= ~FLAG_FRESH;
                }
            } else if ((!type) && (cheat[counter].flags & FLAG_FRESH)) {
                cheat_disable(counter);
                cheat[counter].flags &= ~FLAG_FRESH;
            }
            counter++;
        }
    }
}
