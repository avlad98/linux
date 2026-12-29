#!/bin/bash
# freeze.sh "module arguments" : freeze the phone, time until it is back on the network, show why it restarted
cd "$(dirname "$0")/.."; b=$(timeout 8 ./pssh 'cat /proc/sys/kernel/random/boot_id; sync; mount -o remount,ro / 2>/dev/null; true'); s=$(date +%s)
timeout 6 ./pssh "insmod /root/tt/hangtest/hangtest.ko $1" >/dev/null 2>&1; timeout 4 ./pssh true 2>/dev/null && echo "still answers?" || echo "frozen"
while [ $(($(date +%s)-s)) -lt ${2:-100} ]; do n=$(timeout 5 ./pssh 'cat /proc/sys/kernel/random/boot_id; cut -d. -f1 /proc/uptime' 2>/dev/null); [ -n "$n" ] && [ "${n%%$'\n'*}" != "$b" ] && { u=${n##*$'\n'}; t=$(($(date +%s)-s)); echo "BACK after $t s (up $u s: restarted about $((t-u)) s after the freeze)"; exit; }; sleep 1; done; echo "NOT back after ${2:-100} s"
