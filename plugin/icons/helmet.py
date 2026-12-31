"""python3 helmet.py: makes assets/helmet.png, the helmet of the launcher's former banner with soft edges, for the main menu."""
import os
from PIL import Image, ImageDraw, ImageFilter
H = os.path.dirname(os.path.abspath(__file__))
im = Image.open(os.path.join(H, 'helmet-banner.png')).convert('RGB').crop((30, 40, 800, 640))
mask = Image.new('L', im.size, 0)
ImageDraw.Draw(mask).ellipse((30, 20, 740, 580), fill=255)
im.putalpha(mask.filter(ImageFilter.GaussianBlur(28)))
im.save(os.path.join(H, '..', 'assets', 'helmet.png'))

# The same helmet for the start screen: the strap with the word "LAUNCHER" is replaced by its empty left part, laid
# column by column along the strap (needs numpy).
import numpy as np
a = np.array(im).astype(np.float32)
top = lambda x: np.interp(x, [107, 200, 300, 400, 515], [253, 269, 289, 312, 340])      # upper and lower edge of the strap
low = lambda x: np.interp(x, [87, 200, 300, 400, 515], [297, 323, 346, 367, 391])
src = a[..., :3].copy()
x0, x1, first, last = 190, 520, 112, 186
for x in range(x0, x1):
    t = (x - x0) % (2 * (last - first))
    xs = last - t if t < last - first else first + t - (last - first)      # back and forth, so no seam shows
    for y in range(int(top(x)) - 1, int(low(x)) + 2):
        v = (y - top(x)) / (low(x) - top(x))
        sy = top(xs) + v * (low(xs) - top(xs))
        i = int(sy); f = sy - i
        new = src[i, xs] * (1 - f) + src[i + 1, xs] * f
        cover = min(1.0, (x - x0) / 12, (x1 - x) / 8) * min(1.0, max(0.0, min(v + 0.04, 1.04 - v) / 0.06))
        a[y, x, :3] = a[y, x, :3] * (1 - cover) + new * cover
h_, w_ = a.shape[:2]                                  # the banner's lines at the rim do not belong on an empty screen
a[..., 3] *= np.clip((w_ - 1 - np.arange(w_)) / 40, 0, 1)[None, :] * np.clip((np.arange(w_) - 4) / 60, 0, 1)[None, :]
a[..., 3] *= np.clip((h_ - 6 - np.arange(h_)) / 80, 0, 1)[:, None]
Image.fromarray(a.clip(0, 255).astype(np.uint8)).save(os.path.join(H, '..', 'assets', 'helmet-title.png'), optimize=True)
