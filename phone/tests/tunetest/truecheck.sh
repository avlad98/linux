# does truemhz report the clock? fixed speed, light and heavy, 1 and 4 cores, cool chip
P=/sys/devices/system/cpu/cpufreq; T=/root/truemhz; for f in 1036800 1478400; do for p in 0 2; do echo userspace > $P/policy$p/scaling_governor; echo $f > $P/policy$p/scaling_setspeed; done; sleep .3
echo "$f: light 1 core $(taskset -c 2 $T 3) | heavy 1 core $(taskset -c 2 $T 3 h) | heavy 2 clusters $( (taskset -c 0 $T 3 h & taskset -c 2 $T 3 h; wait) | tr '\n' ' ') | heavy 4 cores $( (for c in 0 1 2 3; do taskset -c $c $T 3 h & done; wait) | tr '\n' ' ') $(cat /sys/class/thermal/thermal_zone*/temp | awk '$1<150000' | sort -n | tail -1)"; done
for p in 0 2; do echo schedutil > $P/policy$p/scaling_governor; done
