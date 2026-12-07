// Copyright 2026 Dr. Kalam Silicon Forge
// SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
// Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
// compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
// the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
// applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
// BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// rtl_views.h - VP-1: run any KSB slave block as Verilator RTL inside the SystemC chip.
//
// Every block can be used in one of three views, chosen per block in vp_demo.toml ([views]):
//   model  - the instructor's SystemC model (the cycle-exact reference)
//   rtl    - Verilated SystemVerilog (the reference RTL in rtl_ref/, or the student's own file)
//   shadow - model and RTL side by side on the same inputs; the chip uses the RTL; the run stops at the
//            first clock where any output pin or any read data differs (Arch-VP 7.4)
// The three views of a block have exactly the same outer ports, so VpDemoSoc binds them the same way.
//
// KsbPinBridge turns each TLM access from the core into one KSB cycle on pins (Spec section 5): at the
// falling edge it drives ksb_sel/re/we/addr/be/wdata, lets the Verilated RTL settle for a few delta cycles,
// returns ksb_rdata (combinational read, KSB-02), and keeps the request on the pins until the next rising
// edge, where the RTL registers the store or read side effect (KSB-01, KSB-03). It then drops them.
// Students never write bus-protocol code: the bridge is instructor-provided.
//
// Build: make -C sc RTL="spim spis i2cm i2cs gpio"   (or RTL=all; SRC_<block>=file to use your own RTL)
#pragma once
#include "ksb.h"
#include "gpio_counters.h"
#include "spi.h"
#include "i2c.h"
#include "memories.h"
#include <tlm_utils/simple_initiator_socket.h>
#include <functional>
#include <iostream>
#include <memory>
#include <sstream>
#include <type_traits>

namespace vp_demo {

// Called on the first shadow-mode difference; the board turns it into a SHADOW result with cycle and PC.
inline std::function<void(const std::string&)>& shadow_fail_hook() {
  static std::function<void(const std::string&)> h;
  return h;
}

class KsbPinBridge : public sc_module {
 public:
  tlm_utils::simple_target_socket<KsbPinBridge> tsock;
  sc_in<bool> clk;
  sc_signal<bool> ksb_sel{"ksb_sel"}, ksb_re{"ksb_re"}, ksb_we{"ksb_we"};
  sc_signal<uint32_t> ksb_addr{"ksb_addr"}, ksb_be{"ksb_be"}, ksb_wdata{"ksb_wdata"}, ksb_rdata{"ksb_rdata"};
  VP_DEMO_HAS_PROCESS(KsbPinBridge);
  explicit KsbPinBridge(sc_module_name n) : sc_module(n), tsock("tsock"), clk("clk") {
    tsock.register_b_transport(this, &KsbPinBridge::b_transport);
    SC_METHOD(drive);  // the only process that writes the KSB pins
    sensitive << clk.pos() << req_ev_;
    dont_initialize();
  }
  // Bind the bridge pins to a Verilated KSB slave (any module following the Arch-VP 7.2 convention).
  template <class V>
  void connect(V& rtl) {
    rtl.ksb_sel(ksb_sel); rtl.ksb_re(ksb_re); rtl.ksb_we(ksb_we);
    rtl.ksb_addr(ksb_addr); rtl.ksb_be(ksb_be); rtl.ksb_wdata(ksb_wdata); rtl.ksb_rdata(ksb_rdata);
  }

