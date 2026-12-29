# ASUS ZenFone 3 Deluxe: performance before and after

Measured 27-29 Dec 2026 on one phone. "Before" means Linux 7.4 with this phone's tuning at that time, **not** Android, which was never benchmarked here. "ASUS stock" values come from the settings files of the original Android.

**The clock fault:** under Linux 7.4 the CPU ran at about **half** the speed it showed at its top speeds. The module `modules/kryo_acd` fixes it. All CPU numbers are from after the fix, or say otherwise. Speeds called "real" were measured with a counting loop, not read from the system.

## Settings

| | ASUS stock | Linux before tuning | Now |
|---|---|---|---|
| CPU top speed (small / fast cores) | 1594 / 2150 MHz | same | same |
| CPU voltage at top speed (small / fast) | up to 1.14 V | 1.14 V | **0.88 / 0.98 V** |
| CPU voltage at low speed | up to 0.67-0.905 V | 1.14 V | **0.71 V** (0.80 V at 1.2 GHz) |
| RAM top speed | about 1804 MHz | about 800 MHz (estimate) | **1804 MHz** |
| GPU speed | up to 624 MHz | up to 624 MHz | 133-624 MHz, by load |
| GPU voltage | 0.67-1.015 V, by speed | 1.015 V always | 1.015 V, off when unused |

## Measured gains from the clock fix and the lower voltage

"Before" here is the phone already undervolted, **with** the clock fault. It is not untuned Linux and not Android. Same script on the same evening; the 35 s test ran twice, the others once. The "now" runs started with a warmer battery (40 instead of 29 °C).

| | Before | Now | Gain |
|---|---|---|---|
| Real top speed, slow / fast cores | 789 / 1065 MHz | **1576 / 2139 MHz** | twice as fast |
| Heaviest full load, 35 s (work score) | 555 | 859 | **+55%** |
| Chip peak in that test | 87 °C | 92 °C | +5 °C |
| Compress 150 MB, 4 threads | 13.6 s | 10.8 s | **1.26 times as fast** |
| Compile Redis on 4 cores | 130 s | 126 s | about the same, heat is the limit |
| RAM read speed, 4 cores | 13.7 GB/s | 17.0 GB/s | **+24%** |
| RAM read speed, 1 core | 9.6 GB/s | 9.8 GB/s | about the same |

Earlier result against untuned Linux (27 Dec, both sides with the clock fault, different test): +17% work, 10 °C cooler.

**Voltage limit:** not found. Correct at 0.91 V at top speed (3 s per speed, the lowest the driver allows) and at 100 mV below the old setting while switching speeds quickly. Set 80 mV below the old setting to keep a margin.

## Long full load

CPU, RAM and GPU together for 12 minutes, before and after the CPU voltage was allowed below 0.85 V (29 Dec, "supply switch"):

| | 0.865 V floor | Factory voltage | Gain |
|---|---|---|---|
| Errors | 0 | 0 | |
| CPU checks | 107 million | 164 million | **+53%** |
| RAM passes | 433 | 619 | **+43%** |
| Pictures by the GPU | 1480 | 1580 | +7% |
| CPU speed after 5 min | 652 MHz | about 840-1040 MHz | |
| Battery at most | 48 °C | 46 °C | -2 °C |

- The second run started about 5 °C cooler, so part of the gain comes from that.
- Neither run holds full speed. The GPU stays at 133 MHz for most of it.
- An earlier try was stopped at 4.5 min because the battery reached 50 °C. Since then the phone stops charging and runs cooler when its battery is warm.

**The supply switch:** the CPU cache needs about 0.85 V, the cores much less. The chip can move the cache to a second supply; Android does that, mainline Linux did not. A small module (`modules/lowvolt`) now does it and uses the voltage the factory stored for each single chip.
