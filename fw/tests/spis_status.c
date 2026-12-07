// Copyright 2026 Dr. Kalam Silicon Forge
// SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
// Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
// compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
// the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
// applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
// BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
#include "vp_demo.h"

/* SPI slave STATUS rules (Spec section 8): SELECTED follows chip select, HOST_WROTE is set by a host
 * mailbox write and cleared only by writing 1, the mailbox is shared both ways, and a core write and a
 * host write to the same word: the host wins. Host = this chip's SPI master on chip select 0. */
static uint32_t xfer(uint32_t tx)
{
    SPIM_TXDATA = tx;
    while (SPIM_STATUS & SPIM_STATUS_BUSY) { }
    return SPIM_RXDATA & 0xFFu;
}
static void sel(uint32_t on) { SPIM_CTRL = SPIM_CTRL_EN | (on ? SPIM_CTRL_CS_ASSERT : 0u); }

int main(void)
{
    SPIM_CLKDIV = 3u;
    sel(0);
    if (SPIS_STATUS != 0u) return 1;                         /* reset: nothing selected, nothing written */
    SPIS_STATUS = SPIS_STATUS_SELECTED;                      /* read-only bit: no effect */
    if (SPIS_STATUS != 0u) return 2;

    sel(1);
    for (volatile int i = 0; i < 2; i++) { }                 /* chip select passes a 2-flop synchroniser */
    if (!(SPIS_STATUS & SPIS_STATUS_SELECTED)) return 3;
    xfer(SPIS_CMD_READ_MBOX); xfer(0); xfer(0); xfer(0);    /* a read does not set HOST_WROTE */
    sel(0);
    for (volatile int i = 0; i < 2; i++) { }
    if (SPIS_STATUS != 0u) return 4;

    sel(1);
    xfer(SPIS_CMD_WRITE_MBOX); xfer(5u);
    xfer(0x11u); xfer(0x22u); xfer(0x33u); xfer(0x44u);
    sel(0);
    if (!(SPIS_STATUS & SPIS_STATUS_HOST_WROTE)) return 5;
    if (SPIS_MBOX(5) != 0x44332211u) return 6;
    SPIS_STATUS = 0u;                                        /* writing 0 does not clear it */
    if (!(SPIS_STATUS & SPIS_STATUS_HOST_WROTE)) return 7;
    SPIS_STATUS = SPIS_STATUS_HOST_WROTE;                    /* write 1 to clear */
    if (SPIS_STATUS & SPIS_STATUS_HOST_WROTE) return 8;

    SPIS_MBOX(6) = 0xCAFEF00Du;                              /* core -> host */
    sel(1);
    xfer(SPIS_CMD_READ_MBOX); xfer(6u); xfer(0);
    uint32_t v = 0;
    for (uint32_t b = 0; b < 32u; b += 8u) v |= xfer(0) << b;
    sel(0);
    if (v != 0xCAFEF00Du) return 9;
    if (SPIS_STATUS & SPIS_STATUS_HOST_WROTE) return 10;
    return 0;
}
