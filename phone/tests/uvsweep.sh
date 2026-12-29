# usage: uvsweep.sh "offsets in mV" [big kHz] [little kHz]  -- stops at the first wrong result. Disk goes read-only: reboot afterwards.
HB=${2:-2342400}; HL=${3:-2188800}; P=/sys/devices/system/cpu/cpufreq; U=/sys/module/qcom_spmi_regulator/parameters/saw_undervolt_mv; G=5a89d8119260f1ff
V=$(for r in /sys/class/regulator/*; do [ "$(cat $r/name)" = s11 ] && echo $r/microvolts; done); B=/sys/class/power_supply/bq27541-0
hot(){ cat /sys/class/thermal/thermal_zone*/temp 2>/dev/null | sort -n | tail -1; }
grep -q '^/dev/root / ext4 ro\|sda15 / ext4 ro' /proc/mounts || { sync; echo u > /proc/sysrq-trigger; sleep 1; }; grep ' / ' /proc/mounts | cut -c1-40
cp /root/cpuverify /run/cv; for p in 0 2; do echo userspace > $P/policy$p/scaling_governor; done
f(){ echo $1 > $P/policy0/scaling_setspeed; echo $2 > $P/policy2/scaling_setspeed; }
cool(){ f 307200 307200; i=0; while [ $(hot) -gt $1 ] && [ $i -lt 10 ]; do sleep 1; i=$((i+1)); done; }
# two cores of one cluster at its true maximum
cl(){ cool 54000; st=$P/policy$1/stats/time_in_state; a=$(awk -v m=$2 '$1==m{print $2}' $st); echo $2 > $P/policy$1/scaling_setspeed
 for c in $1 $(($1+1)); do taskset -c $c /run/cv 2 > /run/w$c & done; sleep 0.3; v=$(cat $V); wait; b=$(awk -v m=$2 '$1==m{print $2}' $st)
 w=$(awk '{s+=$6}END{print s+0}' /run/w$1 /run/w$(($1+1))); n=$(awk '{s+=$2}END{print s+0}' /run/w$1 /run/w$(($1+1))); q=$(awk '{print $4}' /run/w$1 /run/w$(($1+1)) | sort -u | tr '\n' ' ')
 echo "  cluster$1 $(($2/1000))MHz $((v/1000))mV held $(((b-a)*10))ms passes=$n wrong=$w $(($(hot)/1000))C"; [ "$w" = 0 ] && [ "$q" = "$G " ]; }
all(){ m=$1; cool 58000; f $2 $3; for c in 0 1 2 3; do taskset -c $c /run/cv 2 > /run/v$c & done; sleep 0.3; v=$(cat $V)
 if [ $m = switch ]; then k=0; while [ $k -lt 60 ]; do f 307200 $HB; f $HL 307200; f 1286400 1363200; f 1593600 1824000; k=$((k+1)); done; fi
 wait; w=$(awk '{s+=$6}END{print s+0}' /run/v?); q=$(awk '{print $4}' /run/v? | sort -u | tr '\n' ' ')
 echo "  $1 $(($2/1000))/$(($3/1000))MHz $((v/1000))mV wrong=$w $(($(hot)/1000))C"; [ "$w" = 0 ] && [ "$q" = "$G " ]; }
for o in $1; do echo "offset -$o mV  battery $(($(cat $B/voltage_now)/1000))mV"; echo $o > $U
 cl 2 $HB && cl 0 $HL && all mid 1593600 1824000 && all switch $HL $HB || { echo "FAILED at -$o"; break; }; done
echo 0 > $U; f 307200 307200; f 1286400 1363200; for p in 0 2; do echo schedutil > $P/policy$p/scaling_governor; done; dmesg | grep -iE "SError|BUG|Oops|Failed to set" | tail -5; echo SWEEP-END
