# Copyright 2026 Dr. Kalam Silicon Forge
# SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
# Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
# compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
# the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
# applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
# BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# SystemC VP Demo firmware build (Programming Guide section 2).
#   make                  every demo and test -> build/*.elf (the virtual prototype loads the ELF)
#   make TOOLCHAIN=clang  build with clang + lld if RISC-V GCC is not installed (auto-detected by default)
#   make IMEM=256         check that programs still fit a 256-byte instruction memory
# Crucible ships riscv-none-elf-gcc (xPack GCC 14); riscv64-unknown-elf-gcc is used if that is what you have.
CROSS     ?= $(firstword $(foreach c,riscv-none-elf- riscv64-unknown-elf- riscv32-unknown-elf-,$(if $(shell command -v $(c)gcc 2>/dev/null),$(c))) riscv-none-elf-)
TOOLCHAIN ?= $(if $(shell command -v $(CROSS)gcc 2>/dev/null),gcc,clang)
IMEM      ?= 1024
COMMON    = -march=rv32i -mabi=ilp32 -Os -ffreestanding -fno-builtin -fno-jump-tables -nostdlib -I.
# Loads from address 0 are legal on SystemC VP Demo (MAP-02 tests do them on purpose); stop GCC 14 deleting them.
COMMON   += -fno-delete-null-pointer-checks

ifeq ($(TOOLCHAIN),gcc)
  CC      = $(CROSS)gcc
  OBJCOPY = $(CROSS)objcopy
  OBJDUMP = $(CROSS)objdump
  CFLAGS  = $(COMMON)
  LIBS    = -lgcc
else
  CC      = clang
  OBJCOPY = llvm-objcopy
  OBJDUMP = llvm-objdump
  CFLAGS  = --target=riscv32-unknown-elf $(COMMON) -fuse-ld=lld
  LIBS    =
endif

DEMOS = blink echo counters spi_loop i2c_regs
TESTS = isa_selftest spi2spi spis_follow i2c_ext map_unmapped counters_rules halt_illegal halt_ecall halt_misaligned \
        spim_regs i2cm_regs spis_status
ELFS  = $(DEMOS:%=build/%.elf) $(TESTS:%=build/%.elf)

all: $(ELFS) $(ELFS:.elf=.bin)

build/link.ld: link.ld
	@mkdir -p build
	sed '0,/LENGTH = 1024/s//LENGTH = $(IMEM)/' $< > $@

build/%.elf: demos/%.c crt0.S vp_demo.h build/link.ld
	$(CC) $(CFLAGS) -Wl,--no-relax -T build/link.ld crt0.S $< $(LIBS) -o $@

build/%.elf: tests/%.c crt0.S vp_demo.h build/link.ld
	$(CC) $(CFLAGS) -Wl,--no-relax -T build/link.ld crt0.S $< $(LIBS) -o $@

build/%.elf: tests/%.S vp_demo.h build/link.ld
	$(CC) $(CFLAGS) -Wl,--no-relax -T build/link.ld $< $(LIBS) -o $@

build/%.bin: build/%.elf
	$(OBJCOPY) -O binary $< $@

build/%.lst: build/%.elf
	$(OBJDUMP) -d $< > $@

clean:
	rm -rf build
.PHONY: all clean
