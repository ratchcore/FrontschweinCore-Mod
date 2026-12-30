#!/usr/bin/env python3
# The pictures of the remake of the map "Schweineruecken", all drawn here from nothing: ground materials and water.
#   python3 remake_art.py            writes ../assets/remake-ground.png
# remake-ground.png: 512 x 2176, four materials below each other (grass, rock, earth, water), each 16 variants of 128 x 128
# in a grid of 4 x 4, and below them one row with the two layers of the water (surface()). One variant covers one tile of the map. All variants of a material share their border, so that any two
# fit next to each other. The alpha channel is the height of a point, for the transitions.
import os
import numpy as np
from PIL import Image

N = 128
rng = np.random.default_rng(1999)
HERE = os.path.dirname(os.path.abspath(__file__))
ASSETS = os.path.join(HERE, '..', 'assets')


def noise(cells, seed):
    """value noise that repeats after the width of the picture, 0..1"""
    g = np.random.default_rng(seed).random((cells, cells))
    t = np.arange(N) * cells / N
    i = t.astype(int) % cells
    f = t - t.astype(int)
    f = f * f * (3 - 2 * f)
    j = (i + 1) % cells
    a = g[np.ix_(i, i)] * (1 - f)[None, :] + g[np.ix_(i, j)] * f[None, :]
    b = g[np.ix_(j, i)] * (1 - f)[None, :] + g[np.ix_(j, j)] * f[None, :]
    return a * (1 - f)[:, None] + b * f[:, None]


def fbm(seed, cells=(4, 8, 16, 32, 64), falloff=0.6):
    out, total, amp = 0, 0, 1.0
    for k, c in enumerate(cells):
        out = out + noise(c, seed * 100 + k) * amp
        total += amp
        amp *= falloff
    return out / total


def ramp(v, stops):
    xs = [s[0] for s in stops]
    return np.dstack([np.interp(v, xs, [s[1][k] for s in stops]) for k in range(3)])


def worley(seed, cells):
    """distances to the nearest and second point, and which is nearest; repeats"""
    r = np.random.default_rng(seed)
    pts = (np.stack(np.meshgrid(np.arange(cells), np.arange(cells), indexing='ij'), -1) + r.random((cells, cells, 2)) * 0.9 + 0.05) * N / cells
    pts = pts.reshape(-1, 2)
    y, x = np.mgrid[0:N, 0:N] + 0.5
    y = y + (fbm(seed + 7, (8, 16, 32)) - 0.5) * 10
    x = x + (fbm(seed + 8, (8, 16, 32)) - 0.5) * 10
    d = []
    for p in pts:
        dy = (y - p[0] + N / 2) % N - N / 2
        dx = (x - p[1] + N / 2) % N - N / 2
        d.append(np.hypot(dx, dy))
    d = np.array(d)
    order = np.argsort(d, axis=0)
    f1 = np.take_along_axis(d, order[:1], 0)[0]
    f2 = np.take_along_axis(d, order[1:2], 0)[0]
    return f1, f2, order[0]


def stamp(img, height, y, x, colour, alpha, h):
    y %= N
    x %= N
    img[y, x] = img[y, x] * (1 - alpha) + np.array(colour) * alpha
    height[y, x] = max(height[y, x], h)


def grass(seed, r):
    base = fbm(seed, (3, 6, 12, 24, 48))
    img = ramp(base, [(0.2, (40, 70, 16)), (0.45, (62, 100, 22)), (0.6, (84, 122, 28)), (0.8, (112, 142, 38))])
    height = base * 0.4
    for _ in range(1500):                                        # blades, dark at the foot, bright at the tip
        y, x = r.random() * N, r.random() * N
        ang = r.random() * 2 * np.pi
        length = 3 + r.random() * 6
        warm = r.random()
        tip = np.array((132 + 46 * warm, 172 + 20 * r.random(), 40 + 18 * warm))
        foot = np.array((42, 72, 14))
        bend = (r.random() - 0.5) * 0.25
        for k in range(int(length * 1.6)):
            t = k / (length * 1.6)
            a = ang + bend * k
            py, px = int(y + np.sin(a) * k * 0.65), int(x + np.cos(a) * k * 0.65)
            stamp(img, height, py + 1, px + 1, (24, 44, 8), 0.45, 0)          # its shadow
            stamp(img, height, py, px, foot * (1 - t) + tip * t, 0.9, 0.3 + 0.5 * t)
    for _ in range(int(r.integers(2, 9))):                       # clover
        cy, cx = r.integers(10, N - 10, 2)
        for a in range(3):
            oy, ox = int(round(2.2 * np.sin(a * 2.094))), int(round(2.2 * np.cos(a * 2.094)))
            for j in range(-1, 2):
                for i in range(-1, 2):
                    if abs(i) + abs(j) < 2:
                        stamp(img, height, cy + oy + j, cx + ox + i, (88, 150, 52) if i + j else (128, 184, 72), 0.95, 0.8)
    if r.random() < 0.45:                                        # a few flowers
        fy, fx = r.integers(20, N - 20, 2)
        petal = [(246, 242, 222), (250, 206, 60), (214, 226, 250)][int(r.integers(0, 3))]
        for _ in range(int(r.integers(2, 7))):
            y, x = int(fy + r.normal(0, 8)), int(fx + r.normal(0, 8))
            stamp(img, height, y + 2, x + 1, (20, 36, 6), 0.6, 0)
            for j, i in ((0, 1), (1, 0), (0, -1), (-1, 0)):
                stamp(img, height, y + j, x + i, petal, 0.95, 0.95)
            stamp(img, height, y, x, (232, 150, 30), 1, 1)
    return img, height


