# Real speed (passes in 1 s on both cores of a cluster) for each clock and rail voltage.
# usage: acdmap.sh policy "clocks" otherclock(sets the rail) "offsets"
P=/sys/devices/system/cpu/cpufreq; U=/sys/module/qcom_spmi_regulator/parameters/saw_undervolt_mv; o=$((2-$1))
V=$(for r in /sys/class/regulator/*; do [ "$(cat $r/name)" = s11 ] && echo $r/microvolts; done)
hot(){ cat /sys/class/thermal/thermal_zone*/temp 2>/dev/null | sort -n | tail -1; }
[ -x /run/cv ] || cp /root/cpuverify /run/cv
for p in 0 2; do echo userspace > $P/policy$p/scaling_governor; done; for c in 0 1; do echo 307200 > $P/policy$1/scaling_setspeed; done
printf 'mV\\MHz'; for f in $2; do printf '%8s' $((f/1000)); done; echo
for u in $4; do echo $u > $U; echo 307200 > $P/policy$o/scaling_setspeed; echo $3 > $P/policy$o/scaling_setspeed; printf '%6s' "$(($(cat $V)/1000))"
 for f in $2; do echo 307200 > $P/policy$1/scaling_setspeed; i=0; while [ $(hot) -gt 62000 ] && [ $i -lt 5 ]; do sleep 0.5; i=$((i+1)); done
  echo $f > $P/policy$1/scaling_setspeed; for c in $1 $(($1+1)); do taskset -c $c /run/cv 1 > /run/m$c & done; wait
  n=$(awk '{s+=$2;w+=$6}END{print s}' /run/m$1 /run/m$(($1+1))); w=$(awk '{w+=$6}END{print w+0}' /run/m$1 /run/m$(($1+1))); [ "$(cat $P/policy$1/scaling_cur_freq)" = $f ] || n="$n*"; [ $w = 0 ] || n="BAD$w"; printf '%8s' $n; [ $w = 0 ] || { echo; break 2; }
 done; echo; done; echo 0 > $U; for p in 0 2; do echo schedutil > $P/policy$p/scaling_governor; done; echo "$(($(hot)/1000))C batt $(cat /sys/class/power_supply/bq27541-0/capacity)% $(cat /sys/class/power_supply/bq27541-0/voltage_now) $(cat /sys/class/power_supply/pmi8996-charger/charge_behaviour)"