 private:
  struct Req { bool we = false; uint32_t addr = 0, be = 0, wdata = 0; } req_;
  sc_event req_ev_;
  bool active_ = false;
  void b_transport(tlm::tlm_generic_payload& t, sc_time&) {
    req_.we = t.is_write();
    req_.addr = static_cast<uint32_t>(t.get_address());
    req_.be = t.is_write() ? tlm_get_be(t) : 0xF;
    req_.wdata = t.is_write() ? tlm_get_u32(t) : 0;
    req_ev_.notify(SC_ZERO_TIME);
    for (int i = 0; i < 6; i++) wait(SC_ZERO_TIME);  // pins asserted, RTL settled, ksb_rdata updated
    if (t.is_read()) tlm_put_u32(t, ksb_rdata.read());
    t.set_response_status(tlm::TLM_OK_RESPONSE);
  }
  void drive() {
    if (req_ev_.triggered()) {  // falling edge: put this cycle's access on the pins
      ksb_sel.write(true); ksb_re.write(!req_.we); ksb_we.write(req_.we);
      ksb_addr.write(req_.addr); ksb_be.write(req_.be); ksb_wdata.write(req_.wdata);
      active_ = true;
    } else if (active_) {       // rising edge: the RTL sampled the access; drop it one delta later
      active_ = false;
      ksb_sel.write(false); ksb_re.write(false); ksb_we.write(false);
      ksb_be.write(0); ksb_wdata.write(0);
    }
  }
};

// Common part of every shadow view: forwards each access to the model and to the RTL, returns the RTL's
// read data, and stops the run at the first difference in read data or in any compared pin.
class ShadowCore : public sc_module {
 public:
  tlm_utils::simple_target_socket<ShadowCore> tsock;
  tlm_utils::simple_initiator_socket<ShadowCore> to_model, to_rtl;
  ShadowCore(sc_module_name n, std::string block)
      : sc_module(n), tsock("tsock"), to_model("to_model"), to_rtl("to_rtl"), block_(std::move(block)) {
    tsock.register_b_transport(this, &ShadowCore::b_transport);
  }

 protected:
  std::string block_;
  bool failed_ = false;
  template <class T>
  void check(const char* sig, const T& rtl, const T& model) {
    if (failed_ || rtl == model) return;
    failed_ = true;
    std::ostringstream s;
    s << block_ << "." << sig << " rtl=0x" << std::hex << uint64_t(rtl) << " model=0x" << uint64_t(model);
    std::cout << "SHADOW MISMATCH: " << s.str() << std::endl;
    if (shadow_fail_hook()) shadow_fail_hook()(s.str());
    else sc_stop();
  }

 private:
  void b_transport(tlm::tlm_generic_payload& t, sc_time& d) {
    uint32_t data = tlm_get_u32(t);
    uint8_t mdata[4];
    tlm::tlm_generic_payload m;
    m.set_command(t.get_command());
    m.set_address(t.get_address());
    std::memcpy(mdata, &data, 4);
    m.set_data_ptr(mdata);
    m.set_data_length(4);
    m.set_streaming_width(4);
    m.set_byte_enable_ptr(t.get_byte_enable_ptr());
    m.set_byte_enable_length(t.get_byte_enable_length());
    to_model->b_transport(m, d);
    to_rtl->b_transport(t, d);
    if (t.is_read()) {
      std::ostringstream s;
      s << "ksb_rdata@0x" << std::hex << (t.get_address() & 0xFF);
      check(s.str().c_str(), tlm_get_u32(t), tlm_get_u32(m));
    }
  }
};

// Placeholder for a view that this build does not contain (its RTL was not Verilated).
struct NoView {};

}  // namespace vp_demo

// =====================================================================================================
// One section per block. Each is compiled only when its RTL is Verilated into this build
// (the Makefile defines VP_DEMO_RTL_<BLOCK>).
// =====================================================================================================

// ----------------------------------------------- GPIO (B11) -----------------------------------------
#ifdef VP_DEMO_RTL_GPIO
#include "Vgpio.h"
namespace vp_demo {
class GpioRtl : public sc_module {
 public:
  sc_in<bool> clk, rst_n;
  sc_in<uint32_t> gpio_i;
  sc_out<uint32_t> gpio_o, gpio_oe;
  KsbPinBridge bridge;
  Vgpio rtl;
  tlm_utils::simple_target_socket<KsbPinBridge>& tsock;
  explicit GpioRtl(sc_module_name n)
      : sc_module(n), clk("clk"), rst_n("rst_n"), gpio_i("gpio_i"), gpio_o("gpio_o"), gpio_oe("gpio_oe"),
        bridge("bridge"), rtl("rtl"), tsock(bridge.tsock) {
    bridge.clk(clk); bridge.connect(rtl);
    rtl.clk(clk); rtl.rst_n(rst_n);
    rtl.gpio_i(gpio_i); rtl.gpio_o(gpio_o); rtl.gpio_oe(gpio_oe);
  }
};
class GpioShadow : public ShadowCore {
 public:
  sc_in<bool> clk, rst_n;
  sc_in<uint32_t> gpio_i;
  sc_out<uint32_t> gpio_o, gpio_oe;
  Gpio model;
  GpioRtl rtl;
  sc_signal<uint32_t> m_o{"m_o"}, m_oe{"m_oe"};
  VP_DEMO_HAS_PROCESS(GpioShadow);
  explicit GpioShadow(sc_module_name n)
      : ShadowCore(n, "gpio"), clk("clk"), rst_n("rst_n"), gpio_i("gpio_i"), gpio_o("gpio_o"), gpio_oe("gpio_oe"),
        model("model"), rtl("rtl") {
    to_model.bind(model.tsock); to_rtl.bind(rtl.tsock);
    model.clk(clk); model.rst_n(rst_n); model.gpio_i(gpio_i); model.gpio_o(m_o); model.gpio_oe(m_oe);
    rtl.clk(clk); rtl.rst_n(rst_n); rtl.gpio_i(gpio_i); rtl.gpio_o(gpio_o); rtl.gpio_oe(gpio_oe);
    SC_METHOD(compare); sensitive << clk.neg(); dont_initialize();
  }
  void compare() {  // outputs are stable at the falling edge
    check("gpio_o", gpio_o.read(), m_o.read());
    check("gpio_oe", gpio_oe.read(), m_oe.read());
  }
};
}  // namespace vp_demo
#else
namespace vp_demo { using GpioRtl = NoView; using GpioShadow = NoView; }
#endif

