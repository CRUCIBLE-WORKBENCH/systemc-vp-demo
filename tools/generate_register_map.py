#!/usr/bin/env python3
# Copyright 2026 Dr. Kalam Silicon Forge
# SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
# Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
# compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
# the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
# applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
# BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
"""generate_register_map.py - generate fw/vp_demo.h, sc/src/vp_demo_regmap.h and rtl_ref/pkg/vp_demo_regmap_pkg.sv\nfrom spec/regmap.yaml.

Usage: python3 tools/generate_register_map.py            (writes both files)
       python3 tools/generate_register_map.py --check    (fails if either file is out of date; used by the handoff checker)
"""
import pathlib
import sys

import yaml

ROOT = pathlib.Path(__file__).resolve().parent.parent
SRC = ROOT / "spec" / "regmap.yaml"
FW_OUT = ROOT / "fw" / "vp_demo.h"
SC_OUT = ROOT / "sc" / "src" / "vp_demo_regmap.h"
SV_OUT = ROOT / "rtl_ref" / "pkg" / "vp_demo_regmap_pkg.sv"


def load():
    with open(SRC) as f:
        return yaml.safe_load(f)


LICENCE = ["Copyright 2026 Dr. Kalam Silicon Forge",
           "SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1",
           "Licensed under the Solderpad Hardware License v 2.1; see LICENSE in the kit root."]


def gen_fw(m):
    o = ["/* " + "\n * ".join(LICENCE) + " */"]
    o.append(f"/* vp_demo.h - SystemC VP Demo register map (Spec v{m['spec_version']}). "
             "Generated from spec/regmap.yaml by tools/generate_register_map.py; do not edit by hand. */")
    o.append("#ifndef VP_DEMO_H\n#define VP_DEMO_H\n#include <stdint.h>\n")
    o.append("#define REG32(addr) (*(volatile uint32_t *)(addr))\n")
    for name, mem in m["memories"].items():
        o.append(f"#define {name}_BASE 0x{mem['base']:08X}u")
        o.append(f"#define {name}_BYTES {mem['bytes']}u")
    o.append("")
    for b in m["blocks"]:
        bn = b["name"]
        o.append(f"/* {bn} ({b['owner']}) */")
        o.append(f"#define {bn}_BASE 0x{b['base']:08X}u")
        for r in b["regs"]:
            rn = f"{bn}_{r['name']}"
            if "count" in r:
                o.append(f"#define {rn}(n) REG32({bn}_BASE + 0x{r['offset']:02X}u + {r['stride']}u * (n))"
                         f"   /* {r['access']}: {r['desc']} */")
            else:
                o.append(f"#define {rn} REG32({bn}_BASE + 0x{r['offset']:02X}u)   /* {r['access']}: {r['desc']} */")
            for fname, bit in (r.get("fields") or {}).items():
                o.append(f"#define {rn}_{fname} (1u << {bit})")
        for cname, val in (b.get("commands") or {}).items():
            o.append(f"#define {bn}_CMD_{cname} 0x{val:02X}u")
        o.append("")
    o.append("#endif /* VP_DEMO_H */")
    return "\n".join(o) + "\n"


def gen_sc(m):
    o = [f"// {l}" for l in LICENCE]
    o.append(f"// vp_demo_regmap.h - SystemC VP Demo register map for the SystemC models (Spec v{m['spec_version']}).")
    o.append("// Generated from spec/regmap.yaml by tools/generate_register_map.py; do not edit by hand.")
    o.append("#pragma once\n#include <cstdint>\n\nnamespace vp_demo {\nnamespace reg {")
    for name, mem in m["memories"].items():
        o.append(f"constexpr uint32_t {name}_BASE = 0x{mem['base']:08X}u;")
        o.append(f"constexpr uint32_t {name}_BYTES = {mem['bytes']}u;")
    for b in m["blocks"]:
        bn = b["name"]
        o.append(f"// {bn} ({b['owner']}): register offsets inside the 256-byte window")
        o.append(f"constexpr uint32_t {bn}_BASE = 0x{b['base']:08X}u;")
        for r in b["regs"]:
            rn = f"{bn}_{r['name']}"
            o.append(f"constexpr uint32_t {rn} = 0x{r['offset']:02X}u;")
            o.append(f"constexpr uint32_t {rn}_RESET = 0x{r['reset']:X}u;")
            o.append(f"constexpr uint32_t {rn}_MASK = 0x{((1 << r['width']) - 1):X}u;")
            if "count" in r:
                o.append(f"constexpr uint32_t {rn}_COUNT = {r['count']}u;")
            for fname, bit in (r.get("fields") or {}).items():
                o.append(f"constexpr uint32_t {rn}_{fname} = 1u << {bit};")
        for cname, val in (b.get("commands") or {}).items():
            o.append(f"constexpr uint8_t {bn}_CMD_{cname} = 0x{val:02X}u;")
    o.append("}  // namespace reg\n}  // namespace vp_demo")
    return "\n".join(o) + "\n"


def gen_sv(m):
    o = [f"// {l}" for l in LICENCE]
    o.append(f"// vp_demo_regmap_pkg.sv - SystemC VP Demo register map for RTL (Spec v{m['spec_version']}).")
    o.append("// Generated from spec/regmap.yaml by tools/generate_register_map.py; do not edit by hand.")
    o.append("// Offsets are byte offsets inside each block's 256-byte KSB window (ksb_addr[7:0]).")
    o.append("package vp_demo_regmap_pkg;")
    for name, mem in m["memories"].items():
        o.append(f"  localparam logic [31:0] {name}_BASE = 32'h{mem['base']:08X};")
        o.append(f"  localparam int unsigned {name}_BYTES = {mem['bytes']};")
    for b in m["blocks"]:
        bn = b["name"]
        o.append(f"  // {bn} ({b['owner']})")
        o.append(f"  localparam logic [31:0] {bn}_BASE = 32'h{b['base']:08X};")
        for r in b["regs"]:
            rn = f"{bn}_{r['name']}"
            o.append(f"  localparam logic [7:0]  {rn} = 8'h{r['offset']:02X};")
            o.append(f"  localparam logic [31:0] {rn}_RESET = 32'h{r['reset']:X};")
            o.append(f"  localparam logic [31:0] {rn}_MASK = 32'h{((1 << r['width']) - 1):X};")
            if "count" in r:
                o.append(f"  localparam int unsigned {rn}_COUNT = {r['count']};")
            for fname, bit in (r.get("fields") or {}).items():
                o.append(f"  localparam int unsigned {rn}_{fname} = {bit};   // bit index")
        for cname, val in (b.get("commands") or {}).items():
            o.append(f"  localparam logic [7:0]  {bn}_CMD_{cname} = 8'h{val:02X};")
    o.append("endpackage")
    return "\n".join(o) + "\n"


def main():
    m = load()
    outs = {FW_OUT: gen_fw(m), SC_OUT: gen_sc(m), SV_OUT: gen_sv(m)}
    if "--check" in sys.argv:
        stale = [str(p.relative_to(ROOT)) for p, t in outs.items() if not p.exists() or p.read_text() != t]
        if stale:
            print("OUT OF DATE (run tools/generate_register_map.py):", ", ".join(stale))
            sys.exit(1)
        print("regmap: generated files are up to date")
        return
    for p, t in outs.items():
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(t)
        print("wrote", p.relative_to(ROOT))


if __name__ == "__main__":
    main()
