// Copyright 2026 Dr. Kalam Silicon Forge
// SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
// Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
// compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
// the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
// applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
// BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// core_blocks.h - the Eklavya-RV32I core split into its blocks (B1, B3-B8), each one swappable (VP-2).
//
// The core model in eklavya_core.h is wired from the blocks below, exactly as the RTL datapath is
// (Arch-VP section 3). Each block can be, independently, through vp_demo.toml [views]:
//   model  - the C++ reference in this file (the default; identical to the v1.2 instruction model)
//   rtl    - Verilated SystemVerilog: the reference in rtl_ref/core, or a student's file (SRC_<block>=...)
//   shadow - model and RTL on the same inputs; the core uses the RTL; the run stops at the first output that
//            differs, naming the block, the port, both values, the cycle and the pc
// Blocks: pc_unit (B1), decoder (B3), imm_gen (B4), regfile (B5), alu (B6), alu_adder (B6 sub-block, used by
// the model ALU for ADD and SUB), br_cmp (B7), lsu (B8). Ports are those of docs/BLOCK_PORTS.md.
//
// Timing (Arch-VP 6.1): the core evaluates at the falling edge. Combinational blocks answer within the same
// falling edge (a few delta cycles for RTL). The register file and the PC register take their writes at the next
// rising edge, so the next instruction sees them, exactly as in silicon.
#pragma once
#include "rtl_views.h"
#include <map>
#include <string>

