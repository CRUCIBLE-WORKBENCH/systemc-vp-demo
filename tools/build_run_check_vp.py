#!/usr/bin/env python3
# Copyright 2026 Dr. Kalam Silicon Forge
# SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
# Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
# compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
# the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
# applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
# BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
"""build_run_check_vp.py - one command for the SystemC virtual prototype demo (Arch-VP section 9).

  python3 tools/build_run_check_vp.py build [--rtl "spim i2cm"|all]  build firmware, the VP and the RTL views
  python3 tools/build_run_check_vp.py run [vp_demo.toml] [--set k=v ...]
  python3 tools/build_run_check_vp.py check [--set views.spim=rtl] scored acceptance suite (writes out/check_report.txt)
  python3 tools/build_run_check_vp.py lockstep FW.elf --set views.gpio=rtl   VP-0 trace vs the same run with your views
  python3 tools/build_run_check_vp.py regmap                       regenerate fw/vp_demo.h and sc/src/vp_demo_regmap.h
"""
import os
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "out"

# name, firmware, extra settings, requirement IDs covered
SUITE = [
    ("isa_selftest", "isa_selftest", [], "CORE-01..08"),
    ("isa_backdoor", "isa_selftest", ["run.boot=backdoor"], "CORE-01..08, MEM-01"),
    ("halt_illegal", "halt_illegal", ["run.expect=halt"], "CORE-09, CORE-12"),
    ("halt_ecall", "halt_ecall", ["run.expect=halt"], "CORE-09"),
    ("halt_misaligned", "halt_misaligned", ["run.expect=halt"], "CORE-09, CORE-11"),
    ("map_unmapped", "map_unmapped", [], "MAP-01, MAP-02, MAP-06, MAP-07, RST-03"),
    ("counters_rules", "counters_rules", [], "CNT-01..06, CORE-01"),
    ("counters", "counters", [], "CNT-03"),
    ("blink", "blink", [], "GPIO, CNT-01"),
    ("echo", "echo", ["board.gpio_stim=echo"], "GPIO-01, GPIO-02"),
    ("spi_boot+loop", "spi_loop", [], "BOOT-01..05, MEM-02, SPIM, SPIS"),
    ("spi2spi_single", "spi2spi", [], "SPIM-01..07, SPIS-01..07 (4 modes)"),
    ("spi2spi_duo", "spi2spi", ["run.board=duo", "run.firmware_b=@spis_follow"], "SPIS-04 (two SoCs)"),
    ("i2c_regs", "i2c_regs", [], "I2CM-01, I2CS-01"),
    ("i2c_ext", "i2c_ext", [], "I2CM-01..07, I2CS-01..08"),
    ("i2c_stretch", "i2c_ext", ["board.i2c_stretch=400"], "I2CM-02 (clock stretching)"),
    ("spim_regs", "spim_regs", [], "SPIM-01 (LSB first), SPIM-02..07"),
    ("spis_status", "spis_status", [], "SPIS STATUS (HOST_WROTE W1C, SELECTED), SPIS-04"),
    ("i2cm_regs", "i2cm_regs", [], "I2CM-03..07"),
]


def elf(name):
    """fw/build/<name>.elf if you built it, else the shipped fw/prebuilt/<name>.elf (Spec D6)."""
    b = ROOT / "fw" / "build" / f"{name}.elf"
    return f"fw/build/{name}.elf" if b.exists() else f"fw/prebuilt/{name}.elf"


VIEW_BLOCKS = ("gpio", "spim", "spis", "i2cm", "i2cs", "pc_unit", "decoder", "imm_gen", "regfile", "alu",
               "alu_adder", "br_cmp", "lsu")


def toml_views(settings_file):
    """[views] entries of a vp_demo.toml (a tiny reader: only key = "value" lines are needed here)."""
    views, section = {}, ""
    try:
        text = pathlib.Path(settings_file).read_text()
    except OSError:
        return views
    for line in text.splitlines():
        line = line.split("#", 1)[0].strip()
        if line.startswith("["):
            section = line.strip("[]").strip()
        elif section == "views" and "=" in line:
            k, v = (x.strip() for x in line.split("=", 1))
            views[k] = v.strip('"')
    return views


def vp_binary(sets, settings_file=None):
    """build/vp_demo when every block is a model, else build/vp_demo_rtl (which must contain each RTL view)."""
    views = toml_views(settings_file or ROOT / "vp_demo.toml")
    for s in sets:
        if s.startswith("views.") and "=" in s:
            k, v = s.split("=", 1)
            views[k.split(".", 1)[1]] = v.strip('"')
    rtl = sorted(b for b, v in views.items() if v != "model")
    if not rtl:
        return ROOT / "sc" / "build" / "vp_demo"
    b = ROOT / "sc" / "build" / "vp_demo_rtl"
    stamp = ROOT / "sc" / "build" / "views.stamp"
    built = {x.split("=", 1)[0] for x in stamp.read_text().split()} if stamp.exists() else set()
    missing = [x for x in rtl if x not in built]
    if not b.exists() or missing:
        need = " ".join(sorted(set(rtl) | built))
        sys.exit(f"vp_demo_rtl has no RTL view of {', '.join(missing or rtl)}: run  "
                 f"python3 tools/build_run_check_vp.py build --rtl \"{need}\"   (or --rtl all)")
    return b


