// Copyright 2026 Dr. Kalam Silicon Forge
// SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
// Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
// compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
// the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
// applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
// BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// spim.sv - P1 SPI master, instructor reference RTL (SystemC VP Demo Specification v1.2, section 8).
//
// Purpose: send and receive one byte per TXDATA write in any of the 4 SPI modes, MSB or LSB first,
// with a programmable clock divider and 2 firmware-controlled chip selects.
//
// Cycle contract (Arch-VP 6.1): this RTL matches the SystemC model sc/src/spi.h (SpiMaster) in every
// register and every pin on every clock edge. Shadow mode (views.spim = "shadow") checks exactly that.
//
// Register map (offsets in the 256-byte window, from vp_demo_regmap_pkg):
//   0x00 CTRL   RW  [0] EN  [1] CPHA  [2] CPOL  [3] LSB_FIRST  [4] CS_ASSERT  [5] CS_SEL  (ignored while BUSY)
//   0x04 CLKDIV RW  [7:0], reset 3: spim_sclk = clk / (2 x (CLKDIV + 1))           (ignored while BUSY)
//   0x08 TXDATA WO  [7:0] a write starts a transfer; ignored while BUSY or when EN = 0 (SPIM-05)
//   0x0C RXDATA RO  [7:0] last received byte; a read clears RX_VALID
//   0x10 STATUS RO  [0] BUSY  [1] RX_VALID
//
// Transfer timing (SPIM-02, SPIM-06): the TXDATA write is registered at edge E0 (BUSY = 1 from the next
// instruction, D3). spim_sclk toggles every CLKDIV + 1 clocks; the 16th toggle (sclk back at its CPOL idle
// level) happens at edge E0 + 16 x (CLKDIV + 1). On that edge BUSY falls, RXDATA loads and RX_VALID sets.
//
// Sub-blocks named in Arch-VP section 2 are marked below as sections of this one module:
//   spim_regs (register bank and KSB), spim_clkgen (divider and toggle count), spim_shift (shift registers).
module spim
  import vp_demo_regmap_pkg::SPIM_CLKDIV, vp_demo_regmap_pkg::SPIM_CLKDIV_RESET, vp_demo_regmap_pkg::SPIM_CTRL, vp_demo_regmap_pkg::SPIM_CTRL_CPHA, vp_demo_regmap_pkg::SPIM_CTRL_CPOL, vp_demo_regmap_pkg::SPIM_CTRL_CS_ASSERT, vp_demo_regmap_pkg::SPIM_CTRL_CS_SEL, vp_demo_regmap_pkg::SPIM_CTRL_EN, vp_demo_regmap_pkg::SPIM_CTRL_LSB_FIRST, vp_demo_regmap_pkg::SPIM_CTRL_RESET, vp_demo_regmap_pkg::SPIM_RXDATA, vp_demo_regmap_pkg::SPIM_STATUS, vp_demo_regmap_pkg::SPIM_TXDATA;