namespace vp_demo {
namespace core {

// ---------------------------------------------------------------------------------------------------
// ctrl_t of rtl_ref/pkg/rv32i_pkg.sv, packed MSB first, 26 bits
// ---------------------------------------------------------------------------------------------------
enum : uint32_t { SRC_A_RS1 = 0, SRC_A_PC = 1, SRC_A_ZERO = 2 };
enum : uint32_t { SRC_B_RS2 = 0, SRC_B_IMM = 1 };
enum : uint32_t { ALU_ADD, ALU_SUB, ALU_SLL, ALU_SLT, ALU_SLTU, ALU_XOR, ALU_SRL, ALU_SRA, ALU_OR, ALU_AND };
enum : uint32_t { IMM_I, IMM_S, IMM_B, IMM_U, IMM_J };
enum : uint32_t { WB_ALU = 0, WB_MEM = 1, WB_PC4 = 2 };
enum : uint32_t { MEM_BYTE = 0, MEM_HALF = 1, MEM_WORD = 2 };

struct Ctrl {
  uint32_t reg_we = 0, alu_src_a = 0, alu_src_b = 0, alu_op = 0, imm_type = 0, wb_sel = 0, mem_re = 0, mem_we = 0,
           mem_size = 0, mem_unsigned = 0, branch = 0, br_op = 0, jal = 0, jalr = 0, illegal = 0, halt_req = 0;
  uint32_t pack() const {
    return reg_we << 25 | alu_src_a << 23 | alu_src_b << 22 | alu_op << 18 | imm_type << 15 | wb_sel << 13 |
           mem_re << 12 | mem_we << 11 | mem_size << 9 | mem_unsigned << 8 | branch << 7 | br_op << 4 | jal << 3 |
           jalr << 2 | illegal << 1 | halt_req;
  }
  static Ctrl unpack(uint32_t v) {
    Ctrl c;
    c.reg_we = v >> 25 & 1; c.alu_src_a = v >> 23 & 3; c.alu_src_b = v >> 22 & 1; c.alu_op = v >> 18 & 15;
    c.imm_type = v >> 15 & 7; c.wb_sel = v >> 13 & 3; c.mem_re = v >> 12 & 1; c.mem_we = v >> 11 & 1;
    c.mem_size = v >> 9 & 3; c.mem_unsigned = v >> 8 & 1; c.branch = v >> 7 & 1; c.br_op = v >> 4 & 7;
    c.jal = v >> 3 & 1; c.jalr = v >> 2 & 1; c.illegal = v >> 1 & 1; c.halt_req = v & 1;
    return c;
  }
};

// ---------------------------------------------------------------------------------------------------
// Reference models (C++), one function per block. The RTL in rtl_ref/core does exactly this.
// ---------------------------------------------------------------------------------------------------
inline uint32_t m_alu_adder(uint32_t a, uint32_t b, bool sub) { return a + (sub ? ~b : b) + (sub ? 1u : 0u); }

struct DecOut { uint32_t ctrl, rs1, rs2, rd; };
inline DecOut m_decoder(uint32_t insn) {
  const uint32_t op = insn & 0x7F, f3 = insn >> 12 & 7, f7 = insn >> 25;
  Ctrl c;
  bool bad = false;
  switch (op) {
    case 0x37: c.reg_we = 1; c.alu_src_a = SRC_A_ZERO; c.alu_src_b = SRC_B_IMM; c.imm_type = IMM_U; break;  // LUI
    case 0x17: c.reg_we = 1; c.alu_src_a = SRC_A_PC; c.alu_src_b = SRC_B_IMM; c.imm_type = IMM_U; break;    // AUIPC
    case 0x6F: c.reg_we = 1; c.wb_sel = WB_PC4; c.jal = 1; c.imm_type = IMM_J; break;                       // JAL
    case 0x67:                                                                                               // JALR
      if (f3 != 0) bad = true; else { c.reg_we = 1; c.wb_sel = WB_PC4; c.jalr = 1; c.alu_src_b = SRC_B_IMM; }
      break;
    case 0x63:                                                                                               // branches
      if (f3 == 2 || f3 == 3) bad = true; else { c.branch = 1; c.br_op = f3; c.imm_type = IMM_B; }
      break;
    case 0x03:                                                                                               // loads
      if (f3 == 3 || f3 > 5) bad = true;
      else { c.reg_we = 1; c.mem_re = 1; c.wb_sel = WB_MEM; c.alu_src_b = SRC_B_IMM; c.mem_size = f3 & 3; c.mem_unsigned = f3 >> 2; }
      break;
    case 0x23:                                                                                               // stores
      if (f3 > 2) bad = true; else { c.mem_we = 1; c.alu_src_b = SRC_B_IMM; c.imm_type = IMM_S; c.mem_size = f3 & 3; }
      break;
    case 0x13:                                                                                               // OP-IMM
      c.reg_we = 1; c.alu_src_b = SRC_B_IMM;
      switch (f3) {
        case 0: c.alu_op = ALU_ADD; break;
        case 2: c.alu_op = ALU_SLT; break;
        case 3: c.alu_op = ALU_SLTU; break;
        case 4: c.alu_op = ALU_XOR; break;
        case 6: c.alu_op = ALU_OR; break;
        case 7: c.alu_op = ALU_AND; break;
        case 1: if (f7 == 0) c.alu_op = ALU_SLL; else bad = true; break;
        case 5: if (f7 == 0) c.alu_op = ALU_SRL; else if (f7 == 0x20) c.alu_op = ALU_SRA; else bad = true; break;
      }
      break;
    case 0x33:                                                                                               // OP
      if ((f7 != 0 && f7 != 0x20) || (f7 == 0x20 && f3 != 0 && f3 != 5)) { bad = true; break; }
      c.reg_we = 1;
      switch (f3) {
        case 0: c.alu_op = f7 ? ALU_SUB : ALU_ADD; break;
        case 1: c.alu_op = ALU_SLL; break;
        case 2: c.alu_op = ALU_SLT; break;
        case 3: c.alu_op = ALU_SLTU; break;
        case 4: c.alu_op = ALU_XOR; break;
        case 5: c.alu_op = f7 ? ALU_SRA : ALU_SRL; break;
        case 6: c.alu_op = ALU_OR; break;
        case 7: c.alu_op = ALU_AND; break;
      }
      break;
    case 0x0F: if (f3 != 0) bad = true; break;                                                               // FENCE
    case 0x73: if (insn == 0x00000073u || insn == 0x00100073u) c.halt_req = 1; else bad = true; break;       // SYSTEM
    default: bad = true;
  }
  if (bad) { c = Ctrl(); c.illegal = 1; }
  return {c.pack(), insn >> 15 & 31, insn >> 20 & 31, insn >> 7 & 31};
}

inline uint32_t sx(uint32_t v, int bits) { return static_cast<uint32_t>(static_cast<int32_t>(v << (32 - bits)) >> (32 - bits)); }
inline uint32_t m_imm_gen(uint32_t insn, uint32_t type) {
  switch (type) {
    case IMM_I: return sx(insn >> 20, 12);
    case IMM_S: return sx(((insn >> 25) << 5) | ((insn >> 7) & 31), 12);
    case IMM_B: return sx(((insn >> 31) << 12) | (((insn >> 7) & 1) << 11) | (((insn >> 25) & 0x3F) << 5) | (((insn >> 8) & 0xF) << 1), 13);
    case IMM_U: return insn & 0xFFFFF000u;
    case IMM_J: return sx(((insn >> 31) << 20) | (((insn >> 12) & 0xFF) << 12) | (((insn >> 20) & 1) << 11) | (((insn >> 21) & 0x3FF) << 1), 21);
  }
  return 0;
}

inline bool m_br_cmp(uint32_t a, uint32_t b, uint32_t op) {
  switch (op) {
    case 0: return a == b;
    case 1: return a != b;
    case 4: return static_cast<int32_t>(a) < static_cast<int32_t>(b);
    case 5: return static_cast<int32_t>(a) >= static_cast<int32_t>(b);
    case 6: return a < b;
    case 7: return a >= b;
  }
  return false;
}

struct LsuIn { uint32_t ctrl, addr, store_data, active, rdata; };
struct LsuOut { uint32_t re, we, addr, be, wdata, load_data, misaligned; };
inline LsuOut m_lsu(const LsuIn& i) {
  const Ctrl c = Ctrl::unpack(i.ctrl);
  const uint32_t ofs = i.addr & 3, sh = ofs * 8;
  LsuOut o{};
  o.misaligned = (c.mem_re || c.mem_we) && ((c.mem_size == MEM_HALF && (ofs & 1)) || (c.mem_size == MEM_WORD && ofs));
  o.re = i.active && c.mem_re && !o.misaligned;
  o.we = i.active && c.mem_we && !o.misaligned;
  o.addr = i.addr & ~3u;
  if (o.re) o.be = 0xF;
  if (o.we) {
    if (c.mem_size == MEM_BYTE) { o.be = (1u << ofs) & 0xF; o.wdata = (i.store_data & 0xFF) << sh; }
    else if (c.mem_size == MEM_HALF) { o.be = (3u << ofs) & 0xF; o.wdata = (i.store_data & 0xFFFF) << sh; }
    else { o.be = 0xF; o.wdata = i.store_data; }
  }
  const uint32_t w = i.rdata >> sh;
  if (c.mem_size == MEM_BYTE) o.load_data = c.mem_unsigned ? (w & 0xFF) : sx(w & 0xFF, 8);
  else if (c.mem_size == MEM_HALF) o.load_data = c.mem_unsigned ? (w & 0xFFFF) : sx(w & 0xFFFF, 16);
  else o.load_data = i.rdata;
  return o;
}

struct PcIn { uint32_t ctrl, br_taken, imm, alu_res; };
struct PcComb { uint32_t pc4, misaligned, next; };
inline PcComb m_pc_comb(uint32_t pc, const PcIn& i) {
  const Ctrl c = Ctrl::unpack(i.ctrl);
  const bool taken = c.branch && i.br_taken;
  const bool redirect = c.jal || c.jalr || taken;
  PcComb o;
  o.pc4 = pc + 4;
  o.next = c.jalr ? (i.alu_res & ~1u) : (c.jal || taken) ? pc + i.imm : o.pc4;
  o.misaligned = redirect && (o.next & 3);
  return o;
}

// ---------------------------------------------------------------------------------------------------
// View plumbing
// ---------------------------------------------------------------------------------------------------
enum class View { Model, Rtl, Shadow };

struct Ctx {                       // what a shadow failure report needs
  std::function<uint64_t()> cycle;
  std::function<uint32_t()> pc;
};

inline void settle() { for (int i = 0; i < 3; i++) wait(SC_ZERO_TIME); }  // let Verilated RTL evaluate

inline void shadow_check(const Ctx& ctx, const char* block, const char* port, uint64_t rtl, uint64_t model, bool& failed) {
  if (failed || rtl == model) return;
  failed = true;
  std::ostringstream s;
  s << "core." << block << "." << port << " rtl=0x" << std::hex << rtl << " model=0x" << model;
  std::cout << "SHADOW MISMATCH: " << s.str() << std::endl;
  if (shadow_fail_hook()) shadow_fail_hook()(s.str());
  else sc_stop();
}

[[noreturn]] inline void missing_view(const std::string& block) {
  std::cerr << "vp_demo: views." << block << " = rtl/shadow needs the RTL view in this build: make -C sc RTL=" << block
            << "  (then use sc/build/vp_demo_rtl)" << std::endl;
  std::exit(2);
}

}  // namespace core
}  // namespace vp_demo

