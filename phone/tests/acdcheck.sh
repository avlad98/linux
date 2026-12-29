P=/sys/devices/system/cpu/cpufreq; U=/sys/module/qcom_spmi_regulator/parameters/saw_undervolt_mv; cp /root/cpuverify /run/cv 2>/dev/null
V=$(for r in /sys/class/regulator/*; do [ "$(cat $r/name)" = s11 ] && echo $r/microvolts; done); hot(){ cat /sys/class/thermal/thermal_zone*/temp | sort -n | tail -1; }
for p in 0 2; do echo userspace > $P/policy$p/scaling_governor; done
for cl in "2 2150400 0" "0 1593600 2"; do set -- $cl
for o in 0 60 100 130 150 0; do echo $o > $U; echo 307200 > $P/policy$3/scaling_setspeed; echo 307200 > $P/policy$1/scaling_setspeed; sleep 2; i=0; while [ $(hot) -gt 52000 ] && [ $i -lt 8 ]; do sleep 1; i=$((i+1)); done
echo $2 > $P/policy$1/scaling_setspeed; t0=$(hot); taskset -c $1 /run/cv 2 > /run/x & taskset -c $(($1+1)) /run/cv 2 > /run/y; wait; echo "cl$1 $(($(cat $P/policy$1/scaling_cur_freq)/1000))MHz $(($(cat $V)/1000))mV passes $(awk '{s+=$2;w+=$6}END{print s" wrong "w}' /run/x /run/y) temp $t0->$(hot)"; done; done
echo 0 > $U; for p in 0 2; do echo schedutil > $P/policy$p/scaling_governor; done
