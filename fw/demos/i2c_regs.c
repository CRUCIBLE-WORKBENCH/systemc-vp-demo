// Copyright 2026 Dr. Kalam Silicon Forge
// SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
// Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
// compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
// the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
// applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
// BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
#include "vp_demo.h"

static uint32_t i2c_cmd(uint32_t cmd)
{
    I2CM_CMD = cmd;
    while (I2CM_STATUS & I2CM_STATUS_BUSY) { }
    return I2CM_STATUS & I2CM_STATUS_ACK_ERR;      /* non-zero = no ACK */
}

static uint32_t i2c_write_byte(uint32_t b)
{
    I2CM_TXDATA = b;
    return i2c_cmd(I2CM_CMD_WRITE);
}

/* Write one register of a 7-bit-addressed device. Returns 0 on success. */
static uint32_t i2c_reg_write(uint32_t addr7, uint32_t reg, uint32_t val)
{
    uint32_t err;
    i2c_cmd(I2CM_CMD_START);
    err = i2c_write_byte(addr7 << 1);              /* R/W = 0: write */
    if (!err) err = i2c_write_byte(reg);
    if (!err) err = i2c_write_byte(val);
    i2c_cmd(I2CM_CMD_STOP);
    return err;
}

/* Read one register: write the pointer, repeated START, read with NACK. */
static uint32_t i2c_reg_read(uint32_t addr7, uint32_t reg, uint32_t *val)
{
    uint32_t err;
    i2c_cmd(I2CM_CMD_START);
    err = i2c_write_byte(addr7 << 1);
    if (!err) err = i2c_write_byte(reg);
    if (!err) {
        i2c_cmd(I2CM_CMD_START);                   /* repeated START */
        err = i2c_write_byte((addr7 << 1) | 1u);   /* R/W = 1: read */
    }
    if (!err) {
        i2c_cmd(I2CM_CMD_READ | I2CM_CMD_NACK);    /* one byte, NACK ends the read */
        *val = I2CM_RXDATA;
    }
    i2c_cmd(I2CM_CMD_STOP);
    return err;
}

int main(void)
{
    uint32_t v = 0;
    I2CM_PRESC = 62u;                              /* about 99 kHz at 25 MHz */
    I2CM_CTRL  = I2CM_CTRL_EN;
    if (i2c_reg_write(0x42u, 3u, 0x5Au)) return 1;
    if (i2c_reg_read(0x42u, 3u, &v))     return 2;
    return (v == 0x5Au) ? 0 : 3;
}