// One section per block, compiled only when its RTL is Verilated into this build (VP_DEMO_RTL_<BLOCK>).
#ifdef VP_DEMO_RTL_ALU_ADDER
#include "Valu_adder.h"
#endif
#ifdef VP_DEMO_RTL_ALU
#include "Valu.h"
#endif
#ifdef VP_DEMO_RTL_BR_CMP
#include "Vbr_cmp.h"
#endif
#ifdef VP_DEMO_RTL_IMM_GEN
#include "Vimm_gen.h"
#endif
#ifdef VP_DEMO_RTL_DECODER
#include "Vdecoder.h"
#endif
#ifdef VP_DEMO_RTL_REGFILE
#include "Vregfile.h"
#endif
#ifdef VP_DEMO_RTL_PC_UNIT
#include "Vpc_unit.h"
#endif
#ifdef VP_DEMO_RTL_LSU
#include "Vlsu.h"
#endif

namespace vp_demo {
namespace core {

// All core block views, owned by the core. Each call() runs the block in its chosen view.
class Blocks : public sc_module {
 public:
  sc_in<bool> clk, core_hold;
  sc_signal<bool> rstn_core{"rstn_core"};   // the core's reset for B1 and B5: rst_n and boot_hold (core_hold = 0)
  Ctx ctx;
  std::map<std::string, View> view;

