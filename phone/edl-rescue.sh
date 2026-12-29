#!/bin/bash
# Restore the boot partition through Qualcomm EDL (05c6:9008) at the NEXT fresh connection.
# usage: edl-rescue.sh GOOD.img EXPECTED.img  : writes only if boot now holds EXPECTED (or already GOOD)
cd "$(dirname "$0")"; G=$1; X=$2; L=${LOADER:?set LOADER to the signed EDL loader for this phone}; W=$(mktemp -d); N=$(stat -c %s "$X"); NG=$(stat -c %s "$G")
E(){ timeout $1 edl "${@:2}" --memory=ufs --lun=4 --loader=$L 2>&1 | head -c 200000 | tr '\r' '\n' | grep -vE "library is missing|^$" | tail -4 | cut -c1-160; }
sum(){ head -c $2 "$1" | sha256sum | cut -c1-64; }; on(){ lsusb -d 05c6:9008 >/dev/null; }
try(){ E 60 r boot $W/now.img; [ -s $W/now.img ] && [ "$(head -c 8 $W/now.img)" = 'ANDROID!' ] || { echo "$(date +%T) could not read boot, nothing written"; return 1; }
  if [ "$(sum $W/now.img $NG)" = "$(sum $G $NG)" ]; then echo "good kernel is already there"
  elif [ "$(sum $W/now.img $N)" = "$(sum $X $N)" ]; then
    echo "$(date +%T) boot holds the faulty kernel: writing the good one"; E 90 w boot "$G"; rm -f $W/back.img; E 60 r boot $W/back.img
    [ "$(sum $W/back.img $NG)" = "$(sum $G $NG)" ] || { echo "READ BACK DIFFERS, not restarting"; exit 1; }; echo "write verified"
  else echo "boot holds something unexpected, nothing written"; exit 1; fi; E 20 reset; echo "restarted"; exit 0; }
while on; do sleep .3; done; echo "$(date +%T) disconnected, waiting for a fresh connection"
for i in $(seq 40000); do if on; then sleep .5; echo "$(date +%T) connected"; try; while on; do sleep .3; done; fi; sleep .3; done
