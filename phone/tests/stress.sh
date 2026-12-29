# Checked full-load test, run on the phone. Stops at 95 C. usage: sh stress.sh SECONDS
P=/sys/devices/system/cpu/cpufreq; S=${1:-50}; B=/sys/class/power_supply/bq27541-0
for p in 0 2; do cat $P/policy$p/cpuinfo_max_freq > $P/policy$p/scaling_max_freq; done
hot(){ cat /sys/class/thermal/thermal_zone*/temp 2>/dev/null | sort -n | tail -1; }
head -c 32M /dev/urandom > /run/st.bin; ref=$(sha256sum < /run/st.bin); echo "start hot=$(hot) batt=$(cat $B/capacity)% $(cat $B/voltage_now)uV"
rm -f /run/stop; for c in 0 1 2 3; do ( n=0; bad=0; while [ ! -e /run/stop ]; do [ "$(taskset -c $c sha256sum < /run/st.bin)" = "$ref" ] || bad=$((bad+1)); n=$((n+1)); done; echo "cpu$c passes=$n wrong=$bad" ) & done
i=0; pk=0; while [ $i -lt $S ]; do sleep 2; i=$((i+2)); t=$(hot); [ $t -gt $pk ] && pk=$t; [ $((i%6)) = 0 ] && echo "t=$i $((t/1000))C $(($(cat $P/policy0/scaling_cur_freq)/1000))/$(($(cat $P/policy2/scaling_cur_freq)/1000))MHz $(cat $B/status) $(cat $B/current_now)uA"; [ $t -gt 95000 ] && { echo "TOO HOT, stopping"; break; }; done
touch /run/stop; wait; rm -f /run/st.bin /run/stop; echo "peak=$((pk/1000))C batt=$(cat $B/capacity)% $(cat $B/voltage_now)uV"; dmesg | grep -iE 'error|stall|WARN|critical' | tail -3 | cut -c1-140
