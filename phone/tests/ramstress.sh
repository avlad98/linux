# usage: ramstress.sh steady_s switching_s
V=/sys/module/ramvote/parameters/mhz B=/sys/class/power_supply/battery; hot(){ echo $(($(cat /sys/class/thermal/thermal_zone*/temp | sort -n | tail -1)/1000)); }
st(){ echo "$(cut -d. -f1 /proc/uptime)s $1 vote=$(cat $V) $(hot)C batt=$(($(cat $B/temp)/10))C $(cat $B/capacity)%"; }
run(){ for c in 0 1 2 3; do taskset -c $c /run/ramtest $1 850 $((c*1000003+$2)) > /run/r$c & done; }
fin(){ bad=0; for c in 0 1 2 3; do cat /run/r$c; grep -q " bad 0$" /run/r$c || bad=1; done; [ $bad = 0 ] && echo "$1 PASSED" || { echo "$1 FAILED"; echo 0 > $V; exit 1; }; }
guard(){ [ $(hot) -ge 95 ] && { pkill ramtest; echo "too hot, stopped"; echo 0 > $V; exit 1; }; }
now(){ cut -d. -f1 /proc/uptime; }
P=/sys/devices/system/cpu/cpufreq; cap(){ echo $1 > $P/policy0/scaling_max_freq; echo $2 > $P/policy2/scaling_max_freq; }
cap 1228800 1248000; trap 'cap 1593600 2150400' EXIT   # CPU heat is not what this tests
echo 1804 > $V; run $1 1; e=$(($(now)+$1)); n=0; while [ $(now) -lt $e ]; do sleep 5; guard; n=$((n+1)); [ $((n%12)) = 0 ] && st steady; done; wait; fin steady
run $2 2; e=$(($(now)+$2)); n=0; while [ $(now) -lt $e ]; do for m in 0 1804 1017 1555 0 1296 1804; do echo $m > $V; sleep 0.15; done; n=$((n+1)); guard; [ $((n%40)) = 0 ] && st switching; done; wait; echo "switches: $((n*7))"; fin switching
echo 1804 > $V; echo "kernel:"; dmesg | grep -iE "error|fault|bug:|corrupt|stall" | tail -5; echo ALL-DONE
