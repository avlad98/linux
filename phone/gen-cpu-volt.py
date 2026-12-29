"""Print device tree CPU voltages for the OnePlus 3T (run inside linux-7.4).
Stock: 905 mV up to the nominal corner, 1140 mV at turbo. Measured on this phone: stock
clocks are correct down to 910 mV, 2553/2342 MHz down to 940 mV (wrong results at 910 while switching speed, at 890 under steady load; tunetest/cpuall.c). LO/TOP/CBF_TOP are the tuning knobs, in mV."""
import re,sys
LO,MAX=890,1140
TOP=(990,990); CBF_TOP=960
if len(sys.argv)>1: LO,a,b,CBF_TOP=map(int,sys.argv[1:5]); TOP=(a,b)
src=open('arch/arm64/boot/dts/qcom/msm8996pro.dtsi').read()
def interp(f,a,b,hi): return LO if f<=a else min(hi,LO+(hi-LO)*(f-a)/(b-a))
for cl,(a,b) in enumerate(((1286.4,2342.4),(1363.2,2553.6))):
    body=src.split(f'cluster{cl}_opp: opp-table-cluster{cl} {{')[1].split('\n\t};')[0]
    print(f'&cluster{cl}_opp {{')
    for name,f,hw,bw in re.findall(r'(opp-\d+) \{\s*opp-hz = /bits/ 64 <(\d+)>;\s*opp-supported-hw = <(\w+)>;.*?opp-peak-kBps = <(\d+)>;',body,re.S):
        # the CBF cache clock shares the rail
        v=max(interp(int(f)/1e6,a,b,TOP[cl]),interp(int(bw)/1e3,1190.4,1593.6,CBF_TOP)); v=int(-(-v//5)*5)
        if int(hw,16)&0x10: sys.stderr.write(f'c{cl} {int(f)//10**6} MHz cbf {int(bw)//1000}: {v} mV\n')
        print(f'\t{name} {{\n\t\topp-microvolt = <{v*1000} {v*1000} {MAX*1000}>;\n\t}};')
    print('};\n')
