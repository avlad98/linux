#!/bin/bash
. "$(dirname "$0")/device.env"; : "${SERIAL:?fill in device.env}"
# Put a known-good kernel back on the OnePlus 3T as soon as it appears in fastboot or recovery over USB. usage: rescue.sh IMAGE
cd "$(dirname "$0")"; I=$1; S=$SERIAL; [ -s "$I" ] || exit 1
for i in $(seq 10000); do
  if fastboot devices 2>/dev/null | grep -q "^$S"; then echo "$(date +%T) in fastboot"; timeout 60 fastboot -s $S flash boot "$I" && timeout 20 fastboot -s $S reboot && ok=1; break; fi
  if [ "$(timeout 5 adb -s $S get-state 2>/dev/null)" = recovery ]; then echo "$(date +%T) in recovery"; adb -s $S push "$I" /tmp/b.img && adb -s $S shell "dd if=/tmp/b.img of=/dev/block/bootdevice/by-name/boot bs=1048576 && sync && head -c $(stat -c %s "$I") /dev/block/bootdevice/by-name/boot | sha256sum" | tail -1 | grep -q "$(sha256sum < "$I" | cut -c1-64)" && adb -s $S reboot && ok=1; break; fi
  timeout 4 ./pssh true 2>/dev/null && { echo "phone is up by itself: $(./pssh uname -v)"; exit 0; }
  sleep 2
done
[ "$ok" ] || { echo "phone not seen, or writing failed"; exit 1; }
for i in $(seq 50); do sleep 2; timeout 6 ./pssh 'uname -v; systemctl is-system-running --wait' 2>/dev/null && exit 0; done; echo "written, but not back on Wi-Fi"; exit 2
