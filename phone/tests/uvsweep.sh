# usage: uvsweep.sh "offsets in mV"  -- stops at the first wrong result
P=/sys/devices/system/cpu/cpufreq; U=/sys/module/qcom_spmi_regulator/parameters/saw_undervolt_mv
V=$(for r in /sys/class/regulator/*; do [ "$(cat $r/name)" = s11 ] && echo $r/microvolts; done)
hot(){ cat /sys/class/thermal/thermal_zone*/temp | sort -n | tail -1; }
grep -q 'sda16 / ext4 ro' /proc/mounts || { sync; echo u > /proc/sysrq-trigger; sleep 1; }; grep ' / ' /proc/mounts | cut -c1-40
cp /root/cpuverify /run/cv; for p in 0 2; do echo userspace > $P/policy$p/scaling_governor; done
f(){ echo $1 > $P/policy0/scaling_setspeed; echo $2 > $P/policy2/scaling_setspeed; }
cl(){ # policy maxfreq otherpolicy: two cores of one cluster at its true maximum
 f 307200 307200; i=0; while [ $(hot) -gt 54000 ] && [ $i -lt 12 ]; do sleep 1; i=$((i+1)); done
 st=$P/policy$1/stats/time_in_state; a=$(awk -v m=$2 '$1==m{print $2}' $st); echo $2 > $P/policy$1/scaling_setspeed
 for c in $1 $(($1+1)); do taskset -c $c /run/cv 2 > /run/w$c & done; sleep 0.2; v=$(cat $V); wait; b=$(awk -v m=$2 '$1==m{print $2}' $st)
 w=$(awk '{s+=$6}END{print s+0}' /run/w$1 /run/w$(($1+1))); q=$(awk '{print $4}' /run/w$1 /run/w$(($1+1)) | sort -u | tr '\n' ' ')
 echo "  max-cluster$1 $(($2/1000)) MHz $((v/1000)) mV held $(((b-a)*10))ms: wrong=$w $(hot)"; [ "$w" = 0 ] && [ "$q" = "5a89d8119260f1ff " ]; }
burst(){ # name little big secs
 f 307200 307200; i=0; while [ $(hot) -gt 58000 ] && [ $i -lt 12 ]; do sleep 1; i=$((i+1)); done; f $2 $3
 for c in 0 1 2 3; do taskset -c $c /run/cv $4 > /run/v$c & done; sleep 0.6; v=$(cat $V); g="$(($(cat $P/policy0/scaling_cur_freq)/1000))/$(($(cat $P/policy2/scaling_cur_freq)/1000))"
 if [ $1 = switch ]; then k=0; while [ $k -lt 60 ]; do f 307200 2150400; f 1593600 307200; f 1228800 1248000; f 1401600 1785600; k=$((k+1)); done; fi
 wait; w=$(awk '{s+=$6}END{print s+0}' /run/v?); q=$(sort -u -k4,4 /run/v? | awk '{print $4}' | sort -u | tr '\n' ' ')
 echo "  $1 $g MHz $((v/1000)) mV: wrong=$w hash=$q$(hot)"; [ "$w" = 0 ] && [ "$q" = "5a89d8119260f1ff " ]; }
for o in $1; do echo "offset -$o mV"; echo $o > $U
 cl 2 2150400 && cl 0 1593600 && burst mid 1401600 1785600 2 && burst switch 1593600 2150400 2 || { echo "FAILED at -$o"; break; }; done
echo 0 > $U; f 307200 307200; f 1228800 1248000; for p in 0 2; do echo schedutil > $P/policy$p/scaling_governor; done; dmesg | grep -iE "SError|BUG|Oops|error.*(cpu|cache)|edac" | tail -5; echo SWEEP-END
