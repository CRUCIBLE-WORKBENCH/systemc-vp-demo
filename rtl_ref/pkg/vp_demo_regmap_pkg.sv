// Copyright 2026 Dr. Kalam Silicon Forge
// SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
// Licensed under the Solderpad Hardware License v 2.1; see LICENSE in the kit root.
// vp_demo_regmap_pkg.sv - SystemC VP Demo register map for RTL (Spec v1.2).
// Generated from spec/regmap.yaml by tools/generate_register_map.py; do not edit by hand.
// Offsets are byte offsets inside each block's 256-byte KSB window (ksb_addr[7:0]).
package vp_demo_regmap_pkg;
  localparam logic [31:0] IMEM_BASE = 32'h00000000;
  localparam int unsigned IMEM_BYTES = 1024;
  localparam logic [31:0] DMEM_BASE = 32'h10000000;
  localparam int unsigned DMEM_BYTES = 256;
  // GPIO (B11)
  localparam logic [31:0] GPIO_BASE = 32'h20000000;
  localparam logic [7:0]  GPIO_OUT = 8'h00;
  localparam logic [31:0] GPIO_OUT_RESET = 32'h0;
  localparam logic [31:0] GPIO_OUT_MASK = 32'hFF;
  localparam logic [7:0]  GPIO_OE = 8'h04;
  localparam logic [31:0] GPIO_OE_RESET = 32'h0;
  localparam logic [31:0] GPIO_OE_MASK = 32'hFF;
  localparam logic [7:0]  GPIO_IN = 8'h08;
  localparam logic [31:0] GPIO_IN_RESET = 32'h0;
  localparam logic [31:0] GPIO_IN_MASK = 32'hFF;
  localparam logic [7:0]  GPIO_OUT_SET = 8'h0C;
  localparam logic [31:0] GPIO_OUT_SET_RESET = 32'h0;
  localparam logic [31:0] GPIO_OUT_SET_MASK = 32'hFF;
  localparam logic [7:0]  GPIO_OUT_CLR = 8'h10;
  localparam logic [31:0] GPIO_OUT_CLR_RESET = 32'h0;
  localparam logic [31:0] GPIO_OUT_CLR_MASK = 32'hFF;
  localparam logic [7:0]  GPIO_OUT_TGL = 8'h14;
  localparam logic [31:0] GPIO_OUT_TGL_RESET = 32'h0;
  localparam logic [31:0] GPIO_OUT_TGL_MASK = 32'hFF;
  // CNT (B11)
  localparam logic [31:0] CNT_BASE = 32'h20000100;
  localparam logic [7:0]  CNT_CYCLE_LO = 8'h00;
  localparam logic [31:0] CNT_CYCLE_LO_RESET = 32'h0;
  localparam logic [31:0] CNT_CYCLE_LO_MASK = 32'hFFFFFFFF;
  localparam logic [7:0]  CNT_CYCLE_HI = 8'h04;
  localparam logic [31:0] CNT_CYCLE_HI_RESET = 32'h0;
  localparam logic [31:0] CNT_CYCLE_HI_MASK = 32'hFFFFFFFF;
  localparam logic [7:0]  CNT_INSTRET_LO = 8'h08;
  localparam logic [31:0] CNT_INSTRET_LO_RESET = 32'h0;
  localparam logic [31:0] CNT_INSTRET_LO_MASK = 32'hFFFFFFFF;
  localparam logic [7:0]  CNT_INSTRET_HI = 8'h0C;
  localparam logic [31:0] CNT_INSTRET_HI_RESET = 32'h0;
  localparam logic [31:0] CNT_INSTRET_HI_MASK = 32'hFFFFFFFF;
  // SPIM (P1)
  localparam logic [31:0] SPIM_BASE = 32'h20000200;
  localparam logic [7:0]  SPIM_CTRL = 8'h00;
  localparam logic [31:0] SPIM_CTRL_RESET = 32'h0;
  localparam logic [31:0] SPIM_CTRL_MASK = 32'h3F;
  localparam int unsigned SPIM_CTRL_EN = 0;   // bit index
  localparam int unsigned SPIM_CTRL_CPHA = 1;   // bit index
  localparam int unsigned SPIM_CTRL_CPOL = 2;   // bit index
  localparam int unsigned SPIM_CTRL_LSB_FIRST = 3;   // bit index
  localparam int unsigned SPIM_CTRL_CS_ASSERT = 4;   // bit index
  localparam int unsigned SPIM_CTRL_CS_SEL = 5;   // bit index
  localparam logic [7:0]  SPIM_CLKDIV = 8'h04;
  localparam logic [31:0] SPIM_CLKDIV_RESET = 32'h3;
  localparam logic [31:0] SPIM_CLKDIV_MASK = 32'hFF;
  localparam logic [7:0]  SPIM_TXDATA = 8'h08;
  localparam logic [31:0] SPIM_TXDATA_RESET = 32'h0;
  localparam logic [31:0] SPIM_TXDATA_MASK = 32'hFF;
  localparam logic [7:0]  SPIM_RXDATA = 8'h0C;
  localparam logic [31:0] SPIM_RXDATA_RESET = 32'h0;
  localparam logic [31:0] SPIM_RXDATA_MASK = 32'hFF;
  localparam logic [7:0]  SPIM_STATUS = 8'h10;
  localparam logic [31:0] SPIM_STATUS_RESET = 32'h0;
  localparam logic [31:0] SPIM_STATUS_MASK = 32'h3;
  localparam int unsigned SPIM_STATUS_BUSY = 0;   // bit index
  localparam int unsigned SPIM_STATUS_RX_VALID = 1;   // bit index
  // SPIS (P2)
  localparam logic [31:0] SPIS_BASE = 32'h20000300;
  localparam logic [7:0]  SPIS_MBOX = 8'h00;
  localparam logic [31:0] SPIS_MBOX_RESET = 32'h0;
  localparam logic [31:0] SPIS_MBOX_MASK = 32'hFFFFFFFF;
  localparam int unsigned SPIS_MBOX_COUNT = 16;
  localparam logic [7:0]  SPIS_CFG = 8'h40;
  localparam logic [31:0] SPIS_CFG_RESET = 32'h0;
  localparam logic [31:0] SPIS_CFG_MASK = 32'h3;
  localparam int unsigned SPIS_CFG_CPHA = 0;   // bit index
  localparam int unsigned SPIS_CFG_CPOL = 1;   // bit index
  localparam logic [7:0]  SPIS_STATUS = 8'h44;
  localparam logic [31:0] SPIS_STATUS_RESET = 32'h0;
  localparam logic [31:0] SPIS_STATUS_MASK = 32'h3;
  localparam int unsigned SPIS_STATUS_HOST_WROTE = 0;   // bit index
  localparam int unsigned SPIS_STATUS_SELECTED = 1;   // bit index
  localparam logic [7:0]  SPIS_CMD_WRITE_IMEM = 8'h02;
  localparam logic [7:0]  SPIS_CMD_READ_IMEM = 8'h03;
  localparam logic [7:0]  SPIS_CMD_WRITE_MBOX = 8'h10;
  localparam logic [7:0]  SPIS_CMD_READ_MBOX = 8'h11;
  localparam logic [7:0]  SPIS_CMD_READ_ID = 8'h9F;
  // I2CM (P3)
  localparam logic [31:0] I2CM_BASE = 32'h20000400;
  localparam logic [7:0]  I2CM_CTRL = 8'h00;
  localparam logic [31:0] I2CM_CTRL_RESET = 32'h0;
  localparam logic [31:0] I2CM_CTRL_MASK = 32'h1;
  localparam int unsigned I2CM_CTRL_EN = 0;   // bit index
  localparam logic [7:0]  I2CM_PRESC = 8'h04;
  localparam logic [31:0] I2CM_PRESC_RESET = 32'h3E;
  localparam logic [31:0] I2CM_PRESC_MASK = 32'hFFF;
  localparam logic [7:0]  I2CM_CMD = 8'h08;
  localparam logic [31:0] I2CM_CMD_RESET = 32'h0;
  localparam logic [31:0] I2CM_CMD_MASK = 32'h1F;
  localparam int unsigned I2CM_CMD_START = 0;   // bit index
  localparam int unsigned I2CM_CMD_STOP = 1;   // bit index
  localparam int unsigned I2CM_CMD_WRITE = 2;   // bit index
  localparam int unsigned I2CM_CMD_READ = 3;   // bit index
  localparam int unsigned I2CM_CMD_NACK = 4;   // bit index
  localparam logic [7:0]  I2CM_TXDATA = 8'h0C;
  localparam logic [31:0] I2CM_TXDATA_RESET = 32'h0;
  localparam logic [31:0] I2CM_TXDATA_MASK = 32'hFF;
  localparam logic [7:0]  I2CM_RXDATA = 8'h10;
  localparam logic [31:0] I2CM_RXDATA_RESET = 32'h0;
  localparam logic [31:0] I2CM_RXDATA_MASK = 32'hFF;
  localparam logic [7:0]  I2CM_STATUS = 8'h14;
  localparam logic [31:0] I2CM_STATUS_RESET = 32'h0;
  localparam logic [31:0] I2CM_STATUS_MASK = 32'h7;
  localparam int unsigned I2CM_STATUS_BUSY = 0;   // bit index
  localparam int unsigned I2CM_STATUS_ACK_ERR = 1;   // bit index
  localparam int unsigned I2CM_STATUS_BUS_ACTIVE = 2;   // bit index
  // I2CS (P4)
  localparam logic [31:0] I2CS_BASE = 32'h20000500;
  localparam logic [7:0]  I2CS_REG = 8'h00;
  localparam logic [31:0] I2CS_REG_RESET = 32'h0;
  localparam logic [31:0] I2CS_REG_MASK = 32'hFF;
  localparam int unsigned I2CS_REG_COUNT = 8;
  localparam logic [7:0]  I2CS_ADDR = 8'h20;
  localparam logic [31:0] I2CS_ADDR_RESET = 32'h42;
  localparam logic [31:0] I2CS_ADDR_MASK = 32'h7F;
  localparam logic [7:0]  I2CS_STATUS = 8'h24;
  localparam logic [31:0] I2CS_STATUS_RESET = 32'h0;
  localparam logic [31:0] I2CS_STATUS_MASK = 32'h3;
  localparam int unsigned I2CS_STATUS_MASTER_WROTE = 0;   // bit index
  localparam int unsigned I2CS_STATUS_ADDRESSED = 1;   // bit index
  // SIM (P5)
  localparam logic [31:0] SIM_BASE = 32'h20000F00;
  localparam logic [7:0]  SIM_PUTC = 8'h00;
  localparam logic [31:0] SIM_PUTC_RESET = 32'h0;
  localparam logic [31:0] SIM_PUTC_MASK = 32'hFF;
  localparam logic [7:0]  SIM_EXIT = 8'h04;
  localparam logic [31:0] SIM_EXIT_RESET = 32'h0;
  localparam logic [31:0] SIM_EXIT_MASK = 32'hFFFFFFFF;
endpackage
