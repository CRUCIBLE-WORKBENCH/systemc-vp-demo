// Copyright 2026 Dr. Kalam Silicon Forge
// SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
// Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
// compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
// the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
// applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
// BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
#include "vp_demo.h"

/* SPI master register rules (Spec section 8): reset values, EN = 0, BUSY rules, chip-select choice,
 * transfer length, RX_VALID, and LSB-first order in both directions through this chip's own SPI slave.
 * Single board: chip select 0 is wired to this chip's SPI slave; chip select 1 reaches nobody (MISO = 0).
 * Each failure returns its own code, so the report names the rule that broke. */
static uint8_t rev8(uint32_t b)                 /* bit-reverse a byte: what an MSB-first slave sees */
{
    uint32_t r = 0;
    for (uint32_t i = 0; i < 8u; i++) r |= ((b >> i) & 1u) << (7u - i);
    return (uint8_t)r;
}

static uint32_t xfer(uint32_t tx)
{
    SPIM_TXDATA = tx;
    while (SPIM_STATUS & SPIM_STATUS_BUSY) { }
    return SPIM_RXDATA & 0xFFu;
}

int main(void)
{
    /* 1. reset values */
    if (SPIM_CTRL != 0u || SPIM_CLKDIV != 3u || SPIM_STATUS != 0u || SPIM_RXDATA != 0u) return 1;

    /* 2. EN = 0: a TXDATA write is ignored (SPIM-05) */
    SPIM_TXDATA = 0x55u;
    if (SPIM_STATUS & SPIM_STATUS_BUSY) return 2;

    /* 3. BUSY rules, on chip select 1 (nobody there) */
    const uint32_t ctrl = SPIM_CTRL_EN | SPIM_CTRL_CS_ASSERT | SPIM_CTRL_CS_SEL;
    SPIM_CLKDIV = 0u;                           /* clk / 2: a transfer takes 16 clocks */
    SPIM_CTRL = ctrl;
    uint32_t t0 = CNT_CYCLE_LO;
    SPIM_TXDATA = 0xA5u;
    if (!(SPIM_STATUS & SPIM_STATUS_BUSY)) return 3;       /* BUSY from the next instruction (SPIM-02) */
    SPIM_CTRL = 0u;                             /* SPIM-03: ignored while BUSY */
    SPIM_CLKDIV = 7u;
    SPIM_TXDATA = 0x11u;                        /* ignored too: no second transfer */
    if (SPIS_STATUS & SPIS_STATUS_SELECTED) return 4;      /* CS_SEL = 1 must not select CS0 (SPIM-04) */
    while (SPIM_STATUS & SPIM_STATUS_BUSY) { }
    uint32_t t = CNT_CYCLE_LO - t0;
    if (t < 16u || t > 40u) return 5;           /* 16 x (CLKDIV + 1) plus the polling loop (SPIM-06) */
    if (SPIM_CTRL != ctrl || SPIM_CLKDIV != 0u) return 6;
    if (!(SPIM_STATUS & SPIM_STATUS_RX_VALID)) return 7;
    if (SPIM_RXDATA != 0u) return 8;            /* MISO is 0 when nobody drives it */
    if (SPIM_STATUS & SPIM_STATUS_RX_VALID) return 9;      /* reading RXDATA cleared RX_VALID (SPIM-07) */
    if (SPIM_STATUS & SPIM_STATUS_BUSY) return 10;         /* the ignored TXDATA started nothing */

    /* 4. LSB first (SPIM-01), mode 0 and mode 3, through the SPI slave (which is always MSB first) */
    for (uint32_t mode = 0; mode < 4u; mode += 3u) {
        SPIS_CFG = mode;                                        /* CPHA = bit 0, CPOL = bit 1 */
        SPIM_CLKDIV = 3u;                                       /* the fastest the slave accepts */
        const uint32_t c = SPIM_CTRL_EN | SPIM_CTRL_LSB_FIRST | (mode << 1);
        SPIM_CTRL = c;                                          /* idle level first, then select */
        SPIM_CTRL = c | SPIM_CTRL_CS_ASSERT;
        xfer(rev8(SPIS_CMD_WRITE_MBOX));
        xfer(rev8(2u));                                         /* mailbox word 2 */
        xfer(rev8(0x5Au)); xfer(rev8(0xC3u)); xfer(rev8(0x01u)); xfer(rev8(0x80u));
        SPIM_CTRL = c;
        if (SPIS_MBOX(2) != 0x8001C35Au) return 0x20u + mode;  /* the slave saw the right bits */
        SPIS_MBOX(3) = 0x12345678u + mode;
        SPIM_CTRL = c | SPIM_CTRL_CS_ASSERT;
        xfer(rev8(SPIS_CMD_READ_MBOX));
        xfer(rev8(3u));
        xfer(0);                                                /* dummy byte */
        uint32_t v = 0;
        for (uint32_t b = 0; b < 32u; b += 8u) v |= (uint32_t)rev8(xfer(0)) << b;
        SPIM_CTRL = c;
        if (v != 0x12345678u + mode) return 0x30u + mode;       /* received LSB first */
    }
    SPIS_CFG = 0u;
    return 0;
}
