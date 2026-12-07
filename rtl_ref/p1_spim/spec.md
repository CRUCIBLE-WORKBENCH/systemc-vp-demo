# P1 SPI master (`spim`): block specification

| | |
|---|---|
| Version | 1.2.1, 28 November 2026 |
| RTL | `rtl_ref/p1_spim/spim.sv` (instructor reference, written for SystemC VP Demo; no third-party IP) |
| Model | `sc/src/spi.h`, class `SpiMaster` (the cycle-exact reference) |
| Requirements | Spec v1.2 section 8: SPIM-01 to SPIM-07; KSB-01 to KSB-03; TOP-01; MAP-03, MAP-06 |
| Window | `0x2000_0200` to `0x2000_02FF` |
| Dependencies | `rtl_ref/pkg/vp_demo_regmap_pkg.sv` (generated from `spec/regmap.yaml`) |

## 1. Ports

| Port | Dir | Width | Meaning |
|---|---|---|---|
| `clk` | in | 1 | System clock (25 MHz on silicon) |
| `rst_n` | in | 1 | Synchronised, synchronous, active-low reset (RST-01) |
| `ksb_sel` | in | 1 | This slave is selected (from B10) |
| `ksb_re`, `ksb_we` | in | 1 each | Load, store this cycle |
| `ksb_addr` | in | 32 | Byte address; the block uses `[7:2]` |
| `ksb_be` | in | 4 | Byte enables. Unused: peripherals take LW/SW only (MAP-03) |
| `ksb_wdata` | in | 32 | Store data |
| `ksb_rdata` | out | 32 | Read data, combinational from `ksb_addr` and the block's flops (KSB-02) |
| `spim_sclk` | out | 1 | SPI clock, from a flop; idles at CPOL |
| `spim_mosi` | out | 1 | Master out, from a flop |
| `spim_miso` | in | 1 | Master in. Sampled straight, with no synchroniser, because it comes back on `spim_sclk`, which this block makes |
| `spim_cs_n` | out | 2 | Chip selects, active low; decoded from two CTRL flops |

## 2. Registers

| Offset | Name | Access | Reset | Bits |
|---|---|---|---|---|
| 0x00 | CTRL | RW | 0x00 | [0] EN, [1] CPHA, [2] CPOL, [3] LSB_FIRST, [4] CS_ASSERT, [5] CS_SEL. A write while BUSY is ignored (SPIM-03) |
| 0x04 | CLKDIV | RW | 0x03 | [7:0]. `spim_sclk` = clk / (2 × (CLKDIV + 1)). A write while BUSY is ignored |
| 0x08 | TXDATA | WO | — | [7:0]. A write starts a transfer. Ignored while BUSY or when EN = 0 (SPIM-05). Reads 0 |
| 0x0C | RXDATA | RO | 0x00 | [7:0], the last byte received. A read clears RX_VALID (KSB-03) |
| 0x10 | STATUS | RO | 0x0 | [0] BUSY, [1] RX_VALID |
| others | — | — | — | Read 0; a write is ignored (MAP-06) |

Chip selects: with CS_ASSERT = 0, `spim_cs_n = 2'b11`. With CS_ASSERT = 1, CS_SEL = 0 drives `spim_cs_n[0]` low, and CS_SEL = 1 drives `spim_cs_n[1]` low. The chip selects move only when firmware writes CTRL, so a slave stays selected across bytes (SPIM-04). If both chip selects reach slaves that share MISO, deselect, wait at least 3 clocks, then select the other slave. See the shared-MISO host rule in `rtl_ref/p2_spis/spec.md` §4.

## 3. Reset and timing contract

* **Reset.** Every flop takes its reset value on a rising edge with `rst_n = 0`. After reset, `spim_sclk = 0`, `spim_mosi = 0` and `spim_cs_n = 2'b11`.
* **Register writes.** A store is registered on the rising edge that ends its KSB cycle (KSB-01). The new value is visible to the next instruction.
* **Transfer** (D = CLKDIV; the TXDATA write is registered at edge E0):

  | Edge | Event |
  |---|---|
  | E0 | BUSY = 1, `spim_sclk` = CPOL. In CPHA = 0, `spim_mosi` = first bit |
  | E0 + k(D+1), k = 1..16 | `spim_sclk` toggles. Odd k is a leading edge, even k a trailing edge |
  | CPHA = 0 | Sample MISO on the leading edges; shift MOSI on the trailing edges (none after bit 8) |
  | CPHA = 1 | Shift MOSI on the leading edges; sample MISO on the trailing edges |
  | E0 + 16(D+1) | `spim_sclk` is back at CPOL. In the same edge BUSY = 0, RXDATA is loaded and RX_VALID = 1 (SPIM-06) |

  So BUSY reads 1 from the instruction right after the TXDATA write (SPIM-02), and one byte takes 16 × (D + 1) clocks: 16 clocks at D = 0, 64 clocks (2.56 µs at 25 MHz) at the reset value D = 3.
* **Sampling.** "Sample on an edge" means: the value `spim_miso` had just before the rising clock edge on which `spim_sclk` toggles.
* **RX_VALID** (SPIM-07). Starting a transfer does not clear it; only an RXDATA read does. If the read and a completion fall on the same edge, the read returns the old byte and RX_VALID ends set.
* **Outputs.** All outputs come from flops, or from logic of flops only (TOP-01).

## 4. Verification (kit v1.2.1)

* Lint: `verilator --lint-only -Wall` gives no warnings, with no pragmas (`out/verify/lint_spim.log`).
* Self-check, `views.spim = rtl` and `views.spim = shadow`: 19 of 19 programs. Shadow mode compares `spim_sclk`, `spim_mosi`, `spim_cs_n` and every read against the model on every falling edge.
* Lockstep with all five blocks in RTL: retire traces identical to VP-0 for 16 programs.
* Mutation check: swapping the two chip selects is caught at cycle 13 of `spi_loop` (`spim.spim_cs_n rtl=0x1 model=0x2`).
* `fw/tests/spim_regs.c` covers SPIM-01 (LSB first, modes 0 and 3) and SPIM-02 to SPIM-07.
