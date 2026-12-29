#!/bin/sh
# install.sh PSSH GPULOAD.KO : UTF-8 language, btop with Adreno support and the gpuload module on the phone (over SSH, no restart)
here=$(cd "$(dirname "$0")" && pwd); t=$(mktemp -d); cp "$here/btop" "$2" "$t/"
tar cf - -C "$t" btop gpuload.ko | "$1" 'set -e; t=$(mktemp -d); cd $t; tar xmf -; k=$(uname -r)
[ "$(modinfo -F vermagic gpuload.ko | cut -d" " -f1)" = "$k" ] || { echo "module is for another kernel"; exit 1; }
grep -qs "^LANG=." /etc/default/locale || echo "LANG=C.UTF-8" >> /etc/default/locale
install -m755 btop /usr/local/bin/btop; mkdir -p /lib/modules/$k/extra; install -m644 gpuload.ko /lib/modules/$k/extra/; depmod; echo gpuload > /etc/modules-load.d/gpuload.conf
rmmod gpuload 2>/dev/null || true; modprobe gpuload; systemctl restart systemd-modules-load; systemctl is-active systemd-modules-load; cat /etc/default/locale /sys/module/gpuload/parameters/load; ldd /usr/local/bin/btop | grep -c "not found" || true; btop --version | head -1; rm -rf $t; sync'; rm -rf "$t"
