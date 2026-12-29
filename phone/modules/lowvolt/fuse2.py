import sys
d={int(l.split()[0]):int(l.split()[1],16) for l in open(sys.argv[1]) if len(l.split())==2}
def p(*segs):
    v=s=0
    for r,a,b in segs: v|=((d[r]>>a)&((1<<(b-a+1))-1))<<s; s+=b-a+1
    return v
red=p((73,61,63)); print('speedbin',p((38,29,31)),'rev',p((39,51,53)),'redundant',red,'limitation',p((41,31,32)),'partial',p((39,55,59)))
sg=lambda v,n=6:-(v&((1<<n-1)-1)) if v>>(n-1)&1 else v
prim=[[[(67,0,5)],[(66,58,63)],[(66,52,57)],[(66,46,51)]],[[(65,16,21)],[(65,10,15)],[(65,4,9)],[(64,62,63),(65,0,3)]]]
redu=[[[(76,58,63)],[(76,52,57)],[(76,46,51)],[(76,40,45)]],[[(75,10,15)],[(75,4,9)],[(74,62,63),(75,0,3)],[(74,56,61)]]]
T=redu if red==1 else prim; ref=[605,745,905,1140]
for c in 0,1: print('cluster',c,[(n,ref[i]+10*sg(p(*T[c][i]))) for i,n in enumerate(('MinSVS','SVS','NOM','TURBO'))])
print('cbf offsets mV (pro only)',[10*sg(p(*x),4) for x in ([(68,50,52),(41,63,63)],[(61,35,36),(61,62,63)],[(61,26,26),(61,32,34)],[(61,22,25)])])
