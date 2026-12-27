"""python3 gauges.py <folder with Kraft.png, Waffen.png, Timer.png>: makes the pictures of gauges.c out of the templates.
Everything that moves is taken out of them (needles, the bar, the digits, the word in the window) and drawn by the plugin."""
import os, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
SRC = sys.argv[1]
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'assets')

def load(n): return np.array(Image.open(os.path.join(SRC, n + '.png')).convert('RGBA'))
def save(name, a, box, scale):
    im = Image.fromarray(a[box[1]:box[3], box[0]:box[2]])
    # premultiplied while scaling, else the hidden colour of clear pixels shows at the edges
    im = im.convert('RGBa').resize((round(im.width * scale), round(im.height * scale)), Image.LANCZOS).convert('RGBA')
    im.save(os.path.join(OUT, name), optimize=True)
    print(name, im.size, os.path.getsize(os.path.join(OUT, name)))
def polar(a, cx, cy):
    y, x = np.mgrid[:a.shape[0], :a.shape[1]].astype(float)
    return np.hypot(x - cx, y - cy), np.degrees(np.arctan2(cy - y, x - cx)) % 360, x, y
def turned(a, cx, cy, mask, by):          # the pixels in mask from "by" degrees further round
    r, t, _, _ = polar(a, cx, cy)
    u = np.radians(t[mask] + by)
    x = cx + r[mask] * np.cos(u); y = cy - r[mask] * np.sin(u)
    x0, y0 = x.astype(int), y.astype(int); fx, fy = (x - x0)[:, None], (y - y0)[:, None]
    s = a.astype(float)
    a[mask] = ((s[y0, x0] * (1 - fx) + s[y0, x0 + 1] * fx) * (1 - fy) + (s[y0 + 1, x0] * (1 - fx) + s[y0 + 1, x0 + 1] * fx) * fy + .5).astype(np.uint8)

# ---- weapon: needle and word out ----
w = load('Waffen')
r, t, x, y = polar(w, 507, 426)
turned(w, 507, 426, (r >= 62) & (r < 338) & (abs(t - 180) < 13) & (x < 492), 30)
x0, x1, y0, y1 = 598, 952, 366, 468
s = w.astype(float); f = ((np.arange(y0, y1) - y0) / (y1 - 1 - y0))[:, None, None]
w[y0:y1, x0:x1] = (s[y0 - 2:y0, x0:x1].mean(0)[None] * (1 - f) + s[y1:y1 + 2, x0:x1].mean(0)[None] * f + .5).astype(np.uint8)
save('gauge-weapon.png', w, (125, 15, 1095, 825), .55)

