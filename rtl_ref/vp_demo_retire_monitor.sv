// Copyright 2026 Dr. Kalam Silicon Forge
// SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
// Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
// compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
// the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
// applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
// BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// vp_demo_retire_monitor.sv - VP-2 retire monitor: writes the same trace format as the SystemC VP-0 core,
// so tools/compare_retire_traces.py can compare the RTL against the model instruction by instruction (CORE-03).
// Simulation only. Instantiate it inside vp_demo_core under `ifdef VP_DEMO_SIM, connected to the core's
// internal signals (names below follow rv32i_pkg.sv; adjust the connections, never the format).
//
// Trace line per retired instruction:  <cycle> <pc> <insn> [x<rd>=<value>] [M<addr>=<data>/<be>]
// Halt line:                           H <cycle> <pc> <insn>
`ifdef VP_DEMO_SIM
module vp_demo_retire_monitor (
    input logic        clk,
    input logic        rst_n,
    input logic        core_hold,    // 1 while the core is held (synchronised rst_n = 0 or boot_hold = 1)
    input logic        halted,       // Spec section 2 output
    input logic        halt_now,     // 1 in the cycle of the halting instruction (CORE-09)
    input logic [63:0] cycle,        // CYCLE counter value during this instruction (from B11)
    input logic [31:0] pc,
    input logic [31:0] insn,
    input logic        reg_we,       // control from B3 (CORE-02: writes to x0 are not logged)
    input logic [4:0]  rd,
    input logic [31:0] rd_wdata,
    input logic        mem_we,       // KSB store this cycle
    input logic [31:0] ksb_addr,     // word address on the bus
    input logic [31:0] ksb_wdata,    // store data on its byte lanes
    input logic [3:0]  ksb_be
);
  integer fd;
  initial begin
    string f;
    if (!$value$plusargs("trace=%s", f)) f = "rtl.trace";
    fd = $fopen(f, "w");
  end

  always_ff @(posedge clk) begin
    if (rst_n && !core_hold && !halted) begin
      if (halt_now) begin
        $fwrite(fd, "H %0d %08h %08h\n", cycle, pc, insn);
      end else begin
        $fwrite(fd, "%0d %08h %08h", cycle, pc, insn);
        if (reg_we && rd != 5'd0) $fwrite(fd, " x%0d=%08h", rd, rd_wdata);
        if (mem_we) $fwrite(fd, " M%08h=%08h/%0h", ksb_addr & 32'hFFFF_FFFC, ksb_wdata, ksb_be);
        $fwrite(fd, "\n");
      end
    end
  end

  final $fclose(fd);
endmodule
`endif
