// Copyright 2026 Dr. Kalam Silicon Forge
// SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
// Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
// compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
// the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
// applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
// BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// gpio_counters.h - B11 GPIO and 64-bit counters, P5 simulation control (Spec section 7).
#pragma once
#include "ksb.h"
#include "vp_demo_regmap.h"
#include <functional>
#include <iostream>
#include <string>

namespace vp_demo {
using namespace reg;

// B11 gpio: OUT/OE registers, set/clear/toggle, IN through a 2-flop synchroniser that resets to 0 (GPIO-01, GPIO-02).
class Gpio : public KsbSlave {
 public:
  sc_in<uint32_t> gpio_i;
  sc_out<uint32_t> gpio_o;
  sc_out<uint32_t> gpio_oe;
  explicit Gpio(sc_module_name n) : KsbSlave(n), gpio_i("gpio_i"), gpio_o("gpio_o"), gpio_oe("gpio_oe") { reset_state(); }

 protected:
  uint32_t out_ = 0, oe_ = 0, s1_ = 0, s2_ = 0;
  uint32_t read_reg(uint32_t off) override {
    switch (off) {
      case GPIO_OUT: return out_;
      case GPIO_OE: return oe_;
      case GPIO_IN: return s2_;
      default: return 0;  // WO registers and register-less offsets read 0 (MAP-06)
    }
  }
  void reset_state() override {
    out_ = oe_ = s1_ = s2_ = 0;
    drive();
  }
  void clock_edge(const KsbAccess& a) override {
    s2_ = s1_;
    s1_ = gpio_i.read() & 0xFFu;
    if (a.valid && a.we) {
      uint32_t w = a.wdata & 0xFFu;
      switch (a.off) {
        case GPIO_OUT: out_ = w; break;
        case GPIO_OE: oe_ = w; break;
        case GPIO_OUT_SET: out_ |= w; break;
        case GPIO_OUT_CLR: out_ &= ~w; break;
        case GPIO_OUT_TGL: out_ ^= w; break;
        default: break;  // IN is read-only; writes ignored
      }
    }
    drive();
  }
  void drive() {
    if (!ports_ready_) return;
    gpio_o.write(out_);
    gpio_oe.write(oe_);
  }
};

// B11 counters: CYCLE and INSTRET, 64 bits each (CNT-01 to CNT-06).
//  * Reset to 0; held at 0 while the core is held (boot_hold), counting from the first clock the core runs.
//  * A _LO read returns the value at the start of that clock and, on the closing edge, latches bits [63:32]
//    of that same value into the _HI register.
class Counters : public KsbSlave {
 public:
  sc_in<bool> core_hold;  // 1 while the core is held in reset (synchronised rst_n = 0 or boot_hold = 1)
  explicit Counters(sc_module_name n) : KsbSlave(n), core_hold("core_hold") { reset_state(); }
  void retire() { retire_pending_ = true; }  // called by the core for every retired instruction
  uint64_t cycle() const { return cycle_; }
  uint64_t instret() const { return instret_; }

 protected:
  uint64_t cycle_ = 0, instret_ = 0;
  uint32_t cycle_hi_q_ = 0, instret_hi_q_ = 0;
  bool retire_pending_ = false;
  uint32_t read_reg(uint32_t off) override {
    switch (off) {
      case CNT_CYCLE_LO: return static_cast<uint32_t>(cycle_);
      case CNT_CYCLE_HI: return cycle_hi_q_;
      case CNT_INSTRET_LO: return static_cast<uint32_t>(instret_);
      case CNT_INSTRET_HI: return instret_hi_q_;
      default: return 0;
    }
  }
  void reset_state() override {
    cycle_ = instret_ = 0;
    cycle_hi_q_ = instret_hi_q_ = 0;
    retire_pending_ = false;
  }
  void clock_edge(const KsbAccess& a) override {
    // Latch on _LO read (value from the start of this clock). Writes to read-only registers are ignored.
    if (a.valid && !a.we) {
      if (a.off == CNT_CYCLE_LO) cycle_hi_q_ = static_cast<uint32_t>(cycle_ >> 32);
      if (a.off == CNT_INSTRET_LO) instret_hi_q_ = static_cast<uint32_t>(instret_ >> 32);
    }
    if (core_hold.read()) {
      cycle_ = instret_ = 0;
    } else {
      cycle_++;
      if (retire_pending_) instret_++;
    }
    retire_pending_ = false;
  }
};

// P5 simulation control (SIM-01): PUTC prints a character, EXIT ends the run with a code.
class SimCtl : public KsbSlave {
 public:
  std::function<void(uint32_t)> on_exit;  // set by the board
  std::string prefix;                     // printed before each line (e.g. "[soc_b] ")
  explicit SimCtl(sc_module_name n) : KsbSlave(n) {}

 protected:
  std::string line_;
  uint32_t read_reg(uint32_t) override { return 0; }  // both registers are write-only
  void reset_state() override {}
  void clock_edge(const KsbAccess& a) override {
    if (!a.valid || !a.we) return;
    if (a.off == SIM_PUTC) {
      char c = static_cast<char>(a.wdata & 0xFF);
      if (c == '\n') {
        std::cout << prefix << line_ << std::endl;
        line_.clear();
      } else {
        line_ += c;
      }
    } else if (a.off == SIM_EXIT) {
      if (!line_.empty()) {
        std::cout << prefix << line_ << std::endl;
        line_.clear();
      }
      if (on_exit) on_exit(a.wdata);
    }
  }
};

}  // namespace vp_demo
