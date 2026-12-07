// Copyright 2026 Dr. Kalam Silicon Forge
// SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
// Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
// compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
// the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
// applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
// BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// spis.sv - P2 SPI slave with boot loader and mailbox, instructor reference RTL
// (SystemC VP Demo Specification v1.2, sections 6 and 8).
//
// Purpose: lets an external SPI host load the instruction memory while boot_hold = 1 (WRITE_IMEM,
// READ_IMEM, READ_ID), and exchange data with running firmware through 16 mailbox words
// (WRITE_MBOX, READ_MBOX).
//
// Cycle contract (Arch-VP 6.1): matches the SystemC model sc/src/spi.h (SpiSlave) in every register
// and every pin on every clock edge; shadow mode (views.spis = "shadow") checks this.
//
// Register map (offsets in the 256-byte window):
//   0x00-0x3C MBOX0-15  RW  32-bit mailbox words, shared with the SPI host
//   0x40      CFG       RW  [0] CPHA [1] CPOL; latched at each chip select; forced to mode 0 while boot_hold = 1
//   0x44      STATUS    RW  [0] HOST_WROTE (write 1 to clear)  [1] SELECTED (read-only)
//
// SPI command set (byte 0 of a transaction; all data least-significant byte first):
//   0x02 WRITE_IMEM  index, then 4 bytes per word        (written only while boot_hold = 1, MEM-02)
//   0x03 READ_IMEM   index, dummy, then 4 bytes per word (reads 0 unless boot_hold = 1)
//   0x10 WRITE_MBOX  register, then 4 bytes per word     (register index wraps 15 -> 0)
//   0x11 READ_MBOX   register, dummy, then 4 bytes per word
//   0x9F READ_ID     dummy, then "KSOC" = 4B 53 4F 43
//   other            ignored; MISO = 0
//
// Timing. spis_sclk, spis_mosi and spis_cs_n are asynchronous to clk: each passes a 2-flop synchroniser
// (TOP-03), and edges are found by comparing the synchronised value with its previous value (a third flop).
// So the slave acts 2-3 clocks after a pin changes; this is why the fastest host SCLK is clk / 8 (SPIS-01).
// A word is applied only when its 4th byte completes; a cut-short byte or word is discarded (BOOT-02).
// Same-edge priority: a host mailbox write wins over a core write (SPIS-03), and HOST_WROTE set wins
// over its clear (SPIS-07). A CFG write while selected applies at the next select (SPIS-05).
//
// Review note (SPIS-02, open question for Spec v1.2.1): spis_miso_oe comes from a flop (active_q) that
// follows the *synchronised* chip select, so it stays 1 for 3 clocks after spis_cs_n rises (and turns on
// 3 clocks after it falls). TOP-01/TOP-03 forbid a combinational path from spis_cs_n, so the literal text
// "1 only while spis_cs_n = 0" cannot be met; the SystemC model behaves exactly like this RTL.
//
// Boot port to B2 (instruction memory), used by the KSB-pin wrapper or by vp_demo_sys:
//   imem_we_o / imem_widx_o / imem_wdata_o: write this word at this clock edge (combinational request)
//   imem_ridx_o / imem_rdata_i:             combinational read of the word READ_IMEM is about to send
//
// Sub-blocks of Arch-VP section 2, marked as sections: spis_sync, spis_shift, spis_cmd, spis_mbox.
module spis (
    input  logic        clk,
    input  logic        rst_n,        // synchronised, synchronous, active low (RST-01)
    input  logic        boot_hold_i,  // synchronised boot_hold (RST-02, RST-04)
    // KSB slave port (Arch-VP 7.2)
    input  logic        ksb_sel,
    input  logic        ksb_re,
    input  logic        ksb_we,
    input  logic [31:0] ksb_addr,
    input  logic [3:0]  ksb_be,
    input  logic [31:0] ksb_wdata,
    output logic [31:0] ksb_rdata,
    // chip pins (Spec section 2)
    input  logic        spis_sclk,
    input  logic        spis_mosi,
    input  logic        spis_cs_n,
    output logic        spis_miso,
    output logic        spis_miso_oe,
    // boot port to the instruction memory (B2)
    output logic        imem_we_o,
    output logic [7:0]  imem_widx_o,
    output logic [31:0] imem_wdata_o,
    output logic [7:0]  imem_ridx_o,
    input  logic [31:0] imem_rdata_i
);
  import vp_demo_regmap_pkg::SPIS_CFG, vp_demo_regmap_pkg::SPIS_STATUS, vp_demo_regmap_pkg::SPIS_CFG_CPHA,
         vp_demo_regmap_pkg::SPIS_CFG_CPOL, vp_demo_regmap_pkg::SPIS_STATUS_HOST_WROTE,
         vp_demo_regmap_pkg::SPIS_CMD_WRITE_IMEM, vp_demo_regmap_pkg::SPIS_CMD_READ_IMEM,
         vp_demo_regmap_pkg::SPIS_CMD_WRITE_MBOX, vp_demo_regmap_pkg::SPIS_CMD_READ_MBOX,
         vp_demo_regmap_pkg::SPIS_CMD_READ_ID;

  // ------------------------------------------------------------------------------------------
  // spis_sync: [1] first flop, [2] synchronised value, [3] previous synchronised value
  // The chip-select synchroniser resets to 1 ("not selected"); the others to 0.
  // ------------------------------------------------------------------------------------------
  logic s1_q, s2_q, s3_q;           // spis_sclk
  logic m1_q, m2_q;                 // spis_mosi
  logic c1_q, c2_q, c3_q;           // spis_cs_n

  wire cs_fall   =  c3_q & ~c2_q;
  wire cs_rise   = ~c3_q &  c2_q;
  wire sclk_rise = ~s3_q &  s2_q;
  wire sclk_fall =  s3_q & ~s2_q;

  // ------------------------------------------------------------------------------------------
  // spis_mbox: registers visible to the core
  // ------------------------------------------------------------------------------------------
  logic [31:0] mbox_q [16];
  logic [31:0] mbox_d [16];
  logic [1:0]  cfg_q,  cfg_d;
  logic        hw_q,   hw_d;        // HOST_WROTE

  // ------------------------------------------------------------------------------------------
  // spis_shift and spis_cmd: transaction state
  // ------------------------------------------------------------------------------------------
  logic        active_q, active_d;  // selected (also drives spis_miso_oe)
  logic        miso_q,   miso_d;
  logic [1:0]  mode_q,   mode_d;    // SPI mode latched at chip select: [0] CPHA [1] CPOL
  logic [2:0]  bitcnt_q, bitcnt_d;  // bits of the current byte received, 0..7
  logic [7:0]  rx_q,     rx_d;
  logic [7:0]  tx_q,     tx_d;      // byte being sent; MISO = tx[7]
  logic [7:0]  txn_q,    txn_d;     // byte to send next
  logic [15:0] nbyte_q,  nbyte_d;   // bytes completed in this transaction (saturates)
  logic [7:0]  cmd_q,    cmd_d;
  logic [7:0]  index_q,  index_d;   // IMEM word index or mailbox register
  logic [31:0] acc_q,    acc_d;     // word being assembled from incoming bytes
  logic [31:0] snap_q,   snap_d;    // word being sent, captured at its first byte

  // KSB access decode
  wire [7:0] off = {ksb_addr[7:2], 2'b00};
  wire       wr  = ksb_sel & ksb_we;

  // Mailbox contents after this cycle's core write (a host read sees the core's same-edge write).
  logic [31:0] mbox_core [16];
  always_comb begin
    for (int i = 0; i < 16; i++) mbox_core[i] = mbox_q[i];
    if (wr && off < 8'h40) mbox_core[off[5:2]] = ksb_wdata;
  end

  // CFG after this cycle's core write (used when a select is seen on the same edge)
  wire [1:0] cfg_core = (wr && off == SPIS_CFG) ? ksb_wdata[1:0] : cfg_q;

  // ------------------------------------------------------------------------------------------
  // Next state, in the same order as the SystemC model:
  //   1. core register write;  2. SPI event from the synchronised pins;  3. (synchronisers, in always_ff)
  // ------------------------------------------------------------------------------------------
  logic        leading, sample;
  logic [7:0]  b;                   // the byte that completes on this edge
  logic [3:0]  bitcnt_n;
  logic        byte_done;
  logic [15:0] n, m, k;             // byte number just completed, next byte number, data byte number
  logic [31:0] acc_n;

  always_comb begin
    // defaults: hold
    for (int i = 0; i < 16; i++) mbox_d[i] = mbox_core[i];
    cfg_d    = cfg_core;
    hw_d     = hw_q;
    active_d = active_q;  miso_d  = miso_q;   mode_d  = mode_q;   bitcnt_d = bitcnt_q;
    rx_d     = rx_q;      tx_d    = tx_q;     txn_d   = txn_q;    nbyte_d  = nbyte_q;
    cmd_d    = cmd_q;     index_d = index_q;  acc_d   = acc_q;    snap_d   = snap_q;
    imem_we_o    = 1'b0;
    imem_widx_o  = index_q;
    imem_wdata_o = 32'd0;
    leading  = 1'b0; sample = 1'b0; b = 8'd0; bitcnt_n = 4'd0; byte_done = 1'b0;
    n = nbyte_q; m = 16'd0; k = 16'd0; acc_n = 32'd0;

    // 1. spis_mbox: core write (STATUS: write 1 to HOST_WROTE clears it)
    if (wr && off == SPIS_STATUS && ksb_wdata[SPIS_STATUS_HOST_WROTE]) hw_d = 1'b0;

    // 2. spis_shift: one SPI event per clock at most
    if (cs_fall) begin
      active_d = 1'b1;
      mode_d   = boot_hold_i ? 2'b00 : cfg_core;   // forced to mode 0 during boot
      bitcnt_d = 3'd0;
      nbyte_d  = 16'd0;
      rx_d     = 8'd0;
      cmd_d    = 8'd0;
      txn_d    = 8'd0;
      miso_d   = 1'b0;
    end else if (cs_rise) begin
      active_d = 1'b0;                              // partial byte or word discarded (BOOT-02)
      miso_d   = 1'b0;
    end else if (active_q && (sclk_rise || sclk_fall)) begin
      leading = mode_q[SPIS_CFG_CPOL] ? sclk_fall : sclk_rise;
      sample  = mode_q[SPIS_CFG_CPHA] ? !leading : leading;
      if (sample) begin
        b        = {rx_q[6:0], m2_q};
        rx_d     = b;
        bitcnt_n = {1'b0, bitcnt_q} + 4'd1;
        if (bitcnt_n == 4'd8) begin
          bitcnt_d  = 3'd0;
          byte_done = 1'b1;
        end else begin
          bitcnt_d  = bitcnt_n[2:0];
        end
      end else begin                                // shift edge: next byte's MSB, or the next bit
        tx_d   = (bitcnt_q == 3'd0) ? txn_q : {tx_q[6:0], 1'b0};
        miso_d = tx_d[7];
      end
    end

    // spis_cmd: act on a completed byte
    if (byte_done) begin
      if (n == 16'd0) cmd_d = b;                    // byte 0 is the command
      k = n - 16'd2;                                 // data byte number for write commands
      unique case (cmd_d)
        SPIS_CMD_WRITE_IMEM: begin
          if (n == 16'd1) begin
            index_d = b; acc_d = 32'd0;
          end else if (n >= 16'd2) begin
            acc_n = acc_q | (32'(b) << (8 * k[1:0]));
            if (k[1:0] == 2'd3) begin               // whole word received
              imem_we_o    = boot_hold_i;            // MEM-02: only while boot_hold = 1
              imem_widx_o  = index_q;
              imem_wdata_o = acc_n;
              index_d      = index_q + 8'd1;
              acc_d        = 32'd0;
            end else begin
              acc_d = acc_n;
            end
          end
        end
        SPIS_CMD_WRITE_MBOX: begin
          if (n == 16'd1) begin
            index_d = {4'd0, b[3:0]}; acc_d = 32'd0;
          end else if (n >= 16'd2) begin
            acc_n = acc_q | (32'(b) << (8 * k[1:0]));
            if (k[1:0] == 2'd3) begin
              mbox_d[index_q[3:0]] = acc_n;          // host write after the core's: host wins (SPIS-03)
              hw_d                 = 1'b1;           // set wins over a same-edge clear
              index_d              = {4'd0, index_q[3:0] + 4'd1};
              acc_d                = 32'd0;
            end else begin
              acc_d = acc_n;
            end
          end
        end
        SPIS_CMD_READ_IMEM: if (n == 16'd1) index_d = b;
        SPIS_CMD_READ_MBOX: if (n == 16'd1) index_d = {4'd0, b[3:0]};
        default: ;
      endcase
      nbyte_d = (nbyte_q == 16'hFFFF) ? nbyte_q : nbyte_q + 16'd1;

      // Response: the byte MISO sends next, for byte number m of the transaction
      m     = nbyte_d;
      txn_d = 8'd0;
      if (cmd_d == SPIS_CMD_READ_IMEM || cmd_d == SPIS_CMD_READ_MBOX) begin
        if (m >= 16'd3) begin                       // command, index and dummy bytes send 0 (BOOT-05)
          k = m - 16'd3;
          if (k[1:0] == 2'd0) begin                 // first byte of a word: capture the whole word
            if (cmd_d == SPIS_CMD_READ_IMEM) snap_d = boot_hold_i ? imem_rdata_i : 32'd0;
            else                             snap_d = mbox_core[index_d[3:0] + k[5:2]];
          end
          txn_d = 8'(snap_d >> (8 * k[1:0]));
        end
      end else if (cmd_d == SPIS_CMD_READ_ID) begin
        unique case (m)
          16'd2:   txn_d = 8'h4B;                   // 'K'
          16'd3:   txn_d = 8'h53;                   // 'S'
          16'd4:   txn_d = 8'h4F;                   // 'O'
          16'd5:   txn_d = 8'h43;                   // 'C'
          default: txn_d = 8'h00;
        endcase
      end
    end
  end

  // READ_IMEM fetch address: the word whose first byte is about to be captured (see snap_d above).
  assign imem_ridx_o = index_q + 8'((nbyte_q + 16'd1 - 16'd3) >> 2);

  always_ff @(posedge clk) begin
    if (!rst_n) begin
      for (int i = 0; i < 16; i++) mbox_q[i] <= 32'd0;
      cfg_q <= 2'd0;  hw_q <= 1'b0;
      s1_q <= 1'b0; s2_q <= 1'b0; s3_q <= 1'b0;
      m1_q <= 1'b0; m2_q <= 1'b0;
      c1_q <= 1'b1; c2_q <= 1'b1; c3_q <= 1'b1;
      active_q <= 1'b0; miso_q <= 1'b0; mode_q <= 2'd0; bitcnt_q <= 3'd0;
      rx_q <= 8'd0; tx_q <= 8'd0; txn_q <= 8'd0; nbyte_q <= 16'd0;
      cmd_q <= 8'd0; index_q <= 8'd0; acc_q <= 32'd0; snap_q <= 32'd0;
    end else begin
      for (int i = 0; i < 16; i++) mbox_q[i] <= mbox_d[i];
      cfg_q <= cfg_d;  hw_q <= hw_d;
      // 3. spis_sync: shift the synchronisers
      s3_q <= s2_q; s2_q <= s1_q; s1_q <= spis_sclk;
      m2_q <= m1_q; m1_q <= spis_mosi;
      c3_q <= c2_q; c2_q <= c1_q; c1_q <= spis_cs_n;
      active_q <= active_d; miso_q <= miso_d; mode_q <= mode_d; bitcnt_q <= bitcnt_d;
      rx_q <= rx_d; tx_q <= tx_d; txn_q <= txn_d; nbyte_q <= nbyte_d;
      cmd_q <= cmd_d; index_q <= index_d; acc_q <= acc_d; snap_q <= snap_d;
    end
  end

  // ------------------------------------------------------------------------------------------
  // Read data (combinational, KSB-02). Offsets above 0x44 read 0 (MAP-06).
  // ------------------------------------------------------------------------------------------
  always_comb begin
    if (off < 8'h40)             ksb_rdata = mbox_q[off[5:2]];
    else if (off == SPIS_CFG)    ksb_rdata = {30'd0, cfg_q};
    else if (off == SPIS_STATUS) ksb_rdata = {30'd0, ~c2_q, hw_q};
    else                         ksb_rdata = 32'd0;
  end

  assign spis_miso    = miso_q;
  assign spis_miso_oe = active_q;

  logic _unused;
  assign _unused = &{1'b0, ksb_re, ksb_addr[31:8], ksb_addr[1:0], ksb_be, k[15:6]};

endmodule
