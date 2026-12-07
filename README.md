# SystemC VP Demo

A Crucible-managed SystemC virtual prototype that boots RV32I firmware over SPI, models a small SoC and its board, and compares selected blocks with Verilated reference RTL.

The project lets you build firmware, run it before hardware exists, inspect the board pins and retired instructions, and check model and RTL behaviour from one workspace. The included blink program sets GPIO bit 0 as an output, toggles it eight times, and exits with code zero.

## What the virtual prototype models

| Part | Behaviour |
|---|---|
| RV32I CPU | Fetches and executes instructions, accesses memory-mapped devices, and reports halt conditions. |
| Memory and bus | Instruction and data memory connected to a SystemC bus router. |
| Peripherals | GPIO, cycle counters, SPI master and slave, and I2C master and slave. |
| Simulated board | Clock and reset, an external SPI boot host, an optional I2C register device, GPIO stimulus, and pass/fail supervision. |

At startup, the board loads firmware through the SPI boot path and releases the CPU. The firmware then accesses the peripherals through the modelled bus. The default `single` board can loop its SPI master back to its slave; a `duo` board connects two modelled SoCs for cross-chip exercises.

Each selectable block can use one of three **views** in [vp_demo.toml](vp_demo.toml):

- `model` runs the SystemC implementation.
- `rtl` runs a Verilated reference or user-supplied RTL block.
- `shadow` runs the RTL and model side by side and stops on a difference.

The selectable views cover five peripherals and eight core blocks. The repository does **not** contain a complete RTL SoC; its RTL views are individual blocks within the SystemC prototype.

## What you can observe

The blink run produces three useful outputs:

| Output | Location | What it shows |
|---|---|---|
| Run result | Terminal | `VP_DEMO RESULT status=PASS` and the firmware exit code. |
| Retire trace | `out/blink.trace` | Instruction index, program counter, instruction word, and register or memory effect. |
| VCD waveform | `out/blink.vcd` | Clock and board/chip pins, including GPIO output and output enable. |

The VCD contains pin-level signals rather than internal CPU registers. In GTKWave, add `clk`, `gpio_o`, and `gpio_oe`, choose **Zoom Fit**, and inspect GPIO bit 0 toggling. An example from the VCD is included in the [A4 whitepaper](docs/SystemC_Virtual_Prototype_Crucible_Whitepaper_A4_v1.2.pdf).

## Before you start

You need an x86-64 laptop with internet access. The VP runs in **Ubuntu**. On Windows, Ubuntu runs through Windows Subsystem for Linux (WSL); GTKWave needs WSLg or another working graphical display. The C++ model uses Ubuntu's `g++`. Crucible supplies its own Python 3 runtime and installs the five project tools below.

Three Crucible terms are useful before entering commands:

| Term | Meaning in this project |
|---|---|
| `igny` | Crucible's command-line interface. You use it to install and run tools. |
| Environment | A named toolbox. Here it is `vp-demo`, containing the five bound project tools. |
| Workspace | This repository after `igny workspace create` writes `crucible.toml` and selects `vp-demo`. |

### 1. Install Ubuntu (Windows users)

Open **PowerShell as Administrator** and run:

```powershell
wsl --install --no-distribution
wsl --install -d Ubuntu
```

Restart Windows if asked. Open the **Ubuntu** app, then create a Linux username and password when prompted. From this point onward, run the commands marked `bash` in **Ubuntu**, not PowerShell. If you already use native Ubuntu, start at step 2.

### 2. Install Ubuntu prerequisites and Crucible

In Ubuntu:

```bash
sudo apt update
sudo apt install -y libicu-dev libx11-6 libxext6 libxrender1 libfontconfig1 x11-apps build-essential curl git
curl -fsSL https://get-beta.ignytion.io/install.sh | bash
igny --version
```

`sudo` may ask for the Linux password you created earlier. The final command should print the installed Crucible version. You do not need to install Python separately for this workflow: Crucible's foundation runtime supplies it.

### 3. Clone the repository into Ubuntu

Use Ubuntu's Git to clone the public repository into your Ubuntu home directory. Git is installed by `apt` above; it is not an `igny` command. Clone before creating the Crucible workspace. This project does not require `igny init`. A build under `/mnt/c` uses the Windows filesystem and is slower.

```bash
git clone https://github.com/CRUCIBLE-WORKBENCH/systemc-vp-demo.git ~/systemc-vp-demo
cd ~/systemc-vp-demo
pwd
```

`pwd` should end in `/home/<your-username>/systemc-vp-demo`. If `cd` fails, stop there: the later commands must run inside the repository containing `fw/`, `sc/`, and `Makefile`.

### 4. Create the Crucible environment and workspace

Still inside `~/systemc-vp-demo`:

```bash
unset CRUCIBLE_ENV
igny env create vp-demo
igny workspace create --env vp-demo
igny workspace show
```

`unset CRUCIBLE_ENV` clears an override left by another project. The environment is the tool collection; the workspace associates this directory with it. Run the two `create` commands **once**. If they report that the environment or workspace already exists, inspect `igny env show vp-demo` and `igny workspace show`. Use `igny workspace bind vp-demo` if this workspace points to another environment.

### 5. Install the five tools

Run these while inside the workspace. Crucible acquires the tools from Ayudha and binds them to `vp-demo`:

