# lowvolt: CPU voltage below 850 mV (MSM8996 / MSM8996Pro)

`lowvolt.c` moves the CPU cache to its second supply (VDD_MX) while both clusters run at 1.8 GHz or less, and lowers the CPU voltage to the factory value of that chip plus `margin_mv`. Before either cluster goes faster, it goes back.

- The voltage tables in the source belong to **these two phones**. For another one, read the fuse rows and run `fuse2.py`. Read only the rows it uses: other fuse rows reset the phone.
- Load it after start-up and after the clock fix (`kryo_acd`), from the guard, under its crash marker.
- The power chip loses a voltage command that comes less than about 0.1 ms after the last one; the module waits. `lost.sh` checks it.
- Test order: `steps.sh`, `power.sh` (also fast switching), `lost.sh`, a freeze at low voltage, then 12 min of CPU + RAM + GPU.
- State: `cat /sys/module/lowvolt/parameters/status`. Off: `echo 0 > .../enabled`.
