// Copyright 2026 Dr. Kalam Silicon Forge
// SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
// Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
// compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
// the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
// applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
// BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// board.h - what surrounds the chip in the virtual prototype: clock, reset and boot_hold control, the
// external SPI host that boots the chip (Spec section 6), SPI and I2C wiring, an external I2C register
// device, GPIO stimulus and the run controller (pass/fail, halt, timeout).
//
// Boards: "single" = one SoC; its SPI master chip select 0 is wired to its own SPI slave after boot
//         (spi_loopback) and its I2C master and slave share one bus with an optional external device.
//         "duo"    = two SoCs; SoC A's SPI master drives SoC B's SPI slave, A's GPIO[1:0] drive B's GPIO
//         inputs (used to tell B which SPI mode to use). Both are booted over SPI by their own host.
#pragma once
#include "vp_demo_soc.h"
#include "util.h"
#include <tlm_utils/simple_initiator_socket.h>
#include <fstream>
#include <functional>
#include <memory>
#include <vector>

namespace vp_demo {

// All signals around one SoC.
struct SocWires {
  sc_signal<bool> rst_n, boot_hold, halted;
  sc_signal<uint32_t> gpio_i, gpio_o, gpio_oe, spim_cs_n;
  sc_signal<bool> spim_sclk, spim_mosi, spim_miso;
  sc_signal<bool> spis_sclk, spis_mosi, spis_cs_n, spis_miso, spis_miso_oe;
  sc_signal<bool> i2cm_scl_i, i2cm_sda_i, i2cm_scl_oe, i2cm_sda_oe;
  sc_signal<bool> i2cs_scl_i, i2cs_sda_i, i2cs_scl_oe, i2cs_sda_oe;
  // the external SPI host's own outputs (muxed onto spis_* while it owns the slave)
  sc_signal<bool> host_sclk, host_mosi, host_cs_n;
  sc_signal<bool> host_owns{sc_gen_unique_name("host_owns"), true};

  void bind(VpDemoSoc& s, sc_clock& clk) {
    s.clk(clk); s.rst_n(rst_n); s.boot_hold(boot_hold); s.halted(halted);
    s.gpio_i(gpio_i); s.gpio_o(gpio_o); s.gpio_oe(gpio_oe);
    s.spim_sclk(spim_sclk); s.spim_mosi(spim_mosi); s.spim_miso(spim_miso); s.spim_cs_n(spim_cs_n);
    s.spis_sclk(spis_sclk); s.spis_mosi(spis_mosi); s.spis_cs_n(spis_cs_n); s.spis_miso(spis_miso);
    s.spis_miso_oe(spis_miso_oe);
    s.i2cm_scl_i(i2cm_scl_i); s.i2cm_sda_i(i2cm_sda_i); s.i2cm_scl_oe(i2cm_scl_oe); s.i2cm_sda_oe(i2cm_sda_oe);
    s.i2cs_scl_i(i2cs_scl_i); s.i2cs_sda_i(i2cs_sda_i); s.i2cs_scl_oe(i2cs_scl_oe); s.i2cs_sda_oe(i2cs_sda_oe);
  }
};

struct RunResult {
  std::string status = "TIMEOUT";  // PASS, FAIL, HALT, TIMEOUT, BOOTFAIL, SHADOW
  uint32_t code = 0;
  std::string detail;
};

class Board : public sc_module {
 public:
  sc_clock clk;
  std::vector<std::unique_ptr<SocWires>> w;
  std::vector<std::unique_ptr<VpDemoSoc>> soc;
  std::unique_ptr<I2cSlave> i2c_dev;  // external I2C register device (16 registers)
  sc_signal<bool> dev_scl_oe, dev_sda_oe, i2c_scl, i2c_sda, dev_rst_n;
  sc_signal<bool> zero_b{"zero_b"};
  tlm_utils::simple_initiator_socket<Board> dev_unused_bus;
  RunResult result;
  bool done = false;

