#include <stdio.h>
#include <string.h>

#include "common.h"
#include "mips.h"

/*
 * MIPS instruction layouts. Register fields are 5 bits wide, counted from bit 25 down.
 *   R-type: opcode(6) rs(5) rt(5) rd(5) shamt(5) funct(6)
 *   I-type: opcode(6) rs(5) rt(5) imm(16)
 *   J-type: opcode(6) target(26)
 * A jump target is shown as target << 2 only, because the top 4 bits of the PC are not known here.
 */
#define S 0
#define T 1
#define D 2
#define SHAMT 3

static unsigned char mips_num[16];
static unsigned char *mips_register_array[] = {"zero", "at", "v0", "v1", "a0", "a1", "a2", "a3", "t0", "t1", "t2", "t3", "t4", "t5", "t6", "t7", "s0", "s1", "s2", "s3", "s4", "s5", "s6", "s7", "t8", "t9", "k0", "k1", "gp", "sp", "s8", "ra"};

static unsigned int mips_field(unsigned int opcode, unsigned char field) {
    unsigned int field_shift = 6 + (5 * (3 - field));
    return (opcode >> field_shift) & 0x1F;
}

static unsigned int mips_primary_opcode(unsigned int opcode) {
    return (opcode & 0xFC000000) >> 26;
}

static unsigned int mips_funct(unsigned int opcode) {
    return opcode & 0x3F;
}

static unsigned int mips_regimm_code(unsigned int opcode) {
    return (opcode & 0x1F0000) >> 16;
}

static void mips_register(unsigned int opcode, unsigned char field, unsigned char comma_after) {
    strcat(buffer, mips_register_array[mips_field(opcode, field)]);

    if (comma_after) strcat(buffer, ", ");
}

static void mips_shift_amount(unsigned int opcode) {
    snprintf(mips_num, sizeof(mips_num), "$%X", mips_field(opcode, SHAMT));
    strcat(buffer, mips_num);
}

static void mips_imm16(unsigned int opcode) {
    snprintf(mips_num, sizeof(mips_num), "$%04X", opcode & 0xFFFF);
    strcat(buffer, mips_num);
}

static void mips_jump_target(unsigned int opcode) {
    snprintf(mips_num, sizeof(mips_num), "$%08X", (opcode & 0x3FFFFFF) << 2);
    strcat(buffer, mips_num);
}