// ----------------------------------------------- SPI master (P1) ------------------------------------
#ifdef VP_DEMO_RTL_SPIM
#include "Vspim.h"
namespace vp_demo {
class SpimRtl : public sc_module {
 public:
  sc_in<bool> clk, rst_n;
  sc_out<bool> spim_sclk, spim_mosi;
  sc_in<bool> spim_miso;
  sc_out<uint32_t> spim_cs_n;
  KsbPinBridge bridge;
  Vspim rtl;
  tlm_utils::simple_target_socket<KsbPinBridge>& tsock;
  explicit SpimRtl(sc_module_name n)
      : sc_module(n), clk("clk"), rst_n("rst_n"), spim_sclk("spim_sclk"), spim_mosi("spim_mosi"),
        spim_miso("spim_miso"), spim_cs_n("spim_cs_n"), bridge("bridge"), rtl("rtl"), tsock(bridge.tsock) {
    bridge.clk(clk); bridge.connect(rtl);
    rtl.clk(clk); rtl.rst_n(rst_n);
    rtl.spim_sclk(spim_sclk); rtl.spim_mosi(spim_mosi); rtl.spim_miso(spim_miso); rtl.spim_cs_n(spim_cs_n);
  }
};
class SpimShadow : public ShadowCore {
 public:
  sc_in<bool> clk, rst_n;
  sc_out<bool> spim_sclk, spim_mosi;
  sc_in<bool> spim_miso;
  sc_out<uint32_t> spim_cs_n;
  SpiMaster model;
  SpimRtl rtl;
  sc_signal<bool> m_sclk{"m_sclk"}, m_mosi{"m_mosi"};
  sc_signal<uint32_t> m_cs_n{"m_cs_n"};
  VP_DEMO_HAS_PROCESS(SpimShadow);
  explicit SpimShadow(sc_module_name n)
      : ShadowCore(n, "spim"), clk("clk"), rst_n("rst_n"), spim_sclk("spim_sclk"), spim_mosi("spim_mosi"),
        spim_miso("spim_miso"), spim_cs_n("spim_cs_n"), model("model"), rtl("rtl") {
    to_model.bind(model.tsock); to_rtl.bind(rtl.tsock);
    model.clk(clk); model.rst_n(rst_n); model.spim_miso(spim_miso);
    model.spim_sclk(m_sclk); model.spim_mosi(m_mosi); model.spim_cs_n(m_cs_n);
    rtl.clk(clk); rtl.rst_n(rst_n); rtl.spim_miso(spim_miso);
    rtl.spim_sclk(spim_sclk); rtl.spim_mosi(spim_mosi); rtl.spim_cs_n(spim_cs_n);
    SC_METHOD(compare); sensitive << clk.neg(); dont_initialize();
  }
  void compare() {
    check("spim_sclk", spim_sclk.read(), m_sclk.read());
    check("spim_mosi", spim_mosi.read(), m_mosi.read());
    check("spim_cs_n", spim_cs_n.read(), m_cs_n.read());
  }
};
}  // namespace vp_demo
#else
namespace vp_demo { using SpimRtl = NoView; using SpimShadow = NoView; }
#endif

