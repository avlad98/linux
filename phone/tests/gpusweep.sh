# usage: gpusweep.sh "mV list" [seconds] [Hz] : full-speed GPU, checks pixels; stops on the first problem
insmod /run/gfxv.ko 2>/dev/null; N=/sys/module/gfxv/parameters/mv; D=/sys/class/devfreq/b00000.gpu; [ -e $N ] || { echo "no knob"; exit 1; }
sync; echo u > /proc/sysrq-trigger; M=${3:-$(cat $D/max_freq)}; echo $M > $D/max_freq; echo $M > $D/min_freq; dmesg -C
for v in $1; do echo $v > $N || break; EGL_PLATFORM=surfaceless timeout 40 python3 -B /run/gpuheavy.py ${2:-5} /run/gref > /run/g 2>&1; r=$(tail -1 /run/g)
 echo "$(cat $N)mV $(($(cat $D/cur_freq)/1000000))MHz $r $(($(cat /sys/class/thermal/thermal_zone*/temp 2>/dev/null | sort -n | tail -1)/1000))C"
 case "$r" in *"bad samples 0 glerror 0") ;; *) echo STOP; break;; esac; dmesg | grep -iE "gpu fault|hangcheck|recover|iommu.*fault" | head -3 | grep . && break; done
echo 1000 > $N; echo 133000000 > $D/min_freq; dmesg | tail -3
