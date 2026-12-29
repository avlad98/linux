# Worst case: CPU, RAM and GPU all flat out at once, every result checked. usage: stress-full.sh minutes  (needs cpuverify, memverify, gpuheavy.py, gpu.ref in /run/sf)
D=${SECS:-$(($1*60))}; [ "$(timedatectl show -p NTPSynchronized --value)" = yes ] || { echo 'clock not synced yet: a jump would end the tests early'; exit 1; }; X=/run/sf; cd $X; G=5a89d8119260f1ff; bad=0; r=0; export EGL_PLATFORM=surfaceless
B=/sys/class/power_supply/battery; P=/sys/devices/system/cpu/cpufreq; hot(){ m=0; for z in /sys/class/thermal/thermal_zone*; do read -r t < $z/temp 2>/dev/null && [ "$t" -gt $m ] && [ "$t" -lt 150000 ] && m=$t; done; echo $((m/1000)); }
echo "start $(uname -v) boot $(cat /proc/sys/kernel/random/boot_id)"; t0=$(cut -d. -f1 /proc/uptime); peak=0
now(){ echo $(($(cut -d. -f1 /proc/uptime)-t0)); }
./memverify 4000 $D 2 > mem.out 2>&1 & M=$!
python3 -B gpuheavy.py $D gpu.ref > gpu.out 2>&1 & U=$!
while [ $(now) -lt $D ]; do
  r=$((r+1)); for c in 0 1 2 3; do taskset -c $c ./cpuverify 15 > c$c & eval p$c=$!; done
  for s in 1 2 3; do sleep 5; h=$(hot); [ $h -gt $peak ] && peak=$h; [ $h -ge 104 ] && { echo "TOO HOT ${h}C, stopped"; pkill -f 'memverify|gpuheavy|cpuverify'; exit 1; }; done
  st="$(now)s ${h}C cpu $(($(cat $P/policy0/scaling_cur_freq)/1000))/$(($(cat $P/policy2/scaling_cur_freq)/1000)) gpu $(($(cat /sys/class/devfreq/b00000.gpu/cur_freq)/1000000)) ram free $(awk '/MemAvail/{print int($2/1024)}' /proc/meminfo)MB batt $(cat $B/capacity)% $(($(cat $B/voltage_now)/1000))mV $(($(cat $B/current_now)/1000))mA $(($(cat $B/temp)/10))C"
  wait $p0 $p1 $p2 $p3
  for c in 0 1 2 3; do set -- $(cat c$c); [ "$4" = $G ] && [ "$6" = 0 ] || { bad=$((bad+1)); echo "WRONG cpu$c: $*"; }; done
  kill -0 $U 2>/dev/null || [ $(now) -ge $((D-20)) ] || { echo "GPU STOPPED EARLY"; bad=$((bad+1)); break; }
  kill -0 $M 2>/dev/null || [ $(now) -ge $((D-20)) ] || { echo "RAM TEST STOPPED EARLY"; bad=$((bad+1)); break; }
  echo "$st cpu-wrong $bad"
done; wait $M || bad=$((bad+1)); wait $U || bad=$((bad+1)); cat mem.out; tail -1 gpu.out; grep -q 'fps 0.00' gpu.out && { echo 'GPU TEST CUT SHORT'; bad=$((bad+1)); }; grep -q 'bad samples 0 glerror 0' gpu.out || bad=$((bad+1))
dmesg | grep -iE "gpu fault|hang|I/O error|corrupt|SError|stall|oom" | tail -5; echo "peak ${peak}C rounds $r"; [ $bad = 0 ] && echo ALL-PASSED || echo "FAILED bad=$bad"
