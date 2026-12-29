"""usage: raw2png.py IN.raw W H STRIDE rggb|grbg OUT.png [rotate]   half-size colour picture from packed 10 bit Bayer"""
import sys, numpy as np
from PIL import Image
f, w, h, s, bay, out = sys.argv[1], *map(int, sys.argv[2:5]), *sys.argv[5:7]
d = np.fromfile(f, np.uint8); d = d[-s*h:] if d.size >= s*h else np.pad(d, (0, s*h - d.size)); d = d.reshape(h, s)[:, :w*5//4].reshape(h, w//4, 5).astype(np.uint16)
r = (d[:, :, :4] << 2 | (d[:, :, 4:] >> np.array([0, 2, 4, 6], np.uint16)) & 3).reshape(h, w).astype(np.float32)
print('raw min %d mean %.1f max %d std %.1f' % (r.min(), r.mean(), r.max(), r.std()))
a, b, c, e = r[::2, ::2], r[::2, 1::2], r[1::2, ::2], r[1::2, 1::2]
R, G, B = (a, (b+c)/2, e) if bay == 'rggb' else (b, (a+e)/2, c)
print('channel means R %.0f G %.0f B %.0f' % (R.mean(), G.mean(), B.mean()))
im = np.stack([R, G, B], -1) - 64
im = np.clip(im, 0, None); im *= im[..., 1].mean() / np.maximum(im.reshape(-1, 3).mean(0), 1)
im = np.clip(im / max(np.percentile(im, 99.5), 1), 0, 1) ** (1/2.2)
p = Image.fromarray((im * 255).astype(np.uint8))
# the sensors sit sideways in the phone: rear 90 degrees, front 270; upright = phone held upright
p = p.rotate(int(sys.argv[7]) if len(sys.argv) > 7 else -90 if bay == 'rggb' else 90, expand=True)
p.save(out)
