// Copyright 2026 Dr. Kalam Silicon Forge
// SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
// Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
// compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
// the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
// applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
// BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
#include "vp_demo.h"

static uint64_t read_cycles(void)
{
    uint32_t lo = CNT_CYCLE_LO;    /* this read latches the high half */
    uint32_t hi = CNT_CYCLE_HI;
    return ((uint64_t)hi << 32) | lo;
}

static void sim_puthex(uint32_t v)
{
    for (int s = 28; s >= 0; s -= 4) {
        uint32_t d = (v >> s) & 0xFu;
        SIM_PUTC = (d < 10u) ? ('0' + d) : ('a' + d - 10u);
    }
    SIM_PUTC = '\n';
}

int main(void)
{
    uint64_t t0 = read_cycles();
    uint64_t t1 = read_cycles();
    sim_puthex((uint32_t)(t1 - t0));   /* cycles between the two reads */
    return (t1 > t0) ? 0 : 1;
}
