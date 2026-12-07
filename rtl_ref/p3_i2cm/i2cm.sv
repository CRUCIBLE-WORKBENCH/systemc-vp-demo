// Copyright 2026 Dr. Kalam Silicon Forge
// SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
// Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
// compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
// the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
// applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
// BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// i2cm.sv - P3 I2C master, instructor reference RTL (SystemC VP Demo Specification v1.2, section 9).
//
// Purpose: firmware drives an I2C bus one command at a time (START, STOP, WRITE a byte, READ a byte);
// the block generates SCL, drives and samples SDA, reports ACK/NACK and waits while a slave stretches SCL.
//
// Cycle contract (Arch-VP 6.1): matches the SystemC model sc/src/i2c.h (I2cMaster) in every register and
// every pin on every clock edge; shadow mode (views.i2cm = "shadow") checks this.
//
// Register map (offsets in the 256-byte window):
//   0x00 CTRL    RW  [0] EN                              (ignored while BUSY)
//   0x04 PRESC   RW  [11:0], reset 62: SCL period T = 4 x (PRESC + 1) clocks (ignored while BUSY)
//   0x08 CMD     WO  exactly one of [0] START [1] STOP [2] WRITE [3] READ; [4] NACK only with READ
//                    Ignored if the combination is invalid, EN = 0, or BUSY = 1 (I2CM-04, I2CM-05)
//   0x0C TXDATA  RW  [7:0] byte for the next WRITE (sampled when the WRITE starts; writable while BUSY)
//   0x10 RXDATA  RO  [7:0] byte from the last READ
//   0x14 STATUS  RO  [0] BUSY  [1] ACK_ERR (slave did not ACK the last WRITE; cleared by START)
//                    [2] BUS_ACTIVE (from START until STOP completes)
//
// Line drive (TOP-02): the lines are open drain. i2cm_scl_oe / i2cm_sda_oe = 1 pulls the line low;
// 0 releases it and the external pull-up makes it 1. The block never drives a line high.
// The line inputs i2cm_scl_i / i2cm_sda_i pass 2-flop synchronisers that reset to 1 (idle bus).
//
// Bit timing: each SCL period T is four quarters of PRESC + 1 clocks:
//   q0  SCL low:  set or release SDA (data changes only while SCL is low)
//   q1  release SCL; at the end of q1, if SCL is still low (synchronised), a slave is stretching:
//       wait here until it is released (I2CM-02)
//   q2  SCL high: sample SDA (data bits on READ, ACK on WRITE)
//   q3  pull SCL low
// START (1 T): q0 release SDA, q1 release SCL, q2 pull SDA low while SCL is high, q3 pull SCL low.
// STOP  (1 T): q0 pull SDA low, q1 release SCL, q2 release SDA while SCL is high.
// WRITE (9 T): 8 data bits MSB first, then bit 9 releases SDA and samples ACK (SDA high = NACK).
// READ  (9 T): 8 bits sampled MSB first, then bit 9 drives ACK (SDA low) or NACK (released).
// BUSY falls on the edge that ends the last quarter (I2CM-07).
//
// Sub-blocks of Arch-VP section 2, marked as sections: i2cm_regs, i2cm_bitctl, i2cm_bytectl.
module i2cm (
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
    input  logic        i2cm_scl_i,
    input  logic        i2cm_sda_i,
    output logic        i2cm_scl_oe,
    output logic        i2cm_sda_oe
);
  import vp_demo_regmap_pkg::I2CM_CTRL, vp_demo_regmap_pkg::I2CM_PRESC, vp_demo_regmap_pkg::I2CM_CMD,
         vp_demo_regmap_pkg::I2CM_TXDATA, vp_demo_regmap_pkg::I2CM_RXDATA, vp_demo_regmap_pkg::I2CM_STATUS,
         vp_demo_regmap_pkg::I2CM_PRESC_RESET;

  // Command being executed
  typedef enum logic [2:0] { C_NONE = 3'd0, C_START = 3'd1, C_STOP = 3'd2, C_WRITE = 3'd3, C_READ = 3'd4 } cmd_e;

  // ------------------------------------------------------------------------------------------
  // i2cm_regs
  // ------------------------------------------------------------------------------------------
  logic        en_q,     en_d;
  logic [11:0] presc_q,  presc_d;
  logic [7:0]  txdata_q, txdata_d;
  logic [7:0]  rxdata_q, rxdata_d;
  logic        busy_q,   busy_d;
  logic        ackerr_q, ackerr_d;
  logic        active_q, active_d;  // BUS_ACTIVE
  // i2cm_bitctl: quarter timing and line drive
  logic [1:0]  qtr_q,    qtr_d;     // quarter 0..3 of the current bit
  logic [12:0] qcnt_q,   qcnt_d;    // clocks into this quarter
  logic        scl_oe_q, scl_oe_d;
  logic        sda_oe_q, sda_oe_d;
  logic        scl1_q, scl2_q, sda1_q, sda2_q;   // synchronisers (scl2/sda2 = synchronised line)
  // i2cm_bytectl: command and byte state
  cmd_e        cmd_q,    cmd_d;
  logic        nack_q,   nack_d;
  logic [3:0]  bit_q,    bit_d;     // bit of the command, 0..8 (START/STOP have one "bit")
  logic [7:0]  sh_q,     sh_d;      // byte being written
  logic [7:0]  rx_q,     rx_d;      // byte being read

  wire [7:0] off = {ksb_addr[7:2], 2'b00};
  wire       wr  = ksb_sel & ksb_we;

  // Decoded CMD write: exactly one command bit, NACK only together with READ
  cmd_e        new_cmd;
  always_comb begin
    unique case (ksb_wdata[4:0])
      5'b00001: new_cmd = C_START;
      5'b00010: new_cmd = C_STOP;
      5'b00100: new_cmd = C_WRITE;
      5'b01000: new_cmd = C_READ;
      5'b11000: new_cmd = C_READ;     // READ with NACK
      default:  new_cmd = C_NONE;
    endcase
  end

  // ------------------------------------------------------------------------------------------
  // Next state, in the same order as the SystemC model:
  //   1. an active command advances one clock;  2. a register write;  3. one quarter's line actions.
  // ------------------------------------------------------------------------------------------
  logic        do_q;                 // perform the actions of a quarter on this edge
  cmd_e        q_cmd;
  logic [1:0]  q_qtr;
  logic [3:0]  q_bit;
  logic [12:0] qn;
  logic [2:0]  qtr_n;
  logic [3:0]  bit_n, nbits;

  always_comb begin
    en_d = en_q; presc_d = presc_q; txdata_d = txdata_q; rxdata_d = rxdata_q;
    busy_d = busy_q; ackerr_d = ackerr_q; active_d = active_q;
    qtr_d = qtr_q; qcnt_d = qcnt_q; scl_oe_d = scl_oe_q; sda_oe_d = sda_oe_q;
    cmd_d = cmd_q; nack_d = nack_q; bit_d = bit_q; sh_d = sh_q; rx_d = rx_q;
    do_q  = 1'b0; q_cmd = cmd_q; q_qtr = 2'd0; q_bit = 4'd0;
    qn    = qcnt_q + 13'd1;
    qtr_n = {1'b0, qtr_q} + 3'd1;
    bit_n = bit_q + 4'd1;
    nbits = (cmd_q == C_WRITE || cmd_q == C_READ) ? 4'd9 : 4'd1;

    // 1. i2cm_bitctl: one clock of an active command
    if (busy_q) begin
      if (qn >= {1'b0, presc_q} + 13'd1) begin
        if (qtr_q == 2'd1 && !scl2_q) begin
          qcnt_d = {1'b0, presc_q} + 13'd1;   // SCL held low by a slave: wait (I2CM-02)
        end else begin
          qcnt_d = 13'd0;
          if (qtr_n == 3'd4) begin
            qtr_d = 2'd0;
            bit_d = bit_n;
            if (bit_n == nbits) begin         // last quarter of the command done
              busy_d = 1'b0;
              if (cmd_q == C_STOP) active_d = 1'b0;
              if (cmd_q == C_READ) rxdata_d = rx_q;
              cmd_d = C_NONE;
            end else begin
              do_q = 1'b1; q_cmd = cmd_q; q_qtr = 2'd0; q_bit = bit_n;
            end
          end else begin
            qtr_d = qtr_n[1:0];
            do_q = 1'b1; q_cmd = cmd_q; q_qtr = qtr_n[1:0]; q_bit = bit_q;
          end
        end
      end else begin
        qcnt_d = qn;
      end
    end

    // 2. i2cm_regs: register writes
    if (wr) begin
      unique case (off)
        I2CM_CTRL:   if (!busy_q) en_d    = ksb_wdata[0];
        I2CM_PRESC:  if (!busy_q) presc_d = ksb_wdata[11:0];
        I2CM_TXDATA: txdata_d = ksb_wdata[7:0];
        I2CM_CMD: if (new_cmd != C_NONE && en_q && !busy_q) begin
          cmd_d  = new_cmd;
          nack_d = ksb_wdata[4];
          busy_d = 1'b1;
          bit_d  = 4'd0; qtr_d = 2'd0; qcnt_d = 13'd0;
          rx_d   = 8'd0;
          if (new_cmd == C_START) begin ackerr_d = 1'b0; active_d = 1'b1; end
          if (new_cmd == C_WRITE) sh_d = txdata_q;
          do_q = 1'b1; q_cmd = new_cmd; q_qtr = 2'd0; q_bit = 4'd0;
        end
        default: ;
      endcase
    end

    // 3. i2cm_bytectl: line actions at the start of quarter q_qtr of bit q_bit
    if (do_q) begin
      unique case (q_cmd)
        C_START: unique case (q_qtr)
          2'd0: sda_oe_d = 1'b0;               // release SDA (SCL may be low: repeated START)
          2'd1: scl_oe_d = 1'b0;               // release SCL
          2'd2: sda_oe_d = 1'b1;               // SDA falls while SCL is high: START
          2'd3: scl_oe_d = 1'b1;
        endcase
        C_STOP: unique case (q_qtr)
          2'd0: sda_oe_d = 1'b1;
          2'd1: scl_oe_d = 1'b0;
          2'd2: sda_oe_d = 1'b0;               // SDA rises while SCL is high: STOP
          2'd3: ;
        endcase
        C_WRITE: unique case (q_qtr)
          2'd0: sda_oe_d = (q_bit < 4'd8) ? ~sh_d[3'd7 - q_bit[2:0]] : 1'b0;  // bit 9: release for ACK
          2'd1: scl_oe_d = 1'b0;
          2'd2: if (q_bit == 4'd8) ackerr_d = sda2_q;  // SDA high = NACK (I2CM-03)
          2'd3: scl_oe_d = 1'b1;
        endcase
        C_READ: unique case (q_qtr)
          2'd0: sda_oe_d = (q_bit < 4'd8) ? 1'b0 : ~nack_d;  // bit 9: ACK pulls low, NACK releases
          2'd1: scl_oe_d = 1'b0;
          2'd2: if (q_bit < 4'd8) rx_d = {rx_d[6:0], sda2_q};
          2'd3: scl_oe_d = 1'b1;
        endcase
        default: ;
      endcase
    end
  end

  always_ff @(posedge clk) begin
    if (!rst_n) begin
      en_q <= 1'b0; presc_q <= I2CM_PRESC_RESET[11:0]; txdata_q <= 8'd0; rxdata_q <= 8'd0;
      busy_q <= 1'b0; ackerr_q <= 1'b0; active_q <= 1'b0;
      qtr_q <= 2'd0; qcnt_q <= 13'd0; scl_oe_q <= 1'b0; sda_oe_q <= 1'b0;
      scl1_q <= 1'b1; scl2_q <= 1'b1; sda1_q <= 1'b1; sda2_q <= 1'b1;
      cmd_q <= C_NONE; nack_q <= 1'b0; bit_q <= 4'd0; sh_q <= 8'd0; rx_q <= 8'd0;
    end else begin
      en_q <= en_d; presc_q <= presc_d; txdata_q <= txdata_d; rxdata_q <= rxdata_d;
      busy_q <= busy_d; ackerr_q <= ackerr_d; active_q <= active_d;
      qtr_q <= qtr_d; qcnt_q <= qcnt_d; scl_oe_q <= scl_oe_d; sda_oe_q <= sda_oe_d;
      scl2_q <= scl1_q; scl1_q <= i2cm_scl_i;
      sda2_q <= sda1_q; sda1_q <= i2cm_sda_i;
      cmd_q <= cmd_d; nack_q <= nack_d; bit_q <= bit_d; sh_q <= sh_d; rx_q <= rx_d;
    end
  end

  // ------------------------------------------------------------------------------------------
  // Read data (combinational, KSB-02). CMD is write-only; other offsets read 0 (MAP-06).
  // ------------------------------------------------------------------------------------------
  always_comb begin
    unique case (off)
      I2CM_CTRL:   ksb_rdata = {31'd0, en_q};
      I2CM_PRESC:  ksb_rdata = {20'd0, presc_q};
      I2CM_TXDATA: ksb_rdata = {24'd0, txdata_q};
      I2CM_RXDATA: ksb_rdata = {24'd0, rxdata_q};
      I2CM_STATUS: ksb_rdata = {29'd0, active_q, ackerr_q, busy_q};
      default:     ksb_rdata = 32'd0;
    endcase
  end

  assign i2cm_scl_oe = scl_oe_q;
  assign i2cm_sda_oe = sda_oe_q;

  logic _unused;
  assign _unused = &{1'b0, ksb_re, ksb_addr[31:8], ksb_addr[1:0], ksb_be, ksb_wdata[31:12]};

endmodule
