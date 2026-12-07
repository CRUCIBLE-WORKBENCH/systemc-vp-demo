/* Copyright 2026 Dr. Kalam Silicon Forge
 * SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
 * Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
 * compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
 * the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
 * applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
 * BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied. */
/* crt0.S - SystemC VP Demo startup. Data memory resets to zero (Spec MEM-04), so .bss needs no clearing. */
    .section .text.init
    .globl _start
_start:
    la    sp, __stack_top        /* stack grows down from the top of data memory */
    call  main
    li    t0, 0x20000F04         /* SIM_EXIT: report main's return value */
    sw    a0, 0(t0)
1:  j     1b                     /* on silicon, park here */
