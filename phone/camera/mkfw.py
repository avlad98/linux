"""Stock libois_bu63135.so -> lens program for op3t-cam: records of [length][bytes sent]. usage: mkfw.py LIB OUT"""
import struct,sys
b=open(sys.argv[1],'rb').read(); d=b[0x3000:]; o=bytearray(); n=struct.unpack_from('<I',d,0x4c)[0]; assert n==0x406
for i in range(n):
    r,at,v,dt,op,dl=struct.unpack_from('<6I',d,0x50+i*24); assert at==2 and dt in(2,3) and not op and not dl
    m=struct.pack('>H',r)+v.to_bytes(2 if dt==2 else 4,'big'); o+=bytes([len(m)])+m
o+=bytes([2,0x8c,1]); open(sys.argv[2],'wb').write(o); print(len(o),'bytes')
