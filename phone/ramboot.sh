#!/bin/bash
. "$(dirname "$0")/device.env"; : "${SERIAL:?fill in device.env}"
# RAM-boot an image on the OnePlus 3T only (never flashes) and report what comes up. Usage: ramboot.sh IMAGE
cd "$(dirname "$0")"; S=$SERIAL
[ "$(adb -s $S get-state 2>/dev/null)" = recovery ] && adb -s $S reboot bootloader
for i in $(seq 1 25); do fastboot devices | grep -q $S && break; sleep 1; done
timeout 30 fastboot -s $S boot "$1" || exit 1
t0=$SECONDS; last=
while [ $((SECONDS-t0)) -lt ${T:-75} ]; do
  st=
  for d in /sys/bus/usb/devices/*/serial; do [ "$(cat $d 2>/dev/null)" = $S ] && st="usb:$(cat ${d%serial}product)"; done
  lsusb -d 05c6: >/dev/null && st="$st $(lsusb -d 05c6: | cut -d' ' -f6-)"
  timeout 4 ./pssh true 2>/dev/null && st="$st wifi"
  [ "$st" != "$last" ] && echo "$((SECONDS-t0))s: ${st:-nothing}"; last=$st
  case "$st" in *wifi*) k=$(timeout 8 ./pssh uname -r) && { echo "ssh over wifi: $k"; exit 0; };; esac
  I=$(ip -br link | awk '/02:00:00:33:44:56/{print $1}')
  if [ -n "$I" ]; then
    ./usbnet.sh
    k=$(PHONE=172.16.43.1 timeout 8 ./pssh uname -r 2>/dev/null) && { echo "$((SECONDS-t0))s: ssh over usb: $k"; exit 0; }
  fi
  sleep 1
done
echo "timeout; last state: ${last:-nothing}"; ip -br link | grep -i 02:00:00:33:44:56
