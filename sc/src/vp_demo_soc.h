// Copyright 2026 Dr. Kalam Silicon Forge
// SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
// Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
// compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
// the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
// applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
// BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// vp_demo_soc.h - the SystemC VP Demo top level as a SystemC model (VP-0), with the same port names and types
// that Verilator gives the RTL top vp_demo_soc (Spec section 2), so boards and test benches bind either one.
#pragma once
#include "ksb.h"
#include "vp_demo_regmap.h"
#include "memories.h"
#include "ksb_router.h"
#include "gpio_counters.h"
#include "spi.h"
#include "i2c.h"
#include "eklavya_core.h"
#include "rtl_views.h"
#include <map>
#include <memory>
#include <string>
#include <iostream>
#include <algorithm>

namespace vp_demo {

// Every block that vp_demo.toml [views] can switch between model, rtl and shadow.
inline const std::string kViewBlocks[] = {"gpio", "spim", "spis", "i2cm", "i2cs", "pc_unit", "decoder",
                                          "imm_gen", "regfile", "alu", "alu_adder", "br_cmp", "lsu"};

// Reset controller (RST-01, RST-02, TOP-03): 2-flop synchronisers on rst_n and boot_hold.
// The boot_hold synchroniser is reset to 1 by the synchronised reset, so a boot_hold applied during
// reset holds the core from the very first clock after reset (RST-04).
class ResetCtl : public sc_module {
 public:
  sc_in<bool> clk, rst_n, boot_hold;
  sc_out<bool> rst_n_s;      // synchronised chip reset, active low, to every block
  sc_out<bool> boot_hold_s;  // synchronised boot_hold (SPI slave boot port enable)
  sc_out<bool> core_hold;    // 1 = core held in reset
  VP_DEMO_HAS_PROCESS(ResetCtl);
  explicit ResetCtl(sc_module_name n)
      : sc_module(n), clk("clk"), rst_n("rst_n"), boot_hold("boot_hold"), rst_n_s("rst_n_s"),
        boot_hold_s("boot_hold_s"), core_hold("core_hold") {
    SC_METHOD(on_posedge);
    sensitive << clk.pos();
    dont_initialize();
  }
  void start_of_simulation() override { drive(); }

 private:
  bool r1_ = false, r2_ = false, b1_ = true, b2_ = true;
  void on_posedge() {
    const bool r2_before = r2_;
    r2_ = r1_;
    r1_ = rst_n.read();
    if (!r2_before) { b1_ = b2_ = true; }
    else { b2_ = b1_; b1_ = boot_hold.read(); }
    drive();
  }
  void drive() {
    rst_n_s.write(r2_);
    boot_hold_s.write(b2_);
    core_hold.write(!r2_ || b2_);
  }
};

// Which view each KSB slave uses (Arch-VP section 7): "model", "rtl" or "shadow".
using ViewMap = std::map<std::string, std::string>;

class VpDemoSoc : public sc_module {
 public:
  // ---- pins: identical names and types to the Verilated RTL top (Spec section 2) ----
  sc_in<bool> clk, rst_n, boot_hold;
  sc_out<bool> halted;
  sc_in<uint32_t> gpio_i;
  sc_out<uint32_t> gpio_o, gpio_oe;
  sc_out<bool> spim_sclk, spim_mosi;
  sc_in<bool> spim_miso;
  sc_out<uint32_t> spim_cs_n;
  sc_in<bool> spis_sclk, spis_mosi, spis_cs_n;
  sc_out<bool> spis_miso, spis_miso_oe;
  sc_in<bool> i2cm_scl_i, i2cm_sda_i;
  sc_out<bool> i2cm_scl_oe, i2cm_sda_oe;
  sc_in<bool> i2cs_scl_i, i2cs_sda_i;
  sc_out<bool> i2cs_scl_oe, i2cs_sda_oe;

  // ---- internal blocks (public so boards, tests and the debugger can inspect them) ----
  sc_signal<bool> rst_n_s{"rst_n_s"}, boot_hold_s{"boot_hold_s"}, core_hold{"core_hold"};
  ResetCtl rstctl;
  Imem imem;
  EklavyaCore core;
  KsbRouter router;
  Dmem dmem;
  Counters cnt;
  SimCtl sim;
  // The five peripheral blocks can each be a model, RTL or shadow view (vp_demo.toml [views], Arch-VP 7).
  // Each pointer holds whichever view was chosen; all three views of a block have the same ports.
  std::unique_ptr<sc_module> gpio_view, spim_view, spis_view, i2cm_view, i2cs_view;

