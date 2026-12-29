# usage: cpubench.sh seconds   (aborts above 95 C)
D=$1; T=/sys/class/thermal; hot(){ cat $T/thermal_zone*/temp | sort -n | tail -1; }
V=$(for r in /sys/class/regulator/*; do [ "$(cat $r/name)" = s11 ] && echo $r/microvolts; done)
i=0; while [ $(hot) -gt 50000 ] && [ $i -lt 20 ]; do sleep 1; i=$((i+1)); done; echo "start $(hot)"
for c in 0 1 2 3; do taskset -c $c /root/cpuverify $D > /tmp/v$c & done
i=0;m=0;f0=0;f2=0;vs=0;n=0; while [ $i -lt $((D*2)) ]; do sleep 0.5; i=$((i+1)); t=$(hot); [ $t -gt $m ] && m=$t
 a=$(cat /sys/devices/system/cpu/cpufreq/policy0/scaling_cur_freq);b=$(cat /sys/devices/system/cpu/cpufreq/policy2/scaling_cur_freq);v=$(cat $V)
 f0=$((f0+a/1000));f2=$((f2+b/1000));vs=$((vs+v/1000));n=$((n+1)); [ $((i%10)) = 0 ] && echo "$((i/2))s ${t} $((a/1000))/$((b/1000)) MHz $((v/1000)) mV"
 [ $t -gt 95000 ] && { echo ABORT; pkill cpuverify; break; }; done; wait
echo "avg $((f0/n))/$((f2/n)) MHz, avg $((vs/n)) mV, peak $m"; cat /tmp/v?; echo "total passes $(awk '{s+=$2}END{print s}' /tmp/v?)"