// ----------------------------------------------- SPI slave + boot (P2) ------------------------------
#ifdef VP_DEMO_RTL_SPIS
#include "Vspis.h"
namespace vp_demo {
// The RTL's boot port is joined to the SystemC instruction memory here: a write request is applied at the
// rising edge it belongs to (read before the edge, as a flop would), and the read port is answered
// combinationally from the memory.
class SpisRtl : public sc_module {
 public:
  sc_in<bool> clk, rst_n, boot_hold_s;
  sc_in<bool> spis_sclk, spis_mosi, spis_cs_n;
  sc_out<bool> spis_miso, spis_miso_oe;
  KsbPinBridge bridge;
  Vspis rtl;
  tlm_utils::simple_target_socket<KsbPinBridge>& tsock;
  sc_signal<bool> imem_we{"imem_we"};
  sc_signal<uint32_t> imem_widx{"imem_widx"}, imem_wdata{"imem_wdata"}, imem_ridx{"imem_ridx"}, imem_rdata{"imem_rdata"};
  void set_imem(Imem* m) { imem_ = m; }
  VP_DEMO_HAS_PROCESS(SpisRtl);
  explicit SpisRtl(sc_module_name n)
      : sc_module(n), clk("clk"), rst_n("rst_n"), boot_hold_s("boot_hold_s"), spis_sclk("spis_sclk"),
        spis_mosi("spis_mosi"), spis_cs_n("spis_cs_n"), spis_miso("spis_miso"), spis_miso_oe("spis_miso_oe"),
        bridge("bridge"), rtl("rtl"), tsock(bridge.tsock) {
    bridge.clk(clk); bridge.connect(rtl);
    rtl.clk(clk); rtl.rst_n(rst_n); rtl.boot_hold_i(boot_hold_s);
    rtl.spis_sclk(spis_sclk); rtl.spis_mosi(spis_mosi); rtl.spis_cs_n(spis_cs_n);
    rtl.spis_miso(spis_miso); rtl.spis_miso_oe(spis_miso_oe);
    rtl.imem_we_o(imem_we); rtl.imem_widx_o(imem_widx); rtl.imem_wdata_o(imem_wdata);
    rtl.imem_ridx_o(imem_ridx); rtl.imem_rdata_i(imem_rdata);
    SC_METHOD(boot_write); sensitive << clk.pos(); dont_initialize();
    SC_METHOD(boot_read); sensitive << imem_ridx << clk;
  }

 private:
  Imem* imem_ = nullptr;
  void boot_write() {
    if (imem_we.read()) imem_->boot_write(imem_widx.read(), imem_wdata.read());
  }
  void boot_read() {
    if (imem_) imem_rdata.write(imem_->boot_read(imem_ridx.read()));
  }
};
class SpisShadow : public ShadowCore {
 public:
  sc_in<bool> clk, rst_n, boot_hold_s;
  sc_in<bool> spis_sclk, spis_mosi, spis_cs_n;
  sc_out<bool> spis_miso, spis_miso_oe;
  SpiSlave model;
  SpisRtl rtl;
  sc_signal<bool> m_miso{"m_miso"}, m_miso_oe{"m_miso_oe"};
  void set_imem(Imem* m) { model.set_imem(m); rtl.set_imem(m); }
  VP_DEMO_HAS_PROCESS(SpisShadow);
  explicit SpisShadow(sc_module_name n)
      : ShadowCore(n, "spis"), clk("clk"), rst_n("rst_n"), boot_hold_s("boot_hold_s"), spis_sclk("spis_sclk"),
        spis_mosi("spis_mosi"), spis_cs_n("spis_cs_n"), spis_miso("spis_miso"), spis_miso_oe("spis_miso_oe"),
        model("model"), rtl("rtl") {
    to_model.bind(model.tsock); to_rtl.bind(rtl.tsock);
    model.clk(clk); model.rst_n(rst_n); model.boot_hold_s(boot_hold_s);
    model.spis_sclk(spis_sclk); model.spis_mosi(spis_mosi); model.spis_cs_n(spis_cs_n);
    model.spis_miso(m_miso); model.spis_miso_oe(m_miso_oe);
    rtl.clk(clk); rtl.rst_n(rst_n); rtl.boot_hold_s(boot_hold_s);
    rtl.spis_sclk(spis_sclk); rtl.spis_mosi(spis_mosi); rtl.spis_cs_n(spis_cs_n);
    rtl.spis_miso(spis_miso); rtl.spis_miso_oe(spis_miso_oe);
    SC_METHOD(compare); sensitive << clk.neg(); dont_initialize();
  }
  void compare() {
    check("spis_miso", spis_miso.read(), m_miso.read());
    check("spis_miso_oe", spis_miso_oe.read(), m_miso_oe.read());
  }
};
}  // namespace vp_demo
#else
namespace vp_demo { using SpisRtl = NoView; using SpisShadow = NoView; }
#endif

