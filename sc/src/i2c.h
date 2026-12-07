// Copyright 2026 Dr. Kalam Silicon Forge
// SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
// Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
// compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
// the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
// applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
// BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// i2c.h - P3 I2C master and P4 I2C slave (Spec section 9). Open-drain lines are modelled as output
// enables (TOP-02): _oe = 1 pulls the line low, _oe = 0 releases it. Line inputs pass through 2-flop
// synchronisers that reset to 1 (the idle level of an I2C line).
#pragma once
#include "ksb.h"
#include "vp_demo_regmap.h"
#include <vector>

namespace vp_demo {
using namespace reg;

// ---------------------------------------------------------------------------------------------------
// P3 I2C master. T = 4 x (PRESC + 1) clocks = one SCL period, split into four quarters q0..q3:
//   q0 SCL low, set SDA | q1 release SCL (wait while a slave stretches) | q2 SCL high, sample SDA | q3 pull SCL low
// START = 1 T, STOP = 1 T, WRITE = 9 T (8 bits + ACK), READ = 9 T (8 bits + ACK/NACK) (I2CM-07).
// ---------------------------------------------------------------------------------------------------
class I2cMaster : public KsbSlave {
 public:
  sc_in<bool> i2cm_scl_i, i2cm_sda_i;
  sc_out<bool> i2cm_scl_oe, i2cm_sda_oe;
  explicit I2cMaster(sc_module_name n)
      : KsbSlave(n), i2cm_scl_i("i2cm_scl_i"), i2cm_sda_i("i2cm_sda_i"), i2cm_scl_oe("i2cm_scl_oe"),
        i2cm_sda_oe("i2cm_sda_oe") {
    reset_state();
  }

 protected:
  enum Cmd { C_NONE, C_START, C_STOP, C_WRITE, C_READ };
  uint32_t ctrl_ = 0, presc_ = 62, txdata_ = 0, rxdata_ = 0;
  bool busy_ = false, ack_err_ = false, bus_active_ = false;
  bool scl_oe_ = false, sda_oe_ = false;
  bool scl1_ = true, scl2_ = true, sda1_ = true, sda2_ = true;
  Cmd cmd_ = C_NONE;
  bool nack_ = false;
  uint32_t bit_ = 0, quarter_ = 0, qcnt_ = 0, sh_ = 0, rx_ = 0;

  uint32_t read_reg(uint32_t off) override {
    switch (off) {
      case I2CM_CTRL: return ctrl_;
      case I2CM_PRESC: return presc_;
      case I2CM_TXDATA: return txdata_;
      case I2CM_RXDATA: return rxdata_;
      case I2CM_STATUS:
        return (busy_ ? I2CM_STATUS_BUSY : 0) | (ack_err_ ? I2CM_STATUS_ACK_ERR : 0) |
               (bus_active_ ? I2CM_STATUS_BUS_ACTIVE : 0);
      default: return 0;  // CMD is write-only
    }
  }
  void reset_state() override {
    ctrl_ = I2CM_CTRL_RESET;
    presc_ = I2CM_PRESC_RESET;
    txdata_ = rxdata_ = 0;
    busy_ = ack_err_ = bus_active_ = false;
    scl_oe_ = sda_oe_ = false;
    scl1_ = scl2_ = sda1_ = sda2_ = true;
    cmd_ = C_NONE;
    nack_ = false;
    bit_ = quarter_ = qcnt_ = sh_ = rx_ = 0;
    drive();
  }
  uint32_t nbits() const { return (cmd_ == C_WRITE || cmd_ == C_READ) ? 9 : 1; }

  // Output actions at the start of quarter q of bit b of the current command.
  void enter_quarter() {
    const uint32_t q = quarter_, b = bit_;
    switch (cmd_) {
      case C_START:
        if (q == 0) sda_oe_ = false;              // release SDA (SCL may still be low: repeated START)
        if (q == 1) scl_oe_ = false;              // release SCL
        if (q == 2) sda_oe_ = true;               // SDA falls while SCL is high: START
        if (q == 3) scl_oe_ = true;
        break;
      case C_STOP:
        if (q == 0) sda_oe_ = true;
        if (q == 1) scl_oe_ = false;
        if (q == 2) sda_oe_ = false;              // SDA rises while SCL is high: STOP
        break;
      case C_WRITE:
        if (q == 0) sda_oe_ = (b < 8) ? !((sh_ >> (7 - b)) & 1) : false;  // 9th bit: release for ACK
        if (q == 1) scl_oe_ = false;
        if (q == 2 && b == 8) ack_err_ = sda2_;    // SDA high = NACK (I2CM-03)
        if (q == 3) scl_oe_ = true;
        break;
      case C_READ:
        if (q == 0) sda_oe_ = (b < 8) ? false : !nack_;  // 9th bit: ACK pulls low, NACK releases
        if (q == 1) scl_oe_ = false;
        if (q == 2 && b < 8) rx_ = (rx_ << 1) | (sda2_ ? 1 : 0);
        if (q == 3) scl_oe_ = true;
        break;
      default: break;
    }
  }
  void finish() {
    busy_ = false;
    if (cmd_ == C_STOP) bus_active_ = false;
    if (cmd_ == C_READ) rxdata_ = rx_ & 0xFF;
    cmd_ = C_NONE;
  }

