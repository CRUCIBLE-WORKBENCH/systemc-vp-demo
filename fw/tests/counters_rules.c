// Copyright 2026 Dr. Kalam Silicon Forge
// SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
// Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
// compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
// the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
// applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
// BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
#include "vp_demo.h"

/* CNT-01 to CNT-06: exact CYCLE and INSTRET behaviour on a single-cycle core with no stalls.
 * Back-to-back loads (inline assembly, so the compiler cannot move them) differ by exactly 1. */
static inline void two_loads(uint32_t off_a, uint32_t off_b, uint32_t *a, uint32_t *b)
{
    uint32_t base = CNT_BASE, x, y;
    if (off_a == 0 && off_b == 0)
        __asm__ volatile("lw %0, 0(%2)\n\tlw %1, 0(%2)" : "=&r"(x), "=r"(y) : "r"(base) : "memory");
    else
        __asm__ volatile("lw %0, 0(%2)\n\tlw %1, 8(%2)" : "=&r"(x), "=r"(y) : "r"(base) : "memory");
    *a = x; *b = y;
}

int main(void)
{
    uint32_t a, b;
    two_loads(0, 0, &a, &b);                 /* CYCLE_LO, CYCLE_LO: one clock apart (CORE-01, CNT-01) */
    if (b - a != 1u) return 1;
    two_loads(0, 8, &a, &b);                 /* CYCLE_LO then INSTRET_LO: CYCLE = INSTRET + 0 at all times */
    if (b != a + 1u) return 2;               /* ...both count from the same first instruction (CNT-04) */
    if (CNT_CYCLE_HI != 0 || CNT_INSTRET_HI != 0) return 3;   /* latched HI of a small count is 0 */
    CNT_CYCLE_LO = 0;                        /* read-only: write ignored, no side effect */
    if (CNT_CYCLE_LO < b) return 4;
    return 0;
}
