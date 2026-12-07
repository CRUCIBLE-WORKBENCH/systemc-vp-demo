// Copyright 2026 Dr. Kalam Silicon Forge
// SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
// Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
// compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
// the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
// applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
// BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// spi.h - P1 SPI master and P2 SPI slave with boot loader and mailbox (Spec sections 6 and 8).
// Both are cycle-accurate at their pins: every pin changes only at a rising clock edge.
#pragma once
#include "ksb.h"
#include "vp_demo_regmap.h"
#include "memories.h"

namespace vp_demo {
using namespace reg;

// ---------------------------------------------------------------------------------------------------
// P1 SPI master. A transfer lasts 16 x (CLKDIV + 1) clocks: spim_sclk toggles every CLKDIV + 1 clocks,
// 16 toggles = 8 pulses. On the edge of the 16th toggle (sclk back at its CPOL idle level) BUSY falls,
// RXDATA is loaded and RX_VALID is set, all together (SPIM-02, SPIM-06).
// ---------------------------------------------------------------------------------------------------
class SpiMaster : public KsbSlave {
 public:
  sc_out<bool> spim_sclk;
  sc_out<bool> spim_mosi;
  sc_in<bool> spim_miso;
  sc_out<uint32_t> spim_cs_n;  // 2 bits, active low
  explicit SpiMaster(sc_module_name n)
      : KsbSlave(n), spim_sclk("spim_sclk"), spim_mosi("spim_mosi"), spim_miso("spim_miso"), spim_cs_n("spim_cs_n") {
    reset_state();
  }

 protected:
  uint32_t ctrl_ = 0, clkdiv_ = 3, rxdata_ = 0;
  bool busy_ = false, rx_valid_ = false;
  bool sclk_ = false, mosi_ = false;
  uint32_t div_ = 0, toggles_ = 0, tx_ = 0, rx_ = 0;

  bool cpha() const { return ctrl_ & SPIM_CTRL_CPHA; }
  bool cpol() const { return ctrl_ & SPIM_CTRL_CPOL; }
  bool lsb() const { return ctrl_ & SPIM_CTRL_LSB_FIRST; }
  bool bit_out(uint32_t i) const { return lsb() ? (tx_ >> i) & 1 : (tx_ >> (7 - i)) & 1; }

  uint32_t read_reg(uint32_t off) override {
    switch (off) {
      case SPIM_CTRL: return ctrl_;
      case SPIM_CLKDIV: return clkdiv_;
      case SPIM_RXDATA: return rxdata_;
      case SPIM_STATUS: return (busy_ ? SPIM_STATUS_BUSY : 0) | (rx_valid_ ? SPIM_STATUS_RX_VALID : 0);
      default: return 0;  // TXDATA is write-only
    }
  }
  void reset_state() override {
    ctrl_ = SPIM_CTRL_RESET;
    clkdiv_ = SPIM_CLKDIV_RESET;
    rxdata_ = 0;
    busy_ = rx_valid_ = false;
    sclk_ = mosi_ = false;
    div_ = toggles_ = tx_ = rx_ = 0;
    drive();
  }
  void clock_edge(const KsbAccess& a) override {
    const bool busy_before = busy_;
    // RXDATA read clears RX_VALID; a completion on the same edge sets it again (external event wins).
    if (a.valid && !a.we && a.off == SPIM_RXDATA) rx_valid_ = false;
    if (busy_before) {
      if (++div_ == clkdiv_ + 1) {
        div_ = 0;
        toggles_++;
        sclk_ = !sclk_;
        const bool leading = toggles_ & 1;
        const uint32_t bit = (toggles_ - 1) / 2;  // bit index 0..7 of this pulse
        const bool miso = spim_miso.read();
        if (!cpha()) {               // mode 0/2: sample on leading, shift on trailing
          if (leading) rx_ = lsb() ? rx_ | (uint32_t(miso) << bit) : (rx_ << 1) | miso;
          else if (bit < 7) mosi_ = bit_out(bit + 1);
        } else {                     // mode 1/3: shift on leading, sample on trailing
          if (leading) mosi_ = bit_out(bit);
          else rx_ = lsb() ? rx_ | (uint32_t(miso) << bit) : (rx_ << 1) | miso;
        }
        if (toggles_ == 16) {
          busy_ = false;
          rxdata_ = rx_ & 0xFF;
          rx_valid_ = true;
        }
      }
    }
    if (a.valid && a.we && !busy_before) {  // SPIM-03: CTRL/CLKDIV ignored while BUSY; SPIM-05: TXDATA needs EN
      switch (a.off) {
        case SPIM_CTRL:
          ctrl_ = a.wdata & SPIM_CTRL_MASK;
          sclk_ = cpol();
          break;
        case SPIM_CLKDIV: clkdiv_ = a.wdata & SPIM_CLKDIV_MASK; break;
        case SPIM_TXDATA:
          if (ctrl_ & SPIM_CTRL_EN) {
            busy_ = true;           // reads 1 from the next instruction (D3)
            tx_ = a.wdata & 0xFF;
            rx_ = 0;
            div_ = toggles_ = 0;
            sclk_ = cpol();
            if (!cpha()) mosi_ = bit_out(0);  // mode 0/2: first bit is on MOSI before the first edge
          }
          break;
        default: break;
      }
    }
    drive();
  }
  void drive() {
    if (!ports_ready_) return;
    spim_sclk.write(sclk_);
    spim_mosi.write(mosi_);
    uint32_t cs = 3;
    if (ctrl_ & SPIM_CTRL_CS_ASSERT) cs &= (ctrl_ & SPIM_CTRL_CS_SEL) ? ~2u : ~1u;
    spim_cs_n.write(cs);
  }
};

// ---------------------------------------------------------------------------------------------------
// P2 SPI slave: 2-flop synchronisers on sclk, mosi and cs_n (TOP-03), edge detection in the clk domain
// (SPIS-01), the boot command set (section 6), 16 mailbox registers, CFG and STATUS.
// ---------------------------------------------------------------------------------------------------
class SpiSlave : public KsbSlave {
 public:
  sc_in<bool> spis_sclk;
  sc_in<bool> spis_mosi;
  sc_in<bool> spis_cs_n;
  sc_out<bool> spis_miso;
  sc_out<bool> spis_miso_oe;
  sc_in<bool> boot_hold_s;  // synchronised boot_hold from the reset controller
  Imem* imem = nullptr;
  void set_imem(Imem* m) { imem = m; }  // same call on the model, RTL and shadow views

