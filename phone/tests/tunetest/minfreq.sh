# minfreq.sh MIN SECONDS : droop detector off, normal governor with this minimum, bursts and pauses with checked results
P=/sys/devices/system/cpu/cpufreq; A=/sys/module/kryo_acd/parameters/regs; L=/root/tt/minfreq.log; mkdir -p /run/rs; cp /root/tt/cpuall /root/tt/ref.bin /root/truemhz /run/rs; cd /run/rs; systemctl stop zs570kl-guard; insmod /root/tt/kryo_acd.ko 2>/dev/null; [ -e $A ] || exit 1
for p in 0 2; do echo userspace > $P/policy$p/scaling_governor; echo $((p?940800:960000)) > $P/policy$p/scaling_setspeed; done; sleep .2; echo 1 > ${A%/*}/fix || exit 1; cat $P/policy*/cpuinfo_min_freq >> $L
for p in 0 2; do echo $1 > $P/policy$p/scaling_min_freq; cat $P/policy$p/cpuinfo_max_freq > $P/policy$p/scaling_max_freq; done; echo "$(date +%T) min $1: detector off, governor on" >> $L; sync $L
[ "$3" = cool ] && for d in /sys/class/thermal/cooling_device*; do case $(cat $d/type) in cpufreq*|*cpu*) echo "$(cat $d/type) max state $(cat $d/max_state)" >> $L; echo $(cat $d/max_state) > $d/cur_state;; esac; done; sync $L
for p in 0 2; do echo schedutil > $P/policy$p/scaling_governor; done; t=$(($(cut -d. -f1 /proc/uptime)+$2)); n=0; s0=$(cat $P/policy2/stats/total_trans)
while [ $(cut -d. -f1 /proc/uptime) -lt $t ]; do for c in 0 1 2 3; do taskset -c $c ./cpuall run ref.bin 1 > c$c & done; wait; n=$((n+$(cat c? | awk '{s+=$4}END{print s+0}'))); for i in 1 2 3 4 5 6 7 8; do sleep .1; taskset -c $((i%4)) ./truemhz 1 >/dev/null; done
 h=$(cat /sys/class/thermal/thermal_zone*/temp | awk '$1<150000' | sort -n | tail -1); [ $h -gt 72000 ] && sleep 3; echo "up $(cut -d. -f1 /proc/uptime) wrong $n switches $(($(cat $P/policy2/stats/total_trans)-s0)) ${h}" >> $L; sync $L; done
echo "real top speed $(taskset -c 0 ./truemhz 2)/$(taskset -c 2 ./truemhz 2) SURVIVED" >> $L; sync;
