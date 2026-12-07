// Copyright 2026 Dr. Kalam Silicon Forge
// SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
// Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
// compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
// the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
// applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
// BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// gpio.sv - B11 GPIO, reference RTL used to prove the VP-1 RTL view (instructor kit; students write their own).
// Purpose: OUT/OE registers with set/clear/toggle, IN through a 2-flop synchroniser (Spec section 7, GPIO-01, GPIO-02).
// KSB slave port convention (Arch-VP section 7.2): every bus slave block has exactly these bus ports.
module gpio (
    input  logic        clk,
    input  logic        rst_n,       // synchronised, synchronous, active low (RST-01)
    input  logic        ksb_sel,     // this slave is selected (from B10)
    input  logic        ksb_re,
    input  logic        ksb_we,
    input  logic [31:0] ksb_addr,
    input  logic [3:0]  ksb_be,
    input  logic [31:0] ksb_wdata,
    output logic [31:0] ksb_rdata,
    input  logic [7:0]  gpio_i,
    output logic [7:0]  gpio_o,
    output logic [7:0]  gpio_oe
);
  logic [7:0] out_q, oe_q, s1_q, s2_q;
  logic [7:0] out_d;
  logic       wr;

  assign wr = ksb_sel & ksb_we;

  always_comb begin
    out_d = out_q;
    if (wr) begin
      case (ksb_addr[7:0])
        8'h00:   out_d = ksb_wdata[7:0];
        8'h0C:   out_d = out_q | ksb_wdata[7:0];
        8'h10:   out_d = out_q & ~ksb_wdata[7:0];
        8'h14:   out_d = out_q ^ ksb_wdata[7:0];
        default: out_d = out_q;
      endcase
    end
  end

  always_ff @(posedge clk) begin
    if (!rst_n) begin
      out_q <= 8'h00;
      oe_q  <= 8'h00;
      s1_q  <= 8'h00;
      s2_q  <= 8'h00;
    end else begin
      out_q <= out_d;
      if (wr && ksb_addr[7:0] == 8'h04) oe_q <= ksb_wdata[7:0];
      s1_q <= gpio_i;
      s2_q <= s1_q;
    end
  end

  always_comb begin
    case (ksb_addr[7:0])
      8'h00:   ksb_rdata = {24'h0, out_q};
      8'h04:   ksb_rdata = {24'h0, oe_q};
      8'h08:   ksb_rdata = {24'h0, s2_q};
      default: ksb_rdata = 32'h0;          // write-only and register-less offsets read 0 (MAP-06)
    endcase
  end

  assign gpio_o  = out_q;
  assign gpio_oe = oe_q;

  // Bits this block does not need (named *unused* so Verilator -Wall accepts them without a pragma)
  logic _unused;
  assign _unused = &{1'b0, ksb_addr[31:8], ksb_be, ksb_re, ksb_wdata[31:8]};
endmodule
