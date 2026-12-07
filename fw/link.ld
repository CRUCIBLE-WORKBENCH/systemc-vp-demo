/* Copyright 2026 Dr. Kalam Silicon Forge
 * SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
 * Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
 * compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
 * the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
 * applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
 * BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied. */
/* link.ld - SystemC VP Demo memory layout (Spec section 3). Change LENGTH if IMEM_BYTES / DMEM_BYTES change. */
OUTPUT_ARCH(riscv)
ENTRY(_start)
MEMORY
{
  IMEM (rx) : ORIGIN = 0x00000000, LENGTH = 1024
  DMEM (rw) : ORIGIN = 0x10000000, LENGTH = 256
}
SECTIONS
{
  .text : { *(.text.init) *(.text .text.*) } > IMEM
  .rodata : { *(.rodata .rodata.* .srodata .srodata.*) } > DMEM
  .data   : { *(.data .data.* .sdata .sdata.*) } > DMEM
  .bss (NOLOAD) : { *(.bss .bss.* .sbss .sbss.* COMMON) } > DMEM
  __stack_top = ORIGIN(DMEM) + LENGTH(DMEM);
  /DISCARD/ : { *(.comment) *(.riscv.attributes) *(.note*) *(.eh_frame*) }
  ASSERT(SIZEOF(.rodata) == 0, "SystemC VP Demo: constant data is not allowed (loads cannot read IMEM)")
  ASSERT(SIZEOF(.data) == 0, "SystemC VP Demo: initialised globals are not allowed; set them in code")
}