  VP_DEMO_HAS_PROCESS(Blocks);
  Blocks(sc_module_name n, const std::map<std::string, std::string>& views)
      : sc_module(n), clk("clk"), core_hold("core_hold") {
    for (const char* b : {"pc_unit", "decoder", "imm_gen", "regfile", "alu", "alu_adder", "br_cmp", "lsu"}) {
      auto it = views.find(b);
      const std::string v = it == views.end() ? "model" : it->second;
      if (v == "model") view[b] = View::Model;
      else if (v == "rtl") view[b] = View::Rtl;
      else if (v == "shadow") view[b] = View::Shadow;
      else { std::cerr << "vp_demo: views." << b << " = \"" << v << "\" is not model, rtl or shadow" << std::endl; std::exit(2); }
    }
    build_rtl();
    SC_METHOD(drive_rstn); sensitive << core_hold;
  }
  bool uses(const char* b) const { return view.at(b) != View::Model; }

  // ---- B6 sub-block: alu_adder ----
  uint32_t alu_adder(uint32_t a, uint32_t b, bool sub) {
    const uint32_t m = m_alu_adder(a, b, sub);
    if (view["alu_adder"] == View::Model) return m;
#ifdef VP_DEMO_RTL_ALU_ADDER
    ad_a.write(a); ad_b.write(b); ad_sub.write(sub); settle();
    const uint32_t r = ad_sum.read();
    if (view["alu_adder"] == View::Shadow) shadow_check(ctx, "alu_adder", "sum_o", r, m, failed_);
    return r;
#else
    missing_view("alu_adder");
#endif
  }

