#include "cpu_common.h"

/* 每个阶段通过 CPU 结构体中的暂存值传递数据。请补全以下六个阶段。 */
void fetch(CPU *cpu)
{
    uint64_t byte0 = read_mem(cpu, cpu->pc, 1);
    if (cpu->stat != AOK) return;
    cpu->icode = (int)(byte0 >> 4);
    cpu->ifun = (int)(byte0 & 15);

    cpu->rA = cpu->rB = RNONE;
    cpu->valC = 0;
    if (cpu->icode > I_POPQ) {
        cpu->stat = INS;
        return;
    }
    switch (cpu->icode) {
        case I_RRMOVQ:
        case I_JMP:
            if (cpu->ifun > 6) cpu->stat = INS;
            break;
        case I_ALU:
            if (cpu->ifun > 3) cpu->stat = INS;
            break;
        default:
            if (cpu->ifun != 0) cpu->stat = INS;
            break;
    }
    if (cpu->stat != AOK) return;
    if (cpu->icode == I_HALT) {
        cpu->stat = HLT;
        return;
    }
    int need_reg = cpu->icode == I_RRMOVQ || cpu->icode == I_IRMOVQ ||
                   cpu->icode == I_RMMOVQ || cpu->icode == I_MRMOVQ ||
                   cpu->icode == I_ALU || cpu->icode == I_PUSHQ ||
                   cpu->icode == I_POPQ;
    int need_valc = cpu->icode == I_IRMOVQ || cpu->icode == I_RMMOVQ ||
                    cpu->icode == I_MRMOVQ || cpu->icode == I_JMP ||
                    cpu->icode == I_CALL;
    uint64_t offset = 1;
    if(need_reg){
        uint64_t reg_byte = read_mem(cpu, cpu->pc + offset, 1);
        if (cpu->stat != AOK) return;
        cpu->rA = (int)(reg_byte >> 4);
        cpu->rB = (int)(reg_byte & 15);
        int reg_ok;
        if (cpu->icode == I_IRMOVQ) {
            reg_ok = cpu->rA == RNONE && cpu->rB != RNONE;
        } else if (cpu->icode == I_PUSHQ || cpu->icode == I_POPQ) {
            reg_ok = cpu->rA != RNONE && cpu->rB == RNONE;
        } else {
            reg_ok = cpu->rA != RNONE && cpu->rB != RNONE;
        }
        if (!reg_ok) {
            cpu->stat = INS;
            return;
        }
        offset++;
    }
    if (need_valc) {
        cpu->valC = read_mem(cpu, cpu->pc + offset, 8);
        if (cpu->stat != AOK) return;
        offset += 8;
    }
    cpu->valP = cpu->pc + offset;
}

void decode(CPU *cpu)
{

    cpu->valA = 0;
    cpu->valB = 0;
    switch (cpu->icode) {
        case I_RRMOVQ:
            cpu->valA = cpu->reg[cpu->rA];
            break;
        case I_RMMOVQ:
        case I_ALU:
            cpu->valA = cpu->reg[cpu->rA];
            cpu->valB = cpu->reg[cpu->rB];
            break;
        case I_MRMOVQ:
            cpu->valB = cpu->reg[cpu->rB];
            break;
        case I_PUSHQ:
            cpu->valA = cpu->reg[cpu->rA];
            cpu->valB = cpu->reg[RSP];
            break;
        case I_CALL:
            cpu->valB = cpu->reg[RSP];
            break;
        case I_RET:
        case I_POPQ:
            cpu->valA = cpu->reg[RSP];
            cpu->valB = cpu->reg[RSP];
            break;
        default:
            break;
    }
}

void execute(CPU *cpu)
{

    cpu->valE = 0;
    cpu->cnd = 0;

    switch (cpu->icode) {
        case I_RRMOVQ:
            cpu->valE = cpu->valA;
            cpu->cnd = check_cond(cpu, cpu->ifun);
            break;
        case I_IRMOVQ:
            cpu->valE = cpu->valC;
            break;
        case I_RMMOVQ:
        case I_MRMOVQ:
            cpu->valE = cpu->valB + cpu->valC;
            break;
        case I_ALU: {
            uint64_t a = cpu->valA;
            uint64_t b = cpu->valB;
            switch (cpu->ifun) {
                case 0:
                    cpu->valE = b + a;
                    cpu->of = (int)((~(b ^ a) & (b ^ cpu->valE)) >> 63);
                    break;
                case 1:
                    cpu->valE = b - a;
                    cpu->of = (int)(((b ^ a) & (b ^ cpu->valE)) >> 63);
                    break;
                case 2:
                    cpu->valE = b & a;
                    cpu->of = 0;
                    break;
                case 3:
                    cpu->valE = b ^ a;
                    cpu->of = 0;
                    break;
            }
            cpu->zf = cpu->valE == 0;
            cpu->sf = (int)(cpu->valE >> 63);
            break;
        }
    case I_JMP:
        cpu->cnd = check_cond(cpu, cpu->ifun);
        break;
    case I_CALL:
    case I_PUSHQ:
        cpu->valE = cpu->valB - 8;
        break;
    case I_RET:
    case I_POPQ:
        cpu->valE = cpu->valB + 8;
        break;
    default:
        break;
    }
}

void memory_stage(CPU *cpu)
{

    cpu->valM = 0;
    switch (cpu->icode) {
        case I_RMMOVQ:
        case I_PUSHQ:
            write_mem(cpu, cpu->valE, 8, cpu->valA);
            break;
        case I_MRMOVQ:
            cpu->valM = read_mem(cpu, cpu->valE, 8);
            break;
        case I_RET:
        case I_POPQ:
            cpu->valM = read_mem(cpu, cpu->valA, 8);
            break;
        case I_CALL:
            write_mem(cpu, cpu->valE, 8, cpu->valP);
            break;
        default:
            break;
    }
}

void write_back(CPU *cpu)
{

    int dstE = RNONE;
    int dstM = RNONE;
    switch (cpu->icode) {
        case I_RRMOVQ:
            dstE = cpu->cnd ? cpu->rB : RNONE;
            break;
        case I_IRMOVQ:
        case I_ALU:
            dstE = cpu->rB;
            break;
        case I_MRMOVQ:
            dstM = cpu->rA;
            break;
        case I_CALL:
        case I_RET:
        case I_PUSHQ:
            dstE = RSP;
            break;
        case I_POPQ:
            dstE = RSP;
            dstM = cpu->rA;
            break;
        default:
            break;
    }
    if (dstE != RNONE) cpu->reg[dstE] = cpu->valE;
    if (dstM != RNONE) cpu->reg[dstM] = cpu->valM;
}

void update_pc(CPU *cpu)
{

    switch (cpu->icode) {
        case I_CALL:
            cpu->pc = cpu->valC;
            break;
        case I_JMP:
            cpu->pc = cpu->cnd ? cpu->valC : cpu->valP;
            break;
        case I_RET:
            cpu->pc = cpu->valM;
            break;
        default:
            cpu->pc = cpu->valP;
            break;
    }
}
