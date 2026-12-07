# Copyright 2026 Dr. Kalam Silicon Forge
# SPDX-License-Identifier: Apache-2.0 WITH SHL-2.1
# Licensed under the Solderpad Hardware License v 2.1 (the "License"); you may not use this file except in
# compliance with the License, or, at your option, the Apache License version 2.0. You may obtain a copy of
# the License at https://solderpad.org/licenses/SHL-2.1/ (and see LICENSE in the kit root). Unless required by
# applicable law or agreed to in writing, any work distributed under the License is distributed on an "AS IS"
# BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# SystemC virtual prototype demo build.
#   make                          VP-0: every block is a SystemC model                -> build/vp_demo
#   make RTL=spim                 VP-1: adds the Verilated RTL view of one block       -> build/vp_demo_rtl
#   make RTL="spim i2cm gpio"     several blocks; RTL=all (every block), RTL=periph or RTL=core
#   Core blocks (VP-2): pc_unit decoder imm_gen regfile alu alu_adder br_cmp lsu (rtl_ref/core)
#   make RTL=spim SRC_spim=../rtl/p1_spim/spim.sv     use your own RTL instead of the reference
# With an RTL build, vp_demo.toml [views] may set each block listed in RTL to "rtl" or "shadow";
# the other blocks stay "model". SystemC and Verilator both come with Crucible; override the paths
# below if your install differs.
SYSTEMC_HOME    ?= $(shell for d in $$CRUCIBLE_HOME/systemc /opt/systemc /usr/local/systemc /usr; do \
                     [ -f $$d/include/systemc.h ] && echo $$d && break; done)
SYSTEMC_INCLUDE ?= $(SYSTEMC_HOME)/include
SYSTEMC_LIBDIR  ?= $(firstword $(wildcard $(SYSTEMC_HOME)/lib-linux64 $(SYSTEMC_HOME)/lib/x86_64-linux-gnu $(SYSTEMC_HOME)/lib64 $(SYSTEMC_HOME)/lib))
CXX      ?= g++
CXXFLAGS ?= -O2 -g
# SystemC headers are included as system headers so -Wall reports only kit code (SystemC 3.x headers trigger
# -Woverloaded-virtual). Not for /usr/include itself, which is already a system directory (and -isystem there
# breaks libstdc++'s #include_next).
SC_INC_FLAG := $(if $(filter /usr/include /usr/include/,$(SYSTEMC_INCLUDE)),,-isystem $(SYSTEMC_INCLUDE))
CXXFLAGS += -std=c++17 -Wall -Wno-unused-parameter -I src $(SC_INC_FLAG)
LDFLAGS  += -L $(SYSTEMC_LIBDIR) -Wl,-rpath,$(SYSTEMC_LIBDIR) -lsystemc -lpthread

