# bench.sh LABEL [untuned] : the same measurements on every setup; result /root/tt/bench-LABEL.log
exec > /root/tt/bench-$1.log 2>&1; P=/sys/devices/system/cpu/cpufreq; B=/sys/class/power_supply/battery; C=/sys/class/power_supply/pmi8996-charger; X=/run/bn; mkdir -p $X; cp /root/truemhz /root/membench $X; cd $X
hot(){ cat /sys/class/thermal/thermal_zone*/temp 2>/dev/null | awk '$1<150000' | sort -n | tail -1; }
V=$(for r in /sys/class/regulator/*; do [ "$(cat $r/name)" = s11 ] && echo $r/microvolts; done)
[ "$2" = untuned ] && { systemctl stop zs570kl-guard; sleep 1; for p in 0 2; do cat $P/policy$p/cpuinfo_max_freq > $P/policy$p/scaling_max_freq; done; for z in /sys/class/thermal/thermal_zone*; do case $(cat $z/type) in cpu*-thermal) echo 75000 > $z/trip_point_0_temp;; esac; done; echo inhibit-charge > $C/charge_behaviour; }
cool(){ i=0; while [ $(hot) -gt 46000 ] && [ $i -lt 90 ]; do sleep 1; i=$((i+1)); done; }
mon(){ rm -f stop; while [ ! -e stop ]; do echo "$(hot) $(cat $V) $(cat $P/policy0/scaling_cur_freq) $(cat $P/policy2/scaling_cur_freq) $(cat $B/temp)"; sleep .5; done > m.$1; }
res(){ awk '{if($1>p)p=$1;v+=$2;a+=$3;b+=$4;if($5>t)t=$5}END{printf "peak %dC, average %d mV, clocks %d/%d MHz, battery %.1fC\n",p/1000,v/NR/1000,a/NR/1000,b/NR/1000,t/10}' m.$1; }
echo "== $1 $(uname -v | cut -d' ' -f1) top $(cat $P/policy0/scaling_max_freq)/$(cat $P/policy2/scaling_max_freq) guard $(systemctl is-active zs570kl-guard) $(cat $V) uV battery $(cat $B/capacity)% $(cat $B/temp)"
[ "$3" = short ] || {
cool; echo "RAM 1 core: $(taskset -c 2 ./membench | tr '\n' ' ')"; cool; for c in 0 1 2 3; do taskset -c $c ./membench > r$c & done; wait; echo "RAM 4 cores: $(cat r? | awk '/read/{s+=$3}/lat/{l+=$3}END{print "read MB/s sum " s ", latency avg " l/4}')"
}
for k in 1 2; do cool; s=$(hot); mon s & for c in 0 1 2 3; do taskset -c $c ./truemhz 350 h > t$c & done; for c in 0 1 2 3; do while pgrep -x truemhz >/dev/null; do sleep .2; done; done; touch stop; sleep 1; echo "full load 35 s, run $k: start $((s/1000))C, per core $(cat t0 t1 t2 t3 | tr '\n' ' ') average $(cat t0 t1 t2 t3 | awk '{s+=$1}END{print s/4}') MHz, $(res s)"; done
[ "$3" = short ] || {
cool; cat /root/tt/comp.tar > /dev/null; mon x & s=$(date +%s%N); xz -T4 -1 -c < /root/tt/comp.tar | sha1sum | cut -c1-12 > h; e=$(date +%s%N); touch stop; sleep 1; echo "compress: $(((e-s)/10000000))e-2 s, $(cat h), $(res x)"
}
cool; rm -rf b; mkdir b; tar xzf /root/tt/redis.tgz -C b --strip 1; cd b; mon2=1; cd ..; mon c & s=$(date +%s%N); make -s -C b -j4 MALLOC=libc > mk.log 2>&1; r=$?; e=$(date +%s%N); touch stop; sleep 1; echo "compile: rc $r $(((e-s)/10000000))e-2 s, $(res c)"; cp m.c /root/tt/bench-$1.compile; cp m.s /root/tt/bench-$1.full
[ "$2" = untuned ] && systemctl start zs570kl-guard; rm -rf b; echo "DONE up $(cut -d. -f1 /proc/uptime)"; sync