def rock(seed, r):
    f1, f2, which = worley(seed, 4)
    g1, g2, _ = worley(seed + 1, 9)
    edge = np.clip((f2 - f1) / 7, 0, 1)
    fine = np.clip((g2 - g1) / 3.5, 0, 1)
    tone = np.random.default_rng(seed).random(64)[which % 64]
    body = fbm(seed + 2, (4, 8, 16, 32, 64), 0.7)
    v = body * 0.75 + tone * 0.25
    img = ramp(v, [(0.25, (82, 78, 74)), (0.45, (116, 110, 100)), (0.6, (142, 134, 118)), (0.8, (176, 166, 144))])
    dome = np.clip(1 - f1 / 26, 0, 1)
    img *= (0.82 + 0.3 * dome)[..., None]
    img *= (0.52 + 0.48 * edge)[..., None]                       # deep cracks between the blocks
    img *= (0.86 + 0.14 * fine)[..., None]                       # fine ones across them
    rim = np.clip(1 - np.abs(f2 - f1 - 8) / 3, 0, 1) * (body > 0.45)
    img += (rim * 26)[..., None]                                 # worn edges
    moss = np.clip((fbm(seed + 3, (5, 10, 20, 40)) - 0.56) * 7, 0, 1) * (1 - edge * 0.6)
    img = img * (1 - moss[..., None] * 0.75) + ramp(fbm(seed + 4, (16, 32, 64)), [(0.3, (62, 88, 26)), (0.7, (124, 140, 48))]) * moss[..., None] * 0.75
    lichen = (noise(48, seed + 5) > 0.8) & (noise(12, seed + 6) > 0.6)
    img[lichen] = img[lichen] * 0.4 + np.array((198, 188, 120)) * 0.6
    img += (noise(64, seed + 9) - 0.5)[..., None] * 26
    height = np.clip(0.25 + 0.55 * edge + 0.2 * dome, 0, 1)
    return img, height


def earth(seed, r):
    base = fbm(seed, (3, 6, 12, 24, 48, 64), 0.7)
    img = ramp(base, [(0.25, (70, 48, 26)), (0.45, (103, 73, 38)), (0.6, (128, 94, 50)), (0.8, (158, 122, 70))])
    height = base * 0.45
    f1, f2, _ = worley(seed + 1, 6)
    crack = np.clip(1 - (f2 - f1) / 1.6, 0, 1) * (noise(6, seed + 2) > 0.55)
    img *= (1 - 0.38 * crack)[..., None]
    for _ in range(70):                                          # pebbles, lit from the middle
        cy, cx = r.random() * N, r.random() * N
        rad = 1.2 + r.random() ** 3 * 5
        tone = 0.75 + r.random() * 0.5
        colour = np.array((142, 122, 96)) * tone if r.random() < 0.7 else np.array((160, 156, 146)) * tone
        k = int(rad + 3)
        for j in range(-k, k + 1):
            for i in range(-k, k + 1):
                d = np.hypot(i * 1.0, j * 1.2) / rad
                y, x = int(cy) + j, int(cx) + i
                if d <= 1:
                    stamp(img, height, y, x, colour * (1.22 - 0.5 * d * d), 1, 0.5 + 0.5 * (1 - d * d))
                elif d <= 1.5:
                    stamp(img, height, y, x, (48, 32, 16), 0.45 * (1.5 - d) * 2, 0)
    for _ in range(90):                                          # dry straw
        y, x, a = r.random() * N, r.random() * N, r.random() * 2 * np.pi
        for k in range(int(3 + r.random() * 7)):
            stamp(img, height, int(y + np.sin(a) * k), int(x + np.cos(a) * k), (176, 148, 84), 0.65, 0.5)
    img += (noise(64, seed + 9) - 0.5)[..., None] * 24
    return img, height


