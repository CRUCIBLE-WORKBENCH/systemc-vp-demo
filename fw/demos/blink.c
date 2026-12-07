// Copyright 2026 Dr. Kalam Silicon Forge
// SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
// Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
// compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
// the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
// applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
// BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
#include "vp_demo.h"

#define BLINKS 4u
#define HALF_PERIOD_CYCLES 1000u   /* short for simulation; 12500000u = 0.5 s at 25 MHz */

static void delay_cycles(uint32_t n)
{
    uint32_t start = CNT_CYCLE_LO;
    while ((CNT_CYCLE_LO - start) < n) { }
}

int main(void)
{
    GPIO_OE = 0x01u;                      /* GPIO0 is an output */
    for (uint32_t i = 0; i < 2u * BLINKS; i++) {
        GPIO_OUT_TGL = 0x01u;             /* toggle the LED */
        delay_cycles(HALF_PERIOD_CYCLES);
    }
    return 0;                             /* crt0 reports 0 = pass */
}