// ----------------------------------------------- I2C master (P3) ------------------------------------
#ifdef VP_DEMO_RTL_I2CM
#include "Vi2cm.h"
namespace vp_demo {
class I2cmRtl : public sc_module {
 public:
  sc_in<bool> clk, rst_n;
  sc_in<bool> i2cm_scl_i, i2cm_sda_i;
  sc_out<bool> i2cm_scl_oe, i2cm_sda_oe;
  KsbPinBridge bridge;
  Vi2cm rtl;
  tlm_utils::simple_target_socket<KsbPinBridge>& tsock;
  explicit I2cmRtl(sc_module_name n)
      : sc_module(n), clk("clk"), rst_n("rst_n"), i2cm_scl_i("i2cm_scl_i"), i2cm_sda_i("i2cm_sda_i"),
        i2cm_scl_oe("i2cm_scl_oe"), i2cm_sda_oe("i2cm_sda_oe"), bridge("bridge"), rtl("rtl"), tsock(bridge.tsock) {
    bridge.clk(clk); bridge.connect(rtl);
    rtl.clk(clk); rtl.rst_n(rst_n);
    rtl.i2cm_scl_i(i2cm_scl_i); rtl.i2cm_sda_i(i2cm_sda_i); rtl.i2cm_scl_oe(i2cm_scl_oe); rtl.i2cm_sda_oe(i2cm_sda_oe);
  }
};
class I2cmShadow : public ShadowCore {
 public:
  sc_in<bool> clk, rst_n;
  sc_in<bool> i2cm_scl_i, i2cm_sda_i;
  sc_out<bool> i2cm_scl_oe, i2cm_sda_oe;
  I2cMaster model;
  I2cmRtl rtl;
  sc_signal<bool> m_scl_oe{"m_scl_oe"}, m_sda_oe{"m_sda_oe"};
  VP_DEMO_HAS_PROCESS(I2cmShadow);
  explicit I2cmShadow(sc_module_name n)
      : ShadowCore(n, "i2cm"), clk("clk"), rst_n("rst_n"), i2cm_scl_i("i2cm_scl_i"), i2cm_sda_i("i2cm_sda_i"),
        i2cm_scl_oe("i2cm_scl_oe"), i2cm_sda_oe("i2cm_sda_oe"), model("model"), rtl("rtl") {
    to_model.bind(model.tsock); to_rtl.bind(rtl.tsock);
    model.clk(clk); model.rst_n(rst_n); model.i2cm_scl_i(i2cm_scl_i); model.i2cm_sda_i(i2cm_sda_i);
    model.i2cm_scl_oe(m_scl_oe); model.i2cm_sda_oe(m_sda_oe);
    rtl.clk(clk); rtl.rst_n(rst_n); rtl.i2cm_scl_i(i2cm_scl_i); rtl.i2cm_sda_i(i2cm_sda_i);
    rtl.i2cm_scl_oe(i2cm_scl_oe); rtl.i2cm_sda_oe(i2cm_sda_oe);
    SC_METHOD(compare); sensitive << clk.neg(); dont_initialize();
  }
  void compare() {
    check("i2cm_scl_oe", i2cm_scl_oe.read(), m_scl_oe.read());
    check("i2cm_sda_oe", i2cm_sda_oe.read(), m_sda_oe.read());
  }
};
}  // namespace vp_demo
#else
namespace vp_demo { using I2cmRtl = NoView; using I2cmShadow = NoView; }
#endif

