#!/usr/bin/env python3
# Pictures of the map before and after the remake, without the game: reads the player's own map files and runs the
# plugin's own code (remake_paint.c, built for this machine) on them. Not the game's renderer: light, sky and camera are
# close to it, no more. The water in them is a guess at how the game mixes its layers. The pictures show the game's graphics and do not belong into the repository.
#   python3 remake_preview.py <game folder>/Maps <out folder>
import ctypes, os, struct, subprocess, sys, tempfile
import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
PLUGIN = os.path.join(HERE, '..')


def library():
    out = os.path.join(tempfile.mkdtemp(), 'remake.so')
    subprocess.check_call(['gcc', '-O2', '-shared', '-fPIC', '-o', out, os.path.join(PLUGIN, 'remake_paint.c')])
    return ctypes.CDLL(out)


def tim(b, o):
    flags = struct.unpack_from('<I', b, o + 4)[0]
    p = o + 8
    n = struct.unpack_from('<I', b, p)[0]
    w, h = struct.unpack_from('<HH', b, p + 8)
    clut = np.array(struct.unpack_from('<%dH' % (w * h), b, p + 12))
    p += n
    n, _, _, w, h = struct.unpack_from('<IHHHH', b, p)
    data = np.frombuffer(b, np.uint8, n - 12, p + 12)
    idx = np.stack([data & 15, data >> 4], 1).reshape(h, w * 4) if flags & 7 == 0 else data.reshape(h, w * 2)
    c = clut[idx]
    rgb = np.stack([c & 31, c >> 5 & 31, c >> 10 & 31], -1) * 255 // 31
    # the game shows nothing where the highest bit is set: there its water is seen
    clear = (c == 0) | (c >= 0x8000)
    return np.dstack([rgb * ~clear[..., None], np.where(clear, 0, 255)]).astype(np.uint8), p + n


def archive(path):
    b = open(path, 'rb').read()
    first = struct.unpack_from('<I', b, 16)[0]
    out = []
    for i in range(0, first, 24):
        name = b[i:i + 16].split(b'\0')[0].decode()
        o, s = struct.unpack_from('<II', b, i + 16)
        out.append((name, b[o:o + s]))
    return out


def ground_tiles(maps):
    b = open(os.path.join(maps, 'RIDGE.PTG'), 'rb').read()
    o, out = 4, []
    for _ in range(struct.unpack_from('<I', b)[0]):
        im, o = tim(b, o)
        out.append(im)
    return out


def water_picture(one, two):
    """the two layers over a blue, roughly as the game shows them; one, two: RGBA arrays of one size"""
    base = np.array((50, 90, 120.0)) + two[..., :3] * 0.9
    al = one[..., 3:] / 255 * 0.7
    return np.clip(base + one[..., :3] * al, 0, 255).astype(np.uint8)


def over(tiles, water):
    out = []
    for t in tiles:
        n = t.shape[0]
        t = t.copy()
        hole = t[..., 3] < 128
        w = np.asarray(Image.fromarray(water).resize((n, n), Image.BILINEAR))
        t[..., :3][hole] = w[hole]
        t[..., 3] = 255
        out.append(t)
    return out


