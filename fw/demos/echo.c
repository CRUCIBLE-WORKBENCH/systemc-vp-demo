// Copyright 2026 Dr. Kalam Silicon Forge
// SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
// Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
// compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
// the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
// applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
// BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
#include "vp_demo.h"

/* echo: copy GPIO inputs [7:4] to GPIO outputs [3:0] (GPIO-01).
 * The board drives the inputs 1, 2, ... 15 and checks the outputs follow; the program ends at 15. */
int main(void)
{
    GPIO_OE = 0x0Fu;                       /* GPIO3..0 are outputs */
    for (;;) {
        uint32_t v = (GPIO_IN >> 4) & 0x0Fu;
        GPIO_OUT = v;
        if (v == 0x0Fu) break;
    }
    for (uint32_t i = 0; i < 100u; i++) { } /* let the board's checker see the last value */
    return 0;
}
