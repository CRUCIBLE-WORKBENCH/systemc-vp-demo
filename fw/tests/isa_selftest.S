/* Copyright 2026 Dr. Kalam Silicon Forge
 * SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
 * Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
 * compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
 * the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
 * applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
 * BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied. */
/* isa_selftest.S - self-checking test of all 37 RV32I instructions (CORE-01 to CORE-08).
 * Ends with EXIT = 0 on pass, or EXIT = the number of the first failing check.
 * This is the quick self-check; the full acceptance is the adapted rv32ui suite plus lockstep (Spec section 11). */
#define SIM_EXIT 0x20000F04
#define DMEM     0x10000000

    .macro RR op, n, a, b, exp
    li gp, \n
    li a1, \a
    li a2, \b
    \op a3, a1, a2
    li a4, \exp
    bne a3, a4, fail
    .endm

    .macro RI op, n, a, imm, exp
    li gp, \n
    li a1, \a
    \op a3, a1, \imm
    li a4, \exp
    bne a3, a4, fail
    .endm

    .macro BR op, n, a, b, taken
    li gp, \n
    li a1, \a
    li a2, \b
    li a3, 0
    \op a1, a2, 1f
    li a3, 1
1:  li a4, (1 - \taken)
    bne a3, a4, fail
    .endm

    .section .text.init
    .globl _start
_start:
    /* register-register (10) */
    RR add,  1, 0x7FFFFFFF, 1, 0x80000000
    RR sub,  2, 0, 1, 0xFFFFFFFF
    RR sll,  3, 1, 35, 8                    /* only shamt[4:0] used (CORE-04) */
    RR slt,  4, 0xFFFFFFFF, 1, 1            /* signed: -1 < 1 */
    RR sltu, 5, 0xFFFFFFFF, 1, 0            /* unsigned */
    RR xor,  6, 0xF0F0F0F0, 0xFF00FF00, 0x0FF00FF0
    RR srl,  7, 0x80000000, 31, 1
    RR sra,  8, 0x80000000, 31, 0xFFFFFFFF  /* copies the sign bit */
    RR or,   9, 0xF0F0F0F0, 0x0F0F0F0F, 0xFFFFFFFF
    RR and, 10, 0xF0F0F0F0, 0xFF00FF00, 0xF000F000
    /* register-immediate (9) */
    RI addi, 11, 5, -6, 0xFFFFFFFF
    RI slti, 12, 0xFFFFFFFE, -1, 1
    RI sltiu,13, 5, -1, 1                   /* immediate sign-extended, then unsigned compare (CORE-05) */
    RI xori, 14, 0x0000FFFF, -1, 0xFFFF0000
    RI ori,  15, 0x00000F00, 0x0FF, 0x00000FFF
    RI andi, 16, 0x12345678, 0x7F0, 0x00000670
    RI slli, 17, 3, 30, 0xC0000000
    RI srli, 18, 0xC0000000, 30, 3
    RI srai, 19, 0xC0000000, 30, 0xFFFFFFFF
    /* upper immediates (2) */
    li gp, 20
    lui a3, 0xABCDE
    li a4, 0xABCDE000
    bne a3, a4, fail
    li gp, 21
1:  auipc a3, 1
    la a4, 1b
    sub a3, a3, a4
    li a4, 0x1000
    bne a3, a4, fail
    /* branches (6), taken and not taken */
    BR beq,  22, 7, 7, 1
    BR beq,  23, 7, 8, 0
    BR bne,  24, 7, 8, 1
    BR blt,  25, 0xFFFFFFFF, 0, 1
    BR bge,  26, 0, 0xFFFFFFFF, 1
    BR bltu, 27, 0, 0xFFFFFFFF, 1
    BR bgeu, 28, 0, 0xFFFFFFFF, 0
    /* jumps (2): rd = pc + 4; JALR clears bit 0 of the target (CORE-06) */
    li gp, 29
    jal a3, 2f
3:  j fail
2:  la a4, 3b
    bne a3, a4, fail
    li gp, 30
    la a1, 4f
    addi a1, a1, 1                          /* odd address: bit 0 is cleared */
    jalr a3, 0(a1)
5:  j fail
4:  la a4, 5b
    bne a3, a4, fail
    /* stores (3) and loads (5): byte enables and extension (CORE-07) */
    li gp, 31
    li t0, DMEM
    li t1, 0x80F17F02
    sw t1, 0(t0)
    lw a3, 0(t0)
    bne a3, t1, fail
    li gp, 32
    lb a3, 3(t0)
    li a4, 0xFFFFFF80
    bne a3, a4, fail
    li gp, 33
    lbu a3, 3(t0)
    li a4, 0x80
    bne a3, a4, fail
    li gp, 34
    lh a3, 2(t0)
    li a4, 0xFFFF80F1
    bne a3, a4, fail
    li gp, 35
    lhu a3, 2(t0)
    li a4, 0x80F1
    bne a3, a4, fail
    li gp, 36
    li t1, 0xAA
    sb t1, 1(t0)                            /* only byte 1 changes */
    lw a3, 0(t0)
    li a4, 0x80F1AA02
    bne a3, a4, fail
    li gp, 37
    li t1, 0x1234
    sh t1, 2(t0)
    lw a3, 0(t0)
    li a4, 0x1234AA02
    bne a3, a4, fail
    /* FENCE is a no-op (CORE-08); x0 stays zero (CORE-02) */
    li gp, 38
    fence
    addi x0, x0, 5
    bne x0, zero, fail
pass:
    li t0, SIM_EXIT
    sw zero, 0(t0)
1:  j 1b
fail:
    li t0, SIM_EXIT
    sw gp, 0(t0)
1:  j 1b