def split_sets(argv):
    sets, rest, i = [], [], 0
    while i < len(argv):
        if argv[i] == "--set" and i + 1 < len(argv):
            sets.append(argv[i + 1])
            i += 2
        else:
            rest.append(argv[i])
            i += 1
    return sets, rest


def run_vp(settings_file, sets, quiet=False):
    OUT.mkdir(exist_ok=True)  # trace/vcd files usually go to out/
    cmd = [str(vp_binary(sets, settings_file)), str(settings_file)]
    for s in sets:
        cmd += ["--set", s]
    p = subprocess.run(cmd, cwd=ROOT, capture_output=quiet, text=True)
    result = ""
    if quiet:
        for line in p.stdout.splitlines():
            if line.startswith("VP_DEMO RESULT") or "MISMATCH" in line:
                result = line
    return p.returncode, result


def cmd_build(argv):
    rtl = argv[argv.index("--rtl") + 1] if "--rtl" in argv else ""
    if subprocess.run(["make", "-C", "fw"], cwd=ROOT).returncode != 0:
        print("firmware build failed or no compiler: the VP will use fw/prebuilt/ (Spec D6)")
    subprocess.run(["make", "-C", "sc"], cwd=ROOT, check=True)
    if rtl:
        subprocess.run(["make", "-C", "sc", f"RTL={rtl}"], cwd=ROOT, check=True)


def cmd_check(argv):
    sets, _ = split_sets(argv)
    OUT.mkdir(exist_ok=True)
    lines, passed = [], 0
    for name, fw, extra, reqs in SUITE:
        extra = [e.replace("@spis_follow", elf("spis_follow")) for e in extra]
        rc, res = run_vp(ROOT / "vp_demo.toml", [f"run.firmware={elf(fw)}", "run.quiet=true"] + extra + sets,
                         quiet=True)
        ok = rc == 0
        passed += ok
        status = res.split("status=")[1].split()[0] if "status=" in res else "ERROR"
        cycles = res.split("cycles=")[1].split()[0] if "cycles=" in res else "-"
        line = f"{'PASS' if ok else 'FAIL':4}  {name:16} {status:8} cycles={cycles:>8}  {reqs}"
        print(line, flush=True)
        lines.append(line)
    score = f"SCORE {passed}/{len(SUITE)}" + (f"  (views: {', '.join(sets)})" if sets else "")
    print(score)
    (OUT / "check_report.txt").write_text("\n".join(lines + [score]) + "\n")
    sys.exit(0 if passed == len(SUITE) else 1)


def cmd_lockstep(argv):
    sets, rest = split_sets(argv)
    if not rest:
        sys.exit("usage: build_run_check_vp.py lockstep FW.elf --set views.<block>=rtl")
    fw = rest[0]
    OUT.mkdir(exist_ok=True)
    stem = pathlib.Path(fw).stem
    gold, test = OUT / f"{stem}.vp0.trace", OUT / f"{stem}.test.trace"
    base = [f"run.firmware={fw}", "run.quiet=true", "run.boot=backdoor"]
    extra = [s for s in sets if not s.startswith("views.")]
    run_vp(ROOT / "vp_demo.toml", base + extra + [f"run.trace={gold}"], quiet=True)
    run_vp(ROOT / "vp_demo.toml", base + sets + [f"run.trace={test}"], quiet=True)
    sys.exit(subprocess.run([sys.executable, str(ROOT / "tools" / "compare_retire_traces.py"), str(gold), str(test)]).returncode)


def main():
    if len(sys.argv) < 2 or sys.argv[1] in ("-h", "--help"):
        print(__doc__)
        return
    c, argv = sys.argv[1], sys.argv[2:]
    if c == "build":
        cmd_build(argv)
    elif c == "run":
        sets, rest = split_sets(argv)
        rc, _ = run_vp(rest[0] if rest else ROOT / "vp_demo.toml", sets)
        sys.exit(rc)
    elif c == "check":
        cmd_check(argv)
    elif c == "lockstep":
        cmd_lockstep(argv)
    elif c == "regmap":
        subprocess.run([sys.executable, str(ROOT / "tools" / "generate_register_map.py")], check=True)
    else:
        sys.exit(f"unknown command {c}\n{__doc__}")


if __name__ == "__main__":
    os.chdir(ROOT)
    main()
