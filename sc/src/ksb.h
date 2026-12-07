// Copyright 2026 Dr. Kalam Silicon Forge
// SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
// Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
// compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
// the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
// applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
// BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// ksb.h - VP Simple Bus (Spec section 5) as TLM-2.0, and the base class every bus-slave model uses.
//
// Timing contract of the SystemC VP Demo SystemC virtual prototype (Arch-VP section 6, "two-phase clock"):
//   * Rising edge (posedge): every clocked model updates its state exactly as RTL flip-flops would,
//     from the values its inputs had just before the edge.
//   * Falling edge (negedge): the core executes one instruction. Loads read the state that the last
//     rising edge produced (KSB-02, combinational read). A store or a read side effect is only recorded;
//     the slave applies it at the next rising edge (KSB-01, KSB-03), together with that edge's other
//     updates, using the priority rules in the Specification.
// With this contract a model and its RTL agree on every register value at every clock edge, which is
// what makes model/RTL swapping, shadow mode and lockstep possible.
#pragma once
#ifndef SC_INCLUDE_DYNAMIC_PROCESSES
#define SC_INCLUDE_DYNAMIC_PROCESSES
#endif
#include <systemc>
#include <tlm>
#include <tlm_utils/simple_target_socket.h>
#include <cstdint>
#include <cstring>

// SC_HAS_PROCESS is no longer needed from SystemC 3.0 (IEEE 1666-2023) and is deprecated there.
// VP_DEMO_HAS_PROCESS expands to it on SystemC 2.3.x and to nothing on 3.x, so the kit builds warning-free on both.
#if defined(IEEE_1666_SYSTEMC) && IEEE_1666_SYSTEMC >= 202301L
#define VP_DEMO_HAS_PROCESS(name)
#else
#define VP_DEMO_HAS_PROCESS(name) SC_HAS_PROCESS(name)
#endif

namespace vp_demo {

using namespace sc_core;

// One recorded KSB access, applied by the slave at the next rising edge.
struct KsbAccess {
  bool valid = false;
  bool we = false;          // true = store, false = load
  uint32_t off = 0;         // byte offset inside the slave's window
  uint32_t wdata = 0;       // store data, already on its byte lanes
  uint8_t be = 0;           // byte enables
};

inline uint32_t tlm_get_u32(const tlm::tlm_generic_payload& t) {
  uint32_t v = 0;
  std::memcpy(&v, t.get_data_ptr(), 4);
  return v;
}
inline void tlm_put_u32(tlm::tlm_generic_payload& t, uint32_t v) { std::memcpy(t.get_data_ptr(), &v, 4); }
inline uint8_t tlm_get_be(const tlm::tlm_generic_payload& t) {
  if (!t.get_byte_enable_ptr()) return 0xF;
  uint8_t be = 0;
  for (int i = 0; i < 4; i++)
    if (t.get_byte_enable_ptr()[i]) be |= (1u << i);
  return be;
}

// Base class for the peripheral models P1-P5 and B11. Derived classes implement:
//   read_reg(off)   - combinational read data for a load at this offset (no side effects here)
//   reset_state()   - the reset values of every register (RST-03)
//   clock_edge(acc) - one rising edge: apply this cycle's recorded access (if any) and advance state
class KsbSlave : public sc_module {
 public:
  tlm_utils::simple_target_socket<KsbSlave> tsock;
  sc_in<bool> clk;
  sc_in<bool> rst_n;   // chip reset after the 2-flop synchroniser (RST-01), synchronous, active low

  VP_DEMO_HAS_PROCESS(KsbSlave);
  explicit KsbSlave(sc_module_name n) : sc_module(n), tsock("tsock"), clk("clk"), rst_n("rst_n") {
    tsock.register_b_transport(this, &KsbSlave::b_transport);
    SC_METHOD(on_posedge);
    sensitive << clk.pos();
    dont_initialize();
  }

 protected:
  virtual uint32_t read_reg(uint32_t off) = 0;
  virtual void reset_state() = 0;
  virtual void clock_edge(const KsbAccess& acc) = 0;
  KsbAccess pending_;
  uint32_t window_mask_ = 0xFCu;   // word offsets inside the slave's window (MAP-01 aliasing)
  bool ports_ready_ = false;       // outputs may only be written once the ports are bound
  void start_of_simulation() override {
    ports_ready_ = true;
    reset_state();  // drive the reset values on the output pins from time 0
  }

 private:
  void b_transport(tlm::tlm_generic_payload& t, sc_time&) {
    uint32_t off = static_cast<uint32_t>(t.get_address()) & window_mask_;
    if (t.is_read()) {
      tlm_put_u32(t, read_reg(off));
      pending_ = KsbAccess{true, false, off, 0, 0};
    } else {
      pending_ = KsbAccess{true, true, off, tlm_get_u32(t), tlm_get_be(t)};
    }
    t.set_response_status(tlm::TLM_OK_RESPONSE);
  }
  void on_posedge() {
    KsbAccess acc = pending_;
    pending_ = KsbAccess{};
    if (!rst_n.read()) {
      reset_state();
      return;
    }
    clock_edge(acc);
  }
};

}  // namespace vp_demo