  // ---- B6: alu (the model ALU uses the alu_adder view for ADD and SUB) ----
  uint32_t alu(uint32_t a, uint32_t b, uint32_t op) {
    const bool rtl_only = view["alu"] == View::Rtl;
    uint32_t m = 0;
    if (!rtl_only) m = m_alu(a, b, op);
    if (view["alu"] == View::Model) return m;
#ifdef VP_DEMO_RTL_ALU
    al_a.write(a); al_b.write(b); al_op.write(op); settle();
    const uint32_t r = al_res.read();
    if (view["alu"] == View::Shadow) shadow_check(ctx, "alu", "res_o", r, m, failed_);
    return r;
#else
    missing_view("alu");
#endif
  }

  // ---- B7: br_cmp ----
  bool br_cmp(uint32_t a, uint32_t b, uint32_t op) {
    const bool m = m_br_cmp(a, b, op);
    if (view["br_cmp"] == View::Model) return m;
#ifdef VP_DEMO_RTL_BR_CMP
    bc_a.write(a); bc_b.write(b); bc_op.write(op); settle();
    const bool r = bc_taken.read();
    if (view["br_cmp"] == View::Shadow) shadow_check(ctx, "br_cmp", "taken_o", r, m, failed_);
    return r;
#else
    missing_view("br_cmp");
#endif
  }

  // ---- B4: imm_gen ----
  uint32_t imm_gen(uint32_t insn, uint32_t type) {
    const uint32_t m = m_imm_gen(insn, type);
    if (view["imm_gen"] == View::Model) return m;
#ifdef VP_DEMO_RTL_IMM_GEN
    ig_insn.write(insn); ig_type.write(type); settle();
    const uint32_t r = ig_imm.read();
    if (view["imm_gen"] == View::Shadow) shadow_check(ctx, "imm_gen", "imm_o", r, m, failed_);
    return r;
#else
    missing_view("imm_gen");
#endif
  }

  // ---- B3: decoder ----
  DecOut decoder(uint32_t insn) {
    const DecOut m = m_decoder(insn);
    if (view["decoder"] == View::Model) return m;
#ifdef VP_DEMO_RTL_DECODER
    de_insn.write(insn); settle();
    const DecOut r{de_ctrl.read(), de_rs1.read(), de_rs2.read(), de_rd.read()};
    if (view["decoder"] == View::Shadow) {
      shadow_check(ctx, "decoder", "ctrl_o", r.ctrl, m.ctrl, failed_);
      shadow_check(ctx, "decoder", "rs1_o", r.rs1, m.rs1, failed_);
      shadow_check(ctx, "decoder", "rs2_o", r.rs2, m.rs2, failed_);
      shadow_check(ctx, "decoder", "rd_o", r.rd, m.rd, failed_);
    }
    return r;
#else
    missing_view("decoder");
#endif
  }

  // ---- B5: regfile (state; a write is taken at the next rising edge) ----
  void rf_read(uint32_t rs1, uint32_t rs2, uint32_t& d1, uint32_t& d2) {
    const uint32_t m1 = rs1 ? x_[rs1] : 0, m2 = rs2 ? x_[rs2] : 0;
    if (view["regfile"] == View::Model) { d1 = m1; d2 = m2; return; }
#ifdef VP_DEMO_RTL_REGFILE
    rf_rs1.write(rs1); rf_rs2.write(rs2); settle();
    d1 = rf_d1.read(); d2 = rf_d2.read();
    if (view["regfile"] == View::Shadow) {
      shadow_check(ctx, "regfile", "rs1_data_o", d1, m1, failed_);
      shadow_check(ctx, "regfile", "rs2_data_o", d2, m2, failed_);
    }
#else
    missing_view("regfile");
#endif
  }
  void rf_write(bool we, uint32_t rd, uint32_t data) {   // called every falling edge (we = 0 when idle)
    if (we && rd) x_[rd] = data;
#ifdef VP_DEMO_RTL_REGFILE
    if (view["regfile"] != View::Model) { rf_we.write(we); rf_rd.write(rd); rf_wd.write(data); }
#endif
  }
  uint32_t x(int i) const { return i ? x_[i] : 0; }    // model copy (equal to the RTL while shadow is clean)

