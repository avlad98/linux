#!/bin/bash
. "$(dirname "$0")/device.env"; : "${SERIAL:?fill in device.env}"
# Start a boot image from RAM over USB; nothing is written, any restart returns to the installed kernel. usage: ramboot.sh IMAGE
cd "$(dirname "$0")"; S=$SERIAL
fastboot devices | grep -q $S || timeout 6 ./pssh 'sync; systemctl reboot --reboot-argument=bootloader'
for i in $(seq 40); do fastboot devices | grep -q $S && break; sleep 1; done; fastboot devices | grep -q $S || { echo "no fastboot"; exit 1; }
fastboot -s $S boot "$1" 2>&1 | tail -1; t=$SECONDS
for i in $(seq 40); do sleep 1.5; r=$(timeout 5 ./pssh uname -rv 2>/dev/null) && { echo "up after $((SECONDS-t))s: $r"; exit 0; }; done; echo "NOT UP"; lsusb | grep -E "18d1|1d6b:0104"; exit 2
