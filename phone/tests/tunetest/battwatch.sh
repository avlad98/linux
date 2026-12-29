# stops the combined test if the battery reaches 50.0 C; runs on the phone, so it works even when logins are slow
while systemctl is-active -q wide; do t=$(cat /sys/class/power_supply/battery/temp); [ "$t" -ge 500 ] && { echo "$(cut -d. -f1 /proc/uptime) battery $t: stopped" >> /root/tt/battwatch.log; systemctl stop wide; }; sleep 3; done
