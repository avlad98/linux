# OnePlus 3T: performance before and after

Measured 27-28 Dec 2026. The CPU speeds called "real" were measured with a counting loop, not read from the system.

**What the words mean**
- **OnePlus stock**: from OnePlus's own settings files or the chip's tables. **Android itself was never benchmarked on this phone.**
- **Before**: today's Linux 7.4 with the CPU untuned: stock top speeds, constant 1.14 V, the kernel's own heat control, clock fault present.
- **Now**: tuned, clock fault fixed, stepped heat control at 77 °C.
- Same phone, same script (`tests/tunetest/bench.sh`), one session. The 35 s test ran twice per setup, the others once.

**Later changes, 28-29 Dec:** heat target raised from 77 to 85 °C, and the CPU voltage below 1.8 GHz lowered to the factory value of this chip + 20 mV (see "Supply switch" at the end). The short tests in the tables below were **not** repeated with them; the 12-minute test was.

## Settings

| | OnePlus stock | Linux before tuning | Now |
|---|---|---|---|
| CPU top speed, set (fast / slow cores) | 2342 / 2188 MHz | same | **2553 / 2342 MHz** |
| CPU top speed, **real** (short bursts) | not measured | **about 1160 / 1070 MHz** | **about 2540 / 2315 MHz** |
| CPU voltage at top speed | up to 1.14 V | 1.14 V | **0.99 V** |
| CPU voltage at low speed | up to 0.905 V | 1.14 V, never lowered | **0.89 V** |
| RAM speed, requested | up to 1804 MHz | 1804 MHz | 1804 MHz, cannot go higher |
| GPU top speed | 653 MHz | 653 MHz | **748 MHz** |
| GPU voltage | not looked up | 1.00 V | **0.90 V** |

## Measured gains against untuned Linux

| | Before | Now | Gain |
|---|---|---|---|
| Compile Redis on 4 cores | 293 s | 126 s | **2.3 times as fast** |
| Chip peak while compiling | 97 °C | 79 °C | **-18 °C** |
| Compress 150 MB, 4 threads | 15.7 s | 9.6 s | **1.6 times as fast** |
| Heaviest full load, 35 s (work score, mean of 2) | 485 | 889 | **+83%** |
| Chip peak in that test | 92 °C | 80 °C | **-12 °C** |
| CPU average voltage in that test | 1.14 V | 0.91 V | -20% |
| RAM read speed, 1 core | 6.4 GB/s | 11.1 GB/s | **+73%** |
| RAM read speed, 4 cores | 18.1 GB/s | 17.3 GB/s | about the same (-4%) |
| RAM response time, 1 core | 174 ns | 148 ns | 15% faster |
| GPU, mixed test of ten kinds of work | 6.00 pictures/s | 6.7 pictures/s | +12% (clock speed only) |

- The work score counts finished calculations. It is **not** MHz.
- With all cores busy for long, heat holds the CPU at about 1.4-1.5 GHz.

## The clock fault
The chip has a protection that halves the CPU clock for a moment when its voltage dips. Under Linux 7.4 it gets stuck: from about 1.6-1.8 GHz up, the CPU ran at **half** the speed it showed, at stock voltage too. The ASUS shows the same symptom. Android was not checked. The phone now switches the protection off about 30 s after start and never uses speeds below 600 MHz, which crash it in that state.

## Steady speed under long load

| Test | Length | Errors | Chip peak | Battery peak |
|---|---|---|---|---|
| CPU, RAM and GPU together, clock fault fixed | 12 min, cool start | **0** (119 M CPU checks, 460 RAM passes, 3240 pictures) | 89 °C | 48 °C, still rising slowly |
| Same test before the clock fix | 12 min | 0 (104 M, 433, 3330) | 92 °C | 44 °C |
| CPU only, kernel's own heat control | 40 s | 0 in 23 million checks | 85 °C | not noted |

In the combined test heat is the limit: the CPU ran at about 1360-1750 MHz at the start and 614 MHz after 5 min, the GPU between 133 and 748 MHz. After the fix the phone did 14% more CPU work, 6% more RAM work and 3% less GPU work.

A long test with only the CPU busy has not been done.

## Limits found at the real clock (3 s per step, 4 cores)

| | Correct | Fails |
|---|---|---|
| CPU 2553 / 2342 MHz | 0.95 V | 1 wrong result at 0.935 V, crash at 0.92 V |
| CPU 2342 / 2188 MHz and slower | at least 70 mV below today's setting | not found |
| GPU 748 MHz | 0.82 V (lowest tried) | not found |
| GPU 806 MHz | 0.96 V | restarts the phone at 0.94 V |


## Supply switch: CPU voltage below 0.85 V (29 Dec)

The CPU cache needs about 0.85 V, the cores much less. The chip can move the cache to a second supply; Android does that, mainline Linux did not. A module (`modules/lowvolt`) now does it.

| CPU speed | Before | Now | Factory value of this chip |
|---|---|---|---|
| about 1.0 GHz | 0.89 V | 0.71 V | about 0.65 V |
| about 1.3 GHz | 0.89 V | 0.745 V | 0.725 V |
| about 1.6 GHz | 0.915 V | 0.81 V | about 0.79 V |

Correct down to 0.71 V at 1.6 GHz (3 s per step, lowest tried). Whole phone at 1.6 GHz, 4 cores busy: 5.4 -> about 4.3 W.

CPU, RAM and GPU together for 12 minutes:

| | Clock fix only | With low voltage | Change |
|---|---|---|---|
| Errors | 0 | 0 | |
| CPU checks | 119 million | 157 million | **+32%** |
| RAM passes | 460 | 608 | **+32%** |
| Pictures by the GPU | 3240 | 2940 | -9% |
| CPU speed after 5 min | 614 MHz | about 1130, at the end 900 MHz | |
| Chip / battery peak | 89 / 48 °C | 91 / 48 °C | |

The heat limit was also changed between the two runs (77 -> 85 °C), and the second one started with an empty battery that was charging, which adds heat and slowed the GPU.