  // ---- B1: pc_unit (state; the PC register takes the next PC at the next rising edge) ----
  uint32_t pc() {
    if (view["pc_unit"] == View::Model) return pc_;
#ifdef VP_DEMO_RTL_PC_UNIT
    const uint32_t r = pu_pc.read();
    if (view["pc_unit"] == View::Shadow) {
      shadow_check(ctx, "pc_unit", "pc_o", r, pc_, failed_);
      shadow_check(ctx, "pc_unit", "halted_o", pu_halted.read(), halted_, failed_);
    }
    return r;
#else
    missing_view("pc_unit");
#endif
  }
  PcComb pc_comb(const PcIn& in) {                 // misaligned_o and pc4_o for this instruction
    const PcComb m = m_pc_comb(pc_, in);
    if (view["pc_unit"] == View::Model) return m;
#ifdef VP_DEMO_RTL_PC_UNIT
    pu_ctrl.write(in.ctrl); pu_taken.write(in.br_taken); pu_imm.write(in.imm); pu_alu.write(in.alu_res);
    pu_halt.write(false); settle();
    PcComb r = m;
    r.pc4 = pu_pc4.read(); r.misaligned = pu_mis.read();
    if (view["pc_unit"] == View::Shadow) {
      shadow_check(ctx, "pc_unit", "pc4_o", r.pc4, m.pc4, failed_);
      shadow_check(ctx, "pc_unit", "misaligned_o", r.misaligned, m.misaligned, failed_);
    }
    return r;
#else
    missing_view("pc_unit");
#endif
  }
  void pc_commit(bool halt, const PcIn& in) {     // model state now (from its own PC); RTL at the next rising edge
    if (halt) halted_ = true; else pc_ = m_pc_comb(pc_, in).next;
#ifdef VP_DEMO_RTL_PC_UNIT
    if (view["pc_unit"] != View::Model) pu_halt.write(halt);
#endif
  }
  void pc_idle() {                                 // a falling edge where the core does not execute
#ifdef VP_DEMO_RTL_PC_UNIT
    if (view["pc_unit"] != View::Model) { pu_halt.write(false); pu_ctrl.write(0); pu_taken.write(false); }
#endif
  }
  void reset_state() { pc_ = 0; halted_ = false; for (auto& r : x_) r = 0; }

  // ---- B8: lsu ----
  LsuOut lsu(const LsuIn& in) {
    const LsuOut m = m_lsu(in);
    if (view["lsu"] == View::Model) return m;
#ifdef VP_DEMO_RTL_LSU
    ls_ctrl.write(in.ctrl); ls_addr.write(in.addr); ls_sd.write(in.store_data); ls_active.write(in.active);
    ls_rdata.write(in.rdata); settle();
    const LsuOut r{ls_re.read(), ls_we.read(), ls_kaddr.read(), ls_be.read(), ls_wdata.read(), ls_load.read(), ls_mis.read()};
    if (view["lsu"] == View::Shadow) {
      shadow_check(ctx, "lsu", "ksb_re", r.re, m.re, failed_);
      shadow_check(ctx, "lsu", "ksb_we", r.we, m.we, failed_);
      shadow_check(ctx, "lsu", "ksb_addr", r.addr, m.addr, failed_);
      shadow_check(ctx, "lsu", "ksb_be", r.be, m.be, failed_);
      shadow_check(ctx, "lsu", "ksb_wdata", r.wdata, m.wdata, failed_);
      shadow_check(ctx, "lsu", "load_data_o", r.load_data, m.load_data, failed_);
      shadow_check(ctx, "lsu", "misaligned_o", r.misaligned, m.misaligned, failed_);
    }
    return r;
#else
    missing_view("lsu");
#endif
  }

