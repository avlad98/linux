# battery power (charger input paused) with and without the low voltage, all 4 cores
cd /run/rs; P=/sys/devices/system/cpu/cpufreq; M=/sys/module/lowvolt/parameters; C=/sys/class/power_supply/charger/charge_behaviour; B=/sys/class/power_supply/battery; L=/root/tt/power.log; systemctl stop zs570kl-guard; : > $L
V=$(for r in /sys/class/regulator/*; do [ "$(cat $r/name)" = s11 ] && echo $r/microvolts; done)
for p in 0 2; do echo userspace > $P/policy$p/scaling_governor; done; echo 80 > /sys/module/qcom_spmi_regulator/parameters/saw_undervolt_mv; echo force-discharge > $C; echo 0 > $M/margin_mv; echo 1800000 > $M/max_khz
for s in 1228800:1248000 1593600:1708800; do for e in 0 1; do echo $e > $M/enabled; echo ${s%:*} > $P/policy0/scaling_setspeed; echo ${s#*:} > $P/policy2/scaling_setspeed; for c in 0 1 2 3; do taskset -c $c ./cpuall run ref.bin 8 > c$c & done; sleep 5; w=0; for i in 1 2 3 4 5; do w=$((w+$(cat $B/current_now)/1000*$(cat $B/voltage_now)/1000000)); sleep .5; done; v=$(cat $V); h=$(cat /sys/class/thermal/thermal_zone*/temp | awk '$1<150000' | sort -n | tail -1); wait
echo "$s low=$e $((v/1000)) mV $((w/5)) mW $((h/1000))C wrong $(cat c? | awk '{s+=$4}END{print s+0}')" >> $L; done; done
echo auto > $C; for p in 0 2; do echo schedutil > $P/policy$p/scaling_governor; done; echo DONE >> $L
# fast switching with checked results
n=0; t=0; s0=$(cat $P/policy2/stats/total_trans); for k in $(seq 22); do for c in 0 1 2 3; do taskset -c $c ./cpuall run ref.bin 1 > c$c & done; wait; n=$((n+$(cat c? | awk '{s+=$4}END{print s+0}'))); for i in 1 2 3 4 5 6 7 8; do sleep .06; taskset -c $((i%4)) ./truemhz 1 >/dev/null; done; done
echo "switching: wrong $n, speed changes $(($(cat $P/policy2/stats/total_trans)-s0)), $(cat $M/status)" >> $L; echo 0 > $M/enabled; systemctl start zs570kl-guard; echo FINISHED >> $L; sync
