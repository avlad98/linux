#!/bin/bash
. "$(dirname "$0")/device.env"; : "${SERIAL:?fill in device.env}"
# Write a boot image to the running ZenFone 3 Deluxe over SSH, verify it and restart. usage: install-boot.sh IMAGE
cd "$(dirname "$0")"; I=$1; H=$(sha256sum < "$I" | cut -c1-64); N=$(stat -c %s "$I"); [ "$(head -c 8 "$I")" = 'ANDROID!' ] || { echo "not a boot image"; exit 1; }
timeout 60 ./pssh "cat > /run/new.img; [ \"\$(sha256sum < /run/new.img | cut -c1-64)\" = $H ] && grep -q 'androidboot.serialno=$SERIAL' /proc/cmdline && [ \"\$(lsblk -no PARTLABEL /dev/sde17)\" = boot ] || { echo 'BAD COPY OR WRONG PHONE'; exit 1; }; dd if=/run/new.img of=/dev/sde17 bs=1M conv=fsync status=none; echo 3 > /proc/sys/vm/drop_caches; [ \"\$(head -c $N /dev/sde17 | sha256sum | cut -c1-64)\" = $H ] && echo 'write verified'" < "$I" | grep 'write verified' || exit 1
o=$(./pssh cat /proc/sys/kernel/random/boot_id); timeout 6 ./pssh systemctl reboot; t=$SECONDS
for i in $(seq 45); do sleep 2; n=$(timeout 6 ./pssh cat /proc/sys/kernel/random/boot_id 2>/dev/null); [ -n "$n" ] && [ "$n" != "$o" ] && { echo "restarted, back after $((SECONDS-t))s: $(./pssh uname -rv)"; exit 0; }; done; echo "NOT BACK"; exit 2