def remade_tiles(lib, tiles):
    atlas = np.array(Image.open(os.path.join(PLUGIN, 'assets', 'remake-ground.png')).convert('RGBA'))
    atlas = np.ascontiguousarray(atlas[:, :, [2, 1, 0, 3]])
    out = []
    slots = [None, None] + list(tiles)              # the game puts the two water layers first
    for number in range((len(slots) + 48) // 49):
        page = np.zeros((256, 256, 4), np.uint8)
        for i, t in enumerate(slots[number * 49:number * 49 + 49]):
            if t is None:
                continue
            r, c = divmod(i, 7)
            page[r * 34:r * 34 + 32, c * 33:c * 33 + 32] = t[:, :, [2, 1, 0, 3]]
        big = np.zeros((1024, 1024, 4), np.uint8)
        lib.remake_paint(page.ctypes.data_as(ctypes.c_void_p), atlas.ctypes.data_as(ctypes.c_void_p), number,
                         big.ctypes.data_as(ctypes.c_void_p))
        for i, t in enumerate(slots[number * 49:number * 49 + 49]):
            if t is None:
                continue
            r, c = divmod(i, 7)
            out.append(big[r * 136:r * 136 + 128, c * 132:c * 132 + 128][:, :, [2, 1, 0, 3]].copy())
    return out


class Scene:
    def __init__(self, maps, tiles, pmg, pog):
        self.tiles, self.pog = tiles, pog
        self.H = np.zeros((65, 65))
        self.L = np.zeros((65, 65))
        self.T = np.zeros((64, 64), int)
        self.R = self.T.copy()
        for i in range(256):
            by, bx = divmod(i, 16)
            o = i * 368
            for v in range(25):
                vy, vx = divmod(v, 5)
                h, l = struct.unpack_from('<hH', pmg, o + 8 + v * 4)
                self.H[by * 4 + vy, bx * 4 + vx], self.L[by * 4 + vy, bx * 4 + vx] = h, l
            for t in range(16):
                ty, tx = divmod(t, 4)
                r = pmg[o + 112 + t * 16:o + 128 + t * 16]
                self.R[by * 4 + ty, bx * 4 + tx], self.T[by * 4 + ty, bx * 4 + tx] = r[10], r[11]
        self.models = dict(archive(os.path.join(maps, 'RIDGE.MAD')))
        self.skins = [tim(d, 0)[0] for _, d in archive(os.path.join(maps, 'ridge.mtd'))]

    def quads(self):
        """(corners 4 x 3 in the order around, uv 4 x 2, picture, light 4)"""
        for r in range(64):
            for c in range(64):
                t = self.tiles[self.T[r, c]]
                v = self.R[r, c]
                if v & 1:
                    t = t[:, ::-1]
                t = np.rot90(t, -((v >> 1) & 3))
                pts, light = [], []
                for dr, dc in ((0, 0), (0, 1), (1, 1), (1, 0)):
                    pts.append(((c + dc) * 512 - 16384, self.H[r + dr, c + dc], 16384 - (r + dr) * 512))
                    light.append(self.L[r + dr, c + dc] / 255)
                n = t.shape[0]
                yield np.array(pts, float), np.array(((0, 0), (n, 0), (n, n), (0, n)), float), t, light
        for k in range(struct.unpack_from('<H', self.pog)[0]):
            rec = self.pog[2 + k * 94:96 + k * 94]
            name = rec[:16].split(b'\0')[0].decode()
            if name + '.FAC' not in self.models:
                continue
            x, y, z = struct.unpack_from('<3h', rec, 32)
            turn = struct.unpack_from('<h', rec, 42)[0] / 4096 * 2 * np.pi
            vtx = np.frombuffer(self.models[name + '.VTX'], np.int16).reshape(-1, 4)[:, :3].astype(float) * 0.5
            cs, sn = np.cos(turn), np.sin(turn)
            world = np.stack([x + vtx[:, 0] * cs + vtx[:, 2] * sn, y - vtx[:, 1], z - vtx[:, 0] * sn + vtx[:, 2] * cs], 1)
            f = self.models[name + '.FAC']
            ntri = struct.unpack_from('<I', f, 16)[0]
            o = 20 + ntri * 32
            for q in range(struct.unpack_from('<I', f, o)[0]):
                e = f[o + 4 + q * 36:o + 40 + q * 36]
                uv = np.array(struct.unpack_from('8B', e), float).reshape(4, 2)
                idx = struct.unpack_from('<4H', e, 8)
                skin = struct.unpack_from('<H', e, 24)[0]
                if max(idx) < len(world) and skin < len(self.skins):
                    yield world[list(idx)], uv, self.skins[skin], [0.95] * 4


def render(scene, eye, look, size=(1600, 900), fov=55, sky=((150, 188, 240), (214, 226, 244))):
    W, Hh = size
    mix = np.linspace(0, 1, Hh)[:, None, None]
    img = np.ones((Hh, W, 3)) * (np.array(sky[0]) * (1 - mix) + np.array(sky[1]) * mix)
    depth = np.full((Hh, W), 1e18)
    eye, look = np.array(eye, float), np.array(look, float)
    fwd = look - eye
    fwd /= np.linalg.norm(fwd)
    right = np.cross((0, 1, 0), fwd)
    right /= np.linalg.norm(right)
    up = np.cross(fwd, right)
    focal = W / 2 / np.tan(np.radians(fov) / 2)
    for pts, uv, tex, light in scene.quads():
        cam = (pts - eye) @ np.stack([right, up, fwd], 1)
        if (cam[:, 2] < 200).any():
            continue
        sx = W / 2 + focal * cam[:, 0] / cam[:, 2]
        sy = Hh / 2 - focal * cam[:, 1] / cam[:, 2]
        iz = 1 / cam[:, 2]
        for tri in ((0, 1, 2), (0, 2, 3)):
            a, b, c = tri
            x0, x1 = int(max(0, sx[list(tri)].min())), int(min(W - 1, sx[list(tri)].max() + 1))
            y0, y1 = int(max(0, sy[list(tri)].min())), int(min(Hh - 1, sy[list(tri)].max() + 1))
            area = (sx[b] - sx[a]) * (sy[c] - sy[a]) - (sx[c] - sx[a]) * (sy[b] - sy[a])
            if x0 > x1 or y0 > y1 or abs(area) < 1e-6:
                continue
            X, Y = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
            w1 = ((X - sx[a]) * (sy[c] - sy[a]) - (sx[c] - sx[a]) * (Y - sy[a])) / area
            w2 = ((sx[b] - sx[a]) * (Y - sy[a]) - (X - sx[a]) * (sy[b] - sy[a])) / area
            w0 = 1 - w1 - w2
            inside = (w0 >= -1e-6) & (w1 >= -1e-6) & (w2 >= -1e-6)
            z = w0 * iz[a] + w1 * iz[b] + w2 * iz[c]
            zz = 1 / np.where(z > 0, z, 1)
            near = inside & (zz < depth[y0:y1 + 1, x0:x1 + 1])
            if not near.any():
                continue
            u = (w0 * uv[a, 0] * iz[a] + w1 * uv[b, 0] * iz[b] + w2 * uv[c, 0] * iz[c]) * zz
            v = (w0 * uv[a, 1] * iz[a] + w1 * uv[b, 1] * iz[b] + w2 * uv[c, 1] * iz[c]) * zz
            u = np.clip(u.astype(int), 0, tex.shape[1] - 1)
            v = np.clip(v.astype(int), 0, tex.shape[0] - 1)
            texel = tex[v, u]
            solid = near & ((texel[..., 3] > 0) if tex.shape[0] < 100 else True)
            lit = w0 * light[a] + w1 * light[b] + w2 * light[c]
            region = img[y0:y1 + 1, x0:x1 + 1]
            region[solid] = texel[..., :3][solid] * lit[solid][:, None]
            depth[y0:y1 + 1, x0:x1 + 1][solid] = zz[solid]
    return Image.fromarray(np.clip(img, 0, 255).astype(np.uint8))


VIEWS = {'ueberblick': ((-4000, 14500, -23000), (0, 0, -1000)),
         'fluss': ((-9500, 4200, -12500), (-2500, 300, -3500)),
         'nah': ((-3800, 2100, -3900), (-2100, 500, -1500))}


def main():
    maps, out = sys.argv[1], sys.argv[2]
    lib = library()
    pmg = open(os.path.join(maps, 'RIDGE.PMG'), 'rb').read()
    pog = open(os.path.join(maps, 'RIDGE.POG'), 'rb').read()
    tiles = ground_tiles(maps)
    new_pmg = ctypes.create_string_buffer(pmg, len(pmg))
    new_pog = ctypes.create_string_buffer(len(pog) + 40 * 94)
    size = lib.remake_things(new_pmg, pog, len(pog), new_pog, len(new_pog))
    things = new_pog.raw[:size] if size else pog
    lib.remake_light(new_pmg, things, len(things))
    atlas = np.array(Image.open(os.path.join(PLUGIN, 'assets', 'remake-ground.png')).convert('RGBA'), float)
    new_water = water_picture(atlas[2048:, :128], atlas[2048:, 128:256])
    tims = os.path.join(maps, '..', 'Language', 'Tims')
    try:
        old = [tim(open(os.path.join(tims, n), 'rb').read(), 0)[0].astype(float) for n in ('wat01.TIM', 'wat02.tim')]
        old_water = water_picture(*old)
    except OSError:
        old_water = new_water
    before = Scene(maps, over(tiles, old_water), pmg, pog)
    after = Scene(maps, over(remade_tiles(lib, tiles), new_water), new_pmg.raw[:len(pmg)], things)
    os.makedirs(out, exist_ok=True)
    for name, (eye, look) in VIEWS.items():
        render(before, eye, look).save(os.path.join(out, name + '-alt.png'))
        render(after, eye, look).save(os.path.join(out, name + '-neu.png'))


if __name__ == '__main__':
    main()
