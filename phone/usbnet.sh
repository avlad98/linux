#!/bin/bash
. "$(dirname "$0")/device.env"; : "${SERIAL:?fill in device.env}"
# Bring up the laptop side of the OnePlus USB network (172.16.43.2 -> phone 172.16.43.1). Runtime only.
for d in /sys/bus/usb/devices/*/; do [ "$(cat $d/serial 2>/dev/null)" = "$SERIAL" ] || continue
  i=$(basename $d):1.0; [ -e $d/$i ] && [ ! -e $d/$i/driver ] && { echo $i | sudo -n tee /sys/bus/usb/drivers/cdc_ether/bind >/dev/null; sleep 1; }; done
I=$(ip -br link | awk '/02:00:00:33:44:56/{print $1}'); [ -n "$I" ] || exit 1
nmcli dev set "$I" managed no 2>/dev/null; sudo -n ip link set "$I" up
ip -4 a show "$I" | grep -q 172.16.43.2 || sudo -n ip addr add 172.16.43.2/24 dev "$I"
