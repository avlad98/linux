# compare RAM votes: 4-core read/latency, a compression run that misses cache, and heat
V=/sys/module/ramvote/parameters/mhz; hot(){ cat /sys/class/thermal/thermal_zone*/temp | sort -n | tail -1; }
[ -s /run/c.bin ] || tar -C /usr -cf - lib/aarch64-linux-gnu 2>/dev/null | head -c 60M > /run/c.bin
one(){ echo $1 > $V; i=0; while [ $(hot) -gt 48000 ] && [ $i -lt 8 ]; do sleep 1; i=$((i+1)); done
 for c in 0 1 2 3; do taskset -c $c /root/mb > /run/m$c & done; wait
 r=$(cat /run/m? | awk '/read/{s+=$3}/latency/{l+=$3}END{print s" MB/s total, "l/4" ns"}')
 t0=$(cut -d' ' -f1 /proc/uptime); python3 -c "
import lzma,threading
d=open('/run/c.bin','rb').read()
t=[threading.Thread(target=lambda i=i:lzma.compress(d[i*8<<20:(i*8+4)<<20],preset=1)) for i in range(4)]
[x.start() for x in t];[x.join() for x in t]"; t1=$(cut -d' ' -f1 /proc/uptime)
 echo "$1 MHz: 4 cores $r; compress $(echo $t0 $t1 | awk '{print $2-$1}')s; $(($(hot)/1000))C"; }
for m in $*; do one $m; done; echo 0 > $V