# ---- power ----
k = load('Kraft')
s = k.copy()
# empty tube where the bar and the lightning were
fade = np.clip((np.arange(704, 1540) - 704) / 15, 0, 1) * np.clip((1540 - np.arange(704, 1540)) / 12, 0, 1)
fade = fade[None, :, None]
k[165:256, 704:1540] = (s[165:256, 1490:1491] * fade + s[165:256, 704:1540] * (1 - fade) + .5).astype(np.uint8)
# the lightning over the scale: the same two marks of the scale from further right, where it is clean
fade = np.clip(np.minimum(np.arange(92), np.arange(92)[::-1]) / 6, 0, 1)[None, :, None]
k[256:286, 1366:1458] = (s[256:286, 1366 + 85:1458 + 85] * fade + s[256:286, 1366:1458] * (1 - fade) + .5).astype(np.uint8)
# between "75" and the cross below it nothing but the lightning
fade = np.clip(np.minimum(np.arange(56), np.arange(56)[::-1]) / 6, 0, 1)[None, :, None]
k[286:330, 1384:1440] = (s[286:330, 1379:1380] * fade + s[286:330, 1384:1440] * (1 - fade) + .5).astype(np.uint8)
# needle of the dial: the picture repeats every quarter turn
r, t, x, y = polar(k, 442.5, 256)
u = np.radians(45)
along = (x - 442.5) * np.cos(u) + (256 - y) * np.sin(u); across = abs(-(x - 442.5) * np.sin(u) + (256 - y) * np.cos(u))
turned(k, 442.5, 256, (across < 13) & (along > -34) & (along < 84) & (r > 4), 90)
# the number and "AUFLADEN..."
k[128:158, 832:900] = s[128:158, 830:831]
note = s[88:122, 812:950].copy()
k[88:125, 812:950] = 0
# outline of the empty bar at its left end
im = Image.fromarray(k); over = Image.new('RGBA', (im.width * 4, im.height * 4), (0, 0, 0, 0)); d = ImageDraw.Draw(over)
d.rounded_rectangle((719 * 4, 207 * 4, 760 * 4, 247 * 4), 8 * 4, outline=(150, 60, 80, 255), width=8)
over = over.resize(im.size, Image.LANCZOS)
clip = np.array(over); clip[:, 740:] = 0
im.alpha_composite(Image.fromarray(clip)); k = np.array(im)
save('gauge-power.png', k, (60, 50, 1910, 480), .65)
save('gauge-charging.png', note, (0, 0, 138, 34), .65)
# the full bar, 716..1572 x 196..258: colours of the template, as long as the scale
stops = [(720, (60, 214, 72)), (860, (150, 232, 70)), (1000, (250, 228, 72)), (1150, (255, 156, 56)), (1280, (255, 84, 108)), (1400, (255, 46, 150)), (1567, (255, 30, 128))]
xs = np.arange(716, 1572)
colour = np.stack([np.interp(xs, [p for p, _ in stops], [c[i] for _, c in stops]) for i in range(3)], 1)
rows = np.arange(196, 258)
white = np.interp(rows, [208, 210, 216, 224, 228, 232, 244, 246], [.75, .35, .12, .55, .42, .05, .05, .6])
dark = np.interp(rows, [208, 232, 240, 246], [1, 1, .86, .95])
bar = colour[None] * dark[:, None, None]; bar = bar + (255 - bar) * white[:, None, None]
alpha = Image.new('L', (len(xs) * 4, len(rows) * 4), 0)
ImageDraw.Draw(alpha).rounded_rectangle(((720 - 716) * 4, (208 - 196) * 4, (1567 - 716) * 4, (247 - 196) * 4), 7 * 4, fill=255)
alpha = alpha.resize((len(xs), len(rows)), Image.LANCZOS)
glow = np.array(alpha.filter(ImageFilter.GaussianBlur(6))).astype(float) * .7
core = np.array(alpha).astype(float) / 255
full = np.zeros((len(rows), len(xs), 4))
full[..., :3] = np.where(core[..., None] > .5, bar, np.broadcast_to(colour[None], bar.shape)); full[..., 3] = np.maximum(core * 255, glow)
full = np.clip(full + .5, 0, 255).astype(np.uint8)
for q in (932, 1144, 1355):       # the marks at the quarters
    full[14:47, q - 716 - 1:q - 716 + 2, :3] = (full[14:47, q - 716 - 1:q - 716 + 2, :3] * .35 + 255 * .65).astype(np.uint8)
save('gauge-fill.png', full, (0, 0, len(xs), len(rows)), .65)

# ---- time ----
c = load('Timer')
s = c.copy()
for x0, x1, take in ((414, 592, 415), (640, 819, 641)):
    c[408:652, x0:x1] = s[408:652, take:take + 1]
# the lamp in four colours, one above the other; its glow is not part of the empty clock
def recolour(a, rgb):
    f = a.astype(float); R, G, B = f[..., 0], f[..., 1], f[..., 2]
    green = np.clip((G - np.maximum(R, B) * 1.12) / 30, 0, 1)
    green[110:] = 0
    light = np.maximum(G, np.maximum(R, B)) / 255
    white = np.clip(np.minimum(R, B) / np.maximum(G, 1), 0, 1) * .8
    new = np.array(rgb)[None, None] * light[..., None]
    new = new + (255 * light[..., None] - new) * white[..., None]
    out = f.copy(); out[..., :3] = f[..., :3] + (new - f[..., :3]) * green[..., None]
    return np.clip(out + .5, 0, 255).astype(np.uint8)
lamp = s[10:135, 440:780]
save('gauge-lamps.png', np.concatenate([lamp, recolour(lamp, (255, 190, 60)), recolour(lamp, (255, 50, 120)), recolour(lamp, (140, 125, 145))]), (0, 0, 340, 500), .45)
top = c[:130]
top[(top[..., 3] < 250) & (top[..., 1] > top[..., 0])] = 0
save('gauge-time.png', c, (95, 20, 1120, 865), .45)
