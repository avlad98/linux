#!/bin/bash
# Build the own modules against the kernel in phone/build. Needed again for every new kernel. usage: modules/build.sh [MODULE]
set -e; cd "$(dirname "$0")"; P=$(cd .. && pwd); [ -e "$P/build/Module.symvers" ] || { echo "build the kernel first: build.sh"; exit 1; }
T=$(mktemp -d); trap 'rm -r "$T"' EXIT; mkdir -p "$P/release/modules"
for m in ${1:-chgstart gpuload hangguard kryo_acd lowvolt}; do cp -r $m "$T/"
  make -s -C "$P/.." O="$P/build" ARCH=arm64 LLVM=1 LOCALVERSION= M="$T/$m" modules; llvm-strip --strip-debug "$T/$m/$m.ko"; cp "$T/$m/$m.ko" "$P/release/modules/"; echo "$m.ko"; done