```bash
igny tool install systemc --version 3.0.2
igny tool install verilator --version 5.052
igny tool install make --version 4.4.1
igny compiler install riscv-none-elf-gcc --version 14.2.0
igny tool install gtkwave --version 3.4.0
igny env show vp-demo
```

`igny env show vp-demo` should list **five tools**. SystemC builds the model; Verilator builds reference RTL views; Make runs the named project targets; the RISC-V compiler builds firmware; GTKWave opens the waveform. Ubuntu supplies `g++` for the C++ build.

### 6. Build and run the blink demonstration

The root [Makefile](Makefile) gives the project clear commands through Crucible. Run these from the repository root:

```bash
igny run make help
igny run make build
igny run make run-blink
igny run make check
igny run make view-waveform
```

`build` compiles the firmware and the SystemC executable. `run-blink` uses the newly built `fw/build/blink.elf`, writes the trace and VCD, and checks that both files are nonempty. A successful run ends with output like:

```text
[board] board.soc_a: SPI boot of 96 bytes done at cycle 13048
VP_DEMO RESULT status=PASS code=0x0 cycles=8064 instret=8064 firmware=fw/build/blink.elf (EXIT written by firmware)
```

`view-waveform` opens `out/blink.vcd` in GTKWave. For a text view of executed instructions, run `head -n 12 out/blink.trace` in the Ubuntu shell.

The Makefile locates Crucible's SystemC payload automatically. If SystemC is installed elsewhere, set `SYSTEMC_HOME` to the directory containing `include/systemc.h` and `lib/libsystemc.so`, then run `igny run make check-systemc`.

For a page-by-page walkthrough, use the [VP user guide](docs/CRUCIBLE_SYSTEMC_VP_USER_GUIDE.md) or [A4 whitepaper PDF](docs/SystemC_Virtual_Prototype_Crucible_Whitepaper_A4_v1.2.pdf). The [editable whitepaper source](docs/SystemC_Virtual_Prototype_Crucible_Whitepaper_A4_v1.2.pptx) is included.

## Check the model and RTL views

```bash
igny run make check
igny run make verify-rtl
```

`check` runs the 19-program VP suite, covering RV32I execution, memory, GPIO, counters, SPI and I2C behaviour, boot, and expected halt cases. It writes `out/check_report.txt` and ends with `SCORE 19/19` when all checks pass.

`verify-rtl` builds all 13 selectable RTL views, lints them, runs the suite with individual RTL and shadow views and with all views together, then compares retired-instruction traces with the SystemC model. It writes detailed results under `out/verify/` and ends with `VERIFY: ALL PASS` on success.

## Configure another run

[vp_demo.toml](vp_demo.toml) contains firmware, board, boot, trace, waveform, memory-size, and view settings. The default firmware entry points to a shipped prebuilt ELF; the `run-blink` target instead passes the freshly built ELF explicitly. For another program, use the named runner and override the firmware:

```bash
igny run script ./tools/build_run_check_vp.py -- run --set run.firmware=fw/build/echo.elf --set board.gpio_stim=echo
```

The `fw/demos/` directory contains blink, GPIO echo, counters, SPI loopback, and I2C register examples. `fw/tests/` holds the verification programs. The selectable block interfaces and reference implementations are in `rtl_ref/`; `rtl_stubs/` contains starting modules for block work.

## Repository layout

Start at the repository root, the directory containing this README and the root `Makefile`:

| Path | What you will find there | When you need it |
|---|---|---|
| `README.md` | This setup and project overview. | Start here on a new laptop. |
| `Makefile` | The named build, run, check, and waveform commands. | Use through `igny run make <target>`. |
| `vp_demo.toml` | Firmware, board, boot, trace, waveform, memory, and block-view settings. | Change what a simulation runs. |
| `fw/` | RISC-V firmware source, linker script, and firmware `Makefile`. | Edit or build firmware. |
| `fw/demos/` | Blink, GPIO echo, counters, SPI loopback, and I2C examples. | Try a different program. |
| `fw/tests/` | Programs used by the model check suite. | See what the checks exercise. |
| `sc/` | SystemC source and its `Makefile`, including CPU, bus, peripherals, and board models. | Study or change the virtual hardware. |
| `rtl_ref/` | Reference Verilog for individual selectable blocks. | Use `rtl` or `shadow` block views. |
| `rtl_stubs/` | Starting Verilog modules for replacing a block. | Develop your own RTL view. |
| `spec/` | The register map source (`regmap.yaml`). | Find peripheral addresses and registers. |
| `tools/` | Build/run/check helper and RTL/trace verification programs. | Inspect how named targets work. |
| `docs/` | Full user guide, A4 whitepaper PDF and editable source, and waveform figure. | Follow the illustrated workflow. |
| `LICENSE` | Project license terms. | Review before reuse or redistribution. |

Crucible creates `crucible.toml` in the repository root when you create the workspace. `igny workspace lock` additionally creates `crucible.lock` to record tool versions for another machine. Builds create `fw/build/` and `sc/build/`; runs create `out/`, including `out/blink.trace`, `out/blink.vcd`, and check reports. These generated directories are ignored by Git. The optional `tools/generate_register_map.py` command needs PyYAML. The normal build and run workflow uses only the Python standard library.

## Licence

See [LICENSE](LICENSE) and the source-file notices for the applicable Solderpad Hardware License v2.1 / Apache License 2.0 terms and original copyright attribution.
