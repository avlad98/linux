# usage: cpusweep2.sh SECONDS "offsets mV below 1030"  : wide CPU test on all cores at top speed; stops at the first wrong result
P=/sys/devices/system/cpu/cpufreq; U=/sys/module/qcom_spmi_regulator/parameters/saw_undervolt_mv; V=$(for r in /sys/class/regulator/*; do [ "$(cat $r/name)" = s11 ] && echo $r/microvolts; done)
mkdir -p /run/tt; cp -n /root/tt/cpuall /root/tt/ref.bin /run/tt/; cd /run/tt; sync; hot(){ cat /sys/class/thermal/thermal_zone*/temp 2>/dev/null | awk '$1<150000' | sort -n | tail -1; }
G=$(systemctl show -p MainPID --value op3t-guard); kill -STOP $G; trap 'echo 0 > $U; lim 307200 307200; full; sleep .1; kill -CONT $G' EXIT
lim(){ echo $1 > $P/policy0/scaling_max_freq; echo $2 > $P/policy2/scaling_max_freq; }; full(){ lim 2342400 2553600; }
top(){ awk '$1==2342400{print $2}' $P/policy0/stats/time_in_state; awk '$1==2553600{print $2}' $P/policy2/stats/time_in_state; }
for o in $2; do lim 307200 307200; i=0; while [ $(hot) -gt 52000 ] && [ $i -lt 12 ]; do sleep .5; i=$((i+1)); done
 echo $o > $U; full; set -- $1 $(top); for c in 0 1 2 3; do taskset -c $c ./cpuall run ref.bin $1 > c$c & done; sleep .6; v=$(cat $V); wait
 set -- $1 $2 $3 $(top); n=$(awk '{s+=$2}END{print s}' c0 c1 c2 c3); w=$(awk '{s+=$4}END{print s}' c0 c1 c2 c3)
 echo "$((v/1000)) mV: checks $n wrong $w, at top speed $((($4-$2)*10)) / $((($5-$3)*10)) ms, $(($(hot)/1000))C"; [ "$w" = 0 ] || { cat c?; break; }; done
