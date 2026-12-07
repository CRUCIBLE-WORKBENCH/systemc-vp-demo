// Copyright 2026 Dr. Kalam Silicon Forge
// SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
// Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
// compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
// the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
// applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
// BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// memories.h - B2 instruction memory and B9 data memory (Spec MEM-01 to MEM-04).
#pragma once
#include "ksb.h"
#include <vector>

namespace vp_demo {

// B2: IMEM_BYTES/4 words. Fetch port is combinational (read at the falling edge by the core);
// the only write port is the SPI-slave boot port (MEM-02). Every word resets to 0 (MEM-04).
class Imem : public sc_module {
 public:
  sc_in<bool> clk;
  sc_in<bool> rst_n;
  VP_DEMO_HAS_PROCESS(Imem);
  Imem(sc_module_name n, uint32_t bytes) : sc_module(n), clk("clk"), rst_n("rst_n"), words_(bytes / 4, 0) {
    SC_METHOD(on_posedge);
    sensitive << clk.pos();
    dont_initialize();
  }
  uint32_t words() const { return static_cast<uint32_t>(words_.size()); }
  // MEM-01: fetch uses pc[IMEM_AW+1:2]; higher address bits are ignored (MAP-01 aliasing).
  uint32_t fetch(uint32_t pc) const { return words_[(pc >> 2) & (words() - 1)]; }
  // MEM-02 boot port: one 32-bit word per call; the caller (SPI slave) checks boot_hold.
  void boot_write(uint32_t index, uint32_t word) { words_[index & (words() - 1)] = word; }
  uint32_t boot_read(uint32_t index) const { return words_[index & (words() - 1)]; }
  // Backdoor load used by boot = "backdoor" (not a hardware path).
  void backdoor_load(const std::vector<uint32_t>& image) {
    for (size_t i = 0; i < image.size() && i < words_.size(); i++) words_[i] = image[i];
  }

 private:
  void on_posedge() {
    if (!rst_n.read()) std::fill(words_.begin(), words_.end(), 0u);
  }
  std::vector<uint32_t> words_;
};

// B9: DMEM_BYTES/4 words with 4 byte enables, combinational read, write on the rising edge (MEM-03).
class Dmem : public KsbSlave {
 public:
  Dmem(sc_module_name n, uint32_t bytes) : KsbSlave(n), words_(bytes / 4, 0) { window_mask_ = (bytes - 1) & ~3u; }

 protected:
  uint32_t idx(uint32_t off) const { return (off >> 2) & (static_cast<uint32_t>(words_.size()) - 1); }
  uint32_t read_reg(uint32_t off) override { return words_[idx(off)]; }
  void reset_state() override { std::fill(words_.begin(), words_.end(), 0u); }
  void clock_edge(const KsbAccess& a) override {
    if (!a.valid || !a.we) return;
    uint32_t& w = words_[idx(a.off)];
    for (int b = 0; b < 4; b++)
      if (a.be & (1u << b)) w = (w & ~(0xFFu << (8 * b))) | (a.wdata & (0xFFu << (8 * b)));
  }

 private:
  std::vector<uint32_t> words_;
};

}  // namespace vp_demo
