#!/bin/sh
# Pack the 7.4 kernel for the OnePlus 3T bootloader -> boot-op3t-7.4.img
set -e
cd "$(dirname "$0")"
python3 -I check-dtb.py "${DTB:-build/arch/arm64/boot/dts/qcom/msm8996-oneplus3t.dtb}"
python3 -I - <<'P'
import struct,gzip,os
b='build/arch/arm64/boot/'
img=bytearray(open(b+'Image','rb').read())
assert img[56:60]==b'ARMd'
print('Image %.1f MiB, runtime size %.1f MiB'%(len(img)/2**20,struct.unpack_from('<Q',img,16)[0]/2**20))
# This bootloader ignores header addresses: kernel at 0x80080000, DTB at 0x82000000.
end=0x80080000+struct.unpack_from('<Q',img,16)[0]
assert end<=0x82000000-0x80000, 'kernel too big: ends at %#x, DTB is at 0x82000000'%end
print('ends at %#x, %.1f MiB free below the DTB'%(end,(0x82000000-end)/2**20))
open('Image-7.4.gz-dtb','wb').write(gzip.compress(bytes(img),6,mtime=0)+open(os.environ.get('DTB') or b+'dts/qcom/msm8996-oneplus3t.dtb','rb').read())
P
OUT="${OUT:-boot-op3t-7.4.img}"
mkbootimg --kernel Image-7.4.gz-dtb --ramdisk /dev/null --cmdline "root=/dev/sda15 rootwait rw clk_ignore_unused pd_ignore_unused console=tty1 panic=10 softlockup_panic=1 qcom_scm.download_mode=off msm.separate_gpu_kms=1${EXTRA:+ $EXTRA}" --base 0x80000000 --kernel_offset 0x00008000 --ramdisk_offset 0x04000000 --tags_offset 0x00000100 --pagesize 4096 -o "$OUT"
ls -l "$OUT"
