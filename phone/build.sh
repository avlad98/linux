#!/bin/bash
# Build kernel, device tree, modules and boot image from this branch. usage: phone/build.sh [make jobs]
# Result, all in phone/: boot-op3t-7.4.img, modroot/ (kernel modules), release/modules/ (own modules)
set -e -o pipefail; cd "$(dirname "$0")"; export LOCALVERSION=   # no "+" behind the version
mkdir -p build; cp config build/.config
# Wi-Fi firmware is built in: fw-builtin/ath10k/QCA6174/hw3.0/{board,firmware-6}.bin and regulatory.db{,.p7s}, from linux-firmware and wireless-regdb
[ -e fw-builtin/regulatory.db ] || { echo "fill fw-builtin/ first, see README"; exit 1; }
../scripts/config --file build/.config --set-str EXTRA_FIRMWARE_DIR "$PWD/fw-builtin"
mk(){ nice make -s -C .. O="$PWD/build" ARCH=arm64 LLVM=1 "$@"; }
mk olddefconfig
mk -j"${1:-3}" Image modules qcom/msm8996-oneplus3t.dtb > build.log 2>&1 || { grep -m10 -E "error|Error" build.log; exit 1; }
rm -rf modroot; mk INSTALL_MOD_PATH="$PWD/modroot" INSTALL_MOD_STRIP=1 modules_install >> build.log
./pack.sh; modules/build.sh
