# total phone power from the battery gauge (only valid while Discharging). usage: power.sh cpu|gpu|both
B=/sys/class/power_supply/bq27541-0; P=/sys/devices/system/cpu/cpufreq; export EGL_PLATFORM=surfaceless
i=0; while pgrep -x cpuverify >/dev/null || pgrep -f gpuheavy >/dev/null; do sleep 1; i=$((i+1)); [ $i -gt 25 ] && break; done; sleep 7
hot(){ m=0; for z in /sys/class/thermal/thermal_zone*; do case $(cat $z/type) in cpu*) t=$(cat $z/temp); [ $t -gt $m ] && m=$t;; esac; done; echo $((m/1000)); }
s(){ c=$(cat $B/current_now); v=$(cat $B/voltage_now); echo "$1 $(awk -v i=$c -v v=$v 'BEGIN{printf "%.2f W %d mA %.2f V",-i*v/1e12,-i/1000,v/1e6}') cpu $(hot)C lim $(cat $P/policy0/scaling_max_freq)/$(cat $P/policy2/scaling_max_freq) gpu $(cat /sys/class/devfreq/b00000.gpu/cur_freq) bat $(cat $B/temp) $(cat $B/status)"; }
s idle
case $1 in cpu|both) for c in 0 1 2 3; do taskset -c $c /root/cpuverify 18 >/run/c$c 2>&1 & done;; esac
case $1 in gpu|both) python3 -B /run/gpuheavy.py 17 /run/gpu.ref >/run/g 2>&1 & :> /run/g;; esac
for i in 1 2 3 4 5 6 7 8 9 10 11 12; do sleep 1.4; s $1; done; wait
case $1 in cpu|both) cat /run/c?;; esac; case $1 in gpu|both) tail -1 /run/g;; esac
