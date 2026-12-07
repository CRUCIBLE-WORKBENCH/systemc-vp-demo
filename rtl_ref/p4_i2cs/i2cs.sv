// Copyright 2026 Dr. Kalam Silicon Forge
// SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
// Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
// compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
// the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
// applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
// BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// i2cs.sv - P4 I2C slave, instructor reference RTL (SystemC VP Demo Specification v1.2, section 9).
//
// Purpose: makes 8 byte-wide registers visible to an external I2C master at a programmable 7-bit address
// (reset 0x42), so another chip or a test bench can exchange data with running firmware.
//
// Cycle contract (Arch-VP 6.1): matches the SystemC model sc/src/i2c.h (I2cSlave, nregs = 8, no stretch)
// in every register and every pin on every clock edge; shadow mode (views.i2cs = "shadow") checks this.
//
// Register map (offsets in the 256-byte window):
//   0x00-0x1C REG0-7  RW  [7:0] data shared with the external master (upper bits read 0)
//   0x20      ADDR    RW  [6:0] own address, reset 0x42; a change takes effect at the next START (I2CS-06)
//   0x24      STATUS  RW  [0] MASTER_WROTE (write 1 to clear)  [1] ADDRESSED (read-only)
//
// Protocol seen on the bus:
//   write: START, {ADDR,0}, pointer, data, data, ..., STOP
//   read:  START, {ADDR,0}, pointer, repeated START, {ADDR,1}, data (ACK), data (ACK), ..., data (NACK), STOP
//   Only pointer bits [2:0] are used; the pointer wraps 7 -> 0 after each data byte (I2CS-05).
//   A data byte is written only after all 8 bits arrive; START or STOP before that discards it (I2CS-07).
//   Another address: no ACK, and the slave ignores the bus until the next START (I2CS-01).
//   Same-edge priority: a write from the external master wins over a core write (I2CS-04), and MASTER_WROTE set
//   wins over its clear (I2CS-08). This slave never stretches SCL (I2CS-03), so i2cs_scl_oe stays 0.
//
// Line drive (TOP-02): open drain. i2cs_sda_oe = 1 pulls SDA low (ACK, or a 0 data bit); 0 releases it.
// SDA is changed only after the slave has seen SCL fall, so it never changes while SCL is high.
// The line inputs pass 2-flop synchronisers that reset to 1 (idle bus), plus a third flop holding the
// previous synchronised value for edge detection. The slave reacts 2-3 clocks after a line changes.
//
// Sub-blocks of Arch-VP section 2, marked as sections: i2cs_sync, i2cs_fsm, i2cs_regs.
module i2cs (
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
    input  logic        i2cs_scl_i,
    input  logic        i2cs_sda_i,
    output logic        i2cs_scl_oe,
    output logic        i2cs_sda_oe
);
  import vp_demo_regmap_pkg::I2CS_ADDR, vp_demo_regmap_pkg::I2CS_STATUS, vp_demo_regmap_pkg::I2CS_ADDR_RESET,
         vp_demo_regmap_pkg::I2CS_STATUS_MASTER_WROTE;

  typedef enum logic [2:0] { S_IDLE = 3'd0, S_RX = 3'd1, S_ACK_OUT = 3'd2, S_TX = 3'd3, S_TX_ACK = 3'd4 } state_e;

  // ------------------------------------------------------------------------------------------
  // i2cs_regs
  // ------------------------------------------------------------------------------------------
  logic [7:0] regs_q [8];
  logic [7:0] regs_d [8];
  logic [6:0] addr_q,  addr_d;      // ADDR register
  logic       mw_q,    mw_d;        // MASTER_WROTE
  logic       addrd_q, addrd_d;     // ADDRESSED
  // i2cs_sync
  logic scl1_q, scl2_q, scl3_q, sda1_q, sda2_q, sda3_q;
  // i2cs_fsm
  state_e     st_q,    st_d;
  logic [3:0] bitcnt_q, bitcnt_d;   // bits received or sent in this byte, 0..8
  logic [7:0] sh_q,    sh_d;        // shift register
  logic [2:0] ptr_q,   ptr_d;       // register pointer
  logic [1:0] nrx_q,   nrx_d;       // bytes ACKed since START: 0 = address next, 1 = pointer next, 2 = data
  logic [6:0] cur_q,   cur_d;       // address in force for this transaction (ADDR at START)
  logic       rw_q,    rw_d;        // R/W bit of the address; in TX_ACK, 1 = master answered NACK
  logic       sda_oe_q, sda_oe_d;

  wire [7:0] off = {ksb_addr[7:2], 2'b00};
  wire       wr  = ksb_sel & ksb_we;

  // Bus events from the synchronised lines (values before this edge)
  wire scl_rise = ~scl3_q &  scl2_q;
  wire scl_fall =  scl3_q & ~scl2_q;
  wire start    =  scl2_q &  scl3_q &  sda3_q & ~sda2_q;   // SDA falls while SCL is high
  wire stop     =  scl2_q &  scl3_q & ~sda3_q &  sda2_q;   // SDA rises while SCL is high

  // Registers after this cycle's core write (the external master reads what the core just wrote)
  logic [7:0] regs_core [8];
  always_comb begin
    for (int i = 0; i < 8; i++) regs_core[i] = regs_q[i];
    if (wr && off < 8'h20) regs_core[off[4:2]] = ksb_wdata[7:0];
  end
  wire [6:0] addr_core = (wr && off == I2CS_ADDR) ? ksb_wdata[6:0] : addr_q;

  // ------------------------------------------------------------------------------------------
  // Next state, in the same order as the SystemC model:
  //   1. core register write;  2. one bus event;  3. (synchronisers, in always_ff)
  // ------------------------------------------------------------------------------------------
  logic [7:0] next_byte;
  always_comb begin
    for (int i = 0; i < 8; i++) regs_d[i] = regs_core[i];
    addr_d = addr_core; mw_d = mw_q; addrd_d = addrd_q;
    st_d = st_q; bitcnt_d = bitcnt_q; sh_d = sh_q; ptr_d = ptr_q; nrx_d = nrx_q;
    cur_d = cur_q; rw_d = rw_q; sda_oe_d = sda_oe_q;
    next_byte = 8'd0;

    // 1. i2cs_regs: STATUS write 1 to MASTER_WROTE clears it
    if (wr && off == I2CS_STATUS && ksb_wdata[I2CS_STATUS_MASTER_WROTE]) mw_d = 1'b0;

    // 2. i2cs_fsm
    if (start) begin                                 // START or repeated START
      st_d = S_RX; bitcnt_d = 4'd0; sh_d = 8'd0; nrx_d = 2'd0;
      cur_d = addr_core;                             // a new ADDR applies from this START
      addrd_d = 1'b0; sda_oe_d = 1'b0;
    end else if (stop) begin
      st_d = S_IDLE; addrd_d = 1'b0; sda_oe_d = 1'b0; // a byte cut short is discarded (I2CS-07)
    end else if (scl_rise) begin                     // sample on SCL rising
      if (st_q == S_RX) begin
        sh_d = {sh_q[6:0], sda2_q};
        bitcnt_d = bitcnt_q + 4'd1;
      end else if (st_q == S_TX_ACK) begin
        rw_d = sda2_q;                               // 1 = NACK from the master
      end
    end else if (scl_fall) begin                     // change SDA only while SCL is low
      unique case (st_q)
        S_RX: if (bitcnt_q == 4'd8) begin
          if (nrx_q == 2'd0) begin                   // address byte
            if (sh_q[7:1] == cur_q) begin
              addrd_d = 1'b1; rw_d = sh_q[0];
              st_d = S_ACK_OUT; sda_oe_d = 1'b1; nrx_d = 2'd1;
            end else begin
              st_d = S_IDLE;                         // not ours: no ACK, wait for the next START
            end
          end else begin
            if (nrx_q == 2'd1) begin
              ptr_d = sh_q[2:0];                     // pointer byte
            end else begin
              regs_d[ptr_q] = sh_q;                  // data byte, after the core's write: master wins
              mw_d  = 1'b1;
              ptr_d = ptr_q + 3'd1;
            end
            st_d = S_ACK_OUT; sda_oe_d = 1'b1; nrx_d = 2'd2;
          end
        end
        S_ACK_OUT: begin                             // the ACK bit has been clocked: release SDA
          sda_oe_d = 1'b0; bitcnt_d = 4'd0; sh_d = 8'd0;
          if (nrx_q == 2'd1 && rw_q) begin           // address with R: start sending REG[ptr]
            next_byte = regs_core[ptr_q];
            st_d = S_TX; sh_d = next_byte; sda_oe_d = ~next_byte[7]; bitcnt_d = 4'd1;
          end else begin
            st_d = S_RX;
          end
        end
        S_TX: begin
          if (bitcnt_q < 4'd8) begin
            sh_d = {sh_q[6:0], 1'b0}; sda_oe_d = ~sh_q[6]; bitcnt_d = bitcnt_q + 4'd1;
          end else begin
            sda_oe_d = 1'b0; st_d = S_TX_ACK;        // release SDA for the master's ACK/NACK
          end
        end
        S_TX_ACK: begin
          ptr_d = ptr_q + 3'd1;
          if (!rw_q) begin                           // ACK: send the next register
            next_byte = regs_core[ptr_q + 3'd1];
            st_d = S_TX; sh_d = next_byte; sda_oe_d = ~next_byte[7]; bitcnt_d = 4'd1;
          end else begin                             // NACK: the read is over
            st_d = S_IDLE; sda_oe_d = 1'b0;
          end
        end
        default: ;
      endcase
    end
  end

  always_ff @(posedge clk) begin
    if (!rst_n) begin
      for (int i = 0; i < 8; i++) regs_q[i] <= 8'd0;
      addr_q <= I2CS_ADDR_RESET[6:0]; mw_q <= 1'b0; addrd_q <= 1'b0;
      scl1_q <= 1'b1; scl2_q <= 1'b1; scl3_q <= 1'b1;
      sda1_q <= 1'b1; sda2_q <= 1'b1; sda3_q <= 1'b1;
      st_q <= S_IDLE; bitcnt_q <= 4'd0; sh_q <= 8'd0; ptr_q <= 3'd0; nrx_q <= 2'd0;
      cur_q <= I2CS_ADDR_RESET[6:0]; rw_q <= 1'b0; sda_oe_q <= 1'b0;
    end else begin
      for (int i = 0; i < 8; i++) regs_q[i] <= regs_d[i];
      addr_q <= addr_d; mw_q <= mw_d; addrd_q <= addrd_d;
      // 3. i2cs_sync
      scl3_q <= scl2_q; scl2_q <= scl1_q; scl1_q <= i2cs_scl_i;
      sda3_q <= sda2_q; sda2_q <= sda1_q; sda1_q <= i2cs_sda_i;
      st_q <= st_d; bitcnt_q <= bitcnt_d; sh_q <= sh_d; ptr_q <= ptr_d; nrx_q <= nrx_d;
      cur_q <= cur_d; rw_q <= rw_d; sda_oe_q <= sda_oe_d;
    end
  end

  // ------------------------------------------------------------------------------------------
  // Read data (combinational, KSB-02). Other offsets read 0 (MAP-06).
  // ------------------------------------------------------------------------------------------
  always_comb begin
    if (off < 8'h20)             ksb_rdata = {24'd0, regs_q[off[4:2]]};
    else if (off == I2CS_ADDR)   ksb_rdata = {25'd0, addr_q};
    else if (off == I2CS_STATUS) ksb_rdata = {30'd0, addrd_q, mw_q};
    else                         ksb_rdata = 32'd0;
  end

  assign i2cs_sda_oe = sda_oe_q;
  assign i2cs_scl_oe = 1'b0;      // never stretches (I2CS-03)

  logic _unused;
  assign _unused = &{1'b0, ksb_re, ksb_addr[31:8], ksb_addr[1:0], ksb_be, ksb_wdata[31:8]};

endmodule
