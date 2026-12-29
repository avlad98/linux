#!/usr/bin/python3
"""Status light, buttons and vibration for a phone without a screen. Settings: /etc/node-ui.json"""
import fcntl, glob, json, os, select, shutil, signal, socket, struct, subprocess, sys, time

C = dict(red='', green='', blue='', hold=3.0, low=15, period=2.0, blink=0.08)
try: C.update(json.load(open('/etc/node-ui.json')))
except FileNotFoundError: pass
EV = struct.Struct('llHHi'); KEY, FF, POWER, VOLUP = 1, 0x15, 116, 115
PS = '/sys/class/power_supply/'

def rd(p, d=None):
    try: return open(p).read().strip()
    except OSError: return d
def wr(p, v):
    try: open(p, 'w').write(str(v))
    except OSError: pass
def light(r=0, g=0, b=0):
    for n, v in (('red', r), ('green', g), ('blue', b)):
        if C[n]: wr(f'/sys/class/leds/{C[n]}/brightness', int(v * int(rd(f'/sys/class/leds/{C[n]}/max_brightness', 1))) if v else 0)
base = (0, 0, 0)                        # colour set with the "led" command, shown between the blinks
def rest(): light(*base)
def beat(**c):
    """A blink that is visible on any colour: a dark gap if that colour is already on."""
    light() if any(base['rgb'.index(k)] > 0 for k in c) else light(**c)
def listen():
    p = '/run/node/led'
    try: os.unlink(p)
    except FileNotFoundError: pass
    try:
        s = socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM | socket.SOCK_NONBLOCK); s.bind(p)
        shutil.chown(p, group='video'); os.chmod(p, 0o660); return s
    except OSError as x: print('no led commands:', x, flush=True)
def battery():
    cap, chg, on = None, False, False
    for p in glob.glob(PS + '*'):
        if rd(p + '/capacity') is not None: cap, chg = int(rd('/run/battery-percent') or rd(p + '/capacity')), rd(p + '/status') == 'Charging'
        elif rd(p + '/online') == '1': on = True
    return cap, chg, on
def notify(m):
    a = os.environ.get('NOTIFY_SOCKET')
    if a: socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM).sendto(m.encode(), '\0' + a[1:] if a[0] == '@' else a)

class Motor:
    fd = None
    def find(s):
        """The driver may load after this program, so look again when needed."""
        for d in glob.glob('/sys/class/input/event*'):
            if s.fd is None and any(int(w, 16) for w in rd(d + '/device/capabilities/ff', '0').split()):
                try: s.fd = os.open('/dev/input/' + os.path.basename(d), os.O_RDWR)
                except OSError: pass
        return s.fd is not None
    def buzz(s, ms):
        if not s.find(): return False
        try:
            e = bytearray(struct.pack('HhHHHHH2xHH', 0x50, -1, 0, 0, 0, ms, 0, 0xffff, 0xffff).ljust(48, b'\0'))
            fcntl.ioctl(s.fd, 0x40304580, e); i = struct.unpack_from('h', e, 2)[0]
            os.write(s.fd, EV.pack(0, 0, FF, i, 1)); time.sleep(ms / 1000 + .05)
            fcntl.ioctl(s.fd, 0x40044581, i); return True
        except OSError as x: print('vibration failed:', x, flush=True); return False

def keys():
    fds = []
    for d in glob.glob('/sys/class/input/event*'):
        bits = 0
        for w in (rd(d + '/device/capabilities/key', '0') or '0').split(): bits = bits << 64 | int(w, 16)
        if bits >> POWER & 1 or bits >> VOLUP & 1:
            f = os.open('/dev/input/' + os.path.basename(d), os.O_RDONLY | os.O_NONBLOCK); fds.append(f)
    return fds

def shutdown(m):
    print('power button held: shutting down', flush=True)
    m.buzz(150); m.buzz(150); light(r=1); os.sync()
    subprocess.Popen(['systemctl', 'poweroff'])
    while True: notify('WATCHDOG=1'); time.sleep(1)

def main():
    global base
    if '--buzz' in sys.argv:
        m = Motor(); print([m.buzz(x) or time.sleep(.3) for x in (700, 150, 150)]); return
    for n in ('red', 'green', 'blue'):
        if C[n]: wr(f'/sys/class/leds/{C[n]}/trigger', 'none')
    light(); m = Motor(); fds = keys(); ctl = listen(); until = 0; notify('READY=1')
    print(f'buttons: {len(fds)}, vibration: {"yes" if m.find() else "not yet"}', flush=True)
    down = armed = None; status = 0; nxt = time.monotonic(); cap = 100; lit = False
    while True:
        now = time.monotonic()
        if down and not armed and now - down >= C['hold']:
            armed = now; light(r=1)     # red from here on: accepted, let go
            print('held long enough: shutdown accepted', flush=True)
            if not m.buzz(700):
                for _ in range(8): light(r=1); time.sleep(.06); light(); time.sleep(.06)
                light(r=1)
        if armed and time.monotonic() - armed > 4: shutdown(m)      # still held: go anyway
        if status and now > status: status = 0; rest()
        if until and now > until:
            until = 0; base = (0, 0, 0)
            if not status and not armed: rest()
        if not status and not armed and now >= nxt:
            if lit: rest(); lit = False; nxt = now + C['period'] - C['blink']; notify('WATCHDOG=1')
            else:
                cap = battery()[0]; low = cap is not None and cap < C['low']
                beat(r=.5) if low else beat(g=.3); lit = True; nxt = now + C['blink']
        wake = [t for t in (None if status or armed else nxt, status or None, down + C['hold'] if down and not armed else None, armed and armed + 4.1, until or None) if t]
        for f in select.select(fds + ([ctl] if ctl else []), [], [], max(0.01, min(min(wake) - time.monotonic(), 2)))[0]:
            if f is ctl:
                try:
                    *c, sec = (float(x) for x in json.loads(f.recv(200))); assert len(c) == 3
                    base = tuple(min(max(x, 0), 1) for x in c); until = time.monotonic() + sec if sec > 0 else 0
                    if not status and not armed: rest(); lit = False
                except (ValueError, TypeError, AssertionError, OSError) as x: print('bad led command:', x, flush=True)
                continue
            for i in range(0, len(b := os.read(f, EV.size * 32)), EV.size):
                _, _, t, code, v = EV.unpack_from(b, i)
                if t != KEY: continue
                if v != 2: print('button', {POWER: 'power', VOLUP: 'volume up'}.get(code, code), 'pressed' if v else 'released', flush=True)
                if code == POWER and v == 1: down = time.monotonic()
                elif code == POWER and v == 0:
                    if armed: shutdown(m)
                    down = None
                elif code == VOLUP and v == 1:
                    _, chg, on = battery(); lit = False
                    light(b=.6) if chg else light(g=.6) if on else light(r=.6, g=.25)
                    if armed: light(r=1)
                    else: status = time.monotonic() + 3
main()
