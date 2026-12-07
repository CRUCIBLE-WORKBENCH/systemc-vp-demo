// Copyright 2026 Dr. Kalam Silicon Forge
// SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
// Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
// compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
// the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
// applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
// BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
#include "vp_demo.h"

/* MAP-02, MAP-06, MAP-07 and section 3 access rules: unmapped and register-less addresses read 0 and
 * ignore stores without halting; write-only registers read 0; read-only registers ignore writes. */
#define RD(a) REG32(a)
int main(void)
{
    RD(0x30000000u) = 0x1234u;                   /* unmapped region */
    if (RD(0x30000000u) != 0) return 1;
    if (RD(0x20000600u) != 0) return 2;          /* unused peripheral window */
    if (RD(GPIO_BASE + 0x18u) != 0) return 3;    /* register-less offset (MAP-06) */
    if (RD(I2CS_BASE + 0x28u) != 0) return 4;
    if (RD(0x00000000u) != 0) return 5;          /* instruction memory is not on the KSB (MAP-07) */
    RD(0x00000010u) = 0xFFFFFFFFu;               /* store ignored: the program keeps running */
    if (SPIM_TXDATA != 0) return 6;              /* write-only reads 0 */
    if (I2CM_CMD != 0) return 7;
    GPIO_IN = 0xFFu;                             /* read-only: ignored */
    if (GPIO_IN != 0) return 8;
    GPIO_OUT = 0x1FFu;                           /* unused bits read 0 */
    if (GPIO_OUT != 0xFFu) return 9;
    SPIM_CLKDIV = 0x1234u;                       /* CLKDIV is 8 bits */
    if (SPIM_CLKDIV != 0x34u) return 10;
    if (SPIM_CTRL != 0 || I2CM_PRESC != 62u || I2CS_ADDR != 0x42u) return 11;   /* reset values (RST-03) */
    REG32(DMEM_BASE + DMEM_BYTES + 0x10u) = 0xA5A5u;                            /* DMEM aliases in its window */
    if (REG32(DMEM_BASE + 0x10u) != 0xA5A5u) return 12;
    return 0;
}
