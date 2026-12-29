"""Read the OnePlus 3T battery gauge (bq27541) registers, read-only. run: ./pssh 'python3 -' < gauge.py"""
import fcntl, glob, os
b = os.path.basename(glob.glob('/sys/bus/i2c/devices/*-0055')[0]).split('-')[0]
f = os.open(f'/dev/i2c-{b}', os.O_RDWR); fcntl.ioctl(f, 0x0706, 0x55)
def w(r): os.write(f, bytes([r])); d = os.read(f, 2); return d[0] | d[1] << 8
s = lambda v: v - 65536 if v > 32767 else v
for n, r, g in (('temp K/10', 6, 0), ('voltage', 8, 0), ('flags', 0xa, 2), ('nominal avail', 0xc, 0), ('full avail', 0xe, 0), ('remaining', 0x10, 0), ('full', 0x12, 0),
                ('avg current', 0x14, 1), ('time to empty', 0x16, 0), ('internal temp', 0x28, 0), ('cycles', 0x2a, 0), ('soc', 0x2c, 0), ('health', 0x2e, 0), ('passed charge', 0x34, 1), ('dod0', 0x36, 0)):
    v = w(r); print(f'{n}: {hex(v) if g == 2 else s(v) if g else v}')
