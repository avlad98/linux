#!/bin/sh
# Pack the kernel for this phone's LK bootloader -> boot-zs570kl-7.4.img
set -e
cd "$(dirname "$0")"
python3 -I - <<'P'
import struct,gzip
b='build/arch/arm64/boot/'
img=bytearray(open(b+'Image','rb').read())
assert img[56:60]==b'ARMd'
print('Image %.1f MiB, runtime size %.1f MiB'%(len(img)/2**20,struct.unpack_from('<Q',img,16)[0]/2**20))
# This bootloader loads the kernel at RAM base + 0x80000 and puts the DTB at + 0x2000000 (seen in /proc/iomem),
# whatever the headers say. A bigger kernel overwrites the DTB and the phone never starts.
free=0x2000000-0x80000-struct.unpack_from('<Q',img,16)[0]
assert free>=0x40000, 'kernel too big: %.2f MiB free below the DTB'%(free/2**20)
print('%.2f MiB free below the DTB'%(free/2**20))
struct.pack_into('<Q',img,8,0x200000); struct.pack_into('<Q',img,24,0)
open('Image-node.gz-dtb','wb').write(gzip.compress(bytes(img),6,mtime=0)+open(b+'dts/qcom/msm8996-asus-zs570kl.dtb','rb').read())
P
mkbootimg --kernel Image-node.gz-dtb --cmdline "root=/dev/sda16 rw rootwait console=tty0 clk_ignore_unused pd_ignore_unused msm.separate_gpu_kms=1 panic=10${EXTRA:+ $EXTRA}" --base 0x80000000 --kernel_offset 0x00008000 --ramdisk_offset 0x03000000 --second_offset 0x00f00000 --tags_offset 0x00000100 --pagesize 4096 -o "${OUT:-boot-zs570kl-7.4.img}"
ls -la "${OUT:-boot-zs570kl-7.4.img}"
