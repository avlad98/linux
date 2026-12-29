# usage: stress-long.sh minutes_per_phase extra_mV "phase names"   (4 phases; rootfs is made read-only, reboot afterwards)
P=/sys/devices/system/cpu/cpufreq; U=/sys/module/qcom_spmi_regulator/parameters/saw_undervolt_mv; G=5a89d8119260f1ff; D=$(($1*60)); bad=0
V=$(for r in /sys/class/regulator/*; do [ "$(cat $r/name)" = s11 ] && echo $r/microvolts; done); hot(){ cat /sys/class/thermal/thermal_zone*/temp | sort -n | tail -1; }
B=$(ls /sys/bus/iio/devices/iio:device*/in_voltage7_input) || { echo "no battery sensor: load /root/iio modules"; exit 1; }
now(){ cut -d. -f1 /proc/uptime; }
bat(){ echo $(($(cat $B)/1000)); }
for p in 0 2; do cat $P/policy$p/cpuinfo_max_freq > $P/policy$p/scaling_max_freq; done
# battery guard: sample under load, remember the lowest value, drop the load below 3300 mV
echo 9999 > /run/vmin; rm -f /run/sag; ( while :; do b=$(bat); [ $b -lt $(cat /run/vmin) ] && echo $b > /run/vmin; [ $b -lt 3300 ] && { echo $b > /run/sag; pkill -x cv; }; sleep 0.2; done ) & W=$!; trap 'kill $W; echo 0 > $U; gov schedutil; for p in 0 2; do echo 307200 > $P/policy$p/scaling_max_freq; done' EXIT
rest(){ # below ${LOW} mV at rest: charge at minimum speed until ${1:-3850} mV
 [ $(bat) -ge ${LOW:-3700} ] && [ -z "$1" ] && return; gov userspace; f 307200 307200; sleep 5; [ $(bat) -ge ${1:-${LOW:-3700}} ] && return
 echo "$(date +%T) charging, battery $(bat)mV"; t0=$(now); k=0; while [ $(bat) -lt ${1:-3850} ]; do sleep 10; k=$((k+1)); [ $((k%30)) = 0 ] && echo "$(date +%T) charging, battery $(bat)mV"; done; e=$((${e:-0}+$(now)-t0)); echo "$(date +%T) charged to $(bat)mV after $(($(now)-t0))s"; echo 9999 > /run/vmin; }
gov(){ for p in 0 2; do echo $1 > $P/policy$p/scaling_governor; done; }; f(){ echo $1 > $P/policy0/scaling_setspeed; echo $2 > $P/policy2/scaling_setspeed; }
sync; echo u > /proc/sysrq-trigger; sleep 1; grep ' / ' /proc/mounts; cp /root/cpuverify /run/cv; head -c 200M /dev/urandom > /run/big; H=$(sha256sum < /run/big); echo $2 > $U; dmesg -C
stat_(){ echo "$(cut -d. -f1 /proc/uptime)s $1 round=$2 $(($(hot)/1000))C $(($(cat $P/policy0/scaling_cur_freq)/1000))/$(($(cat $P/policy2/scaling_cur_freq)/1000))MHz $(($(cat $V)/1000))mV bat=$(bat)mV batmin=$(cat /run/vmin)mV passes=$tot bad=$bad"; }
chk(){ [ -e /run/sag ] && return 1; for c in $*; do set -- $(cat /run/v$c); [ "$4" = $G ] && [ "$6" = 0 ] || { bad=$((bad+1)); echo "WRONG cpu$c: $*"; }; tot=$((tot+$2)); done; [ $bad = 0 ]; }
run(){ s=$1; shift; J=; for c in $*; do taskset -c $c /run/cv $s > /run/v$c & J="$J $!"; done; }
phase(){ n=$1; e=$(($(now)+D)); r=0; tot=0; while [ $(now) -lt $e ]; do rest; r=$((r+1)); $n || { [ -e /run/sag ] && { echo "$(date +%T) battery sagged to $(cat /run/sag)mV, load dropped, round $r repeated"; rm /run/sag; r=$((r-1)); rest 3900; continue; }; echo "FAIL in $n"; echo 0 > $U; exit 1; }; [ $((r%$2)) = 0 ] && stat_ $n $r; done; stat_ "$n DONE" $r; }
full(){ gov schedutil; run 20 0 1 2 3; wait $J; chk 0 1 2 3; }
memory(){ gov schedutil; run 15 0 2; ( taskset -c 1 sha256sum < /run/big > /run/h1; taskset -c 1 cat /run/big > /run/big2; taskset -c 1 sha256sum < /run/big2 > /run/h3 ) & J="$J $!"; taskset -c 3 sha256sum < /run/big > /run/h2 & J="$J $!"; wait $J; for h in 1 2 3; do [ "$(cat /run/h$h)" = "$H" ] || { bad=$((bad+1)); echo "MEMORY HASH WRONG $h"; }; done; chk 0 2; }
topspeed(){ gov userspace; f 307200 307200; sleep 2; f 307200 2150400; run 3 2 3; wait $J; chk 2 3 || return 1; f 307200 307200; sleep 2; f 1593600 307200; run 3 0 1; wait $J; chk 0 1; }
switching(){ gov userspace; run 12 0 1 2 3; e2=$(($(now)+11)); while [ $(now) -lt $e2 ]; do for x in "307200 2150400" "1593600 307200" "1228800 1248000" "1593600 2150400" "307200 307200" "1478400 1555200"; do f $x; done; done; wait $J; sleep 1; chk 0 1 2 3; }
rest 3850; rm -f /run/sag; for x in ${3:-full memory topspeed switching}; do case $x in topspeed) phase $x 2;; *) phase $x 3;; esac; done
echo 0 > $U; gov schedutil; echo "kernel messages during test:"; dmesg | grep -iE "error|fail|warn|bug|stall|corrupt" | grep -viE "ext4|remount" | head; echo ALL-PASSED
