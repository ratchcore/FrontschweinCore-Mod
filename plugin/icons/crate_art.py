"""The modern bomb crate: one face, 256 x 204 (the game's picture is 64 x 51), drawn here from nothing.
Writes ../assets/crate.raw (blue, green, red, alpha) and, if given, a PNG to look at. Run: python3 crate_art.py [png]"""
import os, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
S = 4; W, H = 256, 204
rng = np.random.default_rng(5)
def grain(a, amount):
    big = np.array(Image.fromarray((rng.random((a.shape[0]//24+2, a.shape[1]//24+2))*255).astype(np.uint8)).resize((a.shape[1], a.shape[0]), Image.BICUBIC), float)/255
    return np.clip(a*(1 + amount*(rng.random(a.shape[:2])-.5) + amount*1.4*(big-.5))[..., None], 0, 255)
im = Image.new('RGB', (W*S, H*S), (30, 33, 30)); d = ImageDraw.Draw(im)
def box(x0, y0, x1, y1, fill, r=0): d.rounded_rectangle([x0*S, y0*S, x1*S, y1*S], r*S, fill=fill)
def poly(p, fill): d.polygon([(x*S, y*S) for x, y in p], fill=fill)
# the frame of dark steel and the sunk olive panel with two ribs
box(0, 0, W, H, (52, 56, 52)); box(3, 3, W-3, H-3, (70, 76, 68), 6)
box(17, 17, W-17, H-17, (24, 28, 20), 8); box(20, 20, W-20, H-20, (86, 98, 52), 6)
for y in (52, 150):
    box(20, y-5, W-20, y-1, (118, 132, 76)); box(20, y-1, W-20, y+5, (78, 89, 47)); box(20, y+5, W-20, y+8, (44, 52, 28))
# a bomb, stencilled in yellow, in a ring
cx, cy = W/2, 101
def ring(r, fill): d.ellipse([(cx-r)*S, (cy-r)*S, (cx+r)*S, (cy+r)*S], fill=fill)
ring(54, (28, 30, 20)); ring(50, (232, 184, 34)); ring(42, (38, 42, 28))
d.ellipse([(cx-19)*S, (cy-13)*S, (cx+19)*S, (cy+30)*S], fill=(240, 196, 40))
box(cx-9, cy-22, cx+9, cy-10, (240, 196, 40), 2)
poly([(cx-22, cy-36), (cx-6, cy-21), (cx+6, cy-21), (cx+22, cy-36), (cx+8, cy-33), (cx, cy-27), (cx-8, cy-33)], (240, 196, 40))
box(cx-19, cy+4, cx+19, cy+9, (38, 42, 28))
# warning stripes at the foot
stripes = Image.new('RGB', (W*S, H*S), (226, 178, 30)); sd = ImageDraw.Draw(stripes)
for x in range(-H, W+H, 24): sd.polygon([(x*S, 0), ((x+12)*S, 0), ((x+12-H)*S, H*S), ((x-H)*S, H*S)], fill=(26, 27, 22))
m = Image.new('L', (W*S, H*S), 0); ImageDraw.Draw(m).rectangle([40*S, (H-37)*S, (W-40)*S, (H-24)*S], fill=255); im.paste(stripes, (0, 0), m)
# corner irons with bolts
for sx in (0, 1):
    for sy in (0, 1):
        f = lambda x, y: (W-x if sx else x, H-y if sy else y)
        poly([f(0, 0), f(50, 0), f(50, 15), f(15, 15), f(15, 46), f(0, 46)], (128, 134, 132))
        poly([f(2, 2), f(48, 2), f(48, 12), f(12, 12), f(12, 44), f(2, 44)], (150, 156, 152))
        for p in ((8, 8), (38, 8), (8, 34)):
            x, y = f(*p)
            for r, c, dx in ((5.5, (44, 48, 46), 1), (4.2, (196, 200, 196), 0), (1.6, (90, 94, 92), 0)):
                d.ellipse([(x-r+dx)*S, (y-r+dx)*S, (x+r+dx)*S, (y+r+dx)*S], fill=c)
for x in (W/2-46, W/2+46):                      # two latches on the lid seam
    box(x-13, 2, x+13, 30, (38, 42, 40), 3); box(x-10, 4, x+10, 27, (160, 166, 160), 2); box(x-6, 14, x+6, 20, (60, 64, 62), 1)
a = grain(np.array(im.resize((W, H), Image.LANCZOS), float), .16)
for _ in range(70):                             # scratches
    x, y = rng.integers(4, W-24), rng.integers(4, H-6); n = rng.integers(5, 20)
    for k in range(n): a[min(H-1, y + k//5), x+k] = np.clip(a[min(H-1, y + k//5), x+k]*1.35 + 8, 0, 255)
yy, xx = np.mgrid[0:H, 0:W]
a *= (1.08 - .2*yy/H)[..., None]               # light from above
a = np.clip(a, 0, 255).astype(np.uint8)
here = os.path.dirname(os.path.abspath(__file__))
np.dstack([a[..., ::-1], np.full((H, W), 255, np.uint8)]).astype(np.uint8).tofile(os.path.join(here, '..', 'assets', 'crate.raw'))
if len(sys.argv) > 1: Image.fromarray(a).save(sys.argv[1])
