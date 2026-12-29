# waits until the battery is at 37 C or 8 min have passed, then the 12 min combined test with the battery stop
B=/sys/class/power_supply/battery; i=0; while [ "$(cat $B/temp)" -gt 370 ] && [ $i -lt 96 ]; do sleep 5; i=$((i+1)); done
rm -f /root/tt/battwatch.log /root/tt/wide.log; echo "started up $(cut -d. -f1 /proc/uptime) battery $(cat $B/capacity)% $(cat $B/temp)" > /root/tt/wide.start; sync
systemd-run --unit=wide --collect sh -c "bash /root/tt/wide.sh 12 > /root/tt/wide.log 2>&1; sync"; systemd-run --unit=battwatch --collect sh /root/tt/battwatch.sh