def water(seed, r):
    """the bed of the river, seen through the game's water above it: dim sand and stones, nothing that looks like a surface"""
    base = fbm(seed, (3, 6, 12, 24, 48))
    img = ramp(base, [(0.3, (24, 52, 54)), (0.5, (34, 68, 66)), (0.7, (52, 86, 74))])
    f1, f2, which = worley(seed + 1, 7)
    stone = np.clip(1 - f1 / 8, 0, 1) * (np.random.default_rng(seed).random(64)[which % 64] > 0.55)
    img += (stone * 26)[..., None]
    img += (noise(64, seed + 4) - 0.5)[..., None] * 8
    return img, base * 0.3


def waves(seed, count, low, high):
    """a sea of crossing waves that repeats after the width of the picture, about -1..1"""
    r = np.random.default_rng(seed)
    y, x = np.mgrid[0:N, 0:N] / N
    y = y + (fbm(seed + 1, (4, 8, 16)) - 0.5) * 0.09
    x = x + (fbm(seed + 2, (4, 8, 16)) - 0.5) * 0.09
    out, total = 0, 0
    for _ in range(count):
        while True:
            kx, ky = r.integers(-high, high + 1, 2)
            if low <= np.hypot(kx, ky) <= high:
                break
        amp = 1 / np.hypot(kx, ky)
        out = out + amp * np.sin(2 * np.pi * (kx * x + ky * y) + r.random() * 7)
        total += amp * amp
    return out / np.sqrt(total) * 0.7


def surface():
    """the two pictures the game lays over its water (Language/Tims/wat01 and wat02), grey as they are there: a layer of
    glints with holes, and the swell below it"""
    swell = waves(31, 22, 2, 7)
    ripple = waves(32, 40, 7, 18)
    crest = np.clip(1 - np.abs(ripple) * 2.2, 0, 1) ** 2
    calm = np.clip(30 + swell * 24 + crest * 22 + ripple * 6, 0, 120)
    lines = np.clip(1 - np.abs(waves(33, 30, 5, 12)) * 4.5, 0, 1) * np.clip(waves(34, 12, 2, 5) + 0.35, 0, 1)
    sparks = np.clip(waves(35, 60, 14, 30) - 0.95, 0, 1) * 2 * np.clip(swell + 0.4, 0, 1)
    glint = np.clip(lines * 105 + sparks * 230, 0, 235)
    tint = np.array((0.88, 0.97, 1.0))
    one = np.dstack([glint[..., None] * tint, np.where(glint > 14, np.clip(glint * 2.4, 0, 255), 0)])
    two = np.dstack([calm[..., None] * tint, np.full((N, N), 255)])
    row = np.zeros((N, 512, 4))
    row[:, :N], row[:, N:2 * N] = one, two
    return row.astype(np.uint8)


def frame_window(inner=18):
    y, x = np.mgrid[0:N, 0:N]
    d = np.minimum(np.minimum(x, N - 1 - x), np.minimum(y, N - 1 - y))
    w = np.clip((d - 1) / inner, 0, 1)
    return w * w * (3 - 2 * w)


def material(make, seed):
    common, common_h = make(seed, np.random.default_rng(seed))
    w = frame_window()
    mean = common.reshape(-1, 3).mean(0)
    out = []
    for k in range(16):
        img, h = make(seed + 10 + k, np.random.default_rng(seed + 10 + k))
        img = img + (mean - img.reshape(-1, 3).mean(0))           # no variant stands out by its tone
        mix = common * (1 - w[..., None]) + img * w[..., None]
        out.append(np.dstack([np.clip(mix, 0, 255), np.clip((common_h * (1 - w) + h * w) * 255, 1, 255)]).astype(np.uint8))
    return np.vstack([np.hstack(out[i * 4:i * 4 + 4]) for i in range(4)])


def main():
    sheet = np.vstack([material(f, s) for f, s in ((grass, 100), (rock, 200), (earth, 300), (water, 400))] + [surface()])
    Image.fromarray(sheet, 'RGBA').save(os.path.join(ASSETS, 'remake-ground.png'), optimize=True)

if __name__ == '__main__':
    main()
