#!/usr/bin/env python3
# Copyright 2026 Dr. Kalam Silicon Forge
# SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
# Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
# compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
# the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
# applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
# BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
"""compare_retire_traces.py - lockstep compare of two retire traces (Spec CORE-03, Arch-VP section 8.4).

Usage: python3 tools/compare_retire_traces.py golden.trace test.trace [--no-cycle]

Each line of a trace is one retired instruction:
    <cycle> <pc> <insn> [x<rd>=<value>] [M<addr>=<data>/<byte-enables>]
or a halt record (the halting instruction does not retire, CORE-11):
    H <cycle> <pc> <insn>
The golden trace comes from VP-0 (the SystemC model); the test trace from VP-1 or the VP-2 retire monitor.
--no-cycle compares everything except the cycle stamp (use it only when a block is known to change timing).
Exit status 0 = identical, 1 = first mismatch printed with 3 lines of context.
"""
import sys


def fields(line, no_cycle):
    f = line.split()
    if no_cycle and f and f[0] != "H":
        f = f[1:]
    return f


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    no_cycle = "--no-cycle" in sys.argv
    if len(args) != 2:
        print(__doc__)
        sys.exit(2)
    with open(args[0]) as f:
        gold = [l.rstrip("\n") for l in f if l.strip()]
    with open(args[1]) as f:
        test = [l.rstrip("\n") for l in f if l.strip()]
    for i, (g, t) in enumerate(zip(gold, test)):
        if fields(g, no_cycle) != fields(t, no_cycle):
            print(f"LOCKSTEP MISMATCH at retired instruction {i}:")
            for k in range(max(0, i - 3), i):
                print(f"   same   {gold[k]}")
            print(f"   golden {g}")
            print(f"   test   {t}")
            sys.exit(1)
    if len(gold) != len(test):
        n = min(len(gold), len(test))
        longer, name = (gold, "golden") if len(gold) > len(test) else (test, "test")
        print(f"LOCKSTEP MISMATCH: traces agree for {n} instructions, then only the {name} trace continues:")
        print(f"   {name} {longer[n]}")
        sys.exit(1)
    print(f"LOCKSTEP OK: {len(gold)} retired instructions identical")


if __name__ == "__main__":
    main()
