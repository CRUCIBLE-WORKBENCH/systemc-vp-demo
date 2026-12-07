// Copyright 2026 Dr. Kalam Silicon Forge
// SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
// Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
// compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
// the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
// applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
// BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
#include "vp_demo.h"

/* SPI-to-SPI acceptance (SPIS-04): 64 bytes into a SystemC VP Demo mailbox and back, in all four SPI modes.
 * Single board: the SPI master's chip select 0 is wired to this chip's own SPI slave.
 * Duo board: it reaches SoC B, which follows the mode shown on GPIO[1:0] (tests/spis_follow.c). */
static void spim_xfer_wait(void) { while (SPIM_STATUS & SPIM_STATUS_BUSY) { } }

static uint32_t spim_xfer(uint32_t tx)
{
    SPIM_TXDATA = tx;
    spim_xfer_wait();
    return SPIM_RXDATA;
}

static void cs(uint32_t mode, uint32_t on)
{
    SPIM_CTRL = SPIM_CTRL_EN | (mode << 1) | (on ? SPIM_CTRL_CS_ASSERT : 0u);
}

static uint32_t pattern(uint32_t mode, uint32_t i) { return (mode << 28) ^ (0x9E3779B9u + (i << 8) + i); }

int main(void)
{
    GPIO_OE = 0x03u;
    for (uint32_t mode = 0; mode < 4u; mode++) {
        GPIO_OUT = mode;                   /* tell SoC B (duo board) which mode to use */
        SPIS_CFG = (mode & 1u ? SPIS_CFG_CPHA : 0u) | (mode & 2u ? SPIS_CFG_CPOL : 0u);  /* own slave (single board) */
        for (uint32_t d = 0; d < 300u; d++) { }   /* SoC B needs a few hundred cycles to follow */
        SPIM_CLKDIV = 3u;                  /* clk / 8, the fastest a SystemC VP Demo slave accepts */
        cs(mode, 0);                       /* set the idle clock level before selecting */
        cs(mode, 1);
        spim_xfer(SPIS_CMD_WRITE_MBOX);
        spim_xfer(0);
        for (uint32_t i = 0; i < 16u; i++) {
            uint32_t v = pattern(mode, i);
            for (uint32_t b = 0; b < 32u; b += 8u) spim_xfer(v >> b);
        }
        cs(mode, 0);
        cs(mode, 1);
        spim_xfer(SPIS_CMD_READ_MBOX);
        spim_xfer(0);
        spim_xfer(0);                      /* dummy byte (BOOT-05) */
        for (uint32_t i = 0; i < 16u; i++) {
            uint32_t v = 0;
            for (uint32_t b = 0; b < 32u; b += 8u) v |= (spim_xfer(0) & 0xFFu) << b;
            if (v != pattern(mode, i)) return 0x100u + (mode << 4) + i;   /* fail code names mode and word */
        }
        cs(mode, 0);
        SIM_PUTC = '0' + mode;
    }
    SIM_PUTC = '\n';
    return 0;
}
