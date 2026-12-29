# realsteps.sh "offsets mV" SEC : droop guard off; every speed pair at its own voltage minus offset, all 4 cores, wide test; real clock checked at each step
cd /root/tt; P=/sys/devices/system/cpu/cpufreq; A=/sys/module/kryo_acd/parameters/regs; U=/sys/module/qcom_spmi_regulator/parameters/saw_undervolt_mv; L=/root/tt/realsteps.log; mkdir -p /run/rs; cp cpuall ref.bin /root/truemhz /run/rs; cd /run/rs
V=$(for r in /sys/class/regulator/*; do [ "$(cat $r/name)" = s11 ] && echo $r/microvolts; done); hot(){ cat /sys/class/thermal/thermal_zone*/temp 2>/dev/null | awk '$1<150000' | sort -n | tail -1; }
[ -e $A ] || insmod /root/tt/kryo_acd.ko; Z0=$(sed -n "s/cpu0: 580=\([0-9a-f]*\).*/\1/p" $A) Z2=$(sed -n "s/cpu2: 580=\([0-9a-f]*\).*/\1/p" $A); systemctl stop zs570kl-guard; sleep 1; echo 0 > $U; for p in 0 2; do cat $P/policy$p/cpuinfo_max_freq > $P/policy$p/scaling_max_freq; echo userspace > $P/policy$p/scaling_governor; done
low(){ for p in 0 2; do echo $((p?940800:960000)) > $P/policy$p/scaling_setspeed; done; }; low; echo "0 580 0" > $A; echo "2 580 0" > $A; tot=0
for u in $1; do for s in ${3:-1228800:1248000 1478400:1478400 1593600:1632000 1593600:1785600 1593600:1920000 1593600:2073600 1593600:2150400}; do
 low; echo $u > $U; echo 1478400 > $P/policy2/scaling_setspeed; sleep .02; low; i=0; while [ $(hot) -gt 52000 ] && [ $i -lt 40 ]; do sleep .5; i=$((i+1)); done
 echo "try -$u $s low $(($(cat $V)/1000))mV" > /root/tt/last; sync /root/tt/last; a=${s%:*} b=${s#*:}; echo $a > $P/policy0/scaling_setspeed; echo $b > $P/policy2/scaling_setspeed; sleep .05; v=$(($(cat $V)/1000)); r0=$(taskset -c 0 ./truemhz 1); r2=$(taskset -c 2 ./truemhz 1)
 for c in 0 1 2 3; do taskset -c $c ./cpuall run ref.bin $2 > c$c & done; sleep $(($2-1)); m2=$(($(cat $P/policy2/scaling_cur_freq)/1000)); h=$(hot); wait; low
 echo "-$u ${v}mV real $r0/$r2 checks $(cat c? | awk '{s+=$2}END{print s+0}') wrong $(cat c? | awk '{s+=$4}END{print s+0}') $((h/1000))C end-clock $m2" | tee -a $L; done; sync; done
echo 0 > $U; low; echo "0 580 $Z0" > $A; echo "2 580 $Z2" > $A; for p in 0 2; do echo schedutil > $P/policy$p/scaling_governor; done; systemctl start zs570kl-guard; echo FINISHED >> $L; sync
