"""Print device tree CPU voltages tuned for this phone (run inside linux-7.4).
ASUS ceilings: 905 mV up to the nominal corner, 1140 mV at turbo. Measured here: the big
cluster loses ~10% real speed below ~1000 mV at 2150 MHz (ACD clock stretching), the
little one runs 1593 MHz unstretched at 905 mV, and everything passed at 865 mV."""
import re,sys
src=open('arch/arm64/boot/dts/qcom/msm8996.dtsi').read()
LO,MAX=885,1140
TOP=(960,1060); CBF_TOP=1010
def interp(f,a,b,hi): return LO if f<=a else min(hi,LO+(hi-LO)*(f-a)/(b-a))
for cl,(a,b) in enumerate(((1228.8,1593.6),(1248.0,2150.4))):
    body=src.split(f'cluster{cl}_opp: opp-table-cluster{cl} {{')[1].split('\n\t};')[0]
    print(f'&cluster{cl}_opp {{')
    for name,f,hw,bw in re.findall(r'(opp-\d+) \{\s*opp-hz = /bits/ 64 <(\d+)>;\s*opp-supported-hw = <(\w+)>;.*?opp-peak-kBps = <(\d+)>;',body,re.S):
        # the CBF cache clock shares the rail: LO to 1190.4 MHz, CBF_TOP at 1593.6 MHz
        v=max(interp(int(f)/1e6,a,b,TOP[cl]),interp(int(bw)/1e3,1190.4,1593.6,CBF_TOP)); v=int(-(-v//5)*5)
        if int(hw,16)&1: sys.stderr.write(f'c{cl} {int(f)//10**6} MHz cbf {int(bw)//1000}: {v} mV\n')
        print(f'\t{name} {{\n\t\topp-microvolt = <{v*1000} {v*1000} {MAX*1000}>;\n\t}};')
    print('};\n')
