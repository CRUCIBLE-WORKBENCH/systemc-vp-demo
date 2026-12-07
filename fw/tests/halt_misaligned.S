/* Copyright 2026 Dr. Kalam Silicon Forge
 * SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
 * Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
 * compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
 * the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
 * applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
 * BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied. */
/* CORE-09: a misaligned LW halts before the register write (run.expect = "halt"). */
    .section .text.init
    .globl _start
_start:
    li    t0, 0x10000002
    lw    t1, 0(t0)          /* addr[1:0] = 2: misaligned */
    li    t0, 0x20000F04
    sw    zero, 0(t0)
1:  j 1b