  VP_DEMO_HAS_PROCESS(Board);
  Board(sc_module_name n, const Settings& cfg)
      : sc_module(n), clk("clk", sc_time(40, SC_NS), 0.5, sc_time(40, SC_NS), true), dev_unused_bus("dev_unused_bus"),
        cfg_(cfg) {
    board_ = cfg.str("run.board", "single");
    const int nsoc = board_ == "duo" ? 2 : 1;
    ViewMap views;
    for (auto& kv : cfg.kv)
      if (kv.first.rfind("views.", 0) == 0) views[kv.first.substr(6)] = kv.second;
    const uint32_t ib = cfg.num("soc.imem_bytes", reg::IMEM_BYTES), db = cfg.num("soc.dmem_bytes", reg::DMEM_BYTES);
    if (ib != 256 && ib != 512 && ib != 1024) throw std::runtime_error("soc.imem_bytes must be 256, 512 or 1024 (MAP-05)");
    if (db < 256 || db > 4096 || (db & (db - 1))) throw std::runtime_error("soc.dmem_bytes must be a power of two, 256-4096");
    for (int i = 0; i < nsoc; i++) {
      w.push_back(std::make_unique<SocWires>());
      // Only SoC A takes student views; SoC B in the duo board is always the reference model.
      soc.push_back(std::make_unique<VpDemoSoc>(i == 0 ? "soc_a" : "soc_b", i == 0 ? views : ViewMap{}, ib, db));
      w[i]->bind(*soc[i], clk);
      soc[i]->sim.prefix = nsoc > 1 ? (i == 0 ? "[A] " : "[B] ") : "";
      soc[i]->sim.on_exit = [this, i](uint32_t code) { on_exit(i, code); };
    }
    fw_.push_back(load_firmware(cfg.str("run.firmware"), ib));
    if (nsoc > 1) fw_.push_back(load_firmware(cfg.str("run.firmware_b", "fw/prebuilt/spis_follow.elf"), ib));

    // External I2C device on SoC A's bus: 16 registers, optional clock stretching.
    if (cfg.flag("board.i2c_device", true)) {
      i2c_dev = std::make_unique<I2cSlave>("i2c_dev", 16, cfg.num("board.i2c_device_addr", 0x50),
                                           cfg.num("board.i2c_stretch", 0));
      i2c_dev->clk(clk); i2c_dev->rst_n(dev_rst_n);
      i2c_dev->i2cs_scl_i(i2c_scl); i2c_dev->i2cs_sda_i(i2c_sda);
      i2c_dev->i2cs_scl_oe(dev_scl_oe); i2c_dev->i2cs_sda_oe(dev_sda_oe);
      dev_unused_bus.bind(i2c_dev->tsock);
    }

    SC_METHOD(wire_up);
    for (auto& x : w)
      sensitive << x->spim_sclk << x->spim_mosi << x->spim_cs_n << x->spis_miso << x->spis_miso_oe
                << x->host_sclk << x->host_mosi << x->host_cs_n << x->i2cm_scl_oe << x->i2cm_sda_oe
                << x->i2cs_scl_oe << x->i2cs_sda_oe << x->gpio_o << x->gpio_oe << x->host_owns;
    sensitive << dev_scl_oe << dev_sda_oe << gpio_stim_;
    for (int i = 0; i < nsoc; i++) sc_spawn(sc_bind(&Board::boot_thread, this, i));
    shadow_fail_hook() = [this](const std::string& what) {
      auto& c = soc[0]->core;
      char b[96];
      std::snprintf(b, sizeof b, " at cycle %llu, pc=0x%08x", static_cast<unsigned long long>(soc[0]->cnt.cycle()), c.pc());
      finish("SHADOW", 0x5AD, what + b);
    };
    SC_THREAD(watchdog);
    if (cfg.str("board.gpio_stim", "none") == "echo") SC_THREAD(echo_stimulus);
  }

  void trace_pins(sc_trace_file* tf) {
    sc_trace(tf, clk, "clk");
    for (size_t i = 0; i < w.size(); i++) {
      std::string p = i == 0 ? "a." : "b.";
      auto& x = *w[i];
      sc_trace(tf, x.rst_n, p + "rst_n"); sc_trace(tf, x.boot_hold, p + "boot_hold"); sc_trace(tf, x.halted, p + "halted");
      sc_trace(tf, x.gpio_i, p + "gpio_i"); sc_trace(tf, x.gpio_o, p + "gpio_o"); sc_trace(tf, x.gpio_oe, p + "gpio_oe");
      sc_trace(tf, x.spim_sclk, p + "spim_sclk"); sc_trace(tf, x.spim_mosi, p + "spim_mosi");
      sc_trace(tf, x.spim_miso, p + "spim_miso"); sc_trace(tf, x.spim_cs_n, p + "spim_cs_n");
      sc_trace(tf, x.spis_sclk, p + "spis_sclk"); sc_trace(tf, x.spis_mosi, p + "spis_mosi");
      sc_trace(tf, x.spis_cs_n, p + "spis_cs_n"); sc_trace(tf, x.spis_miso, p + "spis_miso");
      sc_trace(tf, x.i2cm_scl_i, p + "i2c_scl"); sc_trace(tf, x.i2cm_sda_i, p + "i2c_sda");
      sc_trace(tf, x.i2cm_scl_oe, p + "i2cm_scl_oe"); sc_trace(tf, x.i2cm_sda_oe, p + "i2cm_sda_oe");
      sc_trace(tf, x.i2cs_scl_oe, p + "i2cs_scl_oe"); sc_trace(tf, x.i2cs_sda_oe, p + "i2cs_sda_oe");
      sc_trace(tf, soc[i]->core_hold, p + "core_hold");
    }
  }

