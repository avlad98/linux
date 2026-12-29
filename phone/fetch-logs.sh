#!/bin/bash
. "$(dirname "$0")/device.env"; : "${SERIAL:?fill in device.env}"
# Wait for the OnePlus 3T in recovery, copy its system journal without modifying its disk. usage: fetch-logs.sh OUTDIR
a() { adb -s "$SERIAL" "$@"; }
for i in $(seq 3000); do
  [ "$(timeout 5 adb -s "$SERIAL" get-state 2>/dev/null)" = recovery ] && break
  timeout 5 "$(dirname "$0")/pssh" true 2>/dev/null && { date +%T; echo "on Wi-Fi, copying logs"; timeout 40 "$(dirname "$0")/pssh" 'journalctl --sync; tar -C /var/log -cf - journal' | tar -C "$1" -xf - && { echo "logs copied over Wi-Fi"; exit 0; }; }
  sleep 2; done
[ "$(a get-state 2>/dev/null)" = recovery ] || { echo "not seen"; exit 1; }
date +%T; sleep 3
a shell 'mkdir -p /tmp/r; mount -t ext4 -o ro,noload /dev/block/sda15 /tmp/r; ls /tmp/r | tr "\n" " "; echo; ls -la /tmp/r/var/lib/systemd/pstore /sys/fs/pstore; ls -la /tmp/r/var/log/journal/*; cat /sys/class/power_supply/battery/capacity; ls /tmp/r/usr/lib/modules'
a pull /tmp/r/var/log/journal "$1/" 2>&1 | tail -1
a pull /tmp/r/var/lib/systemd/pstore "$1/" 2>&1 | tail -1
a pull /tmp/r/usr/lib/modules "$1/" 2>&1 | tail -1
a shell umount /tmp/r; echo done
