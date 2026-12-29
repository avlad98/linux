#!/bin/sh
mountpoint -q /sys/kernel/config || mount -t configfs none /sys/kernel/config
G=/sys/kernel/config/usb_gadget/g1
[ -d "$G" ] && exit 0
mkdir -p "$G"
echo 0x1d6b > "$G/idVendor"
echo 0x0104 > "$G/idProduct"
echo 0x0100 > "$G/bcdDevice"
echo 0x0200 > "$G/bcdUSB"
mkdir -p "$G/strings/0x409"
echo "$(sed -n 's/.*androidboot.serialno=\([^ ]*\).*/\1/p' /proc/cmdline)" > "$G/strings/0x409/serialnumber"
echo "OnePlus-Debian13" > "$G/strings/0x409/manufacturer"
echo "OnePlus3T-Linux" > "$G/strings/0x409/product"
mkdir -p "$G/configs/c.1/strings/0x409"
echo "ECM" > "$G/configs/c.1/strings/0x409/configuration"
echo 500 > "$G/configs/c.1/MaxPower"
mkdir -p "$G/functions/ecm.usb0"
echo "02:00:00:33:44:55" > "$G/functions/ecm.usb0/dev_addr"
echo "02:00:00:33:44:56" > "$G/functions/ecm.usb0/host_addr"
ln -s "$G/functions/ecm.usb0" "$G/configs/c.1/"
for i in 1 2 3 4 5; do
    UDC=$(ls /sys/class/udc 2>/dev/null | head -n 1)
    [ -n "$UDC" ] && break
    sleep 1
done
[ -n "$UDC" ] && echo "$UDC" > "$G/UDC"
for i in 1 2 3 4 5; do
    ip link show usb0 >/dev/null 2>&1 && break
    sleep 1
done
ip addr replace 172.16.43.1/24 dev usb0 2>/dev/null || true
ip link set usb0 up 2>/dev/null || true
