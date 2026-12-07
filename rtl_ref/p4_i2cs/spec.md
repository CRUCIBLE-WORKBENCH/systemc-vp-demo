# P4 I2C slave (`i2cs`): block specification

| | |
|---|---|
| Version | 1.2.1, 28 November 2026 |
| RTL | `rtl_ref/p4_i2cs/i2cs.sv` (instructor reference, written for SystemC VP Demo; no third-party IP) |
| Model | `sc/src/i2c.h`, class `I2cSlave` (nregs = 8, no stretch) |
| Requirements | Spec v1.2 section 9: I2CS-01 to I2CS-08; TOP-01 to TOP-03; KSB-01, KSB-02 |
| Window | `0x2000_0500` to `0x2000_05FF` |
| Dependencies | `vp_demo_regmap_pkg.sv` |

## 1. Ports

| Port | Dir | Width | Meaning |
|---|---|---|---|
| `clk`, `rst_n` | in | 1 | As in every block |
| KSB slave port | | | Arch-VP 7.2 (`ksb_be` and `ksb_re` unused: no read side effects) |
| `i2cs_scl_i`, `i2cs_sda_i` | in | 1 each | Bus lines; 2-flop synchronisers that reset to 1, plus a third flop for edge detection |
| `i2cs_scl_oe` | out | 1 | Always 0: this slave never stretches (I2CS-03) |
| `i2cs_sda_oe` | out | 1 | 1 pulls SDA low (ACK, or a 0 data bit). From a flop |

## 2. Registers

| Offset | Name | Access | Reset | Bits |
|---|---|---|---|---|
| 0x00–0x1C | REG0–7 | RW | 0 | [7:0], shared with the external master |
| 0x20 | ADDR | RW | 0x42 | [6:0], own address. A change applies from the next START (I2CS-06) |
| 0x24 | STATUS | RW | 0 | [0] MASTER_WROTE: set by each data byte written by the master; write 1 to clear. [1] ADDRESSED: read-only, from address match until STOP or START |

## 3. Bus protocol

* Write: START, {ADDR, 0}, pointer, data, data, …, STOP.
* Read: START, {ADDR, 0}, pointer, repeated START, {ADDR, 1}, data (master ACK), …, data (master NACK), STOP.
* Pointer: only bits [2:0] are used; the byte is ACKed (I2CS-05). It increments after each data byte and wraps 7 → 0.
* Another address: no ACK, and the slave ignores the bus until the next START (I2CS-01).
* A data byte is written only after all 8 bits arrive; a START or STOP before that discards it (I2CS-07).

## 4. Drive, release and timing contract

* **Reset.** `i2cs_sda_oe` = 0 (released). The synchronisers read 1 (idle bus). ADDR = 0x42.
* **Bus events.** These come from the synchronised lines, with the previous value in the third flop:
  * SCL rise and SCL fall
  * START: SDA falls while SCL is high in both samples
  * STOP: SDA rises while SCL is high in both samples
  * Each is acted on about 3 clocks after the pin changes, at most one event per clock, in priority START > STOP > SCL rise > SCL fall.
* **Sampling.** Bits are sampled on the detected SCL rise, from the synchronised SDA, which has the same latency as SCL.
* **Drive and release** (TOP-02). The slave changes `i2cs_sda_oe` only on a detected SCL fall, so SDA changes about 3 clocks (120 ns at 25 MHz) after SCL falls and never while SCL is high. Hold time is 120 ns, against a 0 ns minimum. The SCL low time at 100 kHz is about 5 µs, so setup to the next SCL rise is far above 250 ns.
  * **ACK.** After the 8th bit of a matching address, pointer or data byte, `sda_oe` = 1 on the next SCL fall, and it is released on the SCL fall that ends the ACK bit.
  * **Transmit.** Bit 7 of `REG[ptr]` is placed on the SCL fall that ends the address ACK, and each next bit on the following SCL falls. SDA is released for the master's ACK/NACK. On ACK the next register (ptr + 1) is sent. On NACK the slave releases and waits for STOP or START.
* **Same-edge rules.**
  * If the external master's register write and a core write hit the same register on one edge, the master wins (I2CS-04).
  * If MASTER_WROTE is set and cleared on the same edge, it ends set (I2CS-08).
  * A byte read by the master includes a core write made on the same edge.
* **Speed** (I2CS-02). It works with SCL up to 100 kHz, and 400 kHz works too: an SCL half period of 1.25 µs is about 31 clocks, against 3 clocks of latency.

## 5. Verification (kit v1.2.1)

* Lint is clean (`out/verify/lint_i2cs.log`).
* Self-check, `rtl` and `shadow`: 19 of 19. Shadow compares both `_oe` and every read.
* Lockstep with all blocks in RTL: identical.
* Mutation check: corrupting bit 0 of a received data byte is caught in `i2c_ext` as `i2cs.ksb_rdata@0x18 rtl=0xa6 model=0xa7`.
* `i2c_regs` (demo) and `i2c_ext` exercise this block from the chip's own I2C master at 0x42.
