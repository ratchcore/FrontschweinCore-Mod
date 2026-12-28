"""Lays the design's texture sheet out as the Sturmkeiler's own texture page: ../assets/sturmkeiler.png (1024 x 1024) and
../assets/sturmkeiler-mask.png (red: how much of a pixel is team cloth, green: how much is trim, blue: the stripe on the sleeve). The plugin colours all for
each team (skin_paint in recolour.c). Places are given in units of 1/256 page, the step of the game's texture coordinates.
Run: python3 sturmkeiler_sheet.py texturbogen.png; needs Pillow and numpy."""
import os, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

# name: width, height. Placed row by row, tallest first
SIZES = dict(jacket=(256, 84), mask=(74, 74), sleeve=(56, 70), leg=(104, 60), boot=(66, 48), laces=(26, 48), head=(54, 48),
             ear=(34, 34), hand=(34, 34), band=(88, 24), top=(32, 36), visor=(36, 15), lens=(26, 26), grille=(26, 26), tusk=(14, 44),
             pouch=(26, 36), belt=(84, 11), buckle=(18, 15), leather=(16, 14), egg=(24, 34), shell=(8, 24), blade=(20, 30), wood=(8, 24),
             board=(12, 20), metal=(10, 10), sole=(24, 48), canvas=(24, 24), strap=(12, 44), skin=(16, 14), tab=(16, 11), rubber=(14, 14))
def places():
    out, x, y, row = {}, 0, 0, 0
    free = []                               # what is left at the right of a row, below its lower pieces
    for name, (w, h) in sorted(SIZES.items(), key=lambda e: (-e[1][1], -e[1][0], e[0])):
        for i, (fx, fy, fw, fh) in enumerate(free):
            if w <= fw and h <= fh:
                out[name] = (fx, fy, w, h)
                free[i:i + 1] = [r for r in ((fx + w, fy, fw - w, h), (fx, fy + h, fw, fh - h)) if r[2] > 3 and r[3] > 3]
                break
        else:
            if x + w > 256: free.append((x, y, 256 - x, row)); x, y, row = 0, y + row, 0
            if not row: row = h
            assert y + h <= 256, 'the page is full: ' + name
            out[name] = (x, y, w, h)
            if row - h > 3: free.append((x, y + h, w, row - h))
            x += w
    return out
PLACES = places()

