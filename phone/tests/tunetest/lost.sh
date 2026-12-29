# does every requested voltage arrive at the power chip? $1 loops, 4 busy cores or not ($2)
cd /run/rs; P=/sys/devices/system/cpu/cpufreq; M=/sys/module/lowvolt/parameters; V=$(for r in /sys/class/regulator/*; do [ "$(cat $r/name)" = s11 ] && echo $r/microvolts; done); systemctl stop zs570kl-guard
for p in 0 2; do echo userspace > $P/policy$p/scaling_governor; echo 1190400 > $P/policy$p/scaling_setspeed; done; [ "$2" = busy ] && for c in 0 1 2 3; do taskset -c $c ./truemhz 200 h >/dev/null & done
up=0; dn=0; n=0; ex=
chk(){ read -r st < $M/status; s=${st#*CPU }; s=${s%% mV*}; read -r v < $V; v=$((v/1000)); n=$((n+1)); [ $v -lt $s ] && { up=$((up+1)); ex="$ex $1:want$s,is$v"; }; [ $v -gt $s ] && { dn=$((dn+1)); ex="$ex $1:want$s,is$v"; }; }
for i in $(seq $1); do echo 1 > $M/enabled; chk on; echo 120 > $M/margin_mv; chk m120; echo 0 > $M/margin_mv; chk m20; echo 0 > $M/enabled; chk off; done
echo "loops $1 $2: checks $n, too low $up, too high $dn |$(echo $ex | cut -c1-300)"; cat $M/status; pkill truemhz; echo 0 > $M/margin_mv; for p in 0 2; do echo schedutil > $P/policy$p/scaling_governor; done; systemctl start zs570kl-guard
