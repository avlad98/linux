# true MHz per clock and rail voltage. usage: truemap.sh policy "clocks" otherclock "offsets"
P=/sys/devices/system/cpu/cpufreq; U=/sys/module/qcom_spmi_regulator/parameters/saw_undervolt_mv; o=$((2-$1)); b=$(($1+1))
V=$(for r in /sys/class/regulator/*; do [ "$(cat $r/name)" = s11 ] && echo $r/microvolts; done); hot(){ cat /sys/class/thermal/thermal_zone*/temp 2>/dev/null | sort -n | tail -1; }
for p in 0 2; do echo userspace > $P/policy$p/scaling_governor; done
echo "policy$1: rail mV | light/heavy(both cores) true MHz for: $2"
for u in $4; do echo $u > $U; for q in $1 $o; do echo 307200 > $P/policy$q/scaling_setspeed; done; echo $3 > $P/policy$o/scaling_setspeed; r=
 for f in $2; do echo $f > $P/policy$1/scaling_setspeed; x=$(taskset -c $1 /run/tm 2); taskset -c $b /run/tm 3 h > /run/t2 & y=$(taskset -c $1 /run/tm 3 h); v=$(($(cat $V)/1000)); wait; r="$r $v:$x/$y"; echo 307200 > $P/policy$1/scaling_setspeed; done; echo "-$u $r $(($(hot)/1000))C"; done
echo 0 > $U; for p in 0 2; do echo schedutil > $P/policy$p/scaling_governor; done