// ----------------------------------------------- I2C slave (P4) -------------------------------------
#ifdef VP_DEMO_RTL_I2CS
#include "Vi2cs.h"
namespace vp_demo {
class I2csRtl : public sc_module {
 public:
  sc_in<bool> clk, rst_n;
  sc_in<bool> i2cs_scl_i, i2cs_sda_i;
  sc_out<bool> i2cs_scl_oe, i2cs_sda_oe;
  KsbPinBridge bridge;
  Vi2cs rtl;
  tlm_utils::simple_target_socket<KsbPinBridge>& tsock;
  explicit I2csRtl(sc_module_name n)
      : sc_module(n), clk("clk"), rst_n("rst_n"), i2cs_scl_i("i2cs_scl_i"), i2cs_sda_i("i2cs_sda_i"),
        i2cs_scl_oe("i2cs_scl_oe"), i2cs_sda_oe("i2cs_sda_oe"), bridge("bridge"), rtl("rtl"), tsock(bridge.tsock) {
    bridge.clk(clk); bridge.connect(rtl);
    rtl.clk(clk); rtl.rst_n(rst_n);
    rtl.i2cs_scl_i(i2cs_scl_i); rtl.i2cs_sda_i(i2cs_sda_i); rtl.i2cs_scl_oe(i2cs_scl_oe); rtl.i2cs_sda_oe(i2cs_sda_oe);
  }
};
class I2csShadow : public ShadowCore {
 public:
  sc_in<bool> clk, rst_n;
  sc_in<bool> i2cs_scl_i, i2cs_sda_i;
  sc_out<bool> i2cs_scl_oe, i2cs_sda_oe;
  I2cSlave model;
  I2csRtl rtl;
  sc_signal<bool> m_scl_oe{"m_scl_oe"}, m_sda_oe{"m_sda_oe"};
  VP_DEMO_HAS_PROCESS(I2csShadow);
  explicit I2csShadow(sc_module_name n)
      : ShadowCore(n, "i2cs"), clk("clk"), rst_n("rst_n"), i2cs_scl_i("i2cs_scl_i"), i2cs_sda_i("i2cs_sda_i"),
        i2cs_scl_oe("i2cs_scl_oe"), i2cs_sda_oe("i2cs_sda_oe"), model("model"), rtl("rtl") {
    to_model.bind(model.tsock); to_rtl.bind(rtl.tsock);
    model.clk(clk); model.rst_n(rst_n); model.i2cs_scl_i(i2cs_scl_i); model.i2cs_sda_i(i2cs_sda_i);
    model.i2cs_scl_oe(m_scl_oe); model.i2cs_sda_oe(m_sda_oe);
    rtl.clk(clk); rtl.rst_n(rst_n); rtl.i2cs_scl_i(i2cs_scl_i); rtl.i2cs_sda_i(i2cs_sda_i);
    rtl.i2cs_scl_oe(i2cs_scl_oe); rtl.i2cs_sda_oe(i2cs_sda_oe);
    SC_METHOD(compare); sensitive << clk.neg(); dont_initialize();
  }
  void compare() {
    check("i2cs_scl_oe", i2cs_scl_oe.read(), m_scl_oe.read());
    check("i2cs_sda_oe", i2cs_sda_oe.read(), m_sda_oe.read());
  }
};
}  // namespace vp_demo
#else
namespace vp_demo { using I2csRtl = NoView; using I2csShadow = NoView; }
#endif

namespace vp_demo {
// Create the requested view of one block and bind it with `bind` (the same code for all three views).
template <class Model, class Rtl, class Shadow, class Bind>
std::unique_ptr<sc_module> make_view(const std::string& block, const std::string& view, Bind bind) {
  const char* nm = block.c_str();
  if (view == "model") { auto p = std::make_unique<Model>(nm); bind(*p); return p; }
  if constexpr (!std::is_same<Rtl, NoView>::value) {
    if (view == "rtl") { auto p = std::make_unique<Rtl>(nm); bind(*p); return p; }
  }
  if constexpr (!std::is_same<Shadow, NoView>::value) {
    if (view == "shadow") { auto p = std::make_unique<Shadow>(nm); bind(*p); return p; }
  }
  if (view == "rtl" || view == "shadow")
    std::cerr << "vp_demo: views." << block << " = \"" << view << "\" needs the RTL view in this build: "
              << "make -C sc RTL=" << block << "  (then use sc/build/vp_demo_rtl)" << std::endl;
  else
    std::cerr << "vp_demo: views." << block << " = \"" << view << "\" is not model, rtl or shadow" << std::endl;
  std::exit(2);
}
}  // namespace vp_demo
