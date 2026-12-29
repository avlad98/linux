# setcap.sh <little kHz> <big kHz> <trip mC> ; then waits until the chip is under 48C
P=/sys/devices/system/cpu/cpufreq; echo $1 > $P/policy0/scaling_max_freq; echo $2 > $P/policy2/scaling_max_freq
for z in /sys/class/thermal/thermal_zone*; do case $(cat $z/type) in cpu*-thermal) echo $3 > $z/trip_point_0_temp;; esac; done
i=0; while [ $(cat /sys/class/thermal/thermal_zone*/temp | sort -n | tail -1) -gt 48000 ] && [ $i -lt 25 ]; do sleep 1; i=$((i+1)); done
echo "caps $(cat $P/policy*/scaling_max_freq | tr '\n' ' ') trip $3 start $(cat /sys/class/thermal/thermal_zone*/temp | sort -n | tail -1)"
