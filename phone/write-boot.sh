#!/bin/bash
# Write a boot image to the running phone and restart it. usage: write-boot.sh IMAGE [usb]
cd "$(dirname "$0")"; I=$1; N=$(stat -c %s "$I") || exit 1; H=$(sha256sum <"$I" | cut -c1-64); R=./pssh; [ "$2" = usb ] && R=./usbssh.sh
timeout 45 $R "cat > /run/b.img && [ \$(sha256sum </run/b.img | cut -c1-64) = $H ] && dd if=/run/b.img of=/dev/sde18 bs=1M conv=fsync 2>/dev/null && echo 3 > /proc/sys/vm/drop_caches && [ \$(head -c $N /dev/sde18 | sha256sum | cut -c1-64) = $H ] && echo write verified && systemctl --no-block reboot" < "$I"
