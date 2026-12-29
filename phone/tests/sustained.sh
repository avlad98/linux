# Sustained true speed: heavy load on all 4 cores. usage: sustained.sh seconds maxlittle maxbig
P=/sys/devices/system/cpu/cpufreq; hot(){ cat /sys/class/thermal/thermal_zone*/temp 2>/dev/null | sort -n | tail -1; }; B=/sys/class/power_supply/bq27541-0
[ -x /run/tm ] || cp /root/truemhz /run/tm; [ -z "$2" ] || { echo $2 > $P/policy0/scaling_max_freq; echo $3 > $P/policy2/scaling_max_freq; }; for p in 0 2; do echo schedutil > $P/policy$p/scaling_governor; done
i=0; while [ $(hot) -gt 48000 ] && [ $i -lt 20 ]; do sleep 1; i=$((i+1)); done; s=$(hot)
for c in 0 1 2 3; do taskset -c $c /run/tm $(($1*10)) h > /run/s$c & done; m=0; i=0; I=0; while [ $i -lt $1 ]; do sleep 1; i=$((i+1)); t=$(hot); [ $t -gt $m ] && m=$t; I=$((I+$(cat $B/current_now)/1000)); done; wait
echo "start $((s/1000))C peak $((m/1000))C end $(($(hot)/1000))C | true heavy MHz per core: $(cat /run/s? | tr '\n' ' ') sum $(cat /run/s? | awk '{s+=$1}END{print s}') | battery avg $((I/$1))mA $(cat /sys/class/power_supply/pmi8996-charger/charge_behaviour | cut -c1-6) paused=$(dmesg | grep op3t-smb | tail -1 | grep -c paused)"
