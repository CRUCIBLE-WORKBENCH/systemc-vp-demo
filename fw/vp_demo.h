/* Copyright 2026 Dr. Kalam Silicon Forge
 * SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
 * Licensed under the Solderpad Hardware License v 2.1; see LICENSE in the kit root. */
/* vp_demo.h - SystemC VP Demo register map (Spec v1.2). Generated from spec/regmap.yaml by tools/generate_register_map.py; do not edit by hand. */
#ifndef VP_DEMO_H
#define VP_DEMO_H
#include <stdint.h>

#define REG32(addr) (*(volatile uint32_t *)(addr))

#define IMEM_BASE 0x00000000u
#define IMEM_BYTES 1024u
#define DMEM_BASE 0x10000000u
#define DMEM_BYTES 256u

/* GPIO (B11) */
#define GPIO_BASE 0x20000000u
#define GPIO_OUT REG32(GPIO_BASE + 0x00u)   /* RW: Bits [7:0] drive gpio_o */
#define GPIO_OE REG32(GPIO_BASE + 0x04u)   /* RW: Bits [7:0] drive gpio_oe (1 = output) */
#define GPIO_IN REG32(GPIO_BASE + 0x08u)   /* RO: Synchronised gpio_i (GPIO-01, GPIO-02) */
#define GPIO_OUT_SET REG32(GPIO_BASE + 0x0Cu)   /* WO: Sets each OUT bit whose wdata bit is 1 */
#define GPIO_OUT_CLR REG32(GPIO_BASE + 0x10u)   /* WO: Clears each OUT bit whose wdata bit is 1 */
#define GPIO_OUT_TGL REG32(GPIO_BASE + 0x14u)   /* WO: Toggles each OUT bit whose wdata bit is 1 */

/* CNT (B11) */
#define CNT_BASE 0x20000100u
#define CNT_CYCLE_LO REG32(CNT_BASE + 0x00u)   /* RO: Low half of CYCLE; reading latches the high half (CNT-03, CNT-06) */
#define CNT_CYCLE_HI REG32(CNT_BASE + 0x04u)   /* RO: High half as latched by the last CYCLE_LO read */
#define CNT_INSTRET_LO REG32(CNT_BASE + 0x08u)   /* RO: Low half of INSTRET; reading latches the high half */
#define CNT_INSTRET_HI REG32(CNT_BASE + 0x0Cu)   /* RO: High half as latched by the last INSTRET_LO read */

/* SPIM (P1) */
#define SPIM_BASE 0x20000200u
#define SPIM_CTRL REG32(SPIM_BASE + 0x00u)   /* RW: SPI master control; writes ignored while BUSY (SPIM-03) */
#define SPIM_CTRL_EN (1u << 0)
#define SPIM_CTRL_CPHA (1u << 1)
#define SPIM_CTRL_CPOL (1u << 2)
#define SPIM_CTRL_LSB_FIRST (1u << 3)
#define SPIM_CTRL_CS_ASSERT (1u << 4)
#define SPIM_CTRL_CS_SEL (1u << 5)
#define SPIM_CLKDIV REG32(SPIM_BASE + 0x04u)   /* RW: spim_sclk = clk / (2 x (CLKDIV + 1)) */
#define SPIM_TXDATA REG32(SPIM_BASE + 0x08u)   /* WO: Write starts an 8-bit transfer; ignored while BUSY or EN = 0 */
#define SPIM_RXDATA REG32(SPIM_BASE + 0x0Cu)   /* RO: Last received byte; reading clears RX_VALID */
#define SPIM_STATUS REG32(SPIM_BASE + 0x10u)   /* RO: Transfer status */
#define SPIM_STATUS_BUSY (1u << 0)
#define SPIM_STATUS_RX_VALID (1u << 1)

/* SPIS (P2) */
#define SPIS_BASE 0x20000300u
#define SPIS_MBOX(n) REG32(SPIS_BASE + 0x00u + 4u * (n))   /* RW: Mailbox registers shared with the SPI host */
#define SPIS_CFG REG32(SPIS_BASE + 0x40u)   /* RW: Slave SPI mode; forced to mode 0 while boot_hold = 1 */
#define SPIS_CFG_CPHA (1u << 0)
#define SPIS_CFG_CPOL (1u << 1)
#define SPIS_STATUS REG32(SPIS_BASE + 0x44u)   /* RW: HOST_WROTE is write-1-to-clear; SELECTED is read-only */
#define SPIS_STATUS_HOST_WROTE (1u << 0)
#define SPIS_STATUS_SELECTED (1u << 1)
#define SPIS_CMD_WRITE_IMEM 0x02u
#define SPIS_CMD_READ_IMEM 0x03u
#define SPIS_CMD_WRITE_MBOX 0x10u
#define SPIS_CMD_READ_MBOX 0x11u
#define SPIS_CMD_READ_ID 0x9Fu

/* I2CM (P3) */
#define I2CM_BASE 0x20000400u
#define I2CM_CTRL REG32(I2CM_BASE + 0x00u)   /* RW: I2C master enable; writes ignored while BUSY */
#define I2CM_CTRL_EN (1u << 0)
#define I2CM_PRESC REG32(I2CM_BASE + 0x04u)   /* RW: SCL period = 4 x (PRESC + 1) clocks */
#define I2CM_CMD REG32(I2CM_BASE + 0x08u)   /* WO: One command per write (I2CM-05) */
#define I2CM_CMD_START (1u << 0)
#define I2CM_CMD_STOP (1u << 1)
#define I2CM_CMD_WRITE (1u << 2)
#define I2CM_CMD_READ (1u << 3)
#define I2CM_CMD_NACK (1u << 4)
#define I2CM_TXDATA REG32(I2CM_BASE + 0x0Cu)   /* RW: Byte to send; sampled when a WRITE starts */
#define I2CM_RXDATA REG32(I2CM_BASE + 0x10u)   /* RO: Last byte received */
#define I2CM_STATUS REG32(I2CM_BASE + 0x14u)   /* RO: Bus status */
#define I2CM_STATUS_BUSY (1u << 0)
#define I2CM_STATUS_ACK_ERR (1u << 1)
#define I2CM_STATUS_BUS_ACTIVE (1u << 2)

/* I2CS (P4) */
#define I2CS_BASE 0x20000500u
#define I2CS_REG(n) REG32(I2CS_BASE + 0x00u + 4u * (n))   /* RW: Registers shared with the external I2C master */
#define I2CS_ADDR REG32(I2CS_BASE + 0x20u)   /* RW: The slave's own 7-bit address */
#define I2CS_STATUS REG32(I2CS_BASE + 0x24u)   /* RW: MASTER_WROTE is write-1-to-clear; ADDRESSED is read-only */
#define I2CS_STATUS_MASTER_WROTE (1u << 0)
#define I2CS_STATUS_ADDRESSED (1u << 1)

/* SIM (P5) */
#define SIM_BASE 0x20000F00u
#define SIM_PUTC REG32(SIM_BASE + 0x00u)   /* WO: Low byte is printed by the virtual prototype */
#define SIM_EXIT REG32(SIM_BASE + 0x04u)   /* WO: Ends the simulation: 0 = pass, other = fail code */

#endif /* VP_DEMO_H */
