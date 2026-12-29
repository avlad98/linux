"""Refuse a device tree with a PM8994 voltage the chip cannot make: one bad value makes Linux drop every supply, storage included."""
import subprocess, sys
D = sys.argv[1]; N = '/rpm-glink/rpm-requests/regulators'
def g(*a): return subprocess.run(['fdtget', *a], capture_output=True, text=True)
base = next((l for l in (N, '/remoteproc/glink-edge/rpm-requests/regulators', '/rpm/glink-edge/rpm-requests/regulators') if g('-l', D, l).returncode == 0), None)
if not base:
    dts = subprocess.run(['dtc', '-I', 'dtb', '-O', 'dts', D], capture_output=True, text=True).stdout.splitlines(); st = []
    for l in dts:
        s = l.strip()
        if s.endswith('{'): st.append(s[:-1].strip())
        elif s == '};': st.pop()
        elif 'qcom,rpm-pm8994-regulators' in s: base = '/' + '/'.join(st[1:])
assert base, 'regulators not found'
def steps(ranges): return {lo + st * i for lo, n, st in ranges for i in range(n)}
nldo = steps([(750000, 64, 12500)]); pldo = steps([(750000, 64, 12500), (1550000, 63, 25000), (3100000, 37, 50000)])
bad = 0; seen = 0
for r in g('-l', D, base).stdout.split():
    if not r.startswith('l') or r.startswith('lvs'): continue
    lo, hi = (g(D, f'{base}/{r}', f'regulator-{m}-microvolt').stdout.strip() for m in ('min', 'max'))
    if not lo: continue
    seen += 1; ok = nldo if r in ('l1', 'l2', 'l3', 'l4', 'l11', 'l26', 'l27', 'l28', 'l31') else pldo | nldo
    if not any(int(lo) <= v <= int(hi) for v in ok): print(f'IMPOSSIBLE VOLTAGE {r}: {lo}-{hi} uV'); bad = 1
print(f'device tree: {seen} supplies checked'); sys.exit(bad or not seen)
