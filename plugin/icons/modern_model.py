"""The modern look of the nine classes: what they wear in 3D (../modern_model.h) and their common texture page
(../assets/modern.png and modern-mask.png; in the mask red is the team's cloth, green the team's gear).
Run: python3 modern_model.py <game>/Chars/british.mad; needs Pillow and numpy. The game's figures are only measured to
place the parts; none of their points or pictures end up in the results."""
import os, struct, sys
import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
REST = np.array([(0,0,0),(0,-21,1),(6,-198,3),(-3,-122,89),(0,-122,199),(-3,-122,310),(-2,-122,-86),(-3,-122,-193),
                 (-2,-122,-303),(2,44,58),(2,120,56),(-2,233,56),(2,44,-55),(2,120,-50),(-2,233,-50)], float)

# ---- the page: name -> place and size in units of 1/256 page ----
BOX = dict(body=(0,0,256,80), sleeve=(0,80,64,64), leg=(64,80,96,64), boot=(160,80,48,48), bootk=(208,80,48,48),
    skin=(0,144,64,48), hand=(64,144,32,32), ear=(96,144,32,32), vest=(128,144,64,48), vestk=(192,144,64,48),
    pouch=(0,192,32,32), strap=(32,192,32,32), black=(64,192,32,32), helmet=(96,192,48,32), boonie=(144,192,48,32),
    scarf=(192,192,32,32), gold=(224,192,16,16), red=(240,192,16,16), white=(224,208,16,16), cross=(240,208,16,16),
    radio=(0,224,16,16), lens=(16,224,16,16), leather=(32,224,16,16), sole=(48,224,16,16), nose=(64,224,32,32),
    nostril=(96,224,16,16), coat=(112,224,48,32), trous=(160,224,32,32), pack=(192,224,32,32), helmetk=(224,224,32,32),
    brown=(0,240,48,16), dark=(48,240,16,16), ghillie=(160,128,96,16))

