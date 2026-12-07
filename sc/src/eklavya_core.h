// Copyright 2026 Dr. Kalam Silicon Forge
// SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
// Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
// compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
// the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
// applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
// BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// eklavya_core.h - Eklavya-RV32I core (blocks B1, B3-B8; Spec section 4), wired from swappable blocks.
//
// One instruction per clock (CORE-01). The core executes at the falling edge: it fetches from IMEM, then runs
// the datapath of Arch-VP section 3 through the blocks in core_blocks.h (decoder, register file, immediate
// generator, ALU, branch comparator, PC unit, load-store unit). Each block can be the C++ model, Verilated RTL
// or a shadow of both (vp_demo.toml [views]). Register and PC updates are visible to the next instruction; bus
// stores are applied by the slave at the next rising edge (see ksb.h), so the timing seen by firmware matches
// the RTL cycle for cycle.
#pragma once
#include "ksb.h"
#include "memories.h"
#include "gpio_counters.h"
#include "core_blocks.h"
#include <tlm_utils/simple_initiator_socket.h>
#include <cstdio>
#include <ostream>

namespace vp_demo {

class EklavyaCore : public sc_module {
 public:
  tlm_utils::simple_initiator_socket<EklavyaCore> isock;  // load-store unit -> KSB
  sc_in<bool> clk;
  sc_in<bool> core_hold;  // 1 = held in reset (synchronised rst_n = 0 or synchronised boot_hold = 1)
  sc_out<bool> halted;

  Imem* imem = nullptr;           // fetch port (Harvard: IMEM is not on the KSB)
  Counters* counters = nullptr;   // retire notification and trace cycle stamp
  std::ostream* trace = nullptr;  // retire trace (Arch-VP section 8.4 format), or null
  std::string halt_reason;

  core::Blocks blocks;            // B1, B3-B8, each in its model, RTL or shadow view

  VP_DEMO_HAS_PROCESS(EklavyaCore);
  EklavyaCore(sc_module_name n, const std::map<std::string, std::string>& views = {})
      : sc_module(n), isock("isock"), clk("clk"), core_hold("core_hold"), halted("halted"), blocks("blocks", views) {
    blocks.clk(clk);
    blocks.core_hold(core_hold);
    blocks.ctx.cycle = [this] { return counters ? counters->cycle() : 0; };
    blocks.ctx.pc = [this] { return pc_; };
    SC_THREAD(run);
    sensitive << clk.neg();
    dont_initialize();
    reset();
  }

  uint32_t pc() const { return pc_; }
  uint32_t x(int i) const { return blocks.x(i); }
  bool is_halted() const { return halted_; }
  uint64_t retired() const { return retired_; }

 private:
  uint32_t pc_ = 0;               // PC of the instruction being executed (read from B1 each cycle)
  bool halted_ = false;
  uint64_t retired_ = 0;
  tlm::tlm_generic_payload gp_;
  uint8_t gp_data_[4];
  unsigned char gp_be_[4];

  void reset() {
    pc_ = 0;
    blocks.reset_state();
    halted_ = false;
    halt_reason.clear();
  }

  // One KSB access: word-aligned address, byte enables, data on its byte lanes (Spec section 5).
  uint32_t ksb(bool write, uint32_t addr, uint32_t wdata, uint8_t be) {
    sc_time d = SC_ZERO_TIME;
    gp_.set_command(write ? tlm::TLM_WRITE_COMMAND : tlm::TLM_READ_COMMAND);
    gp_.set_address(addr & ~3u);
    gp_.set_data_ptr(gp_data_);
    gp_.set_data_length(4);
    gp_.set_streaming_width(4);
    for (int i = 0; i < 4; i++) gp_be_[i] = (be >> i) & 1 ? TLM_BYTE_ENABLED : TLM_BYTE_DISABLED;
    gp_.set_byte_enable_ptr(gp_be_);
    gp_.set_byte_enable_length(4);
    gp_.set_dmi_allowed(false);
    gp_.set_response_status(tlm::TLM_INCOMPLETE_RESPONSE);
    std::memcpy(gp_data_, &wdata, 4);
    isock->b_transport(gp_, d);
    uint32_t r;
    std::memcpy(&r, gp_data_, 4);
    return r;
  }

