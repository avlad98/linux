# wide test of CPU, RAM and GPU together. usage: wide.sh MINUTES (as a systemd unit; log in /root/tt/wide.log)
D=$(($1*60)); mkdir -p /run/tt; cp /root/tt/*.* /root/tt/cpuall /root/tt/memverify /run/tt/ 2>/dev/null; cd /run/tt; export EGL_PLATFORM=surfaceless; bad=0; r=0; peak=0; n=0
for h in /sys/kernel/debug/dri/*/hangcheck_period_ms; do echo 250 > $h; done; B=/sys/class/power_supply/bq27541-0; P=/sys/devices/system/cpu/cpufreq; t0=$(cut -d. -f1 /proc/uptime); now(){ echo $(($(cut -d. -f1 /proc/uptime)-t0)); }
hot(){ cat /sys/class/thermal/thermal_zone*/temp 2>/dev/null | awk '$1<150000' | sort -n | tail -1; }
./memverify 3500 $D 2 > mem.out 2>&1 & M=$!; python3 gpuall.py $D gref.json > gpu.out 2>&1 & U=$!
while [ $(now) -lt $D ]; do r=$((r+1)); for c in 0 1 2 3; do taskset -c $c ./cpuall run ref.bin 15 > c$c & eval p$c=$!; done
 for s in 1 2 3; do sleep 5; h=$(($(hot)/1000)); [ $h -gt $peak ] && peak=$h; done; st="$(now)s ${h}C cpu $(($(cat $P/policy0/scaling_cur_freq)/1000))/$(($(cat $P/policy2/scaling_cur_freq)/1000)) gpu $(($(cat /sys/class/devfreq/b00000.gpu/cur_freq)/1000000)) batt $(cat $B/capacity)% $(($(cat $B/temp)/10))C $(($(cat $B/current_now)/1000))mA"
 wait $p0 $p1 $p2 $p3; w=$(awk '{s+=$4}END{print s+0}' c0 c1 c2 c3); n=$((n+$(awk '{s+=$2}END{print s+0}' c0 c1 c2 c3))); bad=$((bad+w)); [ "$w" = 0 ] || cat c?
 kill -0 $U 2>/dev/null || [ $(now) -ge $((D-20)) ] || { echo "GPU STOPPED: $(tail -1 gpu.out)"; bad=$((bad+1)); break; }; echo "$st wrong $bad"; done
wait $M || bad=$((bad+1)); wait $U || bad=$((bad+1)); cat mem.out; tail -1 gpu.out; dmesg | grep -iE "gpu fault|hangcheck recover|SError|oom" | tail -3; echo "CPU checks $n, peak ${peak}C"; [ $bad = 0 ] && echo ALL-PASSED || echo "FAILED $bad"
