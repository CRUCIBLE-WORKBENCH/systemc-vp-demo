# B11 GPIO (`gpio`): block specification

| | |
|---|---|
| Version | 1.2.1, 28 November 2026 |
| RTL | `rtl_ref/b11_gpio/gpio.sv` (moved from `rtl_ref/gpio.sv` in v1.2) |
| Model | `sc/src/gpio_counters.h`, class `Gpio` |
| Requirements | GPIO-01, GPIO-02, TOP-03, KSB-01, KSB-02, MAP-06 |
| Window | `0x2000_0000` to `0x2000_00FF` |

## Ports

The KSB slave port (Arch-VP 7.2), plus:

| Port | Dir | Width | Meaning |
|---|---|---|---|
| `gpio_i` | in | 8 | Pad inputs, asynchronous |
| `gpio_o` | out | 8 | OUT register |
| `gpio_oe` | out | 8 | OE register; 1 = output |

## Registers

| Offset | Name | Access | Description |
|---|---|---|---|
| 0x00 | OUT | RW | Output value |
| 0x04 | OE | RW | Output enable |
| 0x08 | IN | RO | `gpio_i` through a 2-flop synchroniser (both flops reset to 0) |
| 0x0C | OUT_SET | WO | OUT \|= wdata |
| 0x10 | OUT_CLR | WO | OUT &= ~wdata |
| 0x14 | OUT_TGL | WO | OUT ^= wdata |

All registers are 8 bits and reset to 0.

## Timing

* A write is registered at the edge that ends its KSB cycle.
* IN shows `gpio_i` 2 clocks after it changes, whatever OE is (GPIO-01).
* IN reads 0 for the first 2 clocks after reset (GPIO-02).

## Verification

* Lint is clean.
* Self-check 19 of 19 with `views.gpio` set to `rtl` and to `shadow`.
* Lockstep: identical.