  explicit SpiSlave(sc_module_name n)
      : KsbSlave(n), spis_sclk("spis_sclk"), spis_mosi("spis_mosi"), spis_cs_n("spis_cs_n"),
        spis_miso("spis_miso"), spis_miso_oe("spis_miso_oe"), boot_hold_s("boot_hold_s") {
    reset_state();
  }

 protected:
  uint32_t mbox_[16] = {0}, cfg_ = 0;
  bool host_wrote_ = false;
  // synchronisers: [1] first flop, [2] second flop (synchronised value), [3] previous synchronised value
  bool s1_ = false, s2_ = false, s3_ = false, m1_ = false, m2_ = false, c1_ = true, c2_ = true, c3_ = true;
  // transaction state
  bool active_ = false, miso_ = false;
  uint32_t mode_ = 0, bitcnt_ = 0, rx_ = 0, tx_ = 0, tx_next_ = 0, nbyte_ = 0, cmd_ = 0;
  uint32_t index_ = 0, acc_ = 0, snap_ = 0;

  uint32_t read_reg(uint32_t off) override {
    if (off < 0x40) return mbox_[off >> 2];
    if (off == SPIS_CFG) return cfg_;
    if (off == SPIS_STATUS) return (host_wrote_ ? SPIS_STATUS_HOST_WROTE : 0) | (!c2_ ? SPIS_STATUS_SELECTED : 0);
    return 0;
  }
  void reset_state() override {
    for (auto& m : mbox_) m = 0;
    cfg_ = 0;
    host_wrote_ = false;
    s1_ = s2_ = s3_ = m1_ = m2_ = false;
    c1_ = c2_ = c3_ = true;  // chip select synchroniser resets to "not selected"
    active_ = miso_ = false;
    mode_ = bitcnt_ = rx_ = tx_ = tx_next_ = nbyte_ = cmd_ = index_ = acc_ = snap_ = 0;
    drive();
  }

