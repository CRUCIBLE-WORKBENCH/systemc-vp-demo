// Copyright 2026 Dr. Kalam Silicon Forge
// SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
// Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
// compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
// the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
// applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
// BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// main.cpp - vp_demo: the SystemC VP Demo SystemC virtual prototype.
//
// Usage: vp_demo [settings.toml] [--set section.key=value ...] [--fw firmware.elf]
// Prints one result line that scripts parse:
//   VP_DEMO RESULT status=PASS code=0 cycles=8123 instret=5012 ...
// Exit status: 0 when the result matches run.expect ("pass" or "halt"), 1 otherwise.
#include "board.h"
#include <iostream>

using namespace vp_demo;

int sc_main(int argc, char* argv[]) {
  Settings cfg;
  try {
    for (int i = 1; i < argc; i++) {
      std::string a = argv[i];
      if (a == "--set" && i + 1 < argc) cfg.set(argv[++i]);
      else if (a == "--fw" && i + 1 < argc) cfg.kv["run.firmware"] = argv[++i];
      else if (a == "-h" || a == "--help") {
        std::cout << "vp_demo [settings.toml] [--set section.key=value ...] [--fw firmware.elf]\n";
        return 0;
      } else cfg.load_file(a);
    }
    if (cfg.str("run.firmware").empty()) throw std::runtime_error("no firmware: set run.firmware or use --fw");
  } catch (const std::exception& e) {
    std::cerr << "vp_demo: " << e.what() << std::endl;
    return 2;
  }

  sc_core::sc_report_handler::set_actions("/IEEE_Std_1666/deprecated", sc_core::SC_DO_NOTHING);
  // SystemC 3.x prints "Info: /OSCI/SystemC: Simulation stopped by user." on every sc_stop(); it is not an
  // error, and students would report it as one. Silence SystemC's own information messages only.
  sc_core::sc_report_handler::set_actions("/OSCI/SystemC", sc_core::SC_INFO, sc_core::SC_DO_NOTHING);
  std::unique_ptr<Board> board;
  try {
    board = std::make_unique<Board>("board", cfg);
  } catch (const std::exception& e) {
    std::cerr << "vp_demo: " << e.what() << std::endl;
    return 2;
  }

  std::ofstream trace;
  if (!cfg.str("run.trace").empty()) {
    trace.open(cfg.str("run.trace"));
    board->soc[0]->core.trace = &trace;
  }
  sc_core::sc_trace_file* vcd = nullptr;
  if (!cfg.str("run.vcd").empty()) {
    std::string v = cfg.str("run.vcd");
    if (v.size() > 4 && v.substr(v.size() - 4) == ".vcd") v = v.substr(0, v.size() - 4);
    vcd = sc_core::sc_create_vcd_trace_file(v.c_str());
    vcd->set_time_unit(1, sc_core::SC_NS);
    board->trace_pins(vcd);
  }

  sc_core::sc_start();
  if (vcd) sc_core::sc_close_vcd_trace_file(vcd);

  auto& r = board->result;
  auto& s = *board->soc[0];
  std::cout << "VP_DEMO RESULT status=" << r.status << " code=0x" << std::hex << r.code << std::dec
            << " cycles=" << s.cnt.cycle() << " instret=" << s.cnt.instret() << " firmware=" << cfg.str("run.firmware")
            << " (" << r.detail << ")" << std::endl;
  const std::string expect = cfg.str("run.expect", "pass");
  const bool ok = (expect == "pass" && r.status == "PASS") || (expect == "halt" && r.status == "HALT");
  return ok ? 0 : 1;
}
