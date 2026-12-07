# P3 I2C master (`i2cm`): block specification

| | |
|---|---|
| Version | 1.2.1, 28 November 2026 |
| RTL | `rtl_ref/p3_i2cm/i2cm.sv` (instructor reference, written for SystemC VP Demo; no third-party IP) |
| Model | `sc/src/i2c.h`, class `I2cMaster` |
| Requirements | Spec v1.2 section 9: I2CM-01 to I2CM-07; TOP-01 to TOP-03; KSB-01, KSB-02 |
| Window | `0x2000_0400` to `0x2000_04FF` |
| Dependencies | `vp_demo_regmap_pkg.sv` |

## 1. Ports

| Port | Dir | Width | Meaning |
|---|---|---|---|
| `clk`, `rst_n` | in | 1 | As in every block |
| KSB slave port | | | Arch-VP 7.2 (`ksb_be` unused, MAP-03) |
| `i2cm_scl_i`, `i2cm_sda_i` | in | 1 each | The bus lines as seen at the pad. Asynchronous; each passes a 2-flop synchroniser that resets to 1 |
| `i2cm_scl_oe`, `i2cm_sda_oe` | out | 1 each | 1 pulls the line low; 0 releases it. From flops |

## 2. Registers

| Offset | Name | Access | Reset | Bits |
|---|---|---|---|---|
| 0x00 | CTRL | RW | 0 | [0] EN. Ignored while BUSY (I2CM-06) |
| 0x04 | PRESC | RW | 62 | [11:0]. SCL period T = 4 × (PRESC + 1) clocks. The reset value gives 100 kHz at 25 MHz. Ignored while BUSY |
| 0x08 | CMD | WO | — | One of [0] START, [1] STOP, [2] WRITE, [3] READ. [4] NACK is valid only with READ. Anything else is ignored, as is a CMD while EN = 0 or BUSY = 1 (I2CM-04, I2CM-05) |
| 0x0C | TXDATA | RW | 0 | [7:0]. Accepted while BUSY; sampled when a WRITE starts (I2CM-06) |
| 0x10 | RXDATA | RO | 0 | [7:0], loaded when a READ finishes |
| 0x14 | STATUS | RO | 0 | [0] BUSY, [1] ACK_ERR (loaded by every WRITE: 1 = the slave did not acknowledge; cleared by START), [2] BUS_ACTIVE (from START until STOP finishes). Exact edges in section 4 |

## 3. Drive and release (open drain, TOP-02)

The block never drives a line high. `_oe = 1` pulls the line low. `_oe = 0` releases it, and the board's pull-up (in the VP, the wired-AND in `board.h`) makes it 1. Each line therefore reads as `!(oe of every device on the bus)`. The block reads the line back through its synchroniser, which is how it sees a slave's ACK and a slave holding SCL low.

## 4. Reset and timing contract

* **Reset.** Both `_oe` are 0 (bus released). The synchronisers read 1 (idle bus).
* **Command start.** The CMD write is registered at edge E0: BUSY = 1, and quarter 0's line action happens at E0. BUSY reads 1 from the next instruction (I2CM-04).
* **Bit timing.** Each bit is 4 quarters of PRESC + 1 clocks. A quarter's action happens on the edge that starts it.

  | Quarter | START (1 bit) | STOP (1 bit) | WRITE bit b (9 bits) | READ bit b (9 bits) |
  |---|---|---|---|---|
  | q0 | release SDA | pull SDA | SDA = data bit (b < 8), release (b = 8) | release (b < 8); b = 8: pull for ACK, release for NACK |
  | q1 | release SCL | release SCL | release SCL | release SCL |
  | q2 | pull SDA (START) | release SDA (STOP) | b = 8: ACK_ERR = synchronised SDA | b < 8: shift in synchronised SDA |
  | q3 | pull SCL | — | pull SCL | pull SCL |

  SDA changes only in q0 or, for START and STOP, in q2 while SCL is high. Data changes while SCL is low, at least PRESC + 1 clocks before SCL is released: setup is ≥ 2.5 µs and hold is ≥ 2.5 µs at the reset PRESC, beyond the standard-mode minimums of 250 ns and 0 ns (I2CM-01).
* **Quarter 2 start rule** (I2CM-02, I2CM-07; proposed for Spec v1.2.1 on 3 December 2026, measured cycle by cycle on this RTL). At the end of q1 the block checks the synchronised SCL, and waits in q1 while it reads low. Quarter 2 of every bit starts on the later of: (i) PRESC + 1 clocks after quarter 1 starts; (ii) the third rising clock edge after SCL is high at the pin (two synchroniser flops, then the edge that acts).
* **What the rule gives** (measured): with PRESC ≥ 2 and no stretching, START and STOP take exactly T and WRITE and READ exactly 9T. A bit whose q1 finds SCL already high (the first bit of a command issued after reset or after a STOP) never waits. With PRESC < 2 (SCL faster than 3 MHz at 25 MHz, outside every I2C speed mode), each bit whose q1 has just released SCL takes (2 − PRESC) clocks longer: at PRESC = 0, a WRITE after START takes 9T + 18, a repeated START or a STOP after a WRITE T + 2, and a START from idle exactly T. When a slave stretches SCL, rule (ii) replaces this wait rather than adding to it.
* **Proposed I2CM-07 text** for Spec v1.2.1: "Quarter 2 of each bit starts on the later of PRESC + 1 clocks after quarter 1 starts and the third rising clock edge after SCL is high at the pin. With PRESC ≥ 2 and no clock stretching, START and STOP therefore take T and WRITE and READ take 9T."
* **STATUS bit timing** (I2CM-03; proposed for the Spec). With E0 the edge that registers the CMD write:
  * BUSY rises at E0 for every command.
  * START clears ACK_ERR and sets BUS_ACTIVE at E0.
  * STOP clears BUS_ACTIVE, and BUSY falls, on the edge that ends its last quarter.
  * A WRITE loads ACK_ERR from the synchronised SDA on the edge that starts q2 of the ACK bit (bit 9), two quarters before BUSY falls.
  * Firmware should read ACK_ERR only after BUSY = 0.
* **Commands after a NACK** (I2CM-03, I2CM-05). After a NACK the master does nothing on its own; it holds SCL low and waits for the next command. Any valid command runs, including WRITE or READ (I2CM-05 lists every ignored case, and ACK_ERR = 1 is not one of them). ACK_ERR keeps its value until the next START clears it or the next WRITE reloads it, so an acknowledged WRITE after a NACK clears it. Proposed I2CM-03 text: "... shall then wait for the next command. Every WRITE loads ACK_ERR from the acknowledge bit (1 = no acknowledge); START clears it."
* **Repeated START.** START is allowed while BUS_ACTIVE = 1. Its q0 releases SDA while SCL is still low from the previous command.

## 5. Verification (kit v1.2.1)

* Lint is clean (`out/verify/lint_i2cm.log`).
* Self-check, `rtl` and `shadow`: 19 of 19, including `i2c_stretch`, where the external device stretches SCL 400 clocks after each ACK. Shadow compares both `_oe` and every read.
* Lockstep with all blocks in RTL: identical.
* Mutation check: inverting the READ ACK/NACK bit is caught at cycle 50 997 of `i2c_ext` (`i2cm.i2cm_sda_oe`).
* `fw/tests/i2cm_regs.c` covers I2CM-03 to I2CM-07: invalid commands, EN = 0, writes while BUSY, BUS_ACTIVE, ACK_ERR, and START length.
