#include "cpu_common.h"

void fetch(CPU *cpu)
{
    uint64_t byte0 = read_mem(cpu, cpu->pc, 1);
    if (cpu->stat != AOK) return;
    cpu->icode = (int)(byte0 >> 4);
    cpu->ifun  = (int)(byte0 & 0x0F); 
    cpu->rA = cpu->rB = RNONE;
    cpu->valC = 0;
    uint64_t len = 1;
    int fn_max = 0;
    switch (cpu->icode) {
    case I_HALT:   len = 1;              break;
    case I_NOP:    len = 1;              break;
    case I_RET:    len = 1;              break;
    case I_RRMOVQ: len = 2;  fn_max = 6; break;
    case I_IRMOVQ: len = 10;             break;
    case I_RMMOVQ: len = 10;             break;
    case I_MRMOVQ: len = 10;             break;
    case I_ALU:    len = 2;  fn_max = 3; break;
    case I_JMP:    len = 9;  fn_max = 6; break;
    case I_CALL:   len = 9;              break;
    case I_PUSHQ:  len = 2;              break;
    case I_POPQ:   len = 2;              break;
    default:
        cpu->stat = INS;
        return;
    }
    if (cpu->ifun > fn_max) { cpu->stat = INS; return; }
    if (cpu->icode == I_HALT) { cpu->stat = HLT; return; }
    switch (cpu->icode) {
    case I_RRMOVQ: case I_IRMOVQ: case I_RMMOVQ:
    case I_MRMOVQ: case I_ALU:
    case I_PUSHQ:  case I_POPQ: {
        uint64_t byte1 = read_mem(cpu, cpu->pc + 1, 1);
        if (cpu->stat != AOK) return;
        cpu->rA = (int)(byte1 >> 4);
        cpu->rB = (int)(byte1 & 0x0F);
        break;
    }
    default: break;
    }
    switch (cpu->icode) {
    case I_JMP: case I_CALL:
        cpu->valC = read_mem(cpu, cpu->pc + 1, 8);
        break;
    case I_IRMOVQ: case I_RMMOVQ: case I_MRMOVQ:
        cpu->valC = read_mem(cpu, cpu->pc + 2, 8);
        break;
    default: break;
    }
    if (cpu->stat != AOK) return;
    cpu->valP = cpu->pc + len;
}


void decode(CPU *cpu)
{
    int srcA = RNONE, srcB = RNONE;
    switch (cpu->icode) {
    case I_RRMOVQ: case I_RMMOVQ: case I_ALU:
        srcA = cpu->rA;  srcB = cpu->rB;   break;
    case I_MRMOVQ:
        srcB = cpu->rB;                    break;
    case I_PUSHQ:
        srcA = cpu->rA;  srcB = RSP;       break;
    case I_POPQ: case I_RET: case I_CALL:
        srcA = RSP;      srcB = RSP;       break;
    default: break;
    }
    cpu->valA = cpu->reg[srcA];
    cpu->valB = cpu->reg[srcB];
}

void execute(CPU *cpu)
{
    uint64_t aluA = 0, aluB = 0, valE = 0;
    int alufun = 0, set_cc = 0;
    switch (cpu->icode) {
    case I_RRMOVQ:
        aluA = cpu->valA;                          break;
    case I_ALU:
        aluA = cpu->valA;  aluB = cpu->valB;
        alufun = cpu->ifun;  set_cc = 1;           break;
    case I_IRMOVQ:
        aluA = cpu->valC;                          break;
    case I_RMMOVQ: case I_MRMOVQ:
        aluA = cpu->valC;  aluB = cpu->valB;       break;
    case I_CALL: case I_PUSHQ:
        aluA = (uint64_t)-8;  aluB = cpu->valB;    break;
    case I_RET: case I_POPQ:
        aluA = 8;             aluB = cpu->valB;    break;
    default: break;
    }
    switch (alufun) {
    case 0: valE = aluB + aluA; break;
    case 1: valE = aluB - aluA; break;
    case 2: valE = aluB & aluA; break;
    case 3: valE = aluB ^ aluA; break;
    }
    cpu->valE = valE;
    if (set_cc) {
        cpu->zf = (valE == 0);
        cpu->sf = (int)(valE >> 63);
        if (alufun == 0)
            cpu->of = (int)((~(aluA ^ aluB) & (aluB ^ valE)) >> 63);
        else if (alufun == 1)
            cpu->of = (int)(((aluA ^ aluB) & (aluB ^ valE)) >> 63);
        else
            cpu->of = 0;
    }
    if (cpu->icode == I_RRMOVQ || cpu->icode == I_JMP)
        cpu->cnd = check_cond(cpu, cpu->ifun);
    else
        cpu->cnd = 0;
}

void memory_stage(CPU *cpu)
{
    switch (cpu->icode) {
    case I_RMMOVQ:
        write_mem(cpu, cpu->valE, 8, cpu->valA);   break;
    case I_PUSHQ:
        write_mem(cpu, cpu->valE, 8, cpu->valA);   break;
    case I_CALL:
        write_mem(cpu, cpu->valE, 8, cpu->valP);   break;
    case I_MRMOVQ:
        cpu->valM = read_mem(cpu, cpu->valE, 8);   break;
    case I_POPQ:
    case I_RET:
        cpu->valM = read_mem(cpu, cpu->valA, 8);   break;
    default: break;
    }
}

void write_back(CPU *cpu)
{
    int dstE = RNONE, dstM = RNONE;
    switch (cpu->icode) {
    case I_RRMOVQ:
        dstE = cpu->cnd ? cpu->rB : RNONE;         break;
    case I_IRMOVQ:
        dstE = cpu->rB;                            break;
    case I_ALU:
        dstE = cpu->rB;                            break;
    case I_MRMOVQ:
        dstM = cpu->rA;                            break;
    case I_PUSHQ: case I_CALL: case I_RET:
        dstE = RSP;                                break;
    case I_POPQ:
        dstE = RSP;  dstM = cpu->rA;               break;
    default: break;
    }
    if (dstE != RNONE) cpu->reg[dstE] = cpu->valE;
    if (dstM != RNONE) cpu->reg[dstM] = cpu->valM;
}

void update_pc(CPU *cpu)
{
    switch (cpu->icode) {
    case I_JMP:
        cpu->pc = cpu->cnd ? cpu->valC : cpu->valP;   break;
    case I_CALL:
        cpu->pc = cpu->valC;                          break;
    case I_RET: 
        cpu->pc = cpu->valM;                          break;
    case I_HALT:                         
        break;
    default:
        cpu->pc = cpu->valP;                          break;
    }
}
