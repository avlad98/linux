# usage: uvsoak.sh seconds extra_mV : full load + constant speed switching, rootfs read-only
P=/sys/devices/system/cpu/cpufreq; U=/sys/module/qcom_spmi_regulator/parameters/saw_undervolt_mv
V=$(for r in /sys/class/regulator/*; do [ "$(cat $r/name)" = s11 ] && echo $r/microvolts; done)
sync; echo u > /proc/sysrq-trigger; sleep 1; cp /root/cpuverify /run/cv; echo $2 > $U; for p in 0 2; do echo userspace > $P/policy$p/scaling_governor; done
s=$(date +%s); for c in 0 1 2 3; do taskset -c $c /run/cv $1 > /run/v$c & done; n=0; lo=9999999; m=0
while [ $(($(date +%s)-s)) -lt $1 ]; do for x in "307200 2150400" "1593600 307200" "1228800 1248000" "1593600 2150400" "1401600 1785600" "307200 307200" "1478400 1555200"; do set -- $1 $2 $x; echo $3 > $P/policy0/scaling_setspeed; echo $4 > $P/policy2/scaling_setspeed; n=$((n+1)); [ $((n%50)) = 0 ] && { v=$(cat $V); [ $v -lt $lo ] && lo=$v; }; done
[ $((n%700)) = 0 ] && sleep 1.5; t=$(cat /sys/class/thermal/thermal_zone*/temp | sort -n | tail -1); [ $t -gt $m ] && m=$t; done; wait
echo "$n speed changes, lowest seen $((lo/1000)) mV, peak $m"; cat /run/v?; echo 0 > $U; for p in 0 2; do echo schedutil > $P/policy$p/scaling_governor; done; dmesg | grep -iE "SError|Oops|panic|Failed to set|rcu.*stall|Internal error" | head
