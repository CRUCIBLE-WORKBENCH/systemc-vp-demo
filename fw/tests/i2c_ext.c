// Copyright 2026 Dr. Kalam Silicon Forge
// SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
// Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
// compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
// the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
// applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
// BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
#include "vp_demo.h"

/* I2C acceptance on the single board: the external 16-register device at 0x50 (with clock stretching
 * when board.i2c_stretch > 0), NACK on an absent address (I2CM-03), and the chip's own slave at 0x42. */
static uint32_t cmd(uint32_t c)
{
    I2CM_CMD = c;
    while (I2CM_STATUS & I2CM_STATUS_BUSY) { }
    return I2CM_STATUS & I2CM_STATUS_ACK_ERR;
}
static uint32_t wr(uint32_t b) { I2CM_TXDATA = b; return cmd(I2CM_CMD_WRITE); }

static uint32_t write_regs(uint32_t a7, uint32_t ptr, uint32_t n, uint32_t seed)
{
    uint32_t err;
    cmd(I2CM_CMD_START);
    err = wr(a7 << 1);
    if (!err) err = wr(ptr);
    for (uint32_t i = 0; i < n && !err; i++) err = wr((seed + 7u * i) & 0xFFu);
    cmd(I2CM_CMD_STOP);
    return err;
}
static uint32_t check_regs(uint32_t a7, uint32_t ptr, uint32_t n, uint32_t seed)
{
    uint32_t err;
    cmd(I2CM_CMD_START);
    err = wr(a7 << 1);
    if (!err) err = wr(ptr);
    if (!err) { cmd(I2CM_CMD_START); err = wr((a7 << 1) | 1u); }
    for (uint32_t i = 0; i < n && !err; i++) {
        cmd(I2CM_CMD_READ | (i + 1u == n ? I2CM_CMD_NACK : 0u));
        if (I2CM_RXDATA != ((seed + 7u * i) & 0xFFu)) err = 0x80u + i;
    }
    cmd(I2CM_CMD_STOP);
    return err;
}

int main(void)
{
    I2CM_PRESC = 62u;
    I2CM_CTRL = I2CM_CTRL_EN;
    if (write_regs(0x50u, 0, 16u, 0x31u)) return 1;     /* 16 registers on the external device */
    if (check_regs(0x50u, 0, 16u, 0x31u)) return 2;
    cmd(I2CM_CMD_START);                                 /* nobody at 0x51: NACK sets ACK_ERR */
    if (!wr(0x51u << 1)) return 3;
    cmd(I2CM_CMD_STOP);
    if (I2CS_STATUS & I2CS_STATUS_MASTER_WROTE) return 4;
    if (write_regs(0x42u, 5u, 3u, 0xA0u)) return 5;      /* own slave: REG5, REG6, REG7 */
    if (I2CS_REG(6) != 0xA7u) return 6;                  /* the core sees what the external master wrote */
    if (!(I2CS_STATUS & I2CS_STATUS_MASTER_WROTE)) return 7;
    I2CS_STATUS = I2CS_STATUS_MASTER_WROTE;              /* write 1 to clear */
    if (I2CS_STATUS & I2CS_STATUS_MASTER_WROTE) return 8;
    if (check_regs(0x42u, 5u, 3u, 0xA0u)) return 9;
    return 0;
}