 private:
  uint32_t x_[32] = {0}, pc_ = 0;
  bool halted_ = false, failed_ = false;

  void drive_rstn() { rstn_core.write(!core_hold.read()); }

  uint32_t m_alu(uint32_t a, uint32_t b, uint32_t op) {
    const uint32_t sh = b & 31;
    switch (op) {
      case ALU_ADD: return alu_adder(a, b, false);
      case ALU_SUB: return alu_adder(a, b, true);
      case ALU_SLL: return a << sh;
      case ALU_SLT: return static_cast<int32_t>(a) < static_cast<int32_t>(b);
      case ALU_SLTU: return a < b;
      case ALU_XOR: return a ^ b;
      case ALU_SRL: return a >> sh;
      case ALU_SRA: return static_cast<uint32_t>(static_cast<int32_t>(a) >> sh);
      case ALU_OR: return a | b;
      case ALU_AND: return a & b;
    }
    return 0;
  }

  // Verilated blocks and the signals that join them to the core (created only for blocks not in model view)
#ifdef VP_DEMO_RTL_ALU_ADDER
  std::unique_ptr<Valu_adder> v_adder;
  sc_signal<uint32_t> ad_a{"ad_a"}, ad_b{"ad_b"}, ad_sum{"ad_sum"};
  sc_signal<bool> ad_sub{"ad_sub"};
#endif
#ifdef VP_DEMO_RTL_ALU
  std::unique_ptr<Valu> v_alu;
  sc_signal<uint32_t> al_a{"al_a"}, al_b{"al_b"}, al_op{"al_op"}, al_res{"al_res"};
#endif
#ifdef VP_DEMO_RTL_BR_CMP
  std::unique_ptr<Vbr_cmp> v_br;
  sc_signal<uint32_t> bc_a{"bc_a"}, bc_b{"bc_b"}, bc_op{"bc_op"};
  sc_signal<bool> bc_taken{"bc_taken"};
#endif
#ifdef VP_DEMO_RTL_IMM_GEN
  std::unique_ptr<Vimm_gen> v_imm;
  sc_signal<uint32_t> ig_insn{"ig_insn"}, ig_type{"ig_type"}, ig_imm{"ig_imm"};
#endif
#ifdef VP_DEMO_RTL_DECODER
  std::unique_ptr<Vdecoder> v_dec;
  sc_signal<uint32_t> de_insn{"de_insn"}, de_ctrl{"de_ctrl"}, de_rs1{"de_rs1"}, de_rs2{"de_rs2"}, de_rd{"de_rd"};
#endif
#ifdef VP_DEMO_RTL_REGFILE
  std::unique_ptr<Vregfile> v_rf;
  sc_signal<uint32_t> rf_rs1{"rf_rs1"}, rf_rs2{"rf_rs2"}, rf_d1{"rf_d1"}, rf_d2{"rf_d2"}, rf_rd{"rf_rd"}, rf_wd{"rf_wd"};
  sc_signal<bool> rf_we{"rf_we"};
#endif
#ifdef VP_DEMO_RTL_PC_UNIT
  std::unique_ptr<Vpc_unit> v_pc;
  sc_signal<uint32_t> pu_ctrl{"pu_ctrl"}, pu_imm{"pu_imm"}, pu_alu{"pu_alu"}, pu_pc{"pu_pc"}, pu_pc4{"pu_pc4"};
  sc_signal<bool> pu_halt{"pu_halt"}, pu_taken{"pu_taken"}, pu_halted{"pu_halted"}, pu_mis{"pu_mis"};
#endif
#ifdef VP_DEMO_RTL_LSU
  std::unique_ptr<Vlsu> v_lsu;
  sc_signal<uint32_t> ls_ctrl{"ls_ctrl"}, ls_addr{"ls_addr"}, ls_sd{"ls_sd"}, ls_rdata{"ls_rdata"}, ls_kaddr{"ls_kaddr"},
      ls_be{"ls_be"}, ls_wdata{"ls_wdata"}, ls_load{"ls_load"};
  sc_signal<bool> ls_active{"ls_active"}, ls_re{"ls_re"}, ls_we{"ls_we"}, ls_mis{"ls_mis"};
#endif

