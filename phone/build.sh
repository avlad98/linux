#!/bin/bash
# Build kernel, device tree, modules and boot image from this branch. usage: phone/build.sh [make jobs]
# Result, all in phone/: boot-zs570kl-7.4.img, modroot/ (kernel modules), release/modules/ (own modules)
set -e -o pipefail; cd "$(dirname "$0")"; export LOCALVERSION=   # no "+" behind the version
mkdir -p build; cp config build/.config
mk(){ nice make -s -C .. O="$PWD/build" ARCH=arm64 LLVM=1 "$@"; }
mk olddefconfig
mk -j"${1:-3}" Image modules qcom/msm8996-asus-zs570kl.dtb > build.log 2>&1 || { grep -m10 -E "error|Error" build.log; exit 1; }
rm -rf modroot; mk INSTALL_MOD_PATH="$PWD/modroot" INSTALL_MOD_STRIP=1 modules_install >> build.log
./pack.sh; modules/build.sh
