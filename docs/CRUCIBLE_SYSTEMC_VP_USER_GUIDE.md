# Crucible SystemC virtual prototype: user guide

**Scope:** The supplied SystemC VP kit on Ubuntu x86-64 or Ubuntu under Windows WSL. This guide takes a new user from Crucible installation through firmware build, VP execution, verification, and waveform viewing. The model contains an RV32I CPU, instruction and data memory, GPIO, counters, SPI and I2C peripherals, plus a board that boots firmware over SPI. The blink firmware toggles GPIO bit 0 eight times and exits with code zero.

This guide uses the Crucible CLI to install the project tools and run the VP from a workspace. It includes example output for the demonstration and checks.

## 1. Install Ubuntu and Crucible

On **Windows 10 or 11**, open PowerShell as Administrator:

```powershell
wsl --install --no-distribution
wsl --install -d Ubuntu
```

Restart Windows if prompted. Open Ubuntu and create your Linux username and password. In the **Ubuntu shell**, install the dependencies from the installation guide plus the C++ build tools used by this kit:

```bash
sudo apt update
sudo apt install -y libicu-dev libx11-6 libxext6 libxrender1 libfontconfig1 x11-apps build-essential curl git
```

Install Crucible **inside Ubuntu**:

```bash
curl -fsSL https://get-beta.ignytion.io/install.sh | bash
igny --version
```

On native Ubuntu x86-64, use the same Ubuntu commands; skip the PowerShell/WSL steps. A graphical desktop or working WSLg display is needed to open GTKWave.

## 2. Put the kit in the Linux filesystem

Use Ubuntu's Git to clone the public repository **before** creating a Crucible workspace. Git is a system prerequisite; `igny` does not provide the clone command. Avoid building under `/mnt/c` in WSL.

```bash
git clone https://github.com/CRUCIBLE-WORKBENCH/systemc-vp-demo.git ~/systemc-vp-demo
cd ~/systemc-vp-demo
test -f fw/Makefile && test -f sc/Makefile && echo "VP kit root found"
```

Run every remaining command from this repository root unless a command says otherwise.

## 3. Create the workspace and tool environment

`CRUCIBLE_ENV` overrides the environment selected by a workspace. Clear a value inherited from another project before creating this one:

```bash
unset CRUCIBLE_ENV
igny env create vp-demo
igny workspace create --env vp-demo
igny status
```

`igny workspace create` writes `crucible.toml` in the current directory and binds it to `vp-demo`. If this directory is **already** a workspace, do not create it again; inspect it with `igny workspace show` and use `igny workspace bind vp-demo` if needed.

Install the five project tools through Crucible/Ayudha while inside the workspace:

```bash
igny tool install systemc --version 3.0.2
igny tool install verilator --version 5.052
igny tool install make --version 4.4.1
igny compiler install riscv-none-elf-gcc --version 14.2.0
igny tool install gtkwave --version 3.4.0
igny env show vp-demo
```

The commands below use **`igny run make <target>`** from the workspace. The targets have descriptive names and use the bound Crucible tools. An environment shell is optional. Ubuntu supplies `g++`.

## 4. Check Crucible SystemC

The root Makefile points to Crucible's installed SystemC directory and checks for the header and library before building:

```bash
cd ~/systemc-vp-demo
igny run make check-systemc
```

The Makefile uses `${CRUCIBLE_ROOT:-$HOME/Crucible}/tools/systemc/3.0.2/systemc` by default. If the check fails, inspect `igny tool show systemc` and set `SYSTEMC_HOME` to the reported payload path. No explicit `CXX` export is needed: the Makefile uses `g++`.

## 5. Build firmware and the SystemC VP

The `build` target compiles firmware and the SystemC VP. It checks that the new firmware ELF and VP binary exist:

```bash
igny run make build
```

## 6. Run and inspect the blink demonstration

```bash
igny run make run-blink
head -n 12 out/blink.trace
```

A successful run ends with `VP_DEMO RESULT status=PASS`. The trace lists retired instructions. The VCD records board and chip pins, including GPIO; it does not expose internal CPU registers.

Example run output:

```text
[board] board.soc_a: SPI boot of 96 bytes done at cycle 13048
VP_DEMO RESULT status=PASS code=0x0 cycles=8064 instret=8064 firmware=fw/build/blink.elf (EXIT written by firmware)
```

Open the waveform from the repository root:

```bash
igny run make view-waveform
```

In GTKWave, add `clk`, `gpio_o`, and `gpio_oe`, choose **Zoom Fit**, and inspect GPIO bit 0 toggling.

## 7. Run the VP checks and reference RTL comparison

```bash
igny run make check
igny run make verify-rtl
```

The scored VP suite should report `SCORE 19/19`; see `out/check_report.txt`. The RTL verification script checks lint, RTL and shadow runs, and lockstep traces, writing details under `out/verify/`. Its success marker is `VERIFY: ALL PASS`. The RTL views cover selectable blocks, not a complete RTL SoC.

Successful checks end with `SCORE 19/19` and `VERIFY: ALL PASS`.

## 8. Start another session

Enter the repository and run `unset CRUCIBLE_ENV` before using `igny run make`. If SystemC is installed in a non-default location, set `SYSTEMC_HOME` again before building.

## 9. Dependencies

Ubuntu supplies `g++`, Bash, Git, Curl, and the display libraries. Crucible's foundation runtime supplies Python 3; it is separate from the five Ayudha tools bound to `vp-demo`. Crucible installs SystemC, Verilator, Make, the RISC-V cross-compiler, and GTKWave through Ayudha. The VP runner uses only Python's standard library. PyYAML is needed only for the optional `tools/generate_register_map.py` register-map generator.

## Troubleshooting

| Symptom | Check |
|---|---|
| `igny run` chooses another environment | `unset CRUCIBLE_ENV`; run `igny workspace show` and `igny env show vp-demo`. |
| SystemC headers or library missing | `igny tool show systemc`; confirm the installed payload path and reset `SYSTEMC_HOME`. |
| Firmware uses prebuilt ELF | Run `igny run make build`; `run-blink` passes `fw/build/blink.elf` explicitly. |
| GTKWave does not open | Confirm a graphical desktop/WSLg and run `igny run make view-waveform` inside the workspace. |
| Verification fails | Read `out/check_report.txt` or the relevant file under `out/verify/`; a process exit alone is not the pass marker. |

## Source notes

- CLI behavior and workspace terminology: *Igny CLI Beta User Guide*.
- WSL installation commands: *Crucible Windows Installation Guide (A4)*.
- VP behavior: `fw/Makefile`, `sc/Makefile`, `vp_demo.toml`, `tools/build_run_check_vp.py`, and `tools/verify_rtl_views.sh` in this repository.
