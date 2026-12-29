# usage: stress-long.sh minutes_per_phase  -- run on the phone, survives losing SSH. Log: /run/stress.log; the disk is read-only until reboot
P=/sys/devices/system/cpu/cpufreq; G=5a89d8119260f1ff; D=$(($1*60)); bad=0; B=/sys/class/power_supply/bq27541-0; X=/run/st; mkdir -p $X
V=$(for r in /sys/class/regulator/*; do [ "$(cat $r/name)" = s11 ] && echo $r/microvolts; done); hot(){ cat /sys/class/thermal/thermal_zone*/temp 2>/dev/null | sort -n | tail -1; }
gov(){ for p in 0 2; do echo $1 > $P/policy$p/scaling_governor; done; }; f(){ echo $1 > $P/policy0/scaling_setspeed; echo $2 > $P/policy2/scaling_setspeed; }
cp /root/cpuverify $X/cv; head -c 200M /dev/urandom > $X/big; H=$(sha256sum < $X/big); export EGL_PLATFORM=surfaceless
HL=$(cat $P/policy0/cpuinfo_max_freq); HB=$(cat $P/policy2/cpuinfo_max_freq); GD=/sys/class/devfreq/b00000.gpu
stat_(){ echo "$(cut -d. -f1 /proc/uptime)s $1 round=$2 $(($(hot)/1000))C $(($(cat $P/policy0/scaling_cur_freq)/1000))/$(($(cat $P/policy2/scaling_cur_freq)/1000))MHz $(($(cat $V)/1000))mV passes=$tot bad=$bad batt=$(($(cat $B/voltage_now)/1000))mV $(($(cat $B/current_now)/1000))mA $(($(cat $B/temp)/10))C"; }
chk(){ for c in $*; do set -- $(cat $X/v$c); [ "$4" = $G ] && [ "$6" = 0 ] || { bad=$((bad+1)); echo "WRONG cpu$c: $*"; }; tot=$((tot+$2)); done; [ $bad = 0 ]; }
run(){ s=$1; shift; for c in $*; do taskset -c $c $X/cv $s > $X/v$c & done; }
phase(){ n=$1; e=$(($(date +%s)+D)); r=0; tot=0; while [ $(date +%s) -lt $e ]; do r=$((r+1)); $n || { stat_ "FAIL-$n" $r; gov schedutil; exit 1; }; [ $((r%$2)) = 0 ] && stat_ $n $r; done; stat_ "$n DONE" $r; }
full(){ run 20 0 1 2 3; wait; chk 0 1 2 3; }
memory(){ run 15 0 2; ( taskset -c 1 sha256sum < $X/big > $X/h1; taskset -c 1 cat $X/big > $X/big2; taskset -c 1 sha256sum < $X/big2 > $X/h3 ) & taskset -c 3 sha256sum < $X/big > $X/h2 & wait; for h in 1 2 3; do [ "$(cat $X/h$h)" = "$H" ] || { bad=$((bad+1)); echo "MEMORY HASH WRONG $h"; }; done; chk 0 2; }
topspeed(){ gov userspace; f 307200 307200; sleep 2; f 307200 $HB; run 3 2 3; wait; chk 2 3 || return 1; f 307200 307200; sleep 2; f $HL 307200; run 3 0 1; wait; chk 0 1; }
switching(){ gov userspace; run 12 0 1 2 3; e2=$(($(date +%s)+11)); while [ $(date +%s) -lt $e2 ]; do for x in "307200 $HB" "$HL 307200" "1286400 1363200" "$HL $HB" "307200 307200" "1440000 1977600"; do f $x; done; done; wait; sleep 1; chk 0 1 2 3; }
gpu(){ gov schedutil; run 14 0 1; python3 -B /run/gpuheavy.py 12 /run/gpu.ref > $X/g 2>&1; grep -q 'bad samples 0 glerror 0' $X/g || { bad=$((bad+1)); echo "GPU WRONG: $(tail -1 $X/g)"; }; wait; chk 0 1; }
date; uname -v; cat /run/gpu.ref; echo; sync; echo u > /proc/sysrq-trigger; sleep 1; grep ' / ' /proc/mounts | cut -c1-30; gov schedutil; phase full 3; phase memory 4; phase gpu 4
systemctl stop op3t-guard; sleep 1; echo $HL > $P/policy0/scaling_max_freq; echo $HB > $P/policy2/scaling_max_freq
phase topspeed 6; phase switching 5; systemctl start op3t-guard
gov schedutil; rm -rf $X; dmesg | grep -iE "gpu fault|hang|I/O error|corrupt|SError|stall" | head -5; echo ALL-PASSED; date
