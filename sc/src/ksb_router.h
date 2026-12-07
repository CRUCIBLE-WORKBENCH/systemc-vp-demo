// Copyright 2026 Dr. Kalam Silicon Forge
// SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
// Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
// compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
// the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
// applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
// BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// ksb_router.h - B10 address decoder and read-data mux (Spec MAP-01, MAP-02, MAP-06, MAP-07, KSB-05).
#pragma once
#include "ksb.h"
#include "vp_demo_regmap.h"
#include <tlm_utils/simple_initiator_socket.h>
#include <array>
#include <memory>

namespace vp_demo {

enum Slave : int { S_DMEM = 0, S_GPIO, S_CNT, S_SPIM, S_SPIS, S_I2CM, S_I2CS, S_SIM, S_COUNT };
inline const char* slave_name(int s) {
  static const char* n[] = {"dmem", "gpio", "cnt", "spim", "spis", "i2cm", "i2cs", "simctl"};
  return n[s];
}

class KsbRouter : public sc_module {
 public:
  tlm_utils::simple_target_socket<KsbRouter> tsock;  // from the load-store unit (the only master)
  std::array<std::unique_ptr<tlm_utils::simple_initiator_socket<KsbRouter>>, S_COUNT> isock;
  uint32_t dmem_bytes;

  KsbRouter(sc_module_name n, uint32_t dmem_bytes_) : sc_module(n), tsock("tsock"), dmem_bytes(dmem_bytes_) {
    tsock.register_b_transport(this, &KsbRouter::b_transport);
    for (int i = 0; i < S_COUNT; i++)
      isock[i] = std::make_unique<tlm_utils::simple_initiator_socket<KsbRouter>>(
          (std::string("to_") + slave_name(i)).c_str());
  }

  // Returns the selected slave for an address, or -1 if unmapped (MAP-01 decode on addr[31:28] and addr[11:8]).
  // Instruction memory (0x0 region) is not on the KSB, so loads and stores there are unmapped (MAP-07).
  static int decode(uint32_t a) {
    switch (a >> 28) {
      case 0x1: return S_DMEM;
      case 0x2:
        switch ((a >> 8) & 0xF) {
          case 0x0: return S_GPIO;
          case 0x1: return S_CNT;
          case 0x2: return S_SPIM;
          case 0x3: return S_SPIS;
          case 0x4: return S_I2CM;
          case 0x5: return S_I2CS;
          case 0xF: return S_SIM;
          default: return -1;
        }
      default: return -1;
    }
  }

 private:
  void b_transport(tlm::tlm_generic_payload& t, sc_time& d) {
    uint32_t a = static_cast<uint32_t>(t.get_address());
    int s = decode(a);
    if (s < 0) {  // MAP-02: unmapped load returns 0, store has no effect, no halt
      if (t.is_read()) tlm_put_u32(t, 0);
      t.set_response_status(tlm::TLM_OK_RESPONSE);
      return;
    }
    t.set_address(s == S_DMEM ? (a & (dmem_bytes - 1)) : (a & 0xFFu));
    (*isock[s])->b_transport(t, d);
    t.set_address(a);
  }
};

}  // namespace vp_demo