  VpDemoSoc(sc_module_name n, const ViewMap& views = {}, uint32_t imem_bytes = reg::IMEM_BYTES,
           uint32_t dmem_bytes = reg::DMEM_BYTES)
      : sc_module(n),
        clk("clk"), rst_n("rst_n"), boot_hold("boot_hold"), halted("halted"),
        gpio_i("gpio_i"), gpio_o("gpio_o"), gpio_oe("gpio_oe"),
        spim_sclk("spim_sclk"), spim_mosi("spim_mosi"), spim_miso("spim_miso"), spim_cs_n("spim_cs_n"),
        spis_sclk("spis_sclk"), spis_mosi("spis_mosi"), spis_cs_n("spis_cs_n"), spis_miso("spis_miso"),
        spis_miso_oe("spis_miso_oe"),
        i2cm_scl_i("i2cm_scl_i"), i2cm_sda_i("i2cm_sda_i"), i2cm_scl_oe("i2cm_scl_oe"), i2cm_sda_oe("i2cm_sda_oe"),
        i2cs_scl_i("i2cs_scl_i"), i2cs_sda_i("i2cs_sda_i"), i2cs_scl_oe("i2cs_scl_oe"), i2cs_sda_oe("i2cs_sda_oe"),
        rstctl("rstctl"), imem("imem", imem_bytes), core("core", views), router("router", dmem_bytes),
        dmem("dmem", dmem_bytes), cnt("cnt"), sim("simctl") {
    rstctl.clk(clk); rstctl.rst_n(rst_n); rstctl.boot_hold(boot_hold);
    rstctl.rst_n_s(rst_n_s); rstctl.boot_hold_s(boot_hold_s); rstctl.core_hold(core_hold);

    imem.clk(clk); imem.rst_n(rst_n_s);
    core.clk(clk); core.core_hold(core_hold); core.halted(halted);
    core.imem = &imem;
    core.counters = &cnt;
    core.isock.bind(router.tsock);

    auto slave = [&](KsbSlave& s, Slave id) {
      s.clk(clk);
      s.rst_n(rst_n_s);
      router.isock[id]->bind(s.tsock);
    };
    slave(dmem, S_DMEM);
    slave(cnt, S_CNT);
    cnt.core_hold(core_hold);
    slave(sim, S_SIM);

    auto view_of = [&](const char* b) { return views.count(b) ? views.at(b) : std::string("model"); };
    // Each lambda binds one block's ports; `auto& v` is the model, RTL or shadow view.
    gpio_view = make_view<Gpio, GpioRtl, GpioShadow>("gpio", view_of("gpio"), [&](auto& v) {
      v.clk(clk); v.rst_n(rst_n_s); router.isock[S_GPIO]->bind(v.tsock);
      v.gpio_i(gpio_i); v.gpio_o(gpio_o); v.gpio_oe(gpio_oe);
    });
    spim_view = make_view<SpiMaster, SpimRtl, SpimShadow>("spim", view_of("spim"), [&](auto& v) {
      v.clk(clk); v.rst_n(rst_n_s); router.isock[S_SPIM]->bind(v.tsock);
      v.spim_sclk(spim_sclk); v.spim_mosi(spim_mosi); v.spim_miso(spim_miso); v.spim_cs_n(spim_cs_n);
    });
    spis_view = make_view<SpiSlave, SpisRtl, SpisShadow>("spis", view_of("spis"), [&](auto& v) {
      v.clk(clk); v.rst_n(rst_n_s); router.isock[S_SPIS]->bind(v.tsock);
      v.spis_sclk(spis_sclk); v.spis_mosi(spis_mosi); v.spis_cs_n(spis_cs_n);
      v.spis_miso(spis_miso); v.spis_miso_oe(spis_miso_oe); v.boot_hold_s(boot_hold_s);
      v.set_imem(&imem);
    });
    i2cm_view = make_view<I2cMaster, I2cmRtl, I2cmShadow>("i2cm", view_of("i2cm"), [&](auto& v) {
      v.clk(clk); v.rst_n(rst_n_s); router.isock[S_I2CM]->bind(v.tsock);
      v.i2cm_scl_i(i2cm_scl_i); v.i2cm_sda_i(i2cm_sda_i); v.i2cm_scl_oe(i2cm_scl_oe); v.i2cm_sda_oe(i2cm_sda_oe);
    });
    i2cs_view = make_view<I2cSlave, I2csRtl, I2csShadow>("i2cs", view_of("i2cs"), [&](auto& v) {
      v.clk(clk); v.rst_n(rst_n_s); router.isock[S_I2CS]->bind(v.tsock);
      v.i2cs_scl_i(i2cs_scl_i); v.i2cs_sda_i(i2cs_sda_i); v.i2cs_scl_oe(i2cs_scl_oe); v.i2cs_sda_oe(i2cs_sda_oe);
    });
    for (const auto& kv : views)
      if (!std::count(std::begin(kViewBlocks), std::end(kViewBlocks), kv.first)) {
        std::cerr << "vp_demo: views." << kv.first << " is not a block with views (gpio spim spis i2cm i2cs; "
                  << "pc_unit decoder imm_gen regfile alu alu_adder br_cmp lsu)" << std::endl;
        std::exit(2);
      }
  }
};

}  // namespace vp_demo
