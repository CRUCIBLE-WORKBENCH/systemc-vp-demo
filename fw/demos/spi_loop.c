// Copyright 2026 Dr. Kalam Silicon Forge
// SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
// Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
// compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
// the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
// applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
// BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
#include "vp_demo.h"

static void spim_init(uint32_t mode, uint32_t clkdiv)
{
    SPIM_CLKDIV = clkdiv;                          /* sclk = clk / (2 * (clkdiv + 1)) */
    SPIM_CTRL   = SPIM_CTRL_EN | ((mode & 3u) << 1); /* mode = CPOL*2 + CPHA */
}

static void spim_select(uint32_t cs, uint32_t on)
{
    uint32_t c = SPIM_CTRL & ~(SPIM_CTRL_CS_ASSERT | SPIM_CTRL_CS_SEL);
    if (cs) c |= SPIM_CTRL_CS_SEL;
    if (on) c |= SPIM_CTRL_CS_ASSERT;
    SPIM_CTRL = c;
}

static uint32_t spim_xfer(uint32_t tx)
{
    SPIM_TXDATA = tx;
    while (SPIM_STATUS & SPIM_STATUS_BUSY) { }
    return SPIM_RXDATA;                            /* reading clears RX_VALID */
}

/* Write one word into the mailbox of another SystemC VP Demo on chip select 0 */
static void remote_mbox_write(uint32_t reg, uint32_t val)
{
    spim_select(0, 1);
    spim_xfer(SPIS_CMD_WRITE_MBOX);
    spim_xfer(reg);
    for (uint32_t b = 0; b < 32u; b += 8u) spim_xfer(val >> b);  /* least significant byte first */
    spim_select(0, 0);
}

/* Read one word from the mailbox of another SystemC VP Demo: command, register, one dummy byte, 4 data bytes */
static uint32_t remote_mbox_read(uint32_t reg)
{
    uint32_t val = 0;
    spim_select(0, 1);
    spim_xfer(SPIS_CMD_READ_MBOX);
    spim_xfer(reg);
    spim_xfer(0);                                  /* dummy byte (Spec BOOT-05) */
    for (uint32_t b = 0; b < 32u; b += 8u) val |= (spim_xfer(0) & 0xFFu) << b;
    spim_select(0, 0);
    return val;
}

int main(void)
{
    spim_init(0, 3);                               /* mode 0, clk/8: the fastest a SystemC VP Demo slave accepts */
    remote_mbox_write(0, 0xC0FFEEu);
    return (remote_mbox_read(0) == 0xC0FFEEu) ? 0 : 1;
}
