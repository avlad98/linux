#!/bin/bash
# Install the hardware commands (flashlight, capture, led, mic, speaker, vibrate) on the phone. Run as root, with node-hw, node-ui.py and /etc/node-hw.json in place. usage: node-hw-setup.sh DIR
set -e; D=$1; [ -s /etc/node-hw.json ] || { echo "write /etc/node-hw.json first"; exit 1; }
install -m 755 $D/node-hw /usr/local/bin/node-hw; for c in flashlight capture led mic speaker vibrate; do ln -sf node-hw /usr/local/bin/$c; done
printf 'd /run/node 2775 root video -\n' > /etc/tmpfiles.d/node.conf; systemd-tmpfiles --create /etc/tmpfiles.d/node.conf
T=$(python3 -c "import json;print(json.load(open('/etc/node-hw.json')).get('flashlight',{}).get('led',''))")
[ -z "$T" ] || { printf 'SUBSYSTEM=="leds", ACTION=="add", KERNEL=="%s", RUN+="/bin/chgrp video /sys%%p/brightness", RUN+="/bin/chmod g+w /sys%%p/brightness"\n' "$T" > /etc/udev/rules.d/80-node-hw.rules
  udevadm control --reload; udevadm trigger -c add -s leds; udevadm settle -t 5; }
python3 -c "import ast,sys;ast.parse(open('$D/node-ui.py').read())"; install -m 755 $D/node-ui.py /usr/local/sbin/node-ui
mkdir -p /etc/systemd/system/node-ui.service.d; printf '[Unit]\nAfter=systemd-tmpfiles-setup.service\n' > /etc/systemd/system/node-ui.service.d/tmpfiles.conf
systemctl daemon-reload; systemctl restart node-ui; sync; echo installed