  // Data the slave returns on MISO for byte number m of the transaction (byte 0 = command).
  uint32_t response(uint32_t m) {
    switch (cmd_) {
      case SPIS_CMD_READ_IMEM:
      case SPIS_CMD_READ_MBOX: {
        if (m < 3) return 0;                    // command, index and dummy bytes (BOOT-05)
        const uint32_t k = m - 3;
        if (k % 4 == 0) {                       // take a snapshot of the whole word at its first byte
          const uint32_t i = index_ + k / 4;
          if (cmd_ == SPIS_CMD_READ_IMEM) snap_ = boot_hold_s.read() ? imem->boot_read(i) : 0;
          else snap_ = mbox_[i & 15];
        }
        return (snap_ >> (8 * (k % 4))) & 0xFF; // least-significant byte first
      }
      case SPIS_CMD_READ_ID: {
        static const uint8_t id[4] = {0x4B, 0x53, 0x4F, 0x43};  // "KSOC"
        return (m >= 2 && m <= 5) ? id[m - 2] : 0;
      }
      default: return 0;                        // write commands and unknown commands: MISO = 0 (BOOT-01)
    }
  }

  void byte_done(uint32_t b) {
    const uint32_t n = nbyte_;
    if (n == 0) cmd_ = b;
    switch (cmd_) {
      case SPIS_CMD_WRITE_IMEM:
        if (n == 1) { index_ = b; acc_ = 0; }
        else if (n >= 2) {
          acc_ |= b << (8 * ((n - 2) % 4));
          if ((n - 2) % 4 == 3) {               // full word received (BOOT-02: no partial words)
            if (boot_hold_s.read()) imem->boot_write(index_, acc_);  // MEM-02
            index_ = (index_ + 1) & 0xFF;
            acc_ = 0;
          }
        }
        break;
      case SPIS_CMD_WRITE_MBOX:
        if (n == 1) { index_ = b & 15; acc_ = 0; }
        else if (n >= 2) {
          acc_ |= b << (8 * ((n - 2) % 4));
          if ((n - 2) % 4 == 3) {
            mbox_[index_] = acc_;                // host write applied after the core's: host wins (SPIS-03)
            host_wrote_ = true;                  // set wins over a same-edge write-1-to-clear
            index_ = (index_ + 1) & 15;
            acc_ = 0;
          }
        }
        break;
      case SPIS_CMD_READ_IMEM:
        if (n == 1) index_ = b;
        break;
      case SPIS_CMD_READ_MBOX:
        if (n == 1) index_ = b & 15;
        break;
      default: break;
    }
    if (nbyte_ < 0xFFFF) nbyte_++;
    tx_next_ = response(nbyte_);
  }

  void clock_edge(const KsbAccess& a) override {
    // 1. Core access (applied first so that a same-edge host event wins).
    if (a.valid && a.we) {
      if (a.off < 0x40) mbox_[a.off >> 2] = a.wdata;
      else if (a.off == SPIS_CFG) cfg_ = a.wdata & SPIS_CFG_MASK;
      else if (a.off == SPIS_STATUS && (a.wdata & SPIS_STATUS_HOST_WROTE)) host_wrote_ = false;
    }
    // 2. SPI events, from the synchronised values before this edge.
    const bool cs_fall = c3_ && !c2_, cs_rise = !c3_ && c2_;
    const bool sclk_rise = !s3_ && s2_, sclk_fall = s3_ && !s2_;
    if (cs_fall) {
      active_ = true;
      mode_ = boot_hold_s.read() ? 0 : cfg_;  // mode is latched at select; forced to mode 0 during boot
      bitcnt_ = nbyte_ = rx_ = cmd_ = 0;
      tx_next_ = 0;
      miso_ = false;
    } else if (cs_rise) {
      active_ = false;                        // a partial byte or word is discarded (BOOT-02)
      miso_ = false;
    } else if (active_ && (sclk_rise || sclk_fall)) {
      const bool cpha = mode_ & SPIS_CFG_CPHA, cpol = mode_ & SPIS_CFG_CPOL;
      const bool leading = cpol ? sclk_fall : sclk_rise;
      const bool sample = cpha ? !leading : leading;
      if (sample) {
        rx_ = ((rx_ << 1) | m2_) & 0xFF;
        if (++bitcnt_ == 8) {
          bitcnt_ = 0;
          byte_done(rx_);
        }
      } else {                                // shift edge: load a new byte or move to the next bit
        if (bitcnt_ == 0) tx_ = tx_next_;
        else tx_ = (tx_ << 1) & 0xFF;
        miso_ = (tx_ >> 7) & 1;
      }
    }
    // 3. Synchronisers.
    s3_ = s2_; s2_ = s1_; s1_ = spis_sclk.read();
    m2_ = m1_; m1_ = spis_mosi.read();
    c3_ = c2_; c2_ = c1_; c1_ = spis_cs_n.read();
    drive();
  }
  void drive() {
    if (!ports_ready_) return;
    spis_miso.write(miso_);
    spis_miso_oe.write(active_);
  }
};

}  // namespace vp_demo
