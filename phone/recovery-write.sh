#!/bin/bash
. "$(dirname "$0")/device.env"; : "${SERIAL:?fill in device.env}"
# With the OnePlus 3T in recovery on USB: write IMAGE to boot, verify, restart, wait for Wi-Fi. usage: recovery-write.sh IMAGE
cd "$(dirname "$0")"; I=$1; [ -s "$I" ] || exit 1
a() { adb -s "$SERIAL" "$@"; }
W=$(sha256sum <"$I" | cut -c1-64); N=$(stat -c %s "$I")
a shell 'ls -l /sys/fs/pstore'
a push "$I" /tmp/b.img || exit 1
P=$(a shell "sha256sum /tmp/b.img" | cut -c1-64); T=$(a shell 'readlink -f /dev/block/bootdevice/by-name/boot' | tr -d '\r')
echo "target: $T"
[ "$P" = "$W" ] && [ "$T" = /dev/block/sde18 ] || { echo "copy or target wrong, nothing written"; exit 1; }
a shell "dd if=/tmp/b.img of=$T bs=1048576 && sync && echo 3 > /proc/sys/vm/drop_caches"
R=$(a shell "head -c $N $T | sha256sum" | cut -c1-64)
[ "$R" = "$W" ] || { echo "MISMATCH, not restarting: $R"; exit 1; }
echo "write verified"; a reboot
for i in $(seq 25); do sleep 2; timeout 5 ./pssh 'uname -v; uptime; systemctl --failed --no-legend; cat /sys/class/power_supply/*/capacity' 2>/dev/null && { date +%T; exit 0; }; done; echo "not on Wi-Fi yet"; exit 2