void mips_decode(unsigned int opcode) {
    switch (mips_primary_opcode(opcode)) {
        case 0x00:
            switch (mips_funct(opcode)) {
                case 0x00:
                    if (opcode == 0) {
                        snprintf(buffer, sizeof(buffer), "nop      ");
                    } else {
                        snprintf(buffer, sizeof(buffer), "sll      ");
                        mips_register(opcode, D, 1);
                        mips_register(opcode, T, 1);
                        mips_shift_amount(opcode);
                    }
                    break;

                case 0x02:
                    snprintf(buffer, sizeof(buffer), "srl      ");
                    mips_register(opcode, D, 1);
                    mips_register(opcode, T, 1);
                    mips_shift_amount(opcode);
                    break;

                case 0x03:
                    snprintf(buffer, sizeof(buffer), "sra      ");
                    mips_register(opcode, D, 1);
                    mips_register(opcode, T, 1);
                    mips_shift_amount(opcode);
                    break;

                case 0x04:
                    snprintf(buffer, sizeof(buffer), "sllv     ");
                    mips_register(opcode, D, 1);
                    mips_register(opcode, T, 1);
                    mips_register(opcode, S, 0);
                    break;

                case 0x06:
                    snprintf(buffer, sizeof(buffer), "srlv     ");
                    mips_register(opcode, D, 1);
                    mips_register(opcode, T, 1);
                    mips_register(opcode, S, 0);
                    break;

                case 0x08:
                    snprintf(buffer, sizeof(buffer), "jr       ");
                    mips_register(opcode, S, 0);
                    break;

                case 0x0C:
                    snprintf(buffer, sizeof(buffer), "syscall  ");
                    break;

                case 0x10:
                    snprintf(buffer, sizeof(buffer), "mfhi     ");
                    mips_register(opcode, D, 0);
                    break;

                case 0x12:
                    snprintf(buffer, sizeof(buffer), "mflo     ");
                    mips_register(opcode, D, 0);
                    break;

                case 0x18:
                    snprintf(buffer, sizeof(buffer), "mult     ");
                    mips_register(opcode, S, 1);
                    mips_register(opcode, T, 0);
                    break;

                case 0x19:
                    snprintf(buffer, sizeof(buffer), "multu    ");
                    mips_register(opcode, S, 1);
                    mips_register(opcode, T, 0);
                    break;

                case 0x1A:
                    snprintf(buffer, sizeof(buffer), "div      ");
                    mips_register(opcode, S, 1);
                    mips_register(opcode, T, 0);
                    break;

                case 0x1B:
                    snprintf(buffer, sizeof(buffer), "divu     ");
                    mips_register(opcode, S, 1);
                    mips_register(opcode, T, 0);
                    break;

                case 0x20:
                    snprintf(buffer, sizeof(buffer), "add      ");
                    mips_register(opcode, D, 1);
                    mips_register(opcode, S, 1);
                    mips_register(opcode, T, 0);
                    break;

                case 0x21:
                    snprintf(buffer, sizeof(buffer), "addu     ");
                    mips_register(opcode, D, 1);
                    mips_register(opcode, S, 1);
                    mips_register(opcode, T, 0);
                    break;

                case 0x22:
                    snprintf(buffer, sizeof(buffer), "sub      ");
                    mips_register(opcode, D, 1);
                    mips_register(opcode, S, 1);
                    mips_register(opcode, T, 0);
                    break;

                case 0x23:
                    snprintf(buffer, sizeof(buffer), "subu     ");
                    mips_register(opcode, D, 1);
                    mips_register(opcode, S, 1);
                    mips_register(opcode, T, 0);
                    break;

                case 0x24:
                    snprintf(buffer, sizeof(buffer), "and      ");
                    mips_register(opcode, D, 1);
                    mips_register(opcode, S, 1);
                    mips_register(opcode, T, 0);
                    break;

                case 0x25:
                    snprintf(buffer, sizeof(buffer), "or       ");
                    mips_register(opcode, D, 1);
                    mips_register(opcode, S, 1);
                    mips_register(opcode, T, 0);
                    break;

                case 0x26:
                    snprintf(buffer, sizeof(buffer), "xor      ");
                    mips_register(opcode, D, 1);
                    mips_register(opcode, S, 1);
                    mips_register(opcode, T, 0);
                    break;

                case 0x2A:
                    snprintf(buffer, sizeof(buffer), "slt      ");
                    mips_register(opcode, D, 1);
                    mips_register(opcode, S, 1);
                    mips_register(opcode, T, 0);
                    break;

                case 0x2B:
                    snprintf(buffer, sizeof(buffer), "sltu     ");
                    mips_register(opcode, D, 1);
                    mips_register(opcode, S, 1);
                    mips_register(opcode, T, 0);
                    break;
                default:
                    snprintf(buffer, sizeof(buffer), "???      ");
            }
            break;

        case 0x01:
            switch (mips_regimm_code(opcode)) {
                case 0x00:
                    snprintf(buffer, sizeof(buffer), "bltz     ");
                    mips_register(opcode, S, 1);
                    mips_imm16(opcode);
                    break;

                case 0x01:
                    snprintf(buffer, sizeof(buffer), "bgez     ");
                    mips_register(opcode, S, 1);
                    mips_imm16(opcode);
                    break;
                case 0x10:
                    snprintf(buffer, sizeof(buffer), "bltzal   ");
                    mips_register(opcode, S, 1);
                    mips_imm16(opcode);
                    break;

                case 0x11:
                    snprintf(buffer, sizeof(buffer), "bgezal   ");
                    mips_register(opcode, S, 1);
                    mips_imm16(opcode);
                    break;
                default:
                    snprintf(buffer, sizeof(buffer), "???      ");
            }
            break;

        case 0x02:
            snprintf(buffer, sizeof(buffer), "j        ");
            mips_jump_target(opcode);
            break;

        case 0x03:
            snprintf(buffer, sizeof(buffer), "jal      ");
            mips_jump_target(opcode);
            break;

        case 0x04:
            snprintf(buffer, sizeof(buffer), "beq      ");
            mips_register(opcode, S, 1);
            mips_register(opcode, T, 1);
            mips_imm16(opcode);
            break;

        case 0x05:
            snprintf(buffer, sizeof(buffer), "bne      ");
            mips_register(opcode, S, 1);
            mips_register(opcode, T, 1);
            mips_imm16(opcode);
            break;

        case 0x06:
            snprintf(buffer, sizeof(buffer), "blez     ");
            mips_register(opcode, S, 1);
            mips_imm16(opcode);
            break;

        case 0x07:
            snprintf(buffer, sizeof(buffer), "bgtz     ");
            mips_register(opcode, S, 1);
            mips_imm16(opcode);
            break;

        case 0x08:
            snprintf(buffer, sizeof(buffer), "addi     ");
            mips_register(opcode, T, 1);
            mips_register(opcode, S, 1);
            mips_imm16(opcode);
            break;

        case 0x09:
            snprintf(buffer, sizeof(buffer), "addiu    ");
            mips_register(opcode, T, 1);
            mips_register(opcode, S, 1);
            mips_imm16(opcode);
            break;

        case 0x0A:
            snprintf(buffer, sizeof(buffer), "slti     ");
            mips_register(opcode, T, 1);
            mips_register(opcode, S, 1);
            mips_imm16(opcode);
            break;

        case 0x0B:
            snprintf(buffer, sizeof(buffer), "sltiu    ");
            mips_register(opcode, T, 1);
            mips_register(opcode, S, 1);
            mips_imm16(opcode);
            break;

        case 0x0C:
            snprintf(buffer, sizeof(buffer), "andi     ");
            mips_register(opcode, T, 1);
            mips_register(opcode, S, 1);
            mips_imm16(opcode);
            break;

        case 0x0D:
            snprintf(buffer, sizeof(buffer), "ori      ");
            mips_register(opcode, T, 1);
            mips_register(opcode, S, 1);
            mips_imm16(opcode);
            break;

        case 0x0E:
            snprintf(buffer, sizeof(buffer), "xori     ");
            mips_register(opcode, T, 1);
            mips_register(opcode, S, 1);
            mips_imm16(opcode);
            break;

        case 0x0F:
            snprintf(buffer, sizeof(buffer), "lui      ");
            mips_register(opcode, T, 1);
            mips_imm16(opcode);
            break;

        case 0x20:
            snprintf(buffer, sizeof(buffer), "lb       ");
            mips_register(opcode, T, 1);
            mips_imm16(opcode);
            strcat(buffer, "(");
            mips_register(opcode, S, 0);
            strcat(buffer, ")");
            break;

        case 0x23:
            snprintf(buffer, sizeof(buffer), "lw       ");
            mips_register(opcode, T, 1);
            mips_imm16(opcode);
            strcat(buffer, "(");
            mips_register(opcode, S, 0);
            strcat(buffer, ")");
            break;

        case 0x28:
            snprintf(buffer, sizeof(buffer), "sb       ");
            mips_register(opcode, T, 1);
            mips_imm16(opcode);
            strcat(buffer, "(");
            mips_register(opcode, S, 0);
            strcat(buffer, ")");
            break;

        case 0x2B:
            snprintf(buffer, sizeof(buffer), "sw       ");
            mips_register(opcode, T, 1);
            mips_imm16(opcode);
            strcat(buffer, "(");
            mips_register(opcode, S, 0);
            strcat(buffer, ")");
            break;

        default:
            snprintf(buffer, sizeof(buffer), "???      ");
    }
}