VERILATOR      ?= verilator
VERILATOR_ROOT ?= $(shell $(VERILATOR) --getenv VERILATOR_ROOT 2>/dev/null)
BUILD          := build
HEADERS        := $(wildcard src/*.h)

# ---- RTL views ---------------------------------------------------------------------------------
PERIPH_RTL := gpio spim spis i2cm i2cs
CORE_RTL   := pc_unit decoder imm_gen regfile alu alu_adder br_cmp lsu
ALL_RTL    := $(PERIPH_RTL) $(CORE_RTL)
RTL      ?=
ifeq ($(strip $(RTL)),all)
  override RTL := $(ALL_RTL)
endif
ifeq ($(strip $(RTL)),periph)
  override RTL := $(PERIPH_RTL)
endif
ifeq ($(strip $(RTL)),core)
  override RTL := $(CORE_RTL)
endif
BAD_RTL := $(filter-out $(ALL_RTL),$(RTL))
ifneq ($(BAD_RTL),)
  $(error RTL: unknown block(s) $(BAD_RTL); choose from $(ALL_RTL) or all)
endif

# Default source file of each block's RTL (instructor reference). Students override SRC_<block>.
SRC_gpio ?= ../rtl_ref/b11_gpio/gpio.sv
SRC_spim ?= ../rtl_ref/p1_spim/spim.sv
SRC_spis ?= ../rtl_ref/p2_spis/spis.sv
SRC_i2cm ?= ../rtl_ref/p3_i2cm/i2cm.sv
SRC_i2cs ?= ../rtl_ref/p4_i2cs/i2cs.sv
# Core blocks. SRC_<block> may list several files (a block and the sub-blocks it uses).
# Week 1 drop-in: SRC_alu_adder="../rtl_ref/core/week1/alu_adder.sv <your adder.sv ...>"
#                 SRC_br_cmp="../rtl_ref/core/week1/br_cmp.sv <your comparator.sv>"
CORE_DIR := ../rtl_ref/core
SRC_pc_unit   ?= $(CORE_DIR)/pc_unit.sv
SRC_decoder   ?= $(CORE_DIR)/decoder.sv
SRC_imm_gen   ?= $(CORE_DIR)/imm_gen.sv
SRC_regfile   ?= $(CORE_DIR)/regfile.sv
SRC_alu       ?= $(CORE_DIR)/alu.sv $(CORE_DIR)/alu_adder.sv $(CORE_DIR)/alu_shifter.sv $(CORE_DIR)/alu_logic.sv $(CORE_DIR)/alu_slt.sv
SRC_alu_adder ?= $(CORE_DIR)/alu_adder.sv
SRC_br_cmp    ?= $(CORE_DIR)/br_cmp.sv
SRC_lsu       ?= $(CORE_DIR)/lsu.sv
# Packages every block may import, and the lint waiver for the generated packages only (unused constants).
PKG_SRC  := ../rtl_ref/pkg/vp_demo_regmap_pkg.sv ../rtl_ref/pkg/rv32i_pkg.sv
VLT      := ../rtl_ref/pkg/lint_waivers.vlt

upper = $(shell echo $(1) | tr a-z A-Z)
empty :=
space := $(empty) $(empty)

ifeq ($(strip $(RTL)),)
  TARGET    := $(BUILD)/vp_demo
  RTL_OBJ   :=
  RTL_FLAGS :=
else
  TARGET    := $(BUILD)/vp_demo_rtl
  RTL_LIBS  := $(foreach b,$(RTL),$(BUILD)/rtl_$(b)/V$(b)__ALL.a)
  # verilated.o and verilated_threads.o: one copy, from the first block's build
  FIRST     := $(firstword $(RTL))
  RTL_OBJ   := $(RTL_LIBS) $(BUILD)/rtl_$(FIRST)/verilated.o $(BUILD)/rtl_$(FIRST)/verilated_threads.o
  RTL_FLAGS := $(foreach b,$(RTL),-DVP_DEMO_RTL_$(call upper,$(b)) -I $(BUILD)/rtl_$(b)) \
               -isystem $(VERILATOR_ROOT)/include -isystem $(VERILATOR_ROOT)/include/vltstd
endif

all: $(TARGET)

# The stamp records which blocks and which source files were linked, so changing RTL or SRC_<block>
# rebuilds the binary even when no file is newer.
# (Only for the RTL build: build/views.stamp also tells tools/build_run_check_vp.py which views vp_demo_rtl has.)
ifneq ($(strip $(RTL)),)
STAMP := $(BUILD)/views.stamp
STAMP_TXT := $(foreach b,$(RTL),$(b)=$(subst $(space),+,$(strip $(SRC_$(b)))))
$(shell mkdir -p $(BUILD); [ "$$(cat $(STAMP) 2>/dev/null)" = "$(STAMP_TXT)" ] || echo "$(STAMP_TXT)" > $(STAMP))
endif

$(TARGET): src/main.cpp $(HEADERS) $(RTL_OBJ) $(STAMP)
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) $(RTL_FLAGS) src/main.cpp $(RTL_OBJ) $(LDFLAGS) -o $@
	@echo "built $@ with RTL views: $(if $(RTL),$(RTL),none)"

# Verilate one block as a SystemC module. Lint must be clean with -Wall (Spec section 10).
define RTL_RULE
$(BUILD)/rtl_$(1)/verilated.o $(BUILD)/rtl_$(1)/verilated_threads.o: $(BUILD)/rtl_$(1)/V$(1)__ALL.a
$(BUILD)/rtl_$(1)/V$(1)__ALL.a: $(SRC_$(1)) $(PKG_SRC) $(VLT) $(BUILD)/rtl_$(1)/src.stamp
	@mkdir -p $(BUILD)/rtl_$(1)
	SYSTEMC_INCLUDE=$(SYSTEMC_INCLUDE) SYSTEMC_LIBDIR=$(SYSTEMC_LIBDIR) \
	$(VERILATOR) --sc -Wall --top-module $(1) --Mdir $(BUILD)/rtl_$(1) $(VLT) $(PKG_SRC) $(SRC_$(1)) \
	  --build -j 2 -CFLAGS "-std=c++17 -I$(SYSTEMC_INCLUDE)" > $(BUILD)/rtl_$(1)/verilate.log 2>&1 \
	  || (cat $(BUILD)/rtl_$(1)/verilate.log; exit 1)
$(shell mkdir -p $(BUILD)/rtl_$(1); [ "$$(cat $(BUILD)/rtl_$(1)/src.stamp 2>/dev/null)" = "$(SRC_$(1))" ] || echo "$(SRC_$(1))" > $(BUILD)/rtl_$(1)/src.stamp)
endef
$(foreach b,$(RTL),$(eval $(call RTL_RULE,$(b))))

# Lint every block (or BLOCKS="spim i2cm") with -Wall; logs go to build/lint/<block>.log
BLOCKS ?= $(ALL_RTL)
lint:
	@mkdir -p $(BUILD)/lint
	@fail=0; $(foreach b,$(BLOCKS),\
	  if $(VERILATOR) --lint-only -Wall $(VLT) $(PKG_SRC) $(SRC_$(b)) --top-module $(b) > $(BUILD)/lint/$(b).log 2>&1 \
	     && ! grep -qE '^%(Warning|Error)' $(BUILD)/lint/$(b).log; \
	  then echo "lint $(b): clean ($(strip $(SRC_$(b))))"; else echo "lint $(b): FAIL, see $(BUILD)/lint/$(b).log"; cat $(BUILD)/lint/$(b).log; fail=1; fi;) \
	exit $$fail

# Print the source files of one block (used by tools/verify_rtl_views.sh): make -s -C sc src-<block>
src-%:
	@echo $(SRC_$*)

clean:
	rm -rf $(BUILD)
.PHONY: all clean lint
