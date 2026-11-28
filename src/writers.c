#include <pspkernel.h>
#include <string.h>

#include "cheat.h"
#include "pointer.h"
#include "writers.h"

#define INSTRUCTIONS_TO_LOOK_BACK 12
#define REG_GP 28
#define REG_RA 31
#define WITHOUT_UNCACHED_OR_KERNEL_BITS 0x0FFFFFFF

#define OP_SPECIAL 0x00
#define OP_REGIMM 0x01
#define OP_J 0x02
#define OP_JAL 0x03
#define OP_ADDI 0x08
#define OP_ADDIU 0x09
#define OP_ORI 0x0D
#define OP_LUI 0x0F
#define OP_COP1 0x11
#define OP_SPECIAL2 0x1C
#define OP_SPECIAL3 0x1F
#define OP_LB 0x20
#define OP_LWR 0x27
#define OP_SB 0x28
#define OP_SH 0x29
#define OP_SW 0x2B
#define OP_LL 0x30
#define OP_SWC1 0x39
#define FUNCT_JR 0x08
#define FUNCT_JALR 0x09
#define COP1_MFC1 0x00

Writer writer_list[WRITER_MAX];
unsigned int writer_count = 0;
unsigned int writer_found = 0;

static unsigned int op_of(unsigned int w) {
    return w >> 26;
}

static unsigned int rs_of(unsigned int w) {
    return (w >> 21) & 31;
}

static unsigned int rt_of(unsigned int w) {
    return (w >> 16) & 31;
}

static unsigned int rd_of(unsigned int w) {
    return (w >> 11) & 31;
}

static unsigned int funct_of(unsigned int w) {
    return w & 0x3F;
}

static unsigned int store_size_or_zero(unsigned int w) {
    switch (op_of(w)) {
        case OP_SB:
            return 1;
        case OP_SH:
            return 2;
        case OP_SW:
        case OP_SWC1:
            return 4;
    }
    return 0;
}

// Errs on "yes": that only loses a writer, it never adds a wrong one
static int might_change_register(unsigned int w, unsigned int reg) {
    unsigned int op = op_of(w);

    if (op == OP_SPECIAL) return (rd_of(w) == reg) && (funct_of(w) != FUNCT_JR);
    if ((op == OP_JAL) || (op == OP_REGIMM)) return reg == REG_RA;
    if ((op >= OP_ADDI) && (op <= OP_LUI)) return rt_of(w) == reg;
    if ((op >= OP_LB) && (op <= OP_LWR)) return rt_of(w) == reg;
    if (op == OP_LL) return rt_of(w) == reg;
    if ((op == OP_SPECIAL2) || (op == OP_SPECIAL3)) return (rt_of(w) == reg) || (rd_of(w) == reg);
    if (op == OP_COP1) return (rs_of(w) == COP1_MFC1) && (rt_of(w) == reg);
    return 0;
}

static int is_jump(unsigned int w) {
    unsigned int op = op_of(w);
    if ((op == OP_J) || (op == OP_JAL)) return 1;
    return (op == OP_SPECIAL) && ((funct_of(w) == FUNCT_JR) || (funct_of(w) == FUNCT_JALR));
}

static int register_value_set_just_before(unsigned int pc, unsigned int code_start, unsigned int gp,
                                          unsigned int reg, unsigned int *value) {
    unsigned int added_after_lui = 0;
    unsigned int back;

    if ((reg == REG_GP) && gp) {
        *value = gp;
        return 1;
    }
    for (back = 1; back <= INSTRUCTIONS_TO_LOOK_BACK; back++) {
        unsigned int at = pc - (4 * back);
        unsigned int w;
        unsigned int op;

        if (at < code_start) return 0;
        w = *((volatile unsigned int *) at);
        op = op_of(w);

        if ((op == OP_LUI) && (rt_of(w) == reg)) {
            *value = ((w & 0xFFFF) << 16) + added_after_lui;
            return 1;
        }
        if (((op == OP_ADDIU) || (op == OP_ORI)) && (rt_of(w) == reg)) {
            if (rs_of(w) != reg) return 0;
            added_after_lui += (op == OP_ADDIU) ? (unsigned int) (short) (w & 0xFFFF) : (w & 0xFFFF);
            continue;
        }
        if (might_change_register(w, reg)) return 0;
        // Past a jump (other than the delay slot's own), the code could be reached from somewhere else
        if ((back > 1) && is_jump(w)) return 0;
    }
    return 0;
}

static void writer_keep(unsigned int pc, unsigned char address_is_certain) {
    unsigned int i;

    writer_found++;
    if (writer_count < WRITER_MAX) {
        writer_list[writer_count].pc = pc;
        writer_list[writer_count].address_is_certain = address_is_certain;
        writer_count++;
        return;
    }
    if (!address_is_certain) return;
    for (i = 0; i < writer_count; i++) {
        if (!writer_list[i].address_is_certain) {
            writer_list[i].pc = pc;
            writer_list[i].address_is_certain = 1;
            return;
        }
    }
}

static void writer_sort_certain_first(void) {
    unsigned int i;
    for (i = 1; i < writer_count; i++) {
        Writer w = writer_list[i];
        unsigned int j = i;
        while ((j > 0) && (writer_list[j - 1].address_is_certain < w.address_is_certain)) {
            writer_list[j] = writer_list[j - 1];
            j--;
        }
        writer_list[j] = w;
    }
}

static int store_covers_an_offset(unsigned int store_offset, unsigned int size, const unsigned int *offsets,
                                  unsigned int offset_count) {
    unsigned int i;
    for (i = 0; i < offset_count; i++) {
        if ((offsets[i] - store_offset) < size) return 1;
    }
    return 0;
}

void writer_scan(unsigned int target, const unsigned int *struct_offsets, unsigned int offset_count) {
    unsigned int module = 0;
    unsigned int code_start;
    unsigned int code_end;
    unsigned int gp;

    writer_count = 0;
    writer_found = 0;
    target &= WITHOUT_UNCACHED_OR_KERNEL_BITS;

    while (pointer_module_code(module++, &code_start, &code_end, &gp)) {
        unsigned int pc;
        for (pc = code_start; pc + 4 <= code_end; pc += 4) {
            unsigned int w = *((volatile unsigned int *) pc);
            unsigned int size = store_size_or_zero(w);
            unsigned int store_offset;
            unsigned int base;

            if (!size) continue;
            store_offset = (unsigned int) (short) (w & 0xFFFF);

            if (register_value_set_just_before(pc, code_start, gp, rs_of(w), &base)) {
                unsigned int stores_at = (base + store_offset) & WITHOUT_UNCACHED_OR_KERNEL_BITS;
                if ((target - stores_at) < size) writer_keep(pc, 1);
            } else if (offset_count && (store_offset < 0x8000) &&
                       store_covers_an_offset(store_offset, size, struct_offsets, offset_count)) {
                writer_keep(pc, 0);
            }
        }
        if (!(module & 3)) sceKernelDelayThread(1000);
    }
    writer_sort_certain_first();
}
