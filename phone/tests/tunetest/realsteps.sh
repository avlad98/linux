# realsteps.sh "offsets mV" SEC : droop guard off; every speed pair at its own voltage minus offset, all 4 cores, wide test; real clock checked at each step
cd /root/tt; P=/sys/devices/system/cpu/cpufreq; A=/sys/module/acd/parameters/regs; U=/sys/module/qcom_spmi_regulator/parameters/saw_undervolt_mv; L=/root/tt/realsteps.log; mkdir -p /run/rs; cp cpuall ref.bin /root/truemhz /run/rs; cd /run/rs
V=$(for r in /sys/class/regulator/*; do [ "$(cat $r/name)" = s11 ] && echo $r/microvolts; done); hot(){ cat /sys/class/thermal/thermal_zone*/temp 2>/dev/null | awk '$1<150000' | sort -n | tail -1; }
[ -e $A ] || insmod /root/tt/acd.ko; systemctl stop op3t-guard; sleep 1; echo 0 > $U; for p in 0 2; do cat $P/policy$p/cpuinfo_max_freq > $P/policy$p/scaling_max_freq; echo userspace > $P/policy$p/scaling_governor; done
low(){ for p in 0 2; do echo 979200 > $P/policy$p/scaling_setspeed; done; }; low; echo "0 580 0" > $A; echo "2 580 0" > $A; tot=0
for u in $1; do for s in 1593600:1593600 1593600:1824000 1593600:2054400 2188800:2150400 2188800:2342400 2342400:2553600; do
 low; echo $u > $U; i=0; while [ $(hot) -gt 52000 ] && [ $i -lt 40 ]; do sleep .5; i=$((i+1)); done
 echo "try -$u $s" > /root/tt/last; sync /root/tt/last; a=${s%:*} b=${s#*:}; echo $a > $P/policy0/scaling_setspeed; echo $b > $P/policy2/scaling_setspeed; sleep .05; v=$(($(cat $V)/1000)); r0=$(taskset -c 0 ./truemhz 1); r2=$(taskset -c 2 ./truemhz 1)
 for c in 0 1 2 3; do taskset -c $c ./cpuall run ref.bin $2 > c$c & done; sleep $(($2-1)); m2=$(($(cat $P/policy2/scaling_cur_freq)/1000)); h=$(hot); wait; low
 echo "-$u ${v}mV real $r0/$r2 checks $(cat c? | awk '{s+=$2}END{print s+0}') wrong $(cat c? | awk '{s+=$4}END{print s+0}') $((h/1000))C end-clock $m2" | tee -a $L; done; sync; done
echo 0 > $U; low; echo "0 580 002c5ffd" > $A; echo "2 580 002c5ffd" > $A; for p in 0 2; do echo schedutil > $P/policy$p/scaling_governor; done; systemctl start op3t-guard; echo FINISHED >> $L; sync
