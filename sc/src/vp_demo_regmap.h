// Copyright 2026 Dr. Kalam Silicon Forge
// SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
// Licensed under the Solderpad Hardware License v 2.1; see LICENSE in the kit root.
// vp_demo_regmap.h - SystemC VP Demo register map for the SystemC models (Spec v1.2).
// Generated from spec/regmap.yaml by tools/generate_register_map.py; do not edit by hand.
#pragma once
#include <cstdint>

namespace vp_demo {
namespace reg {
constexpr uint32_t IMEM_BASE = 0x00000000u;
constexpr uint32_t IMEM_BYTES = 1024u;
constexpr uint32_t DMEM_BASE = 0x10000000u;
constexpr uint32_t DMEM_BYTES = 256u;
// GPIO (B11): register offsets inside the 256-byte window
constexpr uint32_t GPIO_BASE = 0x20000000u;
constexpr uint32_t GPIO_OUT = 0x00u;
constexpr uint32_t GPIO_OUT_RESET = 0x0u;
constexpr uint32_t GPIO_OUT_MASK = 0xFFu;
constexpr uint32_t GPIO_OE = 0x04u;
constexpr uint32_t GPIO_OE_RESET = 0x0u;
constexpr uint32_t GPIO_OE_MASK = 0xFFu;
constexpr uint32_t GPIO_IN = 0x08u;
constexpr uint32_t GPIO_IN_RESET = 0x0u;
constexpr uint32_t GPIO_IN_MASK = 0xFFu;
constexpr uint32_t GPIO_OUT_SET = 0x0Cu;
constexpr uint32_t GPIO_OUT_SET_RESET = 0x0u;
constexpr uint32_t GPIO_OUT_SET_MASK = 0xFFu;
constexpr uint32_t GPIO_OUT_CLR = 0x10u;
constexpr uint32_t GPIO_OUT_CLR_RESET = 0x0u;
constexpr uint32_t GPIO_OUT_CLR_MASK = 0xFFu;
constexpr uint32_t GPIO_OUT_TGL = 0x14u;
constexpr uint32_t GPIO_OUT_TGL_RESET = 0x0u;
constexpr uint32_t GPIO_OUT_TGL_MASK = 0xFFu;
// CNT (B11): register offsets inside the 256-byte window
constexpr uint32_t CNT_BASE = 0x20000100u;
constexpr uint32_t CNT_CYCLE_LO = 0x00u;
constexpr uint32_t CNT_CYCLE_LO_RESET = 0x0u;
constexpr uint32_t CNT_CYCLE_LO_MASK = 0xFFFFFFFFu;
constexpr uint32_t CNT_CYCLE_HI = 0x04u;
constexpr uint32_t CNT_CYCLE_HI_RESET = 0x0u;
constexpr uint32_t CNT_CYCLE_HI_MASK = 0xFFFFFFFFu;
constexpr uint32_t CNT_INSTRET_LO = 0x08u;
constexpr uint32_t CNT_INSTRET_LO_RESET = 0x0u;
constexpr uint32_t CNT_INSTRET_LO_MASK = 0xFFFFFFFFu;
constexpr uint32_t CNT_INSTRET_HI = 0x0Cu;
constexpr uint32_t CNT_INSTRET_HI_RESET = 0x0u;
constexpr uint32_t CNT_INSTRET_HI_MASK = 0xFFFFFFFFu;
// SPIM (P1): register offsets inside the 256-byte window
constexpr uint32_t SPIM_BASE = 0x20000200u;
constexpr uint32_t SPIM_CTRL = 0x00u;
constexpr uint32_t SPIM_CTRL_RESET = 0x0u;
constexpr uint32_t SPIM_CTRL_MASK = 0x3Fu;
constexpr uint32_t SPIM_CTRL_EN = 1u << 0;
constexpr uint32_t SPIM_CTRL_CPHA = 1u << 1;
constexpr uint32_t SPIM_CTRL_CPOL = 1u << 2;
constexpr uint32_t SPIM_CTRL_LSB_FIRST = 1u << 3;
constexpr uint32_t SPIM_CTRL_CS_ASSERT = 1u << 4;
constexpr uint32_t SPIM_CTRL_CS_SEL = 1u << 5;
constexpr uint32_t SPIM_CLKDIV = 0x04u;
constexpr uint32_t SPIM_CLKDIV_RESET = 0x3u;
constexpr uint32_t SPIM_CLKDIV_MASK = 0xFFu;
constexpr uint32_t SPIM_TXDATA = 0x08u;
constexpr uint32_t SPIM_TXDATA_RESET = 0x0u;
constexpr uint32_t SPIM_TXDATA_MASK = 0xFFu;
constexpr uint32_t SPIM_RXDATA = 0x0Cu;
constexpr uint32_t SPIM_RXDATA_RESET = 0x0u;
constexpr uint32_t SPIM_RXDATA_MASK = 0xFFu;
constexpr uint32_t SPIM_STATUS = 0x10u;
constexpr uint32_t SPIM_STATUS_RESET = 0x0u;
constexpr uint32_t SPIM_STATUS_MASK = 0x3u;
constexpr uint32_t SPIM_STATUS_BUSY = 1u << 0;
constexpr uint32_t SPIM_STATUS_RX_VALID = 1u << 1;
// SPIS (P2): register offsets inside the 256-byte window
constexpr uint32_t SPIS_BASE = 0x20000300u;
constexpr uint32_t SPIS_MBOX = 0x00u;
constexpr uint32_t SPIS_MBOX_RESET = 0x0u;
constexpr uint32_t SPIS_MBOX_MASK = 0xFFFFFFFFu;
constexpr uint32_t SPIS_MBOX_COUNT = 16u;
constexpr uint32_t SPIS_CFG = 0x40u;
constexpr uint32_t SPIS_CFG_RESET = 0x0u;
constexpr uint32_t SPIS_CFG_MASK = 0x3u;
constexpr uint32_t SPIS_CFG_CPHA = 1u << 0;
constexpr uint32_t SPIS_CFG_CPOL = 1u << 1;
constexpr uint32_t SPIS_STATUS = 0x44u;
constexpr uint32_t SPIS_STATUS_RESET = 0x0u;
constexpr uint32_t SPIS_STATUS_MASK = 0x3u;
constexpr uint32_t SPIS_STATUS_HOST_WROTE = 1u << 0;
constexpr uint32_t SPIS_STATUS_SELECTED = 1u << 1;
constexpr uint8_t SPIS_CMD_WRITE_IMEM = 0x02u;
constexpr uint8_t SPIS_CMD_READ_IMEM = 0x03u;
constexpr uint8_t SPIS_CMD_WRITE_MBOX = 0x10u;
constexpr uint8_t SPIS_CMD_READ_MBOX = 0x11u;
constexpr uint8_t SPIS_CMD_READ_ID = 0x9Fu;
// I2CM (P3): register offsets inside the 256-byte window
constexpr uint32_t I2CM_BASE = 0x20000400u;
constexpr uint32_t I2CM_CTRL = 0x00u;
constexpr uint32_t I2CM_CTRL_RESET = 0x0u;
constexpr uint32_t I2CM_CTRL_MASK = 0x1u;
constexpr uint32_t I2CM_CTRL_EN = 1u << 0;
constexpr uint32_t I2CM_PRESC = 0x04u;
constexpr uint32_t I2CM_PRESC_RESET = 0x3Eu;
constexpr uint32_t I2CM_PRESC_MASK = 0xFFFu;
constexpr uint32_t I2CM_CMD = 0x08u;
constexpr uint32_t I2CM_CMD_RESET = 0x0u;
constexpr uint32_t I2CM_CMD_MASK = 0x1Fu;
constexpr uint32_t I2CM_CMD_START = 1u << 0;
constexpr uint32_t I2CM_CMD_STOP = 1u << 1;
constexpr uint32_t I2CM_CMD_WRITE = 1u << 2;
constexpr uint32_t I2CM_CMD_READ = 1u << 3;
constexpr uint32_t I2CM_CMD_NACK = 1u << 4;
constexpr uint32_t I2CM_TXDATA = 0x0Cu;
constexpr uint32_t I2CM_TXDATA_RESET = 0x0u;
constexpr uint32_t I2CM_TXDATA_MASK = 0xFFu;
constexpr uint32_t I2CM_RXDATA = 0x10u;
constexpr uint32_t I2CM_RXDATA_RESET = 0x0u;
constexpr uint32_t I2CM_RXDATA_MASK = 0xFFu;
constexpr uint32_t I2CM_STATUS = 0x14u;
constexpr uint32_t I2CM_STATUS_RESET = 0x0u;
constexpr uint32_t I2CM_STATUS_MASK = 0x7u;
constexpr uint32_t I2CM_STATUS_BUSY = 1u << 0;
constexpr uint32_t I2CM_STATUS_ACK_ERR = 1u << 1;
constexpr uint32_t I2CM_STATUS_BUS_ACTIVE = 1u << 2;
// I2CS (P4): register offsets inside the 256-byte window
constexpr uint32_t I2CS_BASE = 0x20000500u;
constexpr uint32_t I2CS_REG = 0x00u;
constexpr uint32_t I2CS_REG_RESET = 0x0u;
constexpr uint32_t I2CS_REG_MASK = 0xFFu;
constexpr uint32_t I2CS_REG_COUNT = 8u;
constexpr uint32_t I2CS_ADDR = 0x20u;
constexpr uint32_t I2CS_ADDR_RESET = 0x42u;
constexpr uint32_t I2CS_ADDR_MASK = 0x7Fu;
constexpr uint32_t I2CS_STATUS = 0x24u;
constexpr uint32_t I2CS_STATUS_RESET = 0x0u;
constexpr uint32_t I2CS_STATUS_MASK = 0x3u;
constexpr uint32_t I2CS_STATUS_MASTER_WROTE = 1u << 0;
constexpr uint32_t I2CS_STATUS_ADDRESSED = 1u << 1;
// SIM (P5): register offsets inside the 256-byte window
constexpr uint32_t SIM_BASE = 0x20000F00u;
constexpr uint32_t SIM_PUTC = 0x00u;
constexpr uint32_t SIM_PUTC_RESET = 0x0u;
constexpr uint32_t SIM_PUTC_MASK = 0xFFu;
constexpr uint32_t SIM_EXIT = 0x04u;
constexpr uint32_t SIM_EXIT_RESET = 0x0u;
constexpr uint32_t SIM_EXIT_MASK = 0xFFFFFFFFu;
}  // namespace reg
}  // namespace vp_demo