rng = np.random.default_rng(11)
def noise(w, h, cell):                       # smooth noise that repeats from left to right
    gw, gh = max(2, w // cell), max(2, h // cell) + 1
    g = rng.random((gh, gw)).astype(np.float32)
    g = np.concatenate([g, g[:, :1]], 1)
    x = np.arange(w) * gw / w; y = np.arange(h) * (gh - 1) / h
    ix, iy = x.astype(int), y.astype(int); fx, fy = x - ix, (y - iy)[:, None]
    a = g[iy][:, ix] * (1 - fx) + g[iy][:, ix + 1] * fx
    b = g[iy + 1][:, ix] * (1 - fx) + g[iy + 1][:, ix + 1] * fx
    return a * (1 - fy) + b * fy

def sheet():
    page = np.zeros((1024, 1024, 3), np.float32); mask = np.zeros((1024, 1024, 2), np.float32)
    def put(name, colour, cloth=0, gear=0):
        x, y, w, h = (v * 4 for v in BOX[name])
        page[y:y+h, x:x+w] = colour; mask[y:y+h, x:x+w, 0] = cloth; mask[y:y+h, x:x+w, 1] = gear
    def size(name): return BOX[name][2] * 4, BOX[name][3] * 4
    def flat(name, rgb, grain=.12, coarse=.12, cell=3):
        w, h = size(name)
        k = 1 + grain * (noise(w, h, cell) - .5) + coarse * (noise(w, h, 28) - .5)
        return np.array(rgb, np.float32) * k[..., None]
    def grey(name, level=128, grain=.16): return flat(name, (level,)*3, grain)
    def camo(name, shade_top=True):          # three tones of the team's colour, told by their brightness
        w, h = size(name)
        a = noise(w, h, 40) + .35 * (noise(w, h, 9) - .5); b = noise(w, h, 32) + .35 * (noise(w, h, 7) - .5)
        v = np.full((h, w), 128, np.float32)
        v[a > .62] = 90; v[(b > .66) & (a <= .62)] = 172; v[noise(w, h, 22) > .76] = 70
        v *= 1 + .16 * (noise(w, h, 3) - .5) + .12 * (noise(w, h, 30) - .5)
        yy, xx = np.mgrid[0:h, 0:w]
        v *= 1 - .08 * np.maximum((yy % 10 < 1), (xx % 10 < 1))
        return v
    def creases(v, at, strength=.22):
        h, w = v.shape; wav = 34 * noise(w, h, 40)
        yy = np.arange(h)[:, None] + wav
        for c, r in at:
            near = np.exp(-((np.arange(h)[:, None] - c * h) / (r * h)) ** 2)
            v = v * (1 + strength * near * np.sin(yy / 6.5) * np.clip(noise(w, h, 20) * 2.6 - .6, 0, 1))
        return v
    def cloth_put(name, v): put(name, np.repeat(v[..., None], 3, 2), 1, 0)
    def fall(v, top=0, bottom=0, side=0):    # painted shade towards edges
        h, w = v.shape
        y = np.linspace(0, 1, h)[:, None]
        return v * (1 - top * np.clip(1 - y * 4, 0, 1)) * (1 - bottom * np.clip(y * 4 - 3, 0, 1))

    v = creases(camo('body'), ((.82, .12), (.55, .08)))
    w, h = size('body')
    v[:, w//2-3:w//2+3] *= .55; v[:, w//2-9:w//2+9] *= .9          # zip
    for x in (w//4, 3*w//4): v[:, x-2:x+2] *= .68                   # side seams
    cloth_put('body', fall(v, .25, .3))
    v = creases(camo('sleeve'), ((.45, .12), (.12, .1)))
    h = v.shape[0]; v[int(h*.9):] = 74; v[int(h*.87):int(h*.9)] *= .6
    cloth_put('sleeve', fall(v, .2, .1))
    v = creases(camo('leg'), ((.55, .1), (.9, .12)))
    v[:, v.shape[1]//4-2:v.shape[1]//4+2] *= .7
    cloth_put('leg', fall(v, .3, .2))

    def boot(name, rgb):
        a = flat(name, rgb, .2, .25); w, h = size(name)
        a[:int(h*.12)] *= .55                                        # collar
        for i in range(5):                                           # laces, in front (middle of the box)
            y = int(h * (.22 + .1 * i))
            a[y-3:y+3, w//2-22:w//2+22] = np.array(rgb, np.float32) * 1.9
            a[y+3:y+7, w//2-22:w//2+22] *= .5
        a[int(h*.78):int(h*.8)] *= 1.7; a[int(h*.8):] *= .7          # welt
        put(name, a)
    boot('boot', (88, 44, 10)); boot('bootk', (34, 30, 26))

    s = flat('skin', (224, 181, 134), .09, .10)
    w, h = size('skin')
    blush = np.exp(-(((np.arange(w)[None] - w*.5) / (w*.18))**2 + ((np.arange(h)[:, None] - h*.62) / (h*.16))**2))
    s = s + (np.array((222, 132, 112), np.float32) - s) * (.45 * blush)[..., None]
    s *= (1 - .18 * np.clip(np.linspace(-3, 1, h), 0, 1))[:, None, None]
    put('skin', s)
    put('hand', flat('hand', (222, 180, 131), .09, .1))
    e = flat('ear', (196, 128, 100), .08, .1); e *= np.linspace(.7, 1.15, e.shape[0])[:, None, None]; put('ear', e)

    def molle(name, v):
        w, h = size(name)
        for y in range(int(h*.3), h - 12, 26):
            v[y:y+12] *= 1.18; v[y+12:y+15] *= .55
            for x in range(0, w, 22): v[y:y+12, x:x+2] *= .55
        v[int(h*.08):int(h*.22), int(w*.3):int(w*.7)] *= .5          # name panel
        v[:4] *= .5; v[-4:] *= .5
        return v
    put('vest', np.repeat(molle('vest', grey('vest', 112)[..., 0])[..., None], 3, 2), 0, 1)
    put('vestk', molle('vestk', flat('vestk', (42, 40, 32), .2, .15)[..., 0])[..., None] * np.array((1, .96, .84), np.float32))
    def gear(name, level, draw):
        v = grey(name, level)[..., 0]; draw(v, *size(name)); put(name, np.repeat(v[..., None], 3, 2), 0, 1)
    def flap(v, w, h): v[int(h*.3):int(h*.34)] *= .5; v[int(h*.24):int(h*.4), w//2-6:w//2+6] *= .4; v[:3] *= .6; v[-3:] *= .6
    gear('pouch', 104, flap)
    def weave(v, w, h):
        for x in range(0, w, 12): v[:, x:x+5] *= .82
    gear('strap', 100, weave)
    def pk(v, w, h):                            # canvas with a lid, a front pocket and two straps with buckles
        lid = int(h*.36)
        v[:lid] *= 1.14; v[lid:lid+6] *= .45; v[lid+6:lid+14] *= .75
        v[int(h*.56):int(h*.92), int(w*.2):int(w*.8)] *= 1.1
        v[int(h*.56):int(h*.56)+4, int(w*.2):int(w*.8)] *= .5; v[int(h*.92):int(h*.92)+4, int(w*.2):int(w*.8)] *= .6
        for x in (.26, .66):
            a = int(w*x); v[:int(h*.64), a:a+int(w*.08)] *= .6
            v[lid-6:lid+12, a-2:a+int(w*.08)+2] = 46; v[lid-1:lid+6, a+3:a+int(w*.08)-3] = 150
        v[:4] *= .55; v[-6:] *= .55; v[:, :4] *= .6; v[:, -4:] *= .6
    cv = grey('pack', 92, .22)[..., 0]; pk(cv, *size('pack')); put('pack', np.repeat(cv[..., None], 3, 2), 1, 0)
    def net(v, w, h):
        yy, xx = np.mgrid[0:h, 0:w]; v *= .68 + .5 * (((xx + yy) % 14 < 4) | ((xx - yy) % 14 < 4))
    gear('scarf', 112, net)

    put('black', flat('black', (32, 30, 24), .25, .2))
    gw, gh = size('ghillie'); g_ = flat('ghillie', (84, 92, 36), .5, .4)         # leaves: olive with brown and dry ones
    g_[noise(gw, gh, 9) > .62] = (96, 68, 30); g_[noise(gw, gh, 7) > .72] = (150, 134, 62)
    put('ghillie', g_ * (1 + .5 * (noise(gw, gh, 3) - .5))[..., None])
    w, h = size('helmet'); hv = grey('helmet', 118, .14)[..., 0]; hv[noise(w, h, 4) > .78] *= 1.35
    hv[int(h*.62):int(h*.74)] *= .62
    put('helmet', np.repeat(hv[..., None], 3, 2), 1, 0)
    hk = flat('helmetk', (36, 34, 28), .2, .2); hk[int(hk.shape[0]*.62):int(hk.shape[0]*.74)] *= .6; put('helmetk', hk)
    cloth_put('boonie', camo('boonie'))
    cloth_put('coat', fall(flat('coat', (104,)*3, .18, .14)[..., 0], .15, .25))
    put('trous', flat('trous', (150, 126, 58), .16, .12))
    put('brown', flat('brown', (96, 48, 12), .25, .3))
    put('gold', flat('gold', (218, 170, 50), .35, .2, 4)); put('red', flat('red', (152, 24, 10), .2, .1))
    put('white', flat('white', (226, 222, 210), .08, .05))
    c = flat('cross', (232, 228, 218), .05, .03); n = c.shape[0]
    c[n//8:7*n//8, 3*n//8:5*n//8] = (176, 20, 12); c[3*n//8:5*n//8, n//8:7*n//8] = (176, 20, 12); put('cross', c)
    r = flat('radio', (46, 44, 28), .1, .1); r[::9] *= .6; put('radio', r)
    l = flat('lens', (30, 52, 58), .05, .05); n = l.shape[0]
    for i in range(n): l[i, max(0, n//2 - i//2):max(0, n//2 - i//2 + 8)] = (150, 200, 210)
    put('lens', l)
    put('leather', flat('leather', (110, 62, 20), .25, .25)); put('sole', flat('sole', (36, 26, 18), .5, .2))
    put('dark', flat('dark', (20, 16, 8), .1, .1))
    n_ = flat('nose', (220, 150, 122), .08, .08); n_ *= np.linspace(1.12, .82, n_.shape[0])[:, None, None]; put('nose', n_)
    put('nostril', flat('nostril', (60, 24, 16), .1, .1))

    here = os.path.join(HERE, '..', 'assets')
    Image.fromarray(np.clip(page, 0, 255).astype(np.uint8), 'RGB').save(os.path.join(here, 'modern.png'), optimize=True)
    m = np.zeros((1024, 1024, 3), np.uint8); m[..., :2] = (mask * 255).astype(np.uint8)
    Image.fromarray(m, 'RGB').save(os.path.join(here, 'modern-mask.png'), optimize=True)

# ---- the parts ----
class Figure:
    """A game figure, for measuring, and the parts put on it: each (points[(pos, bone, normal)], triangles[(3 points, 3 uv)])"""
    def __init__(self, mad, name):
        d = open(mad, 'rb').read(); files = {}; o = 0; first = 1 << 30
        while o < first:
            n = d[o:o+16].split(b'\0')[0].decode('latin1'); off, sz = struct.unpack_from('<II', d, o+16)
            first = min(first, off); files[n] = d[off:off+sz]; o += 24
        v = np.frombuffer(files[name + '.VTX'], '<i2').reshape(-1, 4)
        self.bone = v[:, 3].astype(int); self.pos = v[:, :3].astype(float) + REST[self.bone]
        f = files[name + '.FAC']; o = 16; self.faces = []
        for n, size in ((3, 32), (4, 36)):
            count = struct.unpack_from('<I', f, o)[0]; o += 4
            for i in range(count):
                r = f[o:o+size]; o += size
                self.faces.append((np.frombuffer(r, '<u2', n, 2*n).astype(int), struct.unpack_from('<I', r, size-12)[0]))
        self.points = []; self.tris = []
    def front(self, y, z, sign=1):           # how far the torso reaches to the front at (y, z)
        best = None
        for vi, tile in self.faces:
            if not all(self.bone[i] in (0, 1) for i in vi): continue
            for t in ((0,1,2), (0,2,3))[:len(vi)-2]:
                a, b, c = self.pos[vi[list(t)]]
                d = (b[2]-c[2])*(a[1]-c[1]) + (c[1]-b[1])*(a[2]-c[2])
                if abs(d) < 1e-6: continue
                l0 = ((b[2]-c[2])*(y-c[1]) + (c[1]-b[1])*(z-c[2])) / d; l1 = ((c[2]-a[2])*(y-c[1]) + (a[1]-c[1])*(z-c[2])) / d
                if min(l0, l1, 1-l0-l1) >= -.02:
                    x = l0*a[0] + l1*b[0] + (1-l0-l1)*c[0]
                    if best is None or x*sign > best*sign: best = x
        return 90.0*sign if best is None else best
    def leg(self, bones, y, pad=0):          # middle and radii of a leg at height y
        q = self.pos[np.isin(self.bone, bones) & (np.abs(self.pos[:, 1]-y) < 30)]
        lo, hi = q.min(0), q.max(0)
        return (lo[0]+hi[0])/2, (lo[2]+hi[2])/2, (hi[0]-lo[0])/2+pad, (hi[2]-lo[2])/2+pad
    def grid(self, rows, box, bone, closed=False, center=None, both=False):
        a = np.asarray(rows, float); r, c, _ = a.shape; nm = np.zeros_like(a)
        for i in range(r):
            for j in range(c):
                du = a[min(i+1, r-1), j] - a[max(i-1, 0), j]
                dv = a[i, (j+1) % c if closed else min(j+1, c-1)] - a[i, (j-1) % c if closed else max(j-1, 0)]
                v = np.cross(du, dv); v /= np.linalg.norm(v) + 1e-9
                if center is not None and v @ (a[i, j] - center) < 0: v = -v
                if np.linalg.norm(v) < .5: v = a[i, j] - (center if center is not None else 0); v = v / (np.linalg.norm(v) + 1e-9)
                nm[i, j] = v
        base = len(self.points)
        self.points += [(a[i, j], bone, nm[i, j]) for i in range(r) for j in range(c)]
        x, y, w, h = BOX[box]; cols = c if closed else c - 1
        def uv(i, j):                         # inside the box, a unit away from its edges
            return (int(round(x + 1 + (w-3) * j / cols)), int(round(y + 1 + (h-3) * i / (r-1))))
        for i in range(r-1):
            for j in range(cols):
                k = (j+1) % c
                q = [(i*c+j, uv(i, j)), (i*c+k, uv(i, j+1)), ((i+1)*c+k, uv(i+1, j+1)), ((i+1)*c+j, uv(i+1, j))]
                for t in ((0, 1, 2), (0, 2, 3)):
                    p = [a.reshape(-1, 3)[q[n][0]] for n in t]
                    turn = np.cross(p[1]-p[0], p[2]-p[0])
                    if np.linalg.norm(turn) < .5: continue
                    ids, at = [base + q[n][0] for n in t], [q[n][1] for n in t]
                    # in battle the game draws one side of a face only: its corners go around as in the game's own
                    if turn @ sum(nm.reshape(-1, 3)[q[n][0]] for n in t) > 0: ids[1:], at[1:] = ids[:0:-1], at[:0:-1]
                    self.tris.append((ids, at))
                    if both: self.tris.append((ids[::-1], at[::-1]))      # thin things are seen from below too
    def tube(self, path, r, box, bone, k=6, taper=0):
        path = np.array(path, float); rings = []
        for i, q in enumerate(path):
            t = path[min(i+1, len(path)-1)] - path[max(i-1, 0)]; t /= np.linalg.norm(t)
            u = np.cross(t, [0, 1, .013]); u /= np.linalg.norm(u); v = np.cross(t, u)
            rr = r * (1 - taper * i / len(path))
            rings.append([q + rr*(np.cos(a)*u + np.sin(a)*v) for a in np.linspace(0, 2*np.pi, k, endpoint=False)])
        n = len(self.points)
        self.grid(rings, box, bone, True, path.mean(0))
        for i in range(len(path)):            # normals from the middle of each ring
            for j in range(k):
                p, b, _ = self.points[n + i*k + j]; d = p - path[i]; self.points[n + i*k + j] = (p, b, d / (np.linalg.norm(d)+1e-9))
    def ell(self, c, r, box, bone, nu=10, nv=6):
        c = np.array(c, float); r = np.array(r, float)
        self.grid([[c + r*np.array([np.sin(e), np.cos(e)*np.cos(t), np.cos(e)*np.sin(t)]) for t in np.linspace(0, 2*np.pi, nu, endpoint=False)]
                   for e in np.linspace(-1.5, 1.5, nv)], box, bone, True, c)
    def rbox(self, c, hx, hy, hz, box, bone, nu=8, nv=4):
        c = np.array(c, float); f = lambda a: np.sign(a)*np.abs(a)**.45
        ts = np.linspace(0, 2*np.pi, nu, endpoint=False) + np.pi/nu
        rows = [[c + np.array([hx*f(np.cos(e)*np.cos(t)), hy*f(np.sin(e)), hz*f(np.cos(e)*np.sin(t))]) for t in ts]
                for e in (-1.5, -.75, .75, 1.5)]
        self.grid(rows, box, bone, True, c)
    def band_leg(self, bones, y, half, box, pad=2):
        cx, cz, rx, rz = self.leg(bones, y, pad)
        self.grid([[(cx+rx*np.cos(t), y+d, cz+rz*np.sin(t)) for t in np.linspace(0, 2*np.pi, 14, endpoint=False)] for d in (-half, half)],
                  box, bones[0], True, np.array([cx, y, cz]))

def ring(c, rx, rz, dy, n=20, tilt=0, dx=0):
    return [c + np.array([dx + rx*np.cos(a), dy - tilt*np.cos(a), rz*np.sin(a)]) for a in np.linspace(0, 2*np.pi, n, endpoint=False)]

# ---- what all heads and feet get ----
def snout(f):
    base = np.array([190., -243, 0])
    f.grid([ring_x(base, dx, ry, rz) for dx, ry, rz in ((-6,36,42), (14,33,39), (32,30,36), (40,24,30), (42,13,17), (42.5,.5,.5))], 'nose', 2, True, base + [8, 0, 0])
    for s in (-1, 1):
        c = base + np.array([43.2, 0, s*13])
        f.grid([[c + np.array([0, k*11*np.sin(t), k*6.5*np.cos(t)]) for t in np.linspace(0, 2*np.pi, 10, endpoint=False)] for k in (1, .5, .05)], 'nostril', 2, True, c - [30, 0, 0])
def ring_x(base, dx, ry, rz):
    return [base + np.array([dx, ry*np.sin(t), rz*np.cos(t)]) for t in np.linspace(0, 2*np.pi, 16, endpoint=False)]
def brows(f):
    for s in (-1, 1):
        f.tube([(172 - abs(k)*9, -304 - k*s*6, s*47 + k*25) for k in np.linspace(-1, 1, 5)], 6.5, 'brown', 2, 6)
def soles(f):
    for bone in (11, 14):
        foot = f.pos[(f.bone == bone) & (f.pos[:, 1] > 240)]; lo, hi = foot.min(0), foot.max(0); c = (lo+hi)/2
        r = lambda y, g: [(c[0]+((hi[0]-lo[0])/2+g)*np.sign(np.cos(t))*abs(np.cos(t))**.7, y, c[2]+((hi[2]-lo[2])/2+g)*np.sign(np.sin(t))*abs(np.sin(t))**.7)
                          for t in np.linspace(0, 2*np.pi, 16, endpoint=False)]
        f.grid([r(252, 1), r(256, 7), r(268, 7), r(272, 1), r(272, -25)], 'sole', bone, True, np.array([c[0], 260, c[2]]))

# ---- gear ----
HC = np.array([78., -313, 0])
def helm(phi, el, s=1.0):
    ce, se = np.cos(el), np.sin(el)
    p = HC + s*np.array([112*np.cos(phi)*ce**.8, -84*se**.85, 93*np.sin(phi)*ce**.8])
    p[1] += np.interp(np.cos(phi), [-1, 0, 1], [24, -4, -6])*(1-se)**2
    return p
def helmet(f, box='helmet', rim='dark', strap='strap'):
    ph = np.linspace(0, 2*np.pi, 20, endpoint=False)
    f.grid([[helm(a, e) for a in ph] for e in np.linspace(0, 1.55, 7)], box, 2, True, HC)
    f.grid([[helm(a, 0) + [0, dy, 0] + np.array([np.cos(a), 0, np.sin(a)])*o for a in ph] for dy, o in ((-6,1), (-1,7), (8,0))], rim, 2, True, HC)
    for s in (-1, 1):
        path = [(60,-302,s*91), (90,-222,s*86), (134,-168,s*54), (154,-158,0)]
        f.grid([[np.array(q, float)+[0,-5,0] for q in path], [np.array(q, float)+[0,5,0] for q in path]], strap, 2, False, np.array([80, -240, 0]), both=True)
def onhelm(phi, el, lift):
    p = helm(phi, el); d = p - HC
    return p + d/np.linalg.norm(d)*lift
def goggles(f):
    ph = np.linspace(0, 2*np.pi, 20, endpoint=False)
    f.grid([[onhelm(a, e, 6) for a in ph] for e in (.38, .56)], 'dark', 2, True, HC)
    for c0 in (-.34, .34):
        for box, rf, re, lift in (('dark', .33, .22, 9), ('lens', .25, .15, 13)):
            f.grid([[onhelm(c0+rf*k*np.cos(t), .50+re*k*np.sin(t), lift+(1-k*k)*5) for t in np.linspace(0, 2*np.pi, 10, endpoint=False)]
                    for k in (.03, .6, 1.0)], box, 2, True, HC)
def kneepads(f, box='pouch', strap='strap'):
    for bones, zc in (((9, 10), 57), ((12, 13), -57)):
        rows = []
        for y, w in ((112,20), (124,30), (145,33), (166,29), (180,18)):
            q = f.pos[np.isin(f.bone, bones) & (np.abs(f.pos[:, 1]-y) < 30)]; fx = q[:, 0].max() if len(q) else 75
            rows.append([(fx+10-16*t*t, y, zc+t*w) for t in np.linspace(-1, 1, 5)])
        f.grid(rows, box, bones[0], False, np.array([0, 145, zc]))
        for y in (126, 166): f.band_leg(bones, y, 4, strap)
def pouches(f, box, y0=-90, y1=-36, depth=24, lift=10):
    for z0 in (-56, -18, 20):
        x = max(f.front((y0+y1)/2, z0+4), f.front((y0+y1)/2, z0+32)) + lift
        f.rbox((x + depth/2 - 2, (y0+y1)/2, z0+18), depth/2, (y1-y0)/2, 16, box, 1)
def shoulders(f, box, z=62, lift=13):
    for s in (-1, 1):
        path = [(f.front(y, s*z)+lift, y, s*z) for y in (-100, -130, -156)] + [(40,-176,s*(z+4)), (-45,-176,s*(z+4)), (-90,-150,s*z)]
        f.grid([[np.array(q)+[0,0,-13] for q in path], [np.array(q)+[0,-3,0] for q in path], [np.array(q)+[0,0,13] for q in path]], box, 1, False, np.array([0, -90, s*z]), both=True)
def radio(f, y=-112, z=-72, lift=10):
    x = f.front(y, z) + lift
    f.rbox((x+10, y, z), 12, 26, 17, 'radio', 1)
    f.tube([(x+9-t*22, y-26-t*150, z-4-t*14) for t in np.linspace(0, 1, 5)], 4, 'dark', 1, 5)
def canteen(f, box='pouch'):
    q = f.pos[np.isin(f.bone, (0, 1)) & (np.abs(f.pos[:, 0]) < 30) & (np.abs(f.pos[:, 1]+12) < 25)]
    f.ell((0, -12, q[:, 2].min()-12), (33, 26, 17), box, 1, 12, 7)
    f.rbox((5, -18, q[:, 2].max()+8), 30, 28, 15, 'pouch', 1)
def collar(f, box, r=(82, 80)):
    a = np.linspace(0, 2*np.pi, 18, endpoint=False)
    f.grid([[(14+rx*np.cos(t), y+10*np.cos(t), rz*np.sin(t)) for t in a] for y, rx, rz in ((-160, r[0], r[1]), (-178, r[0]-10, r[1]-6), (-192, r[0]-14, r[1]-10))], box, 1, True, np.array([14, -175, 0]))
def peaked_cap(f, band, top):
    C = np.array([74., -322, 0])
    f.grid([ring(C, 100, 88, 4), ring(C, 101, 89, -30)], band, 2, True, C + [0,-14,0])
    for dy in (-2, -24): f.grid([ring(C, 103, 91, dy), ring(C, 103, 91, dy-5)], 'gold', 2, True, C + [0, dy, 0])
    f.grid([ring(C,102,90,-29), ring(C,126,114,-52,tilt=14,dx=6), ring(C,120,108,-70,tilt=16,dx=6), ring(C,84,76,-76,tilt=12,dx=4), ring(C,1,1,-78,dx=8)], top, 2, True, C + [0,-40,0])
    f.grid([[C + np.array([r*np.cos(a), 8+(r-98)*.42, .88*r*np.sin(a)]) for a in np.linspace(-1.15, 1.15, 11)] for r in (98, 122, 146)], 'dark', 2, False, C + [0,200,0], both=True)
    f.ell((C[0]+108, -372, 0), (6, 15, 15), 'gold', 2, 8, 5)
def medals(f, lift=6):
    for i, z in enumerate((42, 62, 82)):
        x = f.front(-122, z) + lift
        f.rbox((x, -132, z), 4, 11, 8, ['red', 'gold', 'red'][i], 1); f.ell((x+2, -113, z), (4, 9, 9), 'gold', 1, 8, 5)
def buttons(f, lift=3):
    for z in (-24, 30):
        for y in (-142, -112, -82, -52): f.ell((f.front(y, z)+lift, y, z), (5, 7, 7), 'gold', 1, 6, 4)
def cross_belt(f, lift=6):
    path = [(f.front(y, z)+lift, y, z) for y, z in zip(np.linspace(-158, -40, 8), np.linspace(-72, 62, 8))]
    f.grid([[np.array(q)+[0,-10,4] for q in path], [np.array(q)+[2,0,0] for q in path], [np.array(q)+[0,10,-4] for q in path]], 'leather', 1, False, np.array([0,-100,0]), both=True)
    x = f.front(-34, 0) + lift + 8
    f.rbox((x, -34, 0), 6, 19, 24, 'gold', 0)
    f.rbox((12, 4, -134), 24, 34, 14, 'leather', 0)

# every class has its own head, chest and back, so that they are told apart from any side
def pack_top(f):                              # how far back and up the backpack reaches
    q = f.pos[np.isin(f.bone, (0, 1)) & (f.pos[:, 1] < -40)]
    return float(q[:, 0].min()), float(q[:, 1].min())
def bedroll(f, box, y=-182):
    x, _ = pack_top(f)
    f.tube([(x+16, y, z) for z in np.linspace(-78, 78, 5)], 22, box, 1, 9)
    for z in (-42, 42): f.tube([(x+16, y, z-7), (x+16, y, z+7)], 25, 'leather', 1, 9)
def cloak(f, box, top=58, bottom=104, down=52):     # hangs from the shoulders, behind the backpack
    x, _ = pack_top(f)
    rows = []
    for k in np.linspace(0, 1, 7):
        y = -176 + (down + 176)*k; half = top + (bottom - top)*k
        back = x - 6 - 30*k if k > .1 else x + 12
        rows.append([(back + 30*t*t + 5*np.sin(5*t+k*4)*k, y + (12*np.cos(9*t) if k == 1 else 0), half*t) for t in np.linspace(-1, 1, 9)])
    f.grid(rows, box, 1, False, np.array([60, -60, 0]), both=True)
def leaves(f, rows, seed):                    # tufts hanging over a cape: olive, brown and a few in the team's colour
    r = np.random.default_rng(seed)
    for y, half, back, n in rows:
        for t in np.linspace(-1, 1, n):
            z = half*t + r.uniform(-9, 9); x = back + 30*t*t - 7; h = r.uniform(34, 52); w = r.uniform(12, 19); lean = r.uniform(-18, 18)
            box = 'boonie' if r.random() < .2 else 'ghillie'
            f.grid([[(x, y, z-w), (x, y, z+w)], [(x - r.uniform(8, 22), y+h, z+lean-1.5), (x - 12, y+h, z+lean+1.5)]], box, 1, False, np.array([60, y, z]), both=True)
def satchel(f, box, lid, strap):              # a backpack of one's own, over what the game has there
    x, _ = pack_top(f)
    f.rbox((x-12, -102, 0), 24, 54, 56, box, 1)
    f.rbox((x-20, -140, 0), 22, 18, 60, lid, 1)
    for z in (-30, 30):
        f.tube([(x-38, -154, z), (x-45, -130, z), (x-39, -58, z)], 7, strap, 1, 5)
        f.ell((x-46, -116, z), (5, 9, 9), 'gold', 1, 6, 4)
def big_shoulders(f, box, rim):
    for s, bone in ((1, 3), (-1, 6)):
        f.ell((2, -148, s*128), (58, 34, 46), box, bone, 12, 7)
        f.tube([(2+50*np.sin(t), -136+6*np.cos(t), s*(128+40*np.cos(t))) for t in np.linspace(-1.5, 1.5, 7)], 6, rim, bone, 6)

def grunt(f):
    helmet(f); goggles(f); kneepads(f); pouches(f, 'pouch'); shoulders(f, 'strap'); radio(f); canteen(f); collar(f, 'body')
    bedroll(f, 'pouch')
def heavy(f):
    helmet(f, 'helmetk', 'dark', 'dark')
    ph = np.linspace(0, 2*np.pi, 20, endpoint=False)
    f.grid([[onhelm(a, e, 3) for a in ph] for e in (.30, .50)], 'coat', 2, True, HC)      # the team's band
    f.grid([[onhelm(a, e, 9) for a in np.linspace(-.75, .75, 9)] for e in (.02, .26)], 'radio', 2, False, HC, both=True)   # visor shield
    big_shoulders(f, 'helmetk', 'gold'); collar(f, 'black', (88, 86))
    for s in (-1, 1):                         # two belts of rounds across the chest
        path = [(f.front(y, z)+24, y, z) for y, z in zip(np.linspace(-158, -70, 7), np.linspace(s*76, -s*36, 7))]
        f.tube(path, 9, 'leather', 1, 5)
        for a, b in zip(path, path[1:]):
            f.tube([(np.array(a)+b)/2 + [7, -14, 0], (np.array(a)+b)/2 + [7, 14, 0]], 6, 'gold', 1, 5)
    x, _ = pack_top(f)
    for z in (-58, 58):                       # two rockets on the back
        f.tube([(x-10, -20, z), (x-18, -215, z*1.25)], 24, 'radio', 1, 9)
        f.ell((x-19, -232, z*1.27), (22, 30, 22), 'red', 1, 9, 6)
    kneepads(f, 'black', 'gold')
def sapper(f):
    helmet(f, 'gold', 'gold', 'dark')                 # a miner's yellow hard hat with a lamp
    x = float(HC[0]) + 108
    f.rbox((x+6, -352, 0), 13, 17, 19, 'dark', 2); f.ell((x+19, -352, 0), (3, 13, 13), 'white', 2, 10, 5)
    for z0 in (-50, -26, -2, 22, 46):                  # sticks of dynamite
        x = f.front(-104, z0) + 24
        f.tube([(x, -128, z0), (x, -76, z0)], 10, 'red', 1, 7); f.tube([(x, -128, z0), (x+3, -144, z0+5)], 2.5, 'dark', 1, 4)
    f.tube([(f.front(-102, z)+34, -102, z) for z in np.linspace(-58, 56, 6)], 7, 'leather', 1, 6)
    for s in (-1, 1):
        cx, cz, rx, rz = f.leg((9, 10) if s > 0 else (12, 13), 55, 3)
        f.rbox((cx, 55, cz + s*(rz+6)), 24, 28, 12, 'leather', 9 if s > 0 else 12)
    x, _ = pack_top(f)
    for r in (50, 38):                                 # a coil of cable
        f.tube([(x-16, -88+r*np.sin(t), r*np.cos(t)) for t in np.linspace(0, 2*np.pi, 15)], 9, 'dark', 1, 6)
    f.tube([(x-22, 10, -86), (x-10, -262, 100)], 9, 'leather', 1, 7)          # a shovel
    f.rbox((x-9, -282, 108), 8, 38, 32, 'radio', 1)
    kneepads(f, 'brown', 'brown')
def medic(f):
    helmet(f, 'white', 'white', 'strap')
    for a in (0, np.pi/2, -np.pi/2, np.pi):            # crosses all round
        f.grid([[onhelm(a + du, .62 + dv, 4) for du in (-.24, 0, .24)] for dv in (.26, 0, -.26)], 'cross', 2, False, HC)
    collar(f, 'white')
    x = max(f.front(-100, -30), f.front(-100, 30)) + 14
    f.grid([[(x+3, y, z) for z in (-34, 0, 34)] for y in (-134, -100, -66)], 'cross', 1, False, np.array([x-40, -100, 0]))
    x, _ = pack_top(f)
    f.rbox((x-16, -100, 0), 24, 62, 66, 'white', 1)    # the big bag with the cross
    f.grid([[(x-41, y, z) for z in (44, 0, -44)] for y in (-144, -100, -56)], 'cross', 1, False, np.array([x+40, -100, 0]))
    canteen(f, 'white')
    for s, bone in ((1, 3), (-1, 6)):                  # armbands
        q = f.pos[(f.bone == bone) & (np.abs(np.abs(f.pos[:, 2]) - 165) < 45)]
        r = max(np.hypot(q[:, 0] - q[:, 0].mean(), q[:, 1] + 122).max() if len(q) else 40, 36) + 4; cx = q[:, 0].mean() if len(q) else -2
        f.grid([[(cx + r*np.cos(t), -122 + r*np.sin(t), s*z) for t in np.linspace(0, 2*np.pi, 14, endpoint=False)] for z in (150, 180)], 'white', bone, True, np.array([cx, -122, s*165]))
def scout(f):
    C = np.array([78., -318, 0])
    f.grid([ring(C,104,90,-2), ring(C,100,87,-30), ring(C,90,80,-52), ring(C,66,60,-64), ring(C,30,28,-70), ring(C,1,1,-71)], 'boonie', 2, True, C + [0,-20,0])
    ph = np.linspace(0, 2*np.pi, 24, endpoint=False)
    f.grid([[C + np.array([rx*np.cos(a), dy + w*np.sin(3*a+1), rz*np.sin(a)]) for a in ph] for dy, rx, rz, w in ((-4,103,89,0), (4,132,120,2), (16,162,152,6), (24,170,160,6))], 'boonie', 2, True, C + [0,120,0], both=True)
    f.grid([ring(C,106,92,-8,24), ring(C,103,90,-24,24)], 'leather', 2, True, C + [0,-16,0])
    for dz, h in ((44, 110), (60, 82)):                # feathers
        f.tube([(20-t*46, -350-t*h, dz+t*24) for t in np.linspace(0, 1, 5)], 8, 'white' if h > 100 else 'red', 2, 5, .8)
    a = np.linspace(0, 2*np.pi, 20, endpoint=False)
    f.grid([[(16+rx*np.cos(t), y+16*max(np.cos(t), 0)**2*k, rz*np.sin(t)) for t in a] for y, rx, rz, k in ((-190,70,72,1), (-180,90,90,1.4), (-162,96,96,2.2), (-146,82,84,2.4))], 'scarf', 1, True, np.array([16,-170,0]))
    x = f.front(-92, 0) + 22
    for s in (-1, 1):
        f.tube([(x-18,-92,s*19), (x+22,-92,s*19)], 16, 'radio', 1, 10)
        f.ell((x+22,-92,s*19), (3,13,13), 'lens', 1, 10, 5)
        f.tube([(x-10,-108,s*30), (x-42,-158,s*62), (x-66,-176,s*66)], 3.5, 'leather', 1, 4)
    cloak(f, 'ghillie', 82, 132, 70)                   # a sniper's cape of leaves
    x, _ = pack_top(f)
    leaves(f, [(-180, 74, x+10, 6), (-146, 88, x-8, 7), (-108, 100, x-15, 8), (-70, 112, x-22, 8), (-32, 122, x-29, 9), (6, 130, x-34, 9)], 7)
    for a in np.linspace(0, 2*np.pi, 16, endpoint=False):          # and round the hat
        c, s_ = np.cos(a), np.sin(a); tip = 1.0 if c < .5 else .45
        p = lambda k, dy, da: C + np.array([162*k*np.cos(a+da), dy, 150*k*np.sin(a+da)])
        f.grid([[p(.86, 6, -.14), p(.86, 6, .14)], [p(1.06, 24+26*tip, -.02), p(1.06, 24+26*tip, .02)]], 'ghillie', 2, False, C + [0, -100, 0], both=True)
    f.tube([(x-52, 10, -96), (x-44, -228, 76)], 17, 'leather', 1, 8)      # a case for maps, across the back
    for k in (0, 1): f.ell((x-52+8*k, 10-238*k, -96+172*k), (19, 19, 19), 'gold', 1, 8, 5)
    kneepads(f, 'brown', 'brown')
def mask(f):                                      # a tactical half mask over snout and mouth; the eyes stay free and blink
    X = 176
    def oval(x, ry, rz, cy): return [(x, cy + ry*np.sin(t), rz*np.cos(t)) for t in np.linspace(0, 2*np.pi, 20, endpoint=False)]
    f.grid([oval(X-24, 46, 66, -188), oval(X+18, 44, 60, -190), oval(X+42, 35, 45, -192), oval(X+56, 24, 29, -192), oval(X+58, 1, 1, -192)],
           'helmetk', 2, True, np.array([X, -190, 0]))
    f.grid([oval(X+10, 47, 64, -189), oval(X+19, 46, 62, -190)], 'strap', 2, True, np.array([X+15, -190, 0]))      # the seal's rim
    f.rbox((X+60, -190, 0), 5, 19, 24, 'radio', 2)                        # the grille in front, three slats
    for dy in (-9, 0, 9):
        f.rbox((X+66, -190+dy, 0), 2, 2.6, 18, 'dark', 2)
    for s in (-1, 1):                                                     # two flat filters, low on the cheeks
        f.tube([(X+22, -180, s*42), (X+38, -168, s*70)], 23, 'radio', 2, 14)
        f.ell((X+39, -167, s*72), (6, 19, 19), 'helmetk', 2, 14, 5)
        f.ell((X+43, -166, s*74), (3, 9, 9), 'dark', 2, 10, 4)
def headset(f):                                   # ear cups with a band over the neck, and a small microphone
    for s in (-1, 1):
        f.ell((74, -262, s*93), (25, 31, 14), 'helmetk', 2, 14, 7)
        f.ell((74, -262, s*105), (14, 18, 4), 'strap', 2, 12, 4)
    f.tube([(74, -248, 93), (130, -196, 96), (196, -172, 40)], 4.5, 'dark', 2, 6)
    f.ell((198, -171, 36), (9, 9, 12), 'dark', 2, 8, 5)
def commando(f):
    f.ell((62, -290, 0), (68, 35, 76), 'black', 2, 16, 8)                         # the hood closes over the skull
    f.tube([(128, -282, 0), (166, -250, 0), (186, -218, 0)], 24, 'black', 2, 12)  # and runs down the nose into the mask
    mask(f); headset(f); collar(f, 'black', (86, 84))
    big_shoulders(f, 'helmetk', 'strap')
    f.rbox((f.front(-112, -52) + 16, -112, -52), 9, 30, 9, 'dark', 1)        # a knife on the chest
    f.tube([(f.front(-112, -52) + 17, -142, -52), (f.front(-112, -52) + 17, -178, -52)], 6, 'leather', 1, 6)
    pouches(f, 'black', -90, -36, 22, 10); shoulders(f, 'black'); radio(f, -114, -70)
    cx, cz, rx, rz = f.leg((12, 13), 80, 3)
    f.rbox((cx+4,88,cz-rz-4), 13, 40, 8, 'radio', 12); f.tube([(cx+4,52,cz-rz-4), (cx+2,22,cz-rz-6)], 7, 'leather', 12, 6)
    f.band_leg((12,13), 70, 6, 'black', 3); f.band_leg((9,10), 55, 7, 'black', 3)
    kneepads(f, 'black', 'black')
    bedroll(f, 'black', -30)
def spy(f):
    collar(f, 'coat', (84, 82))
    for s in (-1, 1):                          # dark glasses
        c = np.array([181., -281, s*44])
        f.grid([[c + np.array([-abs(k)*4, h*(14 if h < 0 else 16), k*25]) for k in np.linspace(-1, 1, 7)] for h in (-1, 0, 1)], 'dark', 2, False, c - [60,0,0], both=True)
        f.tube([(176,-290,s*68), (120,-296,s*96), (90,-296,s*92)], 3, 'dark', 2, 4)
    f.tube([(184,-288,-20), (192,-292,0), (184,-288,20)], 3, 'dark', 2, 4)
    f.ell((86,-262,93), (10,10,7), 'radio', 2, 8, 5); f.tube([(86,-255,95), (70,-200,92), (40,-170,84)], 2.5, 'dark', 2, 4)
    C = np.array([72., -330, 0])                # a dark fedora with the team's band
    f.grid([ring(C,100,88,4), ring(C,92,82,-30), ring(C,80,70,-66), ring(C,56,44,-76), ring(C,1,1,-62)], 'black', 2, True, C + [0,-30,0])
    f.grid([ring(C,103,91,0), ring(C,96,85,-24)], 'coat', 2, True, C + [0,-12,0])
    f.grid([ring(C,100,88,2), ring(C,142,128,8,tilt=-10), ring(C,160,146,0,tilt=-16)], 'black', 2, True, C + [0,120,0], both=True)
    buttons(f, 2)
    satchel(f, 'black', 'dark', 'leather')                 # a radio set on the back
    x, _ = pack_top(f)
    f.tube([(x-14, -150, 44), (x-22, -260, 60), (x-40, -370, 74)], 4, 'dark', 1, 5); f.ell((x-40, -374, 74), (8, 8, 8), 'red', 1, 6, 4)
def ace(f):
    peaked_cap(f, 'red', 'coat'); buttons(f); medals(f); cross_belt(f); collar(f, 'coat', (84, 82))
    satchel(f, 'leather', 'brown', 'dark'); bedroll(f, 'red', -176)        # a field pack with a red blanket
    for s in (-1, 1):
        c = np.array([-4., -181, s*96]); f.rbox(c, 34, 8, 30, 'gold', 1)
        for k in np.linspace(-26, 26, 5): f.tube([c+[k,2,s*28], c+[k,26,s*38]], 4.5, 'gold', 1, 5)
def skull(f):                                 # the head under a hat: the game's ends where its own cap began
    f.ell((56, -300, 0), (76, 42, 76), 'skin', 2, 16, 9)
def legend(f):
    skull(f)
    C = np.array([72., -314, 0])              # a beret in the team's colour, pulled down on the head
    f.grid([ring(C,96,86,10), ring(C,98,88,-8)], 'dark', 2, True, C)
    f.grid([ring(C,99,89,-6), ring(C,108,104,-28,tilt=-8,dx=-6), ring(C,96,96,-48,tilt=-10,dx=-12), ring(C,56,58,-58,dx=-16), ring(C,1,1,-60,dx=-16)], 'coat', 2, True, C + [0,-24,0])
    f.ell((C[0]+101,-326,34), (6,17,14), 'gold', 2, 8, 5)
    medals(f); cross_belt(f); collar(f, 'red', (86, 84))
    for s in (-1, 1):                          # flat epaulettes with a gold fringe
        c = np.array([-4., -180, s*92]); f.rbox(c, 34, 8, 28, 'gold', 1); f.rbox(c + [0,-7,0], 24, 5, 19, 'red', 1)
        for k in np.linspace(-24, 24, 5): f.tube([c+[k,2,s*26], c+[k,24,s*34]], 4.5, 'gold', 1, 5)
    cloak(f, 'red', 80, 128, 118)             # a red cloak with a gold hem
    x, _ = pack_top(f)
    f.tube([(x - 36 + 30*t*t + 5*np.sin(5*t+4), 119 + 12*np.cos(9*t), 128*t) for t in np.linspace(-1, 1, 17)], 6, 'gold', 1, 5)
    f.ell((x-30, -96, 0), (6, 34, 34), 'gold', 1, 12, 7)
    for bones in ((9, 10), (12, 13)):          # tall boots with a gold rim
        f.band_leg(bones[1:], 168, 20, 'leather', 7); f.band_leg(bones[1:], 146, 5, 'gold', 9)

CLASSES = [('gru', grunt), ('hvy', heavy), ('sap', sapper), ('med', medic), ('sni', scout), ('sab', commando), ('spy', spy), ('ace', ace), ('leg', legend)]

def main(mad):
    sheet()
    out = ['// Made by icons/modern_model.py']
    for name, (x, y, w, h) in BOX.items(): out.append('static const BYTE on_%s[4] = { %d, %d, %d, %d };' % (name, x, y, min(w, 255), h))
    out.append('typedef struct { short x, y, z; BYTE bone; signed char nx, ny, nz; } MODERN_POINT;     // from the middle of the figure')
    out.append('typedef struct { WORD point[3]; BYTE uv[6]; } MODERN_TRIANGLE;')
    table = []
    for code, dress in CLASSES:
        f = Figure(mad, 'pc%s_hi' % code); counts = []
        for lv in ('hi', 'me'): counts.append(len(Figure(mad, 'pc%s_%s' % (code, lv)).pos))
        dress(f); soles(f)
        if code != 'sab': brows(f); snout(f)          # the commando's face is under hood and mask
        out.append('static const MODERN_POINT %s_points[%d] = {' % (code, len(f.points)))
        out += [''.join('{%d,%d,%d,%d,%d,%d,%d},' % (*np.round(p).astype(int), b, *np.round(n*100).astype(int)) for p, b, n in f.points[i:i+6]) for i in range(0, len(f.points), 6)]
        out.append('};')
        out.append('static const MODERN_TRIANGLE %s_triangles[%d] = {' % (code, len(f.tris)))
        out += [''.join('{{%d,%d,%d},{%s}},' % (*t, ','.join('%d,%d' % u for u in uv)) for t, uv in f.tris[i:i+6]) for i in range(0, len(f.tris), 6)]
        out.append('};')
        table.append('    { %d, %d, %s_points, %d, %s_triangles, %d },' % (counts[0], counts[1], code, len(f.points), code, len(f.tris)))
        print(code, 'points', len(f.points), 'triangles', len(f.tris), 'game points', counts)
    out.append('typedef struct { int hi, me; const MODERN_POINT *point; int points; const MODERN_TRIANGLE *triangle; int triangles; } MODERN_CLASS;')
    out.append('// in the order grunt, heavy, sapper, medic, scout, commando, spy, ace, legend')
    out.append('static const MODERN_CLASS modern_class[9] = {'); out += table; out.append('};')
    open(os.path.join(HERE, '..', 'modern_model.h'), 'w').write('\n'.join(out) + '\n')

if __name__ == '__main__':
    main(sys.argv[1])
