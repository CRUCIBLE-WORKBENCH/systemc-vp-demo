// Copyright 2026 Dr. Kalam Silicon Forge
// SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
// Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
// compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
// the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
// applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
// BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
#include "vp_demo.h"

/* I2C master register rules (Spec section 9): reset values, CMD while EN = 0, invalid CMD values,
 * writes while BUSY, BUS_ACTIVE, ACK_ERR, and START length. Uses this chip's own I2C slave at 0x42.
 * Each failure returns its own code, so the report names the rule that broke. */
static uint32_t busy(void) { return I2CM_STATUS & I2CM_STATUS_BUSY; }
static void wait(void) { while (busy()) { } }

int main(void)
{
    /* 1. reset values */
    if (I2CM_CTRL != 0u || I2CM_PRESC != 62u || I2CM_STATUS != 0u) return 1;

    /* 2. EN = 0: commands are ignored (I2CM-05) */
    I2CM_CMD = I2CM_CMD_START;
    if (I2CM_STATUS != 0u) return 2;

    /* 3. invalid commands are ignored (I2CM-05): none, two at once, NACK without READ */
    I2CM_PRESC = 3u;                            /* SCL period 16 clocks (I2CM-07) */
    I2CM_CTRL = I2CM_CTRL_EN;
    I2CM_CMD = 0u;
    I2CM_CMD = I2CM_CMD_START | I2CM_CMD_STOP;
    I2CM_CMD = I2CM_CMD_WRITE | I2CM_CMD_NACK;
    I2CM_CMD = I2CM_CMD_WRITE | I2CM_CMD_READ;
    if (I2CM_STATUS != 0u) return 3;

    /* 4. writes while BUSY (I2CM-04, I2CM-06) */
    uint32_t t0 = CNT_CYCLE_LO;
    I2CM_CMD = I2CM_CMD_START;
    if (!busy()) return 4;                      /* BUSY from the next instruction */
    I2CM_PRESC = 9u;                            /* ignored while BUSY */
    I2CM_CTRL = 0u;                             /* ignored while BUSY */
    I2CM_CMD = I2CM_CMD_STOP;                   /* ignored while BUSY */
    I2CM_TXDATA = 0x42u << 1;                   /* accepted while BUSY (sampled when WRITE starts) */
    wait();
    uint32_t t = CNT_CYCLE_LO - t0;
    if (t < 16u || t > 48u) return 5;           /* START = 4 quarters of PRESC + 1 = 16 clocks (I2CM-07) */
    if (I2CM_PRESC != 3u || I2CM_CTRL != I2CM_CTRL_EN) return 6;
    if (I2CM_TXDATA != (0x42u << 1)) return 7;
    if (I2CM_STATUS != I2CM_STATUS_BUS_ACTIVE) return 8;   /* the STOP was not taken */

    /* 5. our own slave ACKs its address; STOP clears BUS_ACTIVE */
    I2CM_CMD = I2CM_CMD_WRITE; wait();
    if (I2CM_STATUS & I2CM_STATUS_ACK_ERR) return 9;
    I2CM_CMD = I2CM_CMD_STOP; wait();
    if (I2CM_STATUS != 0u) return 10;

    /* 6. an absent address NACKs (I2CM-03); the next START clears ACK_ERR */
    I2CM_CMD = I2CM_CMD_START; wait();
    I2CM_TXDATA = 0x52u << 1; I2CM_CMD = I2CM_CMD_WRITE; wait();
    if (!(I2CM_STATUS & I2CM_STATUS_ACK_ERR)) return 11;
    I2CM_CMD = I2CM_CMD_STOP; wait();
    if (!(I2CM_STATUS & I2CM_STATUS_ACK_ERR)) return 12;   /* sticky until the next START */
    I2CM_CMD = I2CM_CMD_START; wait();
    if (I2CM_STATUS & I2CM_STATUS_ACK_ERR) return 13;
    I2CM_CMD = I2CM_CMD_STOP; wait();
    return 0;
}
