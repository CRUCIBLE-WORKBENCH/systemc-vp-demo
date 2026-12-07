# SystemC virtual prototype demo commands. Run through `igny run make <target>`.

CRUCIBLE_TOOLS_ROOT := $(if $(CRUCIBLE_ROOT),$(CRUCIBLE_ROOT),$(HOME)/Crucible)
SYSTEMC_HOME ?= $(CRUCIBLE_TOOLS_ROOT)/tools/systemc/3.0.2/systemc
export SYSTEMC_HOME

PYTHON ?= python3

.PHONY: help check-systemc firmware vp build run-blink check verify-rtl view-waveform

help:
	@echo 'Project commands:'
	@echo '  igny run make build          Build firmware and the SystemC VP'
	@echo '  igny run make run-blink      Run blink and write VCD + retire trace'
	@echo '  igny run make check          Run the 19-program VP suite'
	@echo '  igny run make verify-rtl     Lint, RTL/shadow runs and lockstep'
	@echo '  igny run make view-waveform  Open out/blink.vcd in GTKWave'

check-systemc:
	@test -f "$(SYSTEMC_HOME)/include/systemc.h" || { echo 'SystemC header missing; check SYSTEMC_HOME'; exit 1; }
	@test -f "$(SYSTEMC_HOME)/lib/libsystemc.so" || { echo 'SystemC library missing; check SYSTEMC_HOME'; exit 1; }

firmware:
	$(MAKE) -C fw TOOLCHAIN=gcc CROSS=riscv-none-elf-
	@test -s fw/build/blink.elf

vp: check-systemc
	$(MAKE) -C sc
	@test -x sc/build/vp_demo

build: firmware vp

run-blink: build
	$(PYTHON) tools/build_run_check_vp.py run --set run.firmware=fw/build/blink.elf --set run.vcd=out/blink.vcd --set run.trace=out/blink.trace
	@test -s out/blink.vcd && test -s out/blink.trace

check: build
	$(PYTHON) tools/build_run_check_vp.py check

verify-rtl: build
	$(MAKE) -C sc RTL=all
	bash tools/verify_rtl_views.sh

view-waveform:
	@test -s out/blink.vcd || { echo 'No waveform; run igny run make run-blink first'; exit 1; }
	gtkwave out/blink.vcd
