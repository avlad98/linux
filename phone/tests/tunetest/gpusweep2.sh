# usage: gpusweep2.sh "mV list" SECONDS   all GPU tests at 806 MHz per voltage; stops at the first wrong picture
export FD_MESA_DEBUG=noblit EGL_PLATFORM=surfaceless; D=/sys/class/devfreq/b00000.gpu; N=/sys/module/gfxv/parameters/mv; mkdir -p /run/tt; cp -n /root/tt/*.* /run/tt/; cd /run/tt
[ -e $N ] || insmod gfxv.ko || exit 1; f(){ echo 133000000 > $D/min_freq; echo $1 > $D/max_freq; echo $1 > $D/min_freq; }
hot(){ cat /sys/class/thermal/thermal_zone*/temp 2>/dev/null | awk '$1<150000' | sort -n | tail -1; }
[ -s gref.json ] || cp /root/tt/gref.json . 2>/dev/null || { echo 1000 > $N; f 510000000; timeout 40 python3 gpuall.py .1 gref.json | tail -1; cp gref.json /root/tt/; sync; }
f 806400000; for v in $1; do echo $v > $N || break; o=$(timeout 40 python3 gpuall.py $2 gref.json 2>&1 | tail -1); echo "$(cat $N) mV $(($(cat $D/cur_freq)/1000000)) MHz $(($(hot)/1000))C ${o%%|*}"; case "$o" in *"wrong 0 "*) ;; *) echo STOP; break;; esac; done
echo 980 > $N; echo 133000000 > $D/min_freq; dmesg | grep -E "\*ERROR" | tail -2 | cut -c1-160