(
    input  logic        clk,
    input  logic        rst_n,        // synchronised, synchronous, active low (RST-01)
    // KSB slave port (Arch-VP 7.2)
    input  logic        ksb_sel,
    input  logic        ksb_re,
    input  logic        ksb_we,
    input  logic [31:0] ksb_addr,
    input  logic [3:0]  ksb_be,
    input  logic [31:0] ksb_wdata,
    output logic [31:0] ksb_rdata,
    // chip pins (Spec section 2)
    output logic        spim_sclk,
    output logic        spim_mosi,
    input  logic        spim_miso,    // sampled directly: it comes back on spim_sclk, not asynchronously
    output logic [1:0]  spim_cs_n
);

  // ------------------------------------------------------------------------------------------
  // spim_regs: register state (_q) and its next value (_d)
  // ------------------------------------------------------------------------------------------
  logic [5:0] ctrl_q,   ctrl_d;
  logic [7:0] clkdiv_q, clkdiv_d;
  logic [7:0] rxdata_q, rxdata_d;
  logic       busy_q,   busy_d;
  logic       rxv_q,    rxv_d;       // RX_VALID
  // spim_clkgen
  logic [7:0] div_q,    div_d;       // clocks since the last sclk toggle
  logic [4:0] tog_q,    tog_d;       // sclk toggles in this transfer, 0..16
  logic       sclk_q,   sclk_d;
  // spim_shift
  logic [7:0] tx_q,     tx_d;        // byte being sent (constant during a transfer)
  logic [7:0] rx_q,     rx_d;        // bits received so far
  logic       mosi_q,   mosi_d;

  // Field views of CTRL
  wire en        = ctrl_q[SPIM_CTRL_EN];
  wire cpha      = ctrl_q[SPIM_CTRL_CPHA];
  wire cpol      = ctrl_q[SPIM_CTRL_CPOL];
  wire lsb_first = ctrl_q[SPIM_CTRL_LSB_FIRST];

  // One KSB access per cycle; offsets are word aligned inside the window.
  wire [7:0] off     = {ksb_addr[7:2], 2'b00};
  wire       wr      = ksb_sel & ksb_we;
  wire       rd      = ksb_sel & ksb_re;

  // Bit i (0 = first bit on the wire) of a byte, in the current bit order.
  function automatic logic bit_of(input logic [7:0] b, input logic [2:0] i, input logic lsb);
    bit_of = lsb ? b[i] : b[3'd7 - i];
  endfunction

  // ------------------------------------------------------------------------------------------
  // Next state. Written in the same order as the SystemC model so the two are easy to compare:
  //   1. a read of RXDATA clears RX_VALID;  2. an active transfer advances one clock;
  //   3. a register write (only when not BUSY at the start of this cycle).
  // ------------------------------------------------------------------------------------------
  logic [8:0] div_inc;
  logic [4:0] tog_n;
  logic [2:0] bitn;
  logic       leading;

  always_comb begin
    ctrl_d   = ctrl_q;   clkdiv_d = clkdiv_q; rxdata_d = rxdata_q;
    busy_d   = busy_q;   rxv_d    = rxv_q;
    div_d    = div_q;    tog_d    = tog_q;    sclk_d   = sclk_q;
    tx_d     = tx_q;     rx_d     = rx_q;     mosi_d   = mosi_q;
    div_inc  = {1'b0, div_q} + 9'd1;
    tog_n    = tog_q + 5'd1;
    bitn     = 3'((tog_n - 5'd1) >> 1);     // bit index 0..7 of the pulse this toggle belongs to
    leading  = tog_n[0];                     // odd toggles are leading edges, even are trailing

    // 1. RXDATA read clears RX_VALID (a completion on this same edge sets it again below)
    if (rd && off == SPIM_RXDATA) rxv_d = 1'b0;

    // 2. spim_clkgen + spim_shift: one clock of an active transfer
    if (busy_q) begin
      if (div_inc == {1'b0, clkdiv_q} + 9'd1) begin
        div_d  = 8'd0;
        tog_d  = tog_n;
        sclk_d = ~sclk_q;
        if (!cpha) begin                     // modes 0 and 2: sample on leading, shift on trailing
          if (leading)          rx_d   = lsb_first ? (rx_q | (8'(spim_miso) << bitn)) : {rx_q[6:0], spim_miso};
          else if (bitn != 3'd7) mosi_d = bit_of(tx_q, bitn + 3'd1, lsb_first);
        end else begin                       // modes 1 and 3: shift on leading, sample on trailing
          if (leading)          mosi_d = bit_of(tx_q, bitn, lsb_first);
          else                  rx_d   = lsb_first ? (rx_q | (8'(spim_miso) << bitn)) : {rx_q[6:0], spim_miso};
        end
        if (tog_n == 5'd16) begin            // sclk is back at idle: transfer complete
          busy_d   = 1'b0;
          rxdata_d = rx_d;
          rxv_d    = 1'b1;
        end
      end else begin
        div_d = div_inc[7:0];
      end
    end

    // 3. spim_regs: register writes, ignored while BUSY (SPIM-03)
    if (wr && !busy_q) begin
      unique case (off)
        SPIM_CTRL: begin
          ctrl_d = ksb_wdata[5:0];
          sclk_d = ksb_wdata[SPIM_CTRL_CPOL];     // sclk idles at the new CPOL
        end
        SPIM_CLKDIV: clkdiv_d = ksb_wdata[7:0];
        SPIM_TXDATA: if (en) begin                  // SPIM-05: needs EN
          busy_d = 1'b1;
          tx_d   = ksb_wdata[7:0];
          rx_d   = 8'd0;
          div_d  = 8'd0;
          tog_d  = 5'd0;
          sclk_d = cpol;
          if (!cpha) mosi_d = bit_of(ksb_wdata[7:0], 3'd0, lsb_first);  // first bit before the first edge
        end
        default: ;
      endcase
    end
  end

  always_ff @(posedge clk) begin
    if (!rst_n) begin
      ctrl_q   <= SPIM_CTRL_RESET[5:0];
      clkdiv_q <= SPIM_CLKDIV_RESET[7:0];
      rxdata_q <= 8'd0;
      busy_q   <= 1'b0;
      rxv_q    <= 1'b0;
      div_q    <= 8'd0;
      tog_q    <= 5'd0;
      sclk_q   <= 1'b0;
      tx_q     <= 8'd0;
      rx_q     <= 8'd0;
      mosi_q   <= 1'b0;
    end else begin
      ctrl_q   <= ctrl_d;
      clkdiv_q <= clkdiv_d;
      rxdata_q <= rxdata_d;
      busy_q   <= busy_d;
      rxv_q    <= rxv_d;
      div_q    <= div_d;
      tog_q    <= tog_d;
      sclk_q   <= sclk_d;
      tx_q     <= tx_d;
      rx_q     <= rx_d;
      mosi_q   <= mosi_d;
    end
  end

  // ------------------------------------------------------------------------------------------
  // Read data (combinational, KSB-02). TXDATA is write-only; other offsets read 0 (MAP-06).
  // ------------------------------------------------------------------------------------------
  always_comb begin
    unique case (off)
      SPIM_CTRL:   ksb_rdata = {26'd0, ctrl_q};
      SPIM_CLKDIV: ksb_rdata = {24'd0, clkdiv_q};
      SPIM_RXDATA: ksb_rdata = {24'd0, rxdata_q};
      SPIM_STATUS: ksb_rdata = {30'd0, rxv_q, busy_q};
      default:     ksb_rdata = 32'd0;
    endcase
  end

  // ------------------------------------------------------------------------------------------
  // Pins: all driven straight from flops. CS_SEL picks cs_n[1] (1) or cs_n[0] (0) when CS_ASSERT = 1.
  // ------------------------------------------------------------------------------------------
  assign spim_sclk = sclk_q;
  assign spim_mosi = mosi_q;
  assign spim_cs_n = !ctrl_q[SPIM_CTRL_CS_ASSERT] ? 2'b11 : (ctrl_q[SPIM_CTRL_CS_SEL] ? 2'b01 : 2'b10);

  // Bits this block does not use (named *unused*, so Verilator -Wall accepts them without a pragma).
  logic _unused;
  assign _unused = &{1'b0, ksb_addr[31:8], ksb_addr[1:0], ksb_be, ksb_wdata[31:8]};

endmodule