 private:
  const Settings& cfg_;
  std::string board_;
  std::vector<std::vector<uint32_t>> fw_;
  sc_signal<uint32_t> gpio_stim_{"gpio_stim"};
  uint32_t echo_errors_ = 0;

  void wait_cycles(unsigned n) { for (unsigned i = 0; i < n; i++) wait(clk.negedge_event()); }

  // Combinational board wiring: SPI muxes, wired-AND I2C bus, GPIO connections.
  void wire_up() {
    const bool loop = cfg_.flag("board.spi_loopback", true);
    for (size_t i = 0; i < w.size(); i++) {
      auto& x = *w[i];
      // Which SPI master drives this SoC's slave: its host during boot, then the SoC's SPI master
      // (single board: its own; duo board: SoC A drives SoC B).
      SocWires* src = nullptr;
      if (board_ == "duo") { if (i == 1) src = w[0].get(); }
      else if (loop) src = &x;
      if (x.host_owns.read() || !src) {
        x.spis_sclk.write(x.host_owns.read() ? x.host_sclk.read() : false);
        x.spis_mosi.write(x.host_owns.read() ? x.host_mosi.read() : false);
        x.spis_cs_n.write(x.host_owns.read() ? x.host_cs_n.read() : true);
      } else {
        x.spis_sclk.write(src->spim_sclk.read());
        x.spis_mosi.write(src->spim_mosi.read());
        x.spis_cs_n.write(src->spim_cs_n.read() & 1u);  // chip select 0
      }
    }
    // SPI master MISO: whatever slave its chip select 0 reaches (pull-down when nobody drives it).
    for (size_t i = 0; i < w.size(); i++) {
      SocWires* tgt = nullptr;
      if (board_ == "duo") { if (i == 0 && !w[1]->host_owns.read()) tgt = w[1].get(); }
      else if (loop && !w[i]->host_owns.read()) tgt = w[i].get();
      w[i]->spim_miso.write(tgt && tgt->spis_miso_oe.read() ? tgt->spis_miso.read() : false);
    }
    // I2C: one wired-AND bus per SoC; SoC A's bus also has the external device.
    for (size_t i = 0; i < w.size(); i++) {
      auto& x = *w[i];
      bool dev = (i == 0) && i2c_dev;
      bool scl = !(x.i2cm_scl_oe.read() || x.i2cs_scl_oe.read() || (dev && dev_scl_oe.read()));
      bool sda = !(x.i2cm_sda_oe.read() || x.i2cs_sda_oe.read() || (dev && dev_sda_oe.read()));
      x.i2cm_scl_i.write(scl); x.i2cs_scl_i.write(scl);
      x.i2cm_sda_i.write(sda); x.i2cs_sda_i.write(sda);
      if (i == 0) { i2c_scl.write(scl); i2c_sda.write(sda); }
    }
    // GPIO inputs.
    if (board_ == "duo") {
      w[0]->gpio_i.write(0);
      w[1]->gpio_i.write(w[0]->gpio_o.read() & w[0]->gpio_oe.read() & 0x3u);
    } else {
      w[0]->gpio_i.write(gpio_stim_.read());
    }
  }

  // ---- external SPI host (mode 0, sclk = clk / spi_host_div), pins change at falling clock edges ----
  uint32_t host_xfer(SocWires& x, uint32_t tx, unsigned half) {
    uint32_t rx = 0;
    for (int b = 7; b >= 0; b--) {
      x.host_mosi.write((tx >> b) & 1);
      wait_cycles(half);
      x.host_sclk.write(true);
      rx = (rx << 1) | (x.spis_miso.read() ? 1 : 0);  // sample on the rising edge
      wait_cycles(half);
      x.host_sclk.write(false);
    }
    return rx;
  }
  std::vector<uint32_t> host_txn(SocWires& x, const std::vector<uint32_t>& bytes, unsigned half) {
    std::vector<uint32_t> rx;
    x.host_cs_n.write(false);
    wait_cycles(half);
    for (uint32_t b : bytes) rx.push_back(host_xfer(x, b, half));
    wait_cycles(half);
    x.host_cs_n.write(true);
    wait_cycles(2 * half);
    return rx;
  }

