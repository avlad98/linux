#!/bin/bash
. "$(dirname "$0")/device.env"; : "${SERIAL:?fill in device.env}"
# Reach the OnePlus 3T over USB when its Wi-Fi is missing. Restarts the laptop's USB port until the link works. usage: usbssh.sh COMMAND
cd "$(dirname "$0")"; export PHONE=172.16.43.1
for i in 1 2 3 4 5 6 7 8; do
  ./usbnet.sh 2>/dev/null; ping -c1 -W1 $PHONE >/dev/null 2>&1 && exec ./pssh "$@"
  for d in /sys/bus/usb/devices/*/serial; do [ "$(cat $d 2>/dev/null)" = "$SERIAL" ] && b=$(basename $(dirname $d)); done
  [ "$b" ] || { sleep 2; continue; }
  p=${b##*[-.]}; h=${b%[-.]*}; case $b in *.*) q=/sys/bus/usb/devices/$h/$h:1.0/$h-port$p;; *) q=/sys/bus/usb/devices/usb$h/$h-0:1.0/usb$h-port$p;; esac
  echo 1 | sudo -n tee $q/disable >/dev/null; sleep $((i%3+1)); echo 0 | sudo -n tee $q/disable >/dev/null; sleep 4
done; echo "no USB link" >&2; exit 255
