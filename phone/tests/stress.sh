D=${1:-45}
dmesg -C 2>/dev/null; echo 'start temps:' $(cat /sys/class/thermal/thermal_zone*/temp | sort -n | tail -1)
EGL_PLATFORM=surfaceless timeout $((D+20)) python3 /root/gpu.py $D > /tmp/gpu.out 2>&1 &
for c in 0 1 2; do timeout $D sh -c 'while :; do head -c 64M /dev/zero | sha256sum; done' > /tmp/cpu.$c & done
( dd if=/dev/urandom of=/root/st.bin bs=1M count=600 oflag=direct 2>&1 | tail -1; sha256sum /root/st.bin > /tmp/a; echo 3 > /proc/sys/vm/drop_caches; dd if=/root/st.bin of=/dev/null bs=1M iflag=direct 2>&1 | tail -1; sha256sum /root/st.bin | cmp - /tmp/a && echo ufs data verified; rm -f /root/st.bin ) > /tmp/ufs.out 2>&1 &
i=0; m=0; while [ $i -lt $D ]; do sleep 2; i=$((i+2)); t=$(cat /sys/class/thermal/thermal_zone*/temp | sort -n | tail -1); [ $t -gt $m ] && m=$t; echo "t=$i ${t} khz $(cat /sys/devices/system/cpu/cpufreq/policy0/scaling_cur_freq) $(cat /sys/devices/system/cpu/cpufreq/policy2/scaling_cur_freq)"; [ $t -gt 95000 ] && { echo "ABORT: over 95C"; pkill timeout; break; }; done; wait
echo "peak temp: $m"; cat /tmp/gpu.out /tmp/ufs.out; echo "sha rounds: $(cat /tmp/cpu.? | wc -l) distinct: $(cat /tmp/cpu.? | sort -u | wc -l)"
ping -c 5 -i 0.3 $(ip -4 route show default | cut -d' ' -f3 | head -1) | tail -2; echo "new kernel messages:"; dmesg | tail -20
