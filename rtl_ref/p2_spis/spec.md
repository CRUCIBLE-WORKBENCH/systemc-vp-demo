# P2 SPI slave with boot loader (`spis`): block specification

| | |
|---|---|
| Version | 1.2.1, 28 November 2026 |
| RTL | `rtl_ref/p2_spis/spis.sv` (instructor reference, written for SystemC VP Demo; no third-party IP) |
| Model | `sc/src/spi.h`, class `SpiSlave` |
| Requirements | Spec v1.2 sections 6 and 8: SPIS-01 to SPIS-07, BOOT-01 to BOOT-05, MEM-02, RST-04, TOP-01, TOP-03, KSB-01 to KSB-03 |
| Window | `0x2000_0300` to `0x2000_03FF` |
| Dependencies | `vp_demo_regmap_pkg.sv`. The boot port connects to B2 (`imem_boot_port`) |

## 1. Ports

| Port | Dir | Width | Meaning |
|---|---|---|---|
| `clk`, `rst_n` | in | 1 | As in every block (RST-01) |
| `boot_hold_i` | in | 1 | Synchronised `boot_hold` from the reset controller. It resets to 1 (RST-04) |
| `ksb_sel`, `ksb_re`, `ksb_we`, `ksb_addr`, `ksb_be`, `ksb_wdata`, `ksb_rdata` | | | KSB slave port, Arch-VP 7.2 (`ksb_be` unused, MAP-03) |
| `spis_sclk`, `spis_mosi`, `spis_cs_n` | in | 1 each | From the external host, asynchronous to `clk` |
| `spis_miso` | out | 1 | From a flop (SPIS-02) |
| `spis_miso_oe` | out | 1 | 1 while selected (see section 4, open question) |
| `imem_we_o` | out | 1 | Write `imem_wdata_o` to word `imem_widx_o` on this rising edge. Combinational request, gated by `boot_hold_i` (MEM-02) |
| `imem_widx_o` | out | 8 | Word index. Wraps inside the memory (BOOT-03) |
| `imem_wdata_o` | out | 32 | Word, assembled least-significant byte first |
| `imem_ridx_o` | out | 8 | Word that READ_IMEM is about to send |
| `imem_rdata_i` | in | 32 | Combinational read of `imem_ridx_o` from B2 |

## 2. Registers

| Offset | Name | Access | Reset | Bits |
|---|---|---|---|---|
| 0x00–0x3C | MBOX0–15 | RW | 0 | 32-bit words, shared with the host |
| 0x40 | CFG | RW | 0 | [0] CPHA, [1] CPOL. Latched when the slave is selected (SPIS-05). Mode 0 is used while `boot_hold_i` = 1 (SPIS-06) |
| 0x44 | STATUS | RW | 0 | [0] HOST_WROTE: set by every complete host mailbox word; write 1 to clear. [1] SELECTED: synchronised `!spis_cs_n`, read-only |

## 3. SPI protocol (byte 0 = command; data least-significant byte first)

| Cmd | Name | Bytes after the command | MISO |
|---|---|---|---|
| 0x02 | WRITE_IMEM | index, then 4 bytes per word | 0 |
| 0x03 | READ_IMEM | index, dummy, then words | 0 for command, index and dummy, then data (0 unless `boot_hold` = 1) |
| 0x10 | WRITE_MBOX | register (low 4 bits), then words | 0 |
| 0x11 | READ_MBOX | register, dummy, then words | as READ_IMEM |
| 0x9F | READ_ID | dummy, then 4 bytes | `4B 53 4F 43` ("KSOC") |
| other | — | ignored until `spis_cs_n` rises | 0 (BOOT-01) |

* A word is applied only when its 4th byte completes. If `spis_cs_n` rises mid-word, the word is discarded (BOOT-02).
* After each word the index increments (by 1 word). The mailbox index wraps 15 → 0.

## 4. Reset and timing contract

* **Reset.** The SCLK and MOSI synchronisers reset to 0. The CS synchroniser resets to 1 (not selected). The mailbox, CFG and STATUS reset to 0. `spis_miso` and `spis_miso_oe` are 0.
* **Synchronisers** (TOP-03). Each input passes 2 flops, then a third flop holds the previous synchronised value for edge detection. A pin change before rising edge e1 acts at edge e3, about 3 clocks later. So the host clock must be no faster than clk / 8 (SPIS-01), which is 3.125 MHz at 25 MHz.
* **MISO timing.** `spis_miso` changes 3 clocks after the host's shift edge. With SCLK ≤ clk / 8, a half period is at least 4 clocks, so data is stable at least 1 clock before the host samples. The first data bit is valid before the first sampling edge in all modes (BOOT-05).
* **Same-edge rules.** If the host and the core write the same mailbox word on one edge, the host wins (SPIS-03). If a HOST_WROTE set and a core write-1-to-clear land on one edge, HOST_WROTE ends set (SPIS-07). A host read sees a core write made on the same edge.
* **Boot port.** `imem_we_o` is combinational; B2 registers the write on the same rising edge. It is 1 only on the edge that completes a word, and only while `boot_hold_i` = 1.
* **SPIS-02, agreed with Ignytion io on 30 November 2026** (for Spec v1.2.1). "spis_miso_oe shall follow the synchronised spis_cs_n: it becomes 1 at the third rising clock edge after spis_cs_n falls, and 0 at the third rising clock edge after spis_cs_n rises." The first of those edges is the one that samples the change. TOP-01 and TOP-03 rule out a combinational path, and the model and the RTL both behave this way.
* **Host rule for a shared MISO** (new, for Spec v1.2.1). A host whose slaves share one MISO line shall keep every chip select high for at least 3 VP Demo clock periods (120 ns at 25 MHz) between deselecting one slave and selecting another. This applies to VP Demo's own SPI master too: firmware switching between `spim_cs_n[0]` and `[1]` on a shared MISO must first write CTRL with CS_ASSERT = 0; the store that selects the other slave must come at least 3 instructions later (2 other instructions in between). Writing CS_SEL directly while CS_ASSERT = 1 switches with no gap.

## 5. Verification (kit v1.2.1)

* Lint is clean (`out/verify/lint_spis.log`).
* Self-check, `rtl` and `shadow`: 19 of 19. Shadow compares `spis_miso`, `spis_miso_oe` and every read. The SPI boot of every program goes through this block.
* Lockstep with all blocks in RTL: identical.
* Mutation check: a wrong READ_ID byte is caught during boot, before the first instruction, as `spis.spis_miso`.
* `fw/tests/spis_status.c` covers HOST_WROTE (write 1 to clear), SELECTED, and the mailbox in both directions.