def main(source):
    S = Image.open(source).convert('RGB'); K = 4
    page = np.zeros((1024, 1024, 3), np.float32); mask = np.zeros((1024, 1024, 2), np.float32)
    def crop(x0, y0, x1, y1, w, h): return np.asarray(S.crop((x0, y0, x1, y1)).resize((w, h), 3), np.float32)
    def cloth(a):                           # the sheet's cloth is grey blue, the dirt on it brown
        warm = a[..., 0] - a[..., 2]
        return np.clip((14 - warm) / 22, .55, 1)       # so that it stays on the cloth
    def trim(a): return np.clip((np.minimum(a[..., 0], a[..., 2]) - a[..., 1] - 18) / 40, 0, 1)
    def put(name, a, c=0, t=0):
        x, y, w, h = (v * K for v in PLACES[name])
        assert a.shape[:2] == (h, w), (name, a.shape, h, w)
        page[y:y + h, x:x + w] = a; mask[y:y + h, x:x + w, 0] = c; mask[y:y + h, x:x + w, 1] = t
    def size(name): w, h = SIZES[name]; return w * K, h * K
    def clothes(name, a, only=None):
        t = trim(a); c = cloth(a) * (1 - t); a = a * (1 - .55 * (1 - cloth(a)) * (1 - t) * (1 if only is None else only))[..., None]
        if only is not None: c = c * only; t = t * only
        put(name, a, c, t)
    def simple(name, *box): put(name, crop(*box, *size(name)))
    def soft(shape, blur):
        return np.asarray(shape.filter(ImageFilter.GaussianBlur(blur)), np.float32)[..., None] / 255

    # the jacket once around: the front in the middle, the back at both ends. 1 pixel of the sheet is about 1 here
    w, h = size('jacket')
    plain = crop(450, 118, 610, 262, w // 8, h); wide = np.concatenate([plain, plain[:, ::-1]] * 4, 1)
    a = wide.copy()
    def lay(box, x0, x1, y0, y1, outline, blur=5):
        nonlocal a
        bw, bh = x1 - x0, y1 - y0; piece = np.zeros((h, w, 3), np.float32); part = crop(*box, bw, bh)
        t = max(0, -y0); b = min(bh, h - y0); piece[y0 + t:y0 + b, x0:x1] = part[t:b]
        m = Image.new('L', (w, h)); sx, sy = bw / (box[2] - box[0]), bh / (box[3] - box[1])
        ImageDraw.Draw(m).polygon([(x0 + (px - box[0]) * sx, y0 + (py - box[1]) * sy) for px, py in outline], fill=255)
        k = soft(m, blur); a = a * (1 - k) + piece * k
    lay((108, 18, 412, 392), 360, 664, -20, 340, [(126, 112), (196, 60), (200, 18), (315, 18), (320, 60), (396, 112), (398, 384), (120, 384)])
    back = crop(418, 70, 634, 384, 280, 312); m = Image.new('L', (280, 312)); ImageDraw.Draw(m).rectangle((22, 16, 258, 290), fill=255); k = soft(m, 7)
    roll = np.roll(a, w // 2, 1); roll[8:320, w // 2 - 140:w // 2 + 140] = roll[8:320, w // 2 - 140:w // 2 + 140] * (1 - k) + back * k; a = np.roll(roll, w // 2, 1)
    u = np.abs(np.arange(w) / w - .5) * 2; shade = 1 - .22 * np.exp(-((u - .46) / .13) ** 2)      # below the arms
    a = a * shade[None, :, None]; a[-26:] *= np.linspace(1, .72, 26)[:, None, None]
    keep = Image.new('L', (w, h), 255); d = ImageDraw.Draw(keep)             # the buttons keep their gold
    for x, y in [(263, y) for y in (118, 159, 200, 239, 278, 318)] + [(186, 190), (339, 190), (170, 326), (352, 326)]: d.ellipse((252 + x - 8, (y - 18) * .963 - 28, 252 + x + 8, (y - 18) * .963 - 12), fill=0)
    clothes('jacket', a, np.asarray(keep, np.float32) / 255)

    w, h = size('sleeve'); half = crop(16, 128, 106, 388, w // 2, h); clothes('sleeve', np.concatenate([half, half[:, ::-1]], 1))
    # a leg once around: the front with the patch on the knee is 2 fifths of it, the same cloth without a patch goes around
    w, h = size('leg'); fw = round(w * .4); half = crop(668, 462, 784, 716, fw, h); y0, y1 = (int((v - 462) * h / 254) for v in (570, 666))
    rear = half.copy(); m = np.zeros((h, fw), np.uint8); m[y0 + 5:y1 - 5] = 255
    k = soft(Image.fromarray(m), 5); f = np.zeros_like(rear); f[y0:y1] = crop(690, 500, 780, 560, fw, y1 - y0); rear = rear * (1 - k) + f * k
    around = np.concatenate([rear[:, ::-1], half, rear[:, ::-1]], 1); a = around[:, around.shape[1] // 2 - w // 2:][:, :w]
    patch = np.zeros((h, w), np.float32); left = w // 2 - fw // 2
    patch[y0:y1, left + int((680 - 668) / 116 * fw):left + int((758 - 668) / 116 * fw)] = 1
    grey = np.clip((a[..., 0] - a[..., 2] + 4) / 14, 0, 1) * patch; clothes('leg', a, 1 - grey)

    # the mask: outside its outline goes on with its own colour
    w, h = size('mask'); a = crop(655, 16, 861, 222, w, h); m = Image.new('L', (w, h)); q = w / 206
    half = [(0, 5), (36, 9), (72, 18), (86, 32), (97, 92), (84, 142), (66, 172), (50, 188), (16, 201), (0, 202)]
    ImageDraw.Draw(m).polygon([((103 + s * x) * q, y * q) for s, l in ((1, half), (-1, half[::-1])) for x, y in l], fill=255)
    k = soft(m, 1.2); put('mask', a * k + np.array([58, 54, 40], np.float32) * (1 - k))
    put('rubber', crop(742, 34, 772, 60, *size('rubber')) * .6)
    simple('lens', 839, 173, 904, 239); simple('grille', 725, 153, 793, 215)
    simple('tusk', 866, 262, 892, 384)
    a = crop(14, 802, 238, 960, *size('boot')); m = Image.new('L', size('boot')); q = m.size[0] / 224
    ImageDraw.Draw(m).polygon([(x * q, y * q * (m.size[1] / 158) / q) for x, y in ((126, 0), (224, 0), (224, 110), (190, 84), (140, 62))], fill=255)
    k = soft(m, 2); put('boot', a * (1 - k) + np.array([84, 64, 47], np.float32) * k)
    simple('laces', 160, 738, 240, 884); simple('sole', 250, 734, 326, 882)
    simple('ear', 716, 735, 830, 842); simple('skin', 560, 760, 620, 800)
    a = crop(520, 760, 680, 840, *size('head')); y = np.linspace(1.05, .82, a.shape[0])[:, None, None]; put('head', a * y)
    simple('hand', 795, 850, 872, 962)
    a = np.concatenate([crop(160, 588, 236, 654, 88, 96), crop(15, 588, 157, 654, 176, 96), crop(236, 588, 310, 654, 88, 96)], 1)
    red = np.clip((a[..., 0] - a[..., 2] - 40) / 30, 0, 1); red[:, :150] = red[:, -150:] = 0; clothes('band', a, 1 - red)
    clothes('top', crop(24, 428, 148, 566, *size('top'))); clothes('visor', crop(30, 658, 142, 706, *size('visor')))
    simple('pouch', 412, 423, 452, 481); simple('belt', 330, 580, 452, 615); simple('buckle', 456, 576, 506, 619)
    simple('leather', 340, 584, 380, 610); simple('egg', 453, 628, 518, 716); simple('canvas', 338, 630, 380, 676)
    a = crop(330, 582, 450, 613, SIZES['strap'][1] * K, SIZES['strap'][0] * K)
    put('strap', np.rot90(a).copy())
    put('metal', np.full((40, 40, 3), 98, np.float32) + np.linspace(34, -34, 40)[:, None, None])
    clothes('board', crop(49, 72, 76, 118, *size('board')))
    w, h = size('tab'); a = np.full((h, w, 3), 46, np.float32); m = Image.new('L', (w, h)); d = ImageDraw.Draw(m)
    d.rectangle((3, 3, w - 4, h - 4), outline=255, width=5); d.rectangle((16, h // 2 - 4, w - 17, h // 2 + 3), fill=255); k = np.asarray(m, np.float32) / 255
    put('tab', a * (1 - k[..., None]) + 118 * k[..., None], .8 * (1 - k), k)
    # not on the sheet, after the figure of the design: cartridge, wood, blade
    w, h = size('shell'); r = np.sin(np.linspace(.35, np.pi - .35, w))[None, :, None]
    a = np.zeros((h, w, 3), np.float32); v = np.linspace(0, 1, h)
    for lo, hi, c in ((0, .16, (150, 120, 78)), (.16, .22, (60, 48, 34)), (.22, .55, (108, 108, 92)), (.55, .62, (56, 50, 38)), (.62, .92, (122, 118, 98)), (.92, 1.01, (76, 66, 46))):
        a[(v >= lo) & (v < hi)] = c
    put('shell', a * (r * .9 + .15))
    w, h = size('wood'); g = np.random.default_rng(1); grain = np.repeat(g.normal(0, 7, (1, w, 1)), h, 0) + g.normal(0, 2, (h, w, 1))
    put('wood', np.clip(np.array([132, 78, 48]) + grain, 0, 255) * r)
    w, h = size('blade'); yy, xx = np.mgrid[0:h, 0:w]; e = np.minimum(np.minimum(xx, w - 1 - xx), h - 1 - yy)
    a = 96 + 26 * np.cos((xx / w - .42) * 5) + g.normal(0, 3, (h, w)); a = np.where(e < 5, 168, a); a = np.where((np.abs(xx - w / 2) < 4) & (yy < h * .5), 66, a)
    put('blade', np.stack([a, a * 1.01, a * 1.04], 2))
    here = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'assets')
    Image.fromarray(np.clip(page, 0, 255).astype(np.uint8)).save(os.path.join(here, 'sturmkeiler.png'))
    m = np.zeros((1024, 1024, 3), np.uint8); m[..., :2] = np.clip(mask * 255, 0, 255)
    x, y, w, h = (v * K for v in PLACES['sleeve']); m[y:y + h, x:x + w, 2] = m[y:y + h, x:x + w, 1]; m[y:y + h, x:x + w, 1] = 0
    m = (m // 17) * 17                      # 16 steps are enough, and pack better
    Image.fromarray(m).save(os.path.join(here, 'sturmkeiler-mask.png'))
if __name__ == '__main__': main(sys.argv[1])