  void clock_edge(const KsbAccess& a) override {
    const bool busy_before = busy_;
    if (busy_before) {
      if (++qcnt_ >= presc_ + 1) {
        if (quarter_ == 1 && !scl2_) {
          qcnt_ = presc_ + 1;                     // a slave is stretching SCL: wait (I2CM-02)
        } else {
          qcnt_ = 0;
          if (++quarter_ == 4) {
            quarter_ = 0;
            if (++bit_ == nbits()) finish();
          }
          if (busy_) enter_quarter();
        }
      }
    }
    if (a.valid && a.we) {
      switch (a.off) {
        case I2CM_CTRL: if (!busy_before) ctrl_ = a.wdata & I2CM_CTRL_MASK; break;
        case I2CM_PRESC: if (!busy_before) presc_ = a.wdata & I2CM_PRESC_MASK; break;
        case I2CM_TXDATA: txdata_ = a.wdata & 0xFF; break;  // accepted while BUSY; sampled when WRITE starts
        case I2CM_CMD: {
          const uint32_t c = a.wdata & I2CM_CMD_MASK;
          Cmd nc = C_NONE;
          if (c == I2CM_CMD_START) nc = C_START;
          else if (c == I2CM_CMD_STOP) nc = C_STOP;
          else if (c == I2CM_CMD_WRITE) nc = C_WRITE;
          else if (c == I2CM_CMD_READ || c == (I2CM_CMD_READ | I2CM_CMD_NACK)) nc = C_READ;
          // I2CM-04/05: invalid combinations, CMD while EN = 0, and CMD while BUSY are ignored
          if (nc != C_NONE && (ctrl_ & I2CM_CTRL_EN) && !busy_before) {
            cmd_ = nc;
            nack_ = c & I2CM_CMD_NACK;
            busy_ = true;
            bit_ = quarter_ = qcnt_ = 0;
            rx_ = 0;
            if (nc == C_START) { ack_err_ = false; bus_active_ = true; }
            if (nc == C_WRITE) sh_ = txdata_;
            enter_quarter();
          }
          break;
        }
        default: break;
      }
    }
    scl2_ = scl1_; scl1_ = i2cm_scl_i.read();
    sda2_ = sda1_; sda1_ = i2cm_sda_i.read();
    drive();
  }
  void drive() {
    if (!ports_ready_) return;
    i2cm_scl_oe.write(scl_oe_);
    i2cm_sda_oe.write(sda_oe_);
  }
};

// ---------------------------------------------------------------------------------------------------
// P4 I2C slave (and, with nregs = 16 and stretch > 0, the board's external I2C register device).
// Protocol: write = START, {ADDR,W}, pointer, data..., STOP; read = START, {ADDR,W}, pointer, Sr, {ADDR,R},
// data..., NACK, STOP. The pointer auto-increments after each data byte and wraps (I2CS-05).
// ---------------------------------------------------------------------------------------------------
class I2cSlave : public KsbSlave {
 public:
  sc_in<bool> i2cs_scl_i, i2cs_sda_i;
  sc_out<bool> i2cs_scl_oe, i2cs_sda_oe;
  I2cSlave(sc_module_name n, uint32_t nregs = 8, uint32_t addr_reset = I2CS_ADDR_RESET, uint32_t stretch = 0)
      : KsbSlave(n), i2cs_scl_i("i2cs_scl_i"), i2cs_sda_i("i2cs_sda_i"), i2cs_scl_oe("i2cs_scl_oe"),
        i2cs_sda_oe("i2cs_sda_oe"), regs_(nregs, 0), addr_reset_(addr_reset), stretch_(stretch) {
    reset_state();
  }
  uint32_t reg(uint32_t i) const { return regs_[i % regs_.size()]; }

 protected:
  enum St { IDLE, RX, ACK_OUT, TX, TX_ACK };
  std::vector<uint32_t> regs_;
  uint32_t addr_reset_, stretch_;
  uint32_t addr_ = 0x42, cur_addr_ = 0x42;
  bool master_wrote_ = false, addressed_ = false;
  bool scl1_ = true, scl2_ = true, scl3_ = true, sda1_ = true, sda2_ = true, sda3_ = true;
  bool sda_oe_ = false, scl_oe_ = false;
  St st_ = IDLE;
  uint32_t bitcnt_ = 0, sh_ = 0, ptr_ = 0, nrx_ = 0, stretch_cnt_ = 0;
  bool rw_ = false;

