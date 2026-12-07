#!/usr/bin/env bash
# Copyright 2026 Dr. Kalam Silicon Forge
# SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
# Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
# compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
# the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
# applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
# BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# verify_rtl_views.sh - full sign-off of every RTL view (run from the kit root). Writes out/verify/.
#   1. lint each block with verilator --lint-only -Wall              -> out/verify/lint_<block>.log
#   2. acceptance suite with each block as rtl and as shadow           -> out/verify/check_<block>_<view>.txt
#   3. acceptance suite with all 13 blocks as rtl, then as shadow      -> out/verify/check_all_<view>.txt
#   4. lockstep: retire trace of VP-0 vs all-RTL, every program        -> out/verify/lockstep_all_rtl.txt
#      (the programs built here in fw/build when they exist, so your compiler's code is compared too;
#       otherwise fw/prebuilt)
# Blocks: peripherals gpio spim spis i2cm i2cs (VP-1); core pc_unit decoder imm_gen regfile alu alu_adder
# br_cmp lsu (VP-2). Exit status 0 only if everything passes. Takes about two minutes.
set -u
cd "$(dirname "$0")/.."
OUT=out/verify; mkdir -p "$OUT"; fail=0
BLOCKS="gpio spim spis i2cm i2cs pc_unit decoder imm_gen regfile alu alu_adder br_cmp lsu"
make -C sc -s >/dev/null && make -C sc -s RTL=all >/dev/null || { echo "build failed"; exit 1; }

echo "== 1. lint (verilator $(verilator --version | awk '{print $2}'))"
for b in $BLOCKS; do
  src=""; for f in $(make -s -C sc --no-print-directory src-$b); do src="$src sc/$f"; done
  if verilator --lint-only -Wall rtl_ref/pkg/lint_waivers.vlt rtl_ref/pkg/vp_demo_regmap_pkg.sv rtl_ref/pkg/rv32i_pkg.sv \
       $src --top-module "$b" > "$OUT/lint_$b.log" 2>&1 && ! grep -qE '^%(Warning|Error)' "$OUT/lint_$b.log"; then
    # Clean = exit status 0 and no %Warning/%Error line. Newer Verilators (5.05x) also print a statistics
    # summary with --lint-only; that is kept in the log and is not a failure.
    echo "lint clean (no warnings)" >> "$OUT/lint_$b.log"; echo "  $b: clean"
  else echo "  $b: FAIL (see $OUT/lint_$b.log)"; fail=1; fi
done

echo "== 2. one block at a time"
for b in $BLOCKS; do for v in rtl shadow; do
  python3 tools/build_run_check_vp.py check --set views.$b=$v > "$OUT/check_${b}_$v.txt" 2>&1 || fail=1
  printf "  %-9s %-6s %s\n" $b $v "$(tail -1 "$OUT/check_${b}_$v.txt" | cut -d' ' -f1-2)"
done; done

echo "== 3. all 13 blocks together"
for v in rtl shadow; do
  a=""; for b in $BLOCKS; do a="$a --set views.$b=$v"; done
  python3 tools/build_run_check_vp.py check $a > "$OUT/check_all_$v.txt" 2>&1 || fail=1
  printf "  all       %-6s %s\n" $v "$(tail -1 "$OUT/check_all_$v.txt" | cut -d' ' -f1-2)"
done
python3 tools/build_run_check_vp.py check > "$OUT/check_model.txt" 2>&1 || fail=1
printf "  all       %-6s %s\n" model "$(tail -1 "$OUT/check_model.txt")"

FW=fw/prebuilt; ls fw/build/*.elf >/dev/null 2>&1 && FW=fw/build
echo "== 4. lockstep, VP-0 vs all-RTL (programs from $FW)"
a=""; for b in $BLOCKS; do a="$a --set views.$b=rtl"; done
: > "$OUT/lockstep_all_rtl.txt"
for f in $FW/*.elf; do
  t=$(basename "$f" .elf); [ "$t" = spis_follow ] && continue   # needs the duo board (covered by check)
  r=$(python3 tools/build_run_check_vp.py lockstep "$f" $a 2>&1 | tail -1); echo "$r" | grep -q "LOCKSTEP OK" || fail=1
  printf "  %-16s %s\n" "$t" "$r" | tee -a "$OUT/lockstep_all_rtl.txt"
done
[ $fail = 0 ] && echo "VERIFY: ALL PASS" || echo "VERIFY: FAILURES (see $OUT)"
exit $fail
