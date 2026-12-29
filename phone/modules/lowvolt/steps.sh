# steps.sh "margins" "kHz slow:fast ..." SEC : low voltage steps, all 4 cores, every calculation checked
cd /run/rs; P=/sys/devices/system/cpu/cpufreq; M=/sys/module/lowvolt/parameters; L=/root/tt/lowvolt.log; systemctl stop op3t-guard; rm -f /var/lib/op3t-guard/acd-trying
[ -e /sys/module/kryo_acd ] || modprobe kryo_acd; for p in 0 2; do echo userspace > $P/policy$p/scaling_governor; cat $P/policy$p/cpuinfo_max_freq > $P/policy$p/scaling_max_freq; echo 979200 > $P/policy$p/scaling_setspeed; done; sleep .5; echo 1 > /sys/module/kryo_acd/parameters/fix
hot(){ cat /sys/class/thermal/thermal_zone*/temp 2>/dev/null | awk '$1<150000' | sort -n | tail -1; }
echo 200 > $M/margin_mv; echo 1 > $M/enabled || exit 1
for m in $1; do for s in $2; do echo "margin $m $s" > /root/tt/last; sync /root/tt/last; echo $m > $M/margin_mv; echo ${s%:*} > $P/policy0/scaling_setspeed; echo ${s#*:} > $P/policy2/scaling_setspeed; sleep .1
 for c in 0 1 2 3; do taskset -c $c ./cpuall run ref.bin $3 > c$c & done; sleep $(($3-1)); st=$(cat $M/status); i=$(cat /sys/class/power_supply/bq27541-0/current_now); h=$(hot); wait
 echo "margin $m $(($(cat $P/policy0/scaling_cur_freq)/1000))/$(($(cat $P/policy2/scaling_cur_freq)/1000)) $(echo $st | cut -d' ' -f3,9,10) checks $(cat c? | awk '{s+=$2}END{print s+0}') wrong $(cat c? | awk '{s+=$4}END{print s+0}') $((h/1000))C real $(taskset -c 0 ./truemhz 1)/$(taskset -c 2 ./truemhz 1)" | tee -a $L; sync $L; done; done
echo 0 > $M/enabled; for p in 0 2; do echo schedutil > $P/policy$p/scaling_governor; done; systemctl start op3t-guard; cat $M/status >> $L; echo FINISHED >> $L; sync
