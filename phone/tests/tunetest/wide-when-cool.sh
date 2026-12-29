# waits until the battery is at 33 C or 8 min have passed, then the 12 min combined test with the battery stop
B=/sys/class/power_supply/bq27541-0; i=0; while [ "$(cat $B/temp)" -gt 330 ] && [ $i -lt 96 ]; do sleep 5; i=$((i+1)); done
[ "$(cat $B/capacity)" -ge 30 ] || [ "$(cat $B/voltage_now)" -ge 3780000 ] || { echo "battery $(cat $B/capacity)%, $(cat $B/voltage_now) uV: too low for this test, not started" > /root/tt/wide.start; exit 1; }   # the gauge can stick at 0 after running empty
rm -f /root/tt/battwatch.log; [ -e /root/tt/wide.log ] && mv /root/tt/wide.log /root/tt/wide-before-lowvolt.log; echo "started up $(cut -d. -f1 /proc/uptime) battery $(cat $B/capacity)% $(cat $B/temp)" > /root/tt/wide.start; sync
systemd-run --unit=wide --collect sh -c "sh /root/tt/wide.sh 12 > /root/tt/wide.log 2>&1; sync"; systemd-run --unit=battwatch --collect sh /root/tt/battwatch.sh