  void halt(const char* why, uint32_t insn) {
    halted_ = true;
    char b[96];
    std::snprintf(b, sizeof b, "%s at pc=0x%08x insn=0x%08x", why, pc_, insn);
    halt_reason = b;
    halted.write(true);
    if (trace) {
      char h[48];
      std::snprintf(h, sizeof h, "H %llu %08x %08x", static_cast<unsigned long long>(counters->cycle()), pc_, insn);
      *trace << h << '\n';
    }
  }

  void run() {
    while (true) {
      wait();  // falling edge
      if (core_hold.read()) {         // held in reset: B1 and B5 clear at the rising edge (RTL) / now (model)
        reset();
        halted.write(false);
        idle();
        continue;
      }
      if (halted_) { idle(); continue; }  // CORE-10
      step();
    }
  }

  void idle() {                   // a cycle with no instruction: no register write, PC unchanged
    blocks.rf_write(false, 0, 0);
    blocks.pc_idle();
  }

  // One instruction through the datapath (Arch-VP section 3). Halt priority: illegal, ECALL/EBREAK,
  // misaligned jump or branch target (B1), misaligned load or store (B8); a halting instruction changes nothing.
  void step() {
    using namespace core;
    pc_ = blocks.pc();                                              // B1
    const uint32_t insn = imem->fetch(pc_);                         // B2
    const DecOut d = blocks.decoder(insn);                          // B3
    const Ctrl c = Ctrl::unpack(d.ctrl);
    uint32_t a, b;
    blocks.rf_read(d.rs1, d.rs2, a, b);                             // B5
    const uint32_t imm = blocks.imm_gen(insn, c.imm_type);          // B4
    const uint32_t alu_a = c.alu_src_a == SRC_A_PC ? pc_ : c.alu_src_a == SRC_A_ZERO ? 0 : a;
    const uint32_t alu_b = c.alu_src_b == SRC_B_IMM ? imm : b;
    const uint32_t res = blocks.alu(alu_a, alu_b, c.alu_op);        // B6
    const bool taken = blocks.br_cmp(a, b, c.br_op);                // B7
    const PcIn pin{d.ctrl, taken, imm, res};
    const PcComb pcc = blocks.pc_comb(pin);                         // B1 next-PC logic
    const uint32_t active = !(c.illegal || c.halt_req);
    LsuOut ls = blocks.lsu({d.ctrl, res, b, active, 0});            // B8 request

    const char* why = nullptr;
    if (c.illegal) why = "illegal instruction";
    else if (c.halt_req) why = insn == 0x00000073u ? "ECALL" : "EBREAK";
    else if (pcc.misaligned) why = c.branch ? "misaligned branch target" : "misaligned jump target";
    else if (ls.misaligned) why = c.mem_re ? "misaligned load" : "misaligned store";
    if (why) {
      blocks.rf_write(false, 0, 0);
      blocks.pc_commit(true, {});
      return halt(why, insn);
    }

    if (ls.re) ls = blocks.lsu({d.ctrl, res, b, active, ksb(false, ls.addr, 0, 0xF)});   // B8 load data
    if (ls.we) ksb(true, ls.addr, ls.wdata, static_cast<uint8_t>(ls.be));
    const uint32_t val = c.wb_sel == WB_MEM ? ls.load_data : c.wb_sel == WB_PC4 ? pcc.pc4 : res;
    const uint32_t rd = d.rd;
    const bool wr = c.reg_we;
    blocks.rf_write(wr, rd, val);                                   // B5 write (next rising edge)
    blocks.pc_commit(false, pin);                                  // B1 (next rising edge)
    if (trace) {
      char t[96];
      int n = std::snprintf(t, sizeof t, "%llu %08x %08x", static_cast<unsigned long long>(counters->cycle()), pc_, insn);
      if (wr && rd) n += std::snprintf(t + n, sizeof t - n, " x%u=%08x", rd, val);
      if (ls.we) n += std::snprintf(t + n, sizeof t - n, " M%08x=%08x/%x", ls.addr, ls.wdata, ls.be);
      *trace << t << '\n';
    }
    retired_++;
    counters->retire();
  }
};

}  // namespace vp_demo