  void build_rtl() {
#ifdef VP_DEMO_RTL_ALU_ADDER
    if (uses("alu_adder")) {
      v_adder = std::make_unique<Valu_adder>("alu_adder");
      v_adder->a_i(ad_a); v_adder->b_i(ad_b); v_adder->sub_i(ad_sub); v_adder->sum_o(ad_sum);
    }
#endif
#ifdef VP_DEMO_RTL_ALU
    if (uses("alu")) {
      v_alu = std::make_unique<Valu>("alu");
      v_alu->a_i(al_a); v_alu->b_i(al_b); v_alu->op_i(al_op); v_alu->res_o(al_res);
    }
#endif
#ifdef VP_DEMO_RTL_BR_CMP
    if (uses("br_cmp")) {
      v_br = std::make_unique<Vbr_cmp>("br_cmp");
      v_br->a_i(bc_a); v_br->b_i(bc_b); v_br->op_i(bc_op); v_br->taken_o(bc_taken);
    }
#endif
#ifdef VP_DEMO_RTL_IMM_GEN
    if (uses("imm_gen")) {
      v_imm = std::make_unique<Vimm_gen>("imm_gen");
      v_imm->insn_i(ig_insn); v_imm->imm_type_i(ig_type); v_imm->imm_o(ig_imm);
    }
#endif
#ifdef VP_DEMO_RTL_DECODER
    if (uses("decoder")) {
      v_dec = std::make_unique<Vdecoder>("decoder");
      v_dec->insn_i(de_insn); v_dec->ctrl_o(de_ctrl); v_dec->rs1_o(de_rs1); v_dec->rs2_o(de_rs2); v_dec->rd_o(de_rd);
    }
#endif
#ifdef VP_DEMO_RTL_REGFILE
    if (uses("regfile")) {
      v_rf = std::make_unique<Vregfile>("regfile");
      v_rf->clk(clk); v_rf->rst_n(rstn_core); v_rf->rs1_i(rf_rs1); v_rf->rs2_i(rf_rs2); v_rf->rs1_data_o(rf_d1);
      v_rf->rs2_data_o(rf_d2); v_rf->we_i(rf_we); v_rf->rd_i(rf_rd); v_rf->rd_data_i(rf_wd);
    }
#endif
#ifdef VP_DEMO_RTL_PC_UNIT
    if (uses("pc_unit")) {
      v_pc = std::make_unique<Vpc_unit>("pc_unit");
      v_pc->clk(clk); v_pc->rst_n(rstn_core); v_pc->core_hold_i(core_hold); v_pc->halt_i(pu_halt); v_pc->ctrl_i(pu_ctrl);
      v_pc->br_taken_i(pu_taken); v_pc->imm_i(pu_imm); v_pc->alu_res_i(pu_alu); v_pc->pc_o(pu_pc); v_pc->pc4_o(pu_pc4);
      v_pc->halted_o(pu_halted); v_pc->misaligned_o(pu_mis);
    }
#endif
#ifdef VP_DEMO_RTL_LSU
    if (uses("lsu")) {
      v_lsu = std::make_unique<Vlsu>("lsu");
      v_lsu->ctrl_i(ls_ctrl); v_lsu->addr_i(ls_addr); v_lsu->store_data_i(ls_sd); v_lsu->active_i(ls_active);
      v_lsu->ksb_re(ls_re); v_lsu->ksb_we(ls_we); v_lsu->ksb_addr(ls_kaddr); v_lsu->ksb_be(ls_be);
      v_lsu->ksb_wdata(ls_wdata); v_lsu->ksb_rdata(ls_rdata); v_lsu->load_data_o(ls_load); v_lsu->misaligned_o(ls_mis);
    }
#endif
  }
};

}  // namespace core
}  // namespace vp_demo