  uint32_t read_reg(uint32_t off) override {
    if (off < 4 * regs_.size() && off < 0x20) return regs_[off >> 2];
    if (off == I2CS_ADDR) return addr_;
    if (off == I2CS_STATUS) return (master_wrote_ ? I2CS_STATUS_MASTER_WROTE : 0) | (addressed_ ? I2CS_STATUS_ADDRESSED : 0);
    return 0;
  }
  void reset_state() override {
    std::fill(regs_.begin(), regs_.end(), 0u);
    addr_ = cur_addr_ = addr_reset_;
    master_wrote_ = addressed_ = false;
    scl1_ = scl2_ = scl3_ = sda1_ = sda2_ = sda3_ = true;
    sda_oe_ = scl_oe_ = false;
    st_ = IDLE;
    bitcnt_ = sh_ = ptr_ = nrx_ = stretch_cnt_ = 0;
    rw_ = false;
    drive();
  }
  void drive_bit() { sda_oe_ = !((sh_ >> 7) & 1); }

  void clock_edge(const KsbAccess& a) override {
    // 1. Core access first, so that a same-edge write by the external master wins (I2CS-04).
    if (a.valid && a.we) {
      if (a.off < 0x20 && (a.off >> 2) < regs_.size()) regs_[a.off >> 2] = a.wdata & 0xFF;  // 8-bit registers
      else if (a.off == I2CS_ADDR) addr_ = a.wdata & I2CS_ADDR_MASK;   // used from the next START (I2CS-06)
      else if (a.off == I2CS_STATUS && (a.wdata & I2CS_STATUS_MASTER_WROTE)) master_wrote_ = false;
    }
    // 2. Bus events from the synchronised lines before this edge.
    const bool scl_rise = !scl3_ && scl2_, scl_fall = scl3_ && !scl2_;
    const bool start = scl2_ && scl3_ && sda3_ && !sda2_;
    const bool stop = scl2_ && scl3_ && !sda3_ && sda2_;
    if (stretch_cnt_ > 0 && --stretch_cnt_ == 0) scl_oe_ = false;
    if (start) {
      st_ = RX; bitcnt_ = 0; sh_ = 0; nrx_ = 0; cur_addr_ = addr_;
      addressed_ = false; sda_oe_ = false;
    } else if (stop) {
      st_ = IDLE; addressed_ = false; sda_oe_ = false;  // a byte cut short is discarded (I2CS-07)
    } else if (scl_rise) {
      if (st_ == RX) { sh_ = ((sh_ << 1) | sda2_) & 0xFF; bitcnt_++; }
      else if (st_ == TX_ACK) rw_ = sda2_;            // reuse rw_ as "master answered NACK"
    } else if (scl_fall) {
      switch (st_) {
        case RX:
          if (bitcnt_ == 8) {
            bool ack = true;
            if (nrx_ == 0) {                           // address byte
              if ((sh_ >> 1) == cur_addr_) { addressed_ = true; rw_ = sh_ & 1; }
              else { ack = false; st_ = IDLE; }        // not our address: ignore until the next START (I2CS-01)
            } else if (nrx_ == 1) {
              ptr_ = sh_ % regs_.size();               // pointer byte: only the low bits are used (I2CS-05)
            } else {
              regs_[ptr_] = sh_;                       // written only after all 8 bits (I2CS-07)
              master_wrote_ = true;
              ptr_ = (ptr_ + 1) % regs_.size();
            }
            if (ack) { st_ = ACK_OUT; sda_oe_ = true; nrx_++; if (stretch_) { scl_oe_ = true; stretch_cnt_ = stretch_; } }
          }
          break;
        case ACK_OUT:
          sda_oe_ = false;
          bitcnt_ = 0; sh_ = 0;
          if (nrx_ == 1 && rw_) {                      // address with R: start sending REG[ptr]
            st_ = TX; sh_ = regs_[ptr_]; drive_bit(); bitcnt_ = 1;
          } else {
            st_ = RX;
          }
          break;
        case TX:
          if (bitcnt_ < 8) { sh_ = (sh_ << 1) & 0xFF; drive_bit(); bitcnt_++; }
          else { sda_oe_ = false; st_ = TX_ACK; }
          break;
        case TX_ACK:
          ptr_ = (ptr_ + 1) % regs_.size();
          if (!rw_) { st_ = TX; sh_ = regs_[ptr_]; drive_bit(); bitcnt_ = 1; }  // ACK: next byte
          else { st_ = IDLE; sda_oe_ = false; }                                 // NACK: done
          break;
        default: break;
      }
    }
    // 3. Synchronisers.
    scl3_ = scl2_; scl2_ = scl1_; scl1_ = i2cs_scl_i.read();
    sda3_ = sda2_; sda2_ = sda1_; sda1_ = i2cs_sda_i.read();
    drive();
  }
  void drive() {
    if (!ports_ready_) return;
    i2cs_scl_oe.write(scl_oe_);
    i2cs_sda_oe.write(sda_oe_);
  }
};

}  // namespace vp_demo