  void boot_thread(int i) {
    auto& x = *w[i];
    auto& s = *soc[i];
    const unsigned half = std::max<long long>(1, cfg_.num("run.spi_host_div", 8) / 2);
    const bool spi_boot = cfg_.str("run.boot", "spi") == "spi";
    x.host_cs_n.write(true);
    x.rst_n.write(false);
    x.boot_hold.write(true);
    if (i == 0) dev_rst_n.write(false);
    wait_cycles(4);
    x.rst_n.write(true);
    if (i == 0) dev_rst_n.write(true);
    wait_cycles(4);
    const auto& img = fw_[i];
    if (spi_boot) {
      // READ_ID: command, dummy, 4 ID bytes
      auto id = host_txn(x, {0x9F, 0, 0, 0, 0, 0}, half);
      if (!(id[2] == 0x4B && id[3] == 0x53 && id[4] == 0x4F && id[5] == 0x43)) return boot_fail(i, "READ_ID did not return KSOC");
      // WRITE_IMEM: command, index 0, 4 bytes per word, least-significant byte first
      std::vector<uint32_t> wr{0x02, 0x00};
      for (uint32_t v : img) for (int k = 0; k < 4; k++) wr.push_back((v >> (8 * k)) & 0xFF);
      host_txn(x, wr, half);
      // READ_IMEM: command, index 0, dummy, then 4 bytes per word; check byte for byte (BOOT-04)
      std::vector<uint32_t> rd{0x03, 0x00, 0x00};
      for (size_t k = 0; k < 4 * img.size(); k++) rd.push_back(0);
      auto back = host_txn(x, rd, half);
      for (size_t k = 0; k < img.size(); k++) {
        uint32_t v = 0;
        for (int b = 0; b < 4; b++) v |= back[3 + 4 * k + b] << (8 * b);
        if (v != img[k]) return boot_fail(i, "READ_IMEM mismatch at word " + std::to_string(k));
      }
    } else {
      s.imem.backdoor_load(img);
    }
    if (!cfg_.flag("run.quiet", false))
      std::cout << "[board] " << s.name() << ": " << (spi_boot ? "SPI boot" : "backdoor load") << " of "
                << img.size() * 4 << " bytes done at cycle " << sc_time_stamp().value() / 40000 << std::endl;
    x.host_owns.write(false);
    x.boot_hold.write(false);
  }

  void boot_fail(int i, const std::string& why) { finish("BOOTFAIL", 0xB007, soc[i]->name() + std::string(": ") + why); }

  // GPIO echo stimulus: drive gpio_i[7:4] = 1..15, check gpio_o[3:0] follows within 64 cycles.
  void echo_stimulus() {
    while (w[0]->host_owns.read()) wait_cycles(1);  // start once the core runs
    wait_cycles(200);
    for (uint32_t v = 1; v <= 15; v++) {
      gpio_stim_.write(v << 4);
      wait_cycles(64);
      if ((w[0]->gpio_o.read() & 0xF) != v || (w[0]->gpio_oe.read() & 0xF) != 0xF) echo_errors_++;
      wait_cycles(64);
    }
  }

  void on_exit(int i, uint32_t code) {
    if (i != 0) return;  // SoC B never ends the run
    if (echo_errors_) return finish("FAIL", code ? code : 0xEC, "GPIO echo checker saw wrong outputs");
    finish(code == 0 ? "PASS" : "FAIL", code, "EXIT written by firmware");
  }

  void watchdog() {
    const long long max_cycles = cfg_.num("run.max_cycles", 2000000);
    for (long long c = 0;; c++) {
      wait(clk.negedge_event());
      for (size_t i = 0; i < soc.size(); i++)
        if (soc[i]->core.is_halted()) {
          wait_cycles(2);
          return finish("HALT", 0, std::string(soc[i]->name()) + ": " + soc[i]->core.halt_reason);
        }
      if (c >= max_cycles) {
        // Stop at the next rising edge, after the core has finished this falling edge's instruction in every
        // view (RTL core blocks take a few delta cycles), so model and RTL runs end on the same instruction.
        wait(clk.posedge_event());
        return finish("TIMEOUT", 0, "no EXIT after " + std::to_string(max_cycles) + " cycles");
      }
    }
  }

  void finish(const std::string& status, uint32_t code, const std::string& detail) {
    if (done) return;
    done = true;
    result.status = status;
    result.code = code;
    result.detail = detail;
    sc_stop();
  }
};

}  // namespace vp_demo
