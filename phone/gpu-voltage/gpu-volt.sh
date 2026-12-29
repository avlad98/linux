#!/bin/bash
# GPU voltage test, pixels checked. usage: gpu-volt.sh SECONDS "MHz:mV MHz:mV ..."  Stops at the first problem; ends at 1015 mV.
cd /root/loadtest; N=/sys/module/gfxv/parameters/mv; D=/sys/class/devfreq/b00000.gpu; [ -e $N ] || insmod gfxv.ko || exit 1
fin(){ echo 1015 > $N; echo 133000000 > $D/min_freq; echo 624000000 > $D/max_freq; systemctl start zs570kl-guard; }; trap fin EXIT
systemctl stop zs570kl-guard; dm=$(dmesg | wc -l)
for p in $2; do f=${p%:*} v=${p#*:}; echo 1015 > $N; h=$(tr ' ' '\n' < $D/available_frequencies | grep "^$f" | head -1)
  echo 133000000 > $D/min_freq; echo $h > $D/max_freq; echo $h > $D/min_freq; sleep .3; echo $v > $N; echo "try $f MHz $v mV" >> /root/gpu-volt.log; sync /root/gpu-volt.log
  EGL_PLATFORM=surfaceless timeout $(($1+25)) python3 -B gpuheavy.py $1 gpu.ref > /tmp/g 2>&1; r=$(tail -1 /tmp/g)
  t=$(cat /sys/class/thermal/thermal_zone*/temp 2>/dev/null | sort -n | awk '$1<150000' | tail -1); echo "$f MHz $(cat $N) mV now $(($(cat $D/cur_freq)/1000000)) MHz: $r $((t/1000))C" | tee -a /root/gpu-volt.log
  case "$r" in *"bad samples 0 glerror 0") ;; *) echo "STOP: wrong result" | tee -a /root/gpu-volt.log; break;; esac
  dmesg | tail -n +$((dm+1)) | grep -iE "gpu fault|hangcheck|recover|iommu.*fault|SError" | head -3 | grep . && { echo STOP | tee -a /root/gpu-volt.log; break; }
done
