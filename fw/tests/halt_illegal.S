/* Copyright 2026 Dr. Kalam Silicon Forge
 * SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
 * Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
 * compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
 * the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
 * applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
 * BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied. */
/* CORE-09, CORE-12: the all-zero word is illegal; the core halts before any write (run.expect = "halt"). */
    .section .text.init
    .globl _start
_start:
    li    t0, 0x20000000
    li    t1, 0x55
    sw    t1, 4(t0)          /* GPIO OE = 0x55: visible before the halt */
    .word 0x00000000         /* illegal */
    sw    t1, 0(t0)          /* must never execute */
1:  j 1b
