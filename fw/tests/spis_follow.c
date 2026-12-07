// Copyright 2026 Dr. Kalam Silicon Forge
// SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
// Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
// compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
// the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
// applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
// BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
#include "vp_demo.h"

/* SoC B on the duo board: use the SPI mode that SoC A shows on our GPIO inputs [1:0].
 * A CFG write while selected takes effect at the next chip select (Spec answer 18). Never exits. */
int main(void)
{
    for (;;) {
        uint32_t m = GPIO_IN & 3u;
        SPIS_CFG = (m & 1u ? SPIS_CFG_CPHA : 0u) | (m & 2u ? SPIS_CFG_CPOL : 0u);
    }
}
