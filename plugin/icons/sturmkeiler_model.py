"""Builds the Sturmkeiler's own parts in 3D and writes them to ../sturmkeiler_model.h: gas mask, tusks, cap, straps, bandolier,
belt with pouches, grenade and spade, the skirt of the jacket. Straps and belt lie on the body, so this needs the game's figure
(british.mad and pig.HIR). Every point hangs on a bone and follows it. Run: python3 sturmkeiler_model.py <folder Chars>

The game's axes: x to the front, y down, z to the side (here larger z is left, seen from the front; the game has it the other way, so main turns it over at the end)."""
import math, os, struct, sys
import numpy as np
from sturmkeiler_sheet import PLACES
HIP, CHEST, HEAD = 0, 1, 2      # bones
JACKET = (-200, 86)             # the heights at the edges of the jacket's picture
FACE_FRONT = 96                 # the game's head ends here, before it the mask begins
V, T = [], []                   # points (place, direction, bone), triangles (points, places on the page)

def files(path):                # the game's archives: 16 bytes name, offset, length
    d = open(path, 'rb').read(); first = struct.unpack_from('<I', d, 16)[0]; out = {}
    for i in range(0, first, 24):
        o, n = struct.unpack_from('<II', d, i + 16); out[d[i:i + 16].split(b'\0')[0].decode()] = d[o:o + n]
    return out
def body(folder):               # triangles of the torso as an array n x 3 x 3
    mad, hir = files(os.path.join(folder, 'british.mad')), open(os.path.join(folder, 'pig.HIR'), 'rb').read()
    bones = [struct.unpack_from('<Ihhh', hir, i) for i in range(0, len(hir), 20)]
    def origin(i, deep=0):
        p, *o = bones[i]
        return np.array(o) + (origin(p, deep + 1) if p != i and p < len(bones) and deep < 20 else 0)
    points = [np.array(struct.unpack_from('<3h', mad['pcsab_hi.VTX'], i)) + origin(struct.unpack_from('<h', mad['pcsab_hi.VTX'], i + 6)[0]) for i in range(0, len(mad['pcsab_hi.VTX']), 8)]
    bone = [struct.unpack_from('<h', mad['pcsab_hi.VTX'], i + 6)[0] for i in range(0, len(mad['pcsab_hi.VTX']), 8)]
    d = mad['pcsab_hi.FAC']; at, faces = 20, []
    for _ in range(struct.unpack_from('<I', d, 16)[0]): faces.append((struct.unpack_from('<3H', d, at + 6), struct.unpack_from('<I', d, at + 20)[0])); at += 32
    count, = struct.unpack_from('<I', d, at); at += 4
    for _ in range(count):
        a, b, c, e = struct.unpack_from('<4H', d, at + 8); tile, = struct.unpack_from('<I', d, at + 24); at += 36
        faces += [((a, b, c), tile), ((c, b, e), tile)]
    torso = [[points[i] for i in f] for f, tile in faces if tile not in (106, 108, 117) and any(bone[i] in (0, 1) for i in f)]
    head = [[points[i] for i in f] for f, tile in faces if tile not in (33, 100) and all(bone[i] == 2 for i in f)]
    return np.array(torso, float), np.array(head, float)
def hit(mesh, origin, way):     # how far the outermost face lies on the ray
    o, d = np.array(origin, float), np.array(way, float); a = mesh[:, 0]; e, f = mesh[:, 1] - a, mesh[:, 2] - a
    h = np.cross(d, f); det = (e * h).sum(1); ok = abs(det) > 1e-9; inv = np.where(ok, 1 / np.where(ok, det, 1), 0)
    s = o - a; u = (s * h).sum(1) * inv; q = np.cross(s, e); v = (q @ d) * inv; t = (f * q).sum(1) * inv
    t = t[ok & (u >= -.01) & (v >= -.01) & (u + v <= 1.01) & (t > 0)]
    return t.max() if len(t) else None

def unit(a): a = np.array(a, float); return a / max(1e-9, np.linalg.norm(a))
def point(p, n, bone): V.append((np.array(p, float), unit(n), bone)); return len(V) - 1
def on(name, u, v):             # 0 to 1 on a piece of the page
    x, y, w, h = PLACES[name]; return round(x + 1 + min(1, max(0, u)) * (w - 2)), round(y + 1 + min(1, max(0, v)) * (h - 2))
def tri(a, b, c, ua, ub, uc):   # in battle the game draws only one side of a face: its corners must go around as in the game's own
    # (against the direction; here with it, as main turns the figure over at the end)
    (p, n, _), (q, m, _), (r, l, _) = V[a], V[b], V[c]
    if np.dot(np.cross(q - p, r - p), n + m + l) < 0: b, c, ub, uc = c, b, uc, ub
    T.append(((a, b, c), (*ua, *ub, *uc)))
def backside(since):            # the triangles since then once more, for a look at their other side
    turned = {}
    def other(i):
        if i not in turned: p, d, b = V[i]; turned[i] = point(p, -d, b)
        return turned[i]
    for (a, b, c), u in T[since:]: tri(other(a), other(b), other(c), u[:2], u[2:4], u[4:])
def quad(p, u): tri(p[0], p[1], p[2], u[0], u[1], u[2]); tri(p[2], p[1], p[3], u[2], u[1], u[3])      # 0 1 / 2 3
def grid(rows, uv):             # rows of points, uv the same form
    for r in range(len(rows) - 1):
        for i in range(len(rows[r]) - 1):
            quad((rows[r][i], rows[r][i + 1], rows[r + 1][i], rows[r + 1][i + 1]), (uv[r][i], uv[r][i + 1], uv[r + 1][i], uv[r + 1][i + 1]))
def frame(axis, up=(0, -1, 0)):
    axis = unit(axis); side = np.cross(axis, up); side = unit(side if np.linalg.norm(side) > .01 else np.cross(axis, (1, 0, 0))); return axis, side, unit(np.cross(side, axis))
def tube(path, radii, sides, name, bone, box=(0, 0, 1, 1), up=(0, -1, 0), start=0.0, way=None, inside=False):     # round, along a path; `way`: all rings stand square to it
    rows, uv = [], []; path = [np.array(p, float) for p in path]
    for i, p in enumerate(path):
        axis = path[min(i + 1, len(path) - 1)] - path[max(i - 1, 0)] if way is None else way; _, s, t = frame(axis, up)
        row, places = [], []
        for k in range(sides + 1):
            a = 2 * math.pi * k / sides + start; d = s * math.cos(a) + t * math.sin(a); row.append(point(p + d * radii[i], way * .5 - d if inside else d, bone))
            f = k / sides; f = 2 * f if f <= .5 else 2 - 2 * f       # the picture goes forth and back: no seam
            places.append(on(name, box[0] + (box[2] - box[0]) * f, box[1] + (box[3] - box[1]) * i / (len(path) - 1)))
        rows.append(row); uv.append(places)
    grid(rows, uv); return rows
def disc(c, axis, r, sides, name, bone, bulge=0.0, box=(0, 0, 1, 1)):    # its picture upright, seen from the front
    axis, s, t = frame(axis); c = np.array(c, float); mid = point(c + axis * bulge, axis, bone); edge = []
    for k in range(sides + 1):
        a = 2 * math.pi * k / sides; d = s * math.cos(a) + t * math.sin(a); p = c + d * r
        right = -d[2] if abs(axis[0]) > .4 else math.cos(a); down = d[1] if abs(axis[1]) < .8 else -d[0]
        n = math.hypot(right, down) or 1; right, down = right / n, down / n
        edge.append((point(p, axis + d * (.5 if bulge else 0), bone), on(name, box[0] + (box[2] - box[0]) * (.5 + right * .5), box[1] + (box[3] - box[1]) * (.5 + down * .5))))
    for k in range(sides): tri(mid, edge[k][0], edge[k + 1][0], on(name, (box[0] + box[2]) / 2, (box[1] + box[3]) / 2), edge[k][1], edge[k + 1][1])
def block(c, out, down, w, h, d, name, bone, box=(0, 0, 1, 1), taper=1.0):       # a box with its picture on the front; c: middle of the back
    out = unit(out); down = unit(np.array(down) - out * np.dot(out, down)); right = np.cross(down, out); right = right if right[2] < 0 or abs(right[2]) < .3 and right[0] > 0 else -right
    c = np.array(c, float); l, t, r, b = box
    def corner(x, y, z, n): return point(c + right * x * w / 2 * (taper if z else 1) + down * y * h / 2 * (taper if z else 1) + out * d * z, n, bone)
    e = .12
    faces = [(out, ((-1, -1, 1), (1, -1, 1), (-1, 1, 1), (1, 1, 1)), ((l, t), (r, t), (l, b), (r, b))),
             (-right, ((-1, -1, 0), (-1, -1, 1), (-1, 1, 0), (-1, 1, 1)), ((l, t), (l + e, t), (l, b), (l + e, b))),
             (right, ((1, -1, 1), (1, -1, 0), (1, 1, 1), (1, 1, 0)), ((r - e, t), (r, t), (r - e, b), (r, b))),
             (-down, ((-1, -1, 0), (1, -1, 0), (-1, -1, 1), (1, -1, 1)), ((l, t), (r, t), (l, t + e), (r, t + e))),
             (down, ((-1, 1, 1), (1, 1, 1), (-1, 1, 0), (1, 1, 0)), ((l, b - e), (r, b - e), (l, b), (r, b)))]
    for n, places, uv in faces: quad([corner(*q, n * .8 + out * .3) for q in places], [on(name, *q) for q in uv])

def main(folder):
    torso, head = body(folder)
    # the face: a shield over the front of the head with the muzzle standing out, its picture laid on from the front
    MIDDLE, TALL, WIDE = -243, 81, 80
    half = [(0, 5), (36, 9), (72, 18), (86, 32), (97, 92), (84, 142), (66, 172), (50, 188), (16, 201), (0, 202)]       # the outline on the sheet, 206 high
    outline = [(-x, y) for x, y in half] + [(x, y) for x, y in half[::-1]][1:-1]
    outline = [((x / 103), (y - 103) / 103) for x, y in outline]           # left is -1: there z is large
    def dome(u, v, r):          # r: 0 in the middle, 1 at the outline
        z, y = -u * WIDE, MIDDLE + v * TALL
        x = 97 + 55 * math.sqrt(max(0, 1 - (r * .97) ** 2)) + 12 * max(0, -v) * r
        return np.array((x + 24 * math.exp(-((u / .30) ** 2 + ((v - .60) / .34) ** 2)), y, z))
    rows, uv = [], []
    steps = (0, .2, .4, .6, .8, .93, 1.0)
    def place(r, k): ox, oy = outline[k % len(outline)]; return ox * r, .1 * (1 - r) + oy * r
    for r in steps:
        row, places = [], []
        for k in range(len(outline) + 1):
            u, v = place(r, k); p = dome(u, v, r); e = .02
            a, b = dome(u + e, v, min(1, r + e * u)) - dome(u - e, v, min(1, r - e * u)), dome(u, v + e, min(1, r + e * v)) - dome(u, v - e, min(1, r - e * v))
            n = np.cross(b, a); n = n if n[0] > 0 else -n
            row.append(point(p, n, HEAD)); places.append(on('mask', .03 + .94 * (u * .5 + .5), .03 + .94 * (v * .5 + .5)))
        rows.append(row); uv.append(places)
    edge = [point(V[i][0] * np.array((1, 1, .93)) - np.array((26, 0, 0)), (.1, V[i][0][1] - MIDDLE, V[i][0][2]), HEAD) for i in rows[-1]]     # and back to the skin
    rows.append(edge); uv.append(uv[-1]); grid(rows, uv)
    for s in (-1, 1):
        axis = unit((.93, -.10, .30 * s)); c = np.array(dome(-s * 48 / 103, -34 / 103, .55)); n = 14           # large round glasses
        tube([c - axis * 8, c + axis * 9, c + axis * 11], (27, 26, 23), n, 'metal', HEAD, way=axis)
        tube([c + axis * 11, c + axis * 5], (23, 20), n, 'metal', HEAD, way=axis, inside=True)
        disc(c + axis * 4, axis, 21, n, 'lens', HEAD, 5, (.16, .16, .84, .84))
        axis = unit((.72, .05, .55 * s)); c = np.array(dome(-s * 54 / 103, 55 / 103, .7))                       # the holders of the tusks
        tube([c - axis * 6, c + axis * 7], (14, 12), 10, 'rubber', HEAD)
        base = c + axis * 2
        path = [base, base + (9, 3, 9 * s), base + (12, -6, 21 * s), base + (8, -24, 29 * s), base + (1, -45, 31 * s), base + (-6, -66, 26 * s)]
        tube(path, (10, 11, 10.5, 8.5, 5.5, .8), 8, 'tusk', HEAD, (0, 1, 1, 0), up=(1, 0, 0))
    axis = unit((1, .16, 0)); c = np.array(dome(0, .66, .66))                          # the filter
    tube([c - axis * 14, c + axis * 9, c + axis * 14], (31, 29, 25), 12, 'metal', HEAD, start=math.pi / 12, way=axis)
    tube([c + axis * 14, c + axis * 9], (25, 22), 12, 'metal', HEAD, start=math.pi / 12, way=axis, inside=True)
    disc(c + axis * 9.5, axis, 23, 12, 'grille', HEAD, 0, (.12, .1, .88, .9))
    for y, t in ((-268, 15), (-196, 15)):                                                   # straps to the back of the head
        rows = [[], []]; uv = [[], []]; n = 14
        for k in range(n + 1):
            a = math.radians(40 + (360 - 80) * k / n); way = (math.cos(a), 0, math.sin(a))
            r = hit(head, (45, y, 0), way) or 80; r = min(r, 118) + 6
            for j in (0, 1): rows[j].append(point((45 + way[0] * r, y + (j - .5) * t, way[2] * r), way, HEAD)); uv[j].append(on('strap', j, (k % 5) / 4 if k % 5 else 0))
        for k in range(n): quad((rows[0][k], rows[0][k + 1], rows[1][k], rows[1][k + 1]), (on('strap', 0, .1), on('strap', 0, .35), on('strap', 1, .1), on('strap', 1, .35)))

    # the field cap: band, crown leaning a little forward, visor
    n = 20; rows, uv = [], []; LEAN = math.radians(9)
    def cap(x, y, z):           # the whole cap leans back a little, as the head falls off there
        dx, dy = x - 118, y + 318; return np.array((118 + dx * math.cos(LEAN) + dy * math.sin(LEAN), -318 - dx * math.sin(LEAN) + dy * math.cos(LEAN), z))
    for y, rx, rz, cx, v in ((-312, 57, 56, 66, 1), (-334, 58, 58, 66, .72), (-352, 58, 58, 66, .42), (-371, 57, 56, 68, .1), (-379, 50, 49, 68, 0)):
        row, places = [], []
        for k in range(n + 1):
            a = -math.pi + 2 * math.pi * k / n; d = (math.cos(a), 0, -math.sin(a)); high = -7 * max(0, d[0]) if v < .5 else 0
            p = cap(cx + rx * d[0], y + high, rz * d[2])
            if v == 1:                                  # the rim reaches down to the head
                r = hit(head, (p[0], -100, p[2] * .8), (0, -1, 0)); p[1] = max(p[1], min(-262, -100 - r + 8 if r else -262)) if d[0] < .5 else p[1]
            row.append(point(p, (d[0], -.25 if v else -1, d[2]), HEAD)); places.append(on('band', k / n, v))
        rows.append(row); uv.append(places)
    grid(rows, uv); last = rows[-1]; mid = point(cap(66, -389, 0), (0, -1, 0), HEAD)
    around = [on('top', .5 - V[i][0][2] / 49 * .46, .5 - (V[i][0][0] - V[mid][0][0]) / 52 * .46) for i in last]
    for k in range(n): tri(mid, last[k], last[k + 1], on('top', .5, .5), around[k], around[k + 1])
    rows, uv = [[], [], []], [[], [], []]; since = len(T)
    for k in range(11):
        a = math.radians(-68 + 136 * k / 10); c, s = math.cos(a), -math.sin(a)
        for j, (rx, rz, y) in enumerate(((55, 54, -322), (79, 57, -314), (93, 58, -304))):
            f = max(0, (c - .37) / .63) if j else 1
            x = 66 + 55 * c + (rx - 55) * f; rows[j].append(point((x, y if j == 0 else -320 + (y + 320) * f, rz * s), (.5, -.85, .2 * s), HEAD)); uv[j].append(on('visor', k / 10, j / 2))
    grid(rows, uv); backside(since)

    # on the body: the way out from a middle, and what lies there
    def bone(y): return HIP if y > -30 else CHEST
    def ring(angle, y, off):    # around the hips; angle 0: the front, positive: larger z
        way = np.array((math.cos(angle), 0, math.sin(angle))); r = hit(torso, (-5, y, 0), way) or 100
        return np.array((-5, y, 0)) + way * (r + off), way
    n = 28
    def belt(low, high, off, name, wide, b):
        rows, uv = [], []
        for y, o in ((low, 0), (low, off), (high, off), (high, 0)):
            rows.append([]); uv.append([])
            for k in range(n + 1):
                a = -math.pi + 2 * math.pi * k / n; r = [np.linalg.norm(ring(a, q, 0)[0] - np.array((-5, q, 0))) for q in (low, (low + high) / 2, high)]
                way = ring(a, y, 0)[1]; rows[-1].append(point(np.array((-5, y, 0)) + way * (max(r) + o), way + (0, .4 if y == high else -.4, 0), b))
        for k in range(n):
            for j in range(3): quad((rows[j][k], rows[j][k + 1], rows[j + 1][k], rows[j + 1][k + 1]), (on(name, (k % 4) / 4 * wide, (0, .1, .9)[j]), on(name, (k % 4 + 1) / 4 * wide, (0, .1, .9)[j]), on(name, (k % 4) / 4 * wide, (.1, .9, 1)[j]), on(name, (k % 4 + 1) / 4 * wide, (.1, .9, 1)[j])))
    belt(-27, -5, 6, 'belt', 1, HIP)
    # the skirt of the jacket falls from the belt
    rows, uv = [], []; since = len(T)
    for y, off in ((-8, 1), (24, 7), (60, 13)):
        rows.append([]); uv.append([])
        for k in range(n + 1):
            a = -math.pi + 2 * math.pi * k / n; p, way = ring(a, -8, 0); q, _ = ring(a, min(y, 24), 0)
            r = max(np.linalg.norm(p - (-5, -8, 0)), np.linalg.norm(q - (-5, min(y, 24), 0))) + off
            at = np.array((-5, y, 0)) + way * r; rows[-1].append(point(at, way + (0, .1, 0), HIP))
            x, z = (at[0] + 5) / 95, at[2] / 118; front, back = .29, .27; side = (1 - front - back) / 2           # as around() in model.c
            ax, az = abs(x), abs(z)
            if x > 0 and ax >= az: u = .5 - z / ax * front / 2
            elif ax >= az: u = back / 2 * (1 - z / ax) if z > 0 else 1 - back / 2 * (1 + z / ax)
            else: u = back / 2 + side * (1 + x / az) / 2 if z > 0 else 1 - back / 2 - side * (1 + x / az) / 2
            if k == 0: u = 1
            if k == n: u = 0
            uv[-1].append(on('jacket', u, (y - JACKET[0]) / (JACKET[1] - JACKET[0])))
    grid(rows, uv); backside(since)
    def loop(middle, along, low, high, wide, off, n, name='strap'):  # a strap in the plane of x and `along`; angles from the front
        middle, along = np.array(middle, float), unit(along); across = np.cross(along, (1, 0, 0)); path = []
        for k in range(n + 1):
            a = math.radians(low + (high - low) * k / n); way = math.cos(a) * np.array((1, 0, 0)) + math.sin(a) * along
            r = max([hit(torso, middle + across * s * wide / 2, way) or 0 for s in (-1, 0, 1)]); path.append((middle + way * (r + off), way))
        for k in range(n):
            ids = [point(path[j][0] + across * s * wide / 2 + path[j][1] * o, path[j][1] + across * s * .3, bone(path[j][0][1])) for j in (k, k + 1) for s, o in ((-1, -off), (-1, 0), (1, 0), (1, -off))]
            v0, v1 = (k % 3) / 3, (k % 3 + 1) / 3
            for i, (a, b) in enumerate(((0, .1), (0, 1), (.9, 1))): quad((ids[i], ids[i + 1], ids[4 + i], ids[5 + i]), (on(name, a, v0), on(name, b, v0), on(name, a, v1), on(name, b, v1)))
        return path
    loop((-5, -80, 84), (0, -1, 0), -52, 232, 20, 4, 16)                # over both shoulders, down to the belt
    loop((-5, -80, -74), (0, -1, 0), -52, 232, 15, 4, 16)
    # the bandolier, from the figure's left shoulder to its right hip
    a, b = np.array((-5., -165, -80)), np.array((-5., -26, 84)); middle, along = (a + b) / 2, unit(a - b)
    loop(middle, along, -180, 180, 27, 8, 28)
    down = np.cross((1, 0, 0), along); down = down if down[1] > 0 else -down
    def front(t, side, off):    # t: 0 at the shoulder, 1 at the hip
        p = a + (b - a) * t + down * side; return np.array((-5 + (hit(torso, (-5, p[1], p[2]), (1, 0, 0)) or 95) + off, p[1], p[2]))
    for i in range(7):                                                                       # cartridges
        t = .09 + i * .073; p, q = front(t, -21, 15), front(t, 23, 15); x = max(p[0], q[0]) - 1; p[0] = q[0] = x; m = (p + q) / 2
        rows = tube([p, m, q], (6.6, 6.6, 6.6), 7, 'shell', bone(m[1]))
        for end, way in ((p, p - q), (q, q - p)): disc(end, way, 6.6, 7, 'metal', bone(m[1]))
        block(m - (6, 0, 0), (1, 0, 0), -along, 15, 9, 14, 'leather', bone(m[1]))
    for t in (.645, .80):                                                                       # and two pouches
        m = front(t, 0, 7); block(m, (1, 0, 0), down, 31, 32, 15, 'pouch', bone(m[1]), taper=.94)

    def hang(angle, y, w, h, d, name, box=(0, 0, 1, 1), off=6, taper=.94):
        p, _ = ring(angle, -14, off); e = .06; side = ring(angle + e, -14, off)[0] - ring(angle - e, -14, off)[0]
        out = unit(np.cross(side, (0, 1, 0))); out = out if np.dot(out, p - (-5, -14, 0)) > 0 else -out
        block((p[0], y, p[2]), out, (0, 1, 0), w, h, d, name, HIP, box, taper)
    hang(math.atan2(0, 1), -16, 36, 29, 5, 'buckle')
    hang(math.atan2(60, 100), -6, 31, 50, 19, 'pouch'); hang(math.atan2(97, 82), -6, 31, 50, 19, 'pouch')
    hang(math.atan2(118, -25), 32, 44, 78, 18, 'canvas', off=10)                      # the bag at the side
    # the egg grenade on the left strap
    p = ring(math.atan2(-72, 95), -14, 20)[0]; p[1] = -8; prof = ((-29, 5), (-20, 6), (-17, 11), (-6, 16), (6, 17), (18, 12), (25, 3))
    rows, uv = [], []
    for y, r in prof:
        rows.append([]); uv.append([]); v = (y + 29) / 54
        for k in range(11):
            a = 2 * math.pi * k / 10; d = np.array((math.cos(a), 0, math.sin(a))); rows[-1].append(point(p + d * r + (0, y, 0), d + (0, y / 40, 0), HIP))
            uv[-1].append(on('egg', (.45 - .42 * math.sin(a) * r / 17) if d[0] > -.01 else (.45 - .42 * math.sin(a) * r / 17), v))
    grid(rows, uv)
    block(p + (8, -20, -8), (1, 0, -.4), (0, 1, 0), 6, 30, 3, 'metal', HIP)
    block(p + (-6, -32, 0), (1, 0, 0), (0, 1, 0), 12, 16, 7, 'leather', HIP)
    # the spade at the left hip
    p = ring(math.atan2(-112, 45), -14, 15)[0]; lean = np.array((.05, 1, -.2))
    def along_spade(y): return p + lean * (y + 14)
    out = unit((.7, 0, -.7)); side = np.cross(out, (0, 1, 0))
    tube([along_spade(-54), along_spade(20), along_spade(76)], (5.5, 5, 4.5), 7, 'wood', HIP)
    tube([along_spade(-56) - side * 13, along_spade(-56) + side * 13], (5.5, 5.5), 7, 'wood', HIP)
    for s in (-1, 1): disc(along_spade(-56) + side * 13 * s, side * s, 5.5, 7, 'wood', HIP)
    block(along_spade(-14) - out * 5, out, (0, 1, 0), 18, 9, 13, 'leather', HIP)
    top, shoulder, low, tip = along_spade(62), along_spade(72), along_spade(112), along_spade(134)
    for face in (1, -1):
        def q(c, s, bulge, u, v): return point(c + side * s + out * (face * 1.5 + bulge), out * face + side * s * .02, HIP), on('blade', u, v)
        g = [[q(top, -19, 3, 0, 0), q(top, 0, 0, .5, 0), q(top, 19, 3, 1, 0)], [q(shoulder, -21, 3, 0, .15), q(shoulder, 0, 0, .5, .15), q(shoulder, 21, 3, 1, .15)],
             [q(low, -19, 2, 0, .72), q(low, 0, 0, .5, .72), q(low, 19, 2, 1, .72)], [q(tip, -3, 0, .4, 1), q(tip, 0, 0, .5, 1), q(tip, 3, 0, .6, 1)]]
        grid([[i for i, _ in r] for r in g], [[u for _, u in r] for r in g])
    # the collar: two flaps, each with a tab
    for s in (-1, 1):
        def flap(z, y, off): return np.array((-5 + (hit(torso, (-5, y, z * s), (1, 0, 0)) or 60) + off, y, z * s))
        a, b, c, d = flap(3, -160, 5), flap(30, -132, 6), flap(56, -160, 4), flap(26, -176, 5); n = (1, -.3, .2 * s)
        quad([point(p, n, CHEST) for p in (d, a, c, b)], [on('sleeve', *q) for q in ((.3, .4), (.4, .4), (.3, .55), (.4, .55))])
        m = (a + b + c + d) / 4 + (3.5, 1, 0); way = unit(c - a) * 14; down = unit(b - a) * 7.5
        if way[2] * s < 0: way = -way
        quad([point(m + way * x + down * y, n, CHEST) for y in (-1, 1) for x in (-1, 1)], [on('tab', *q) for q in ((0, 0), (1, 0), (0, 1), (1, 1))])
    # shoulder boards
    for s in (-1, 1):
        ends = []
        for z in (70, 106): r = hit(torso, (-8, -60, z * s), (0, -1, 0)) or 110; ends.append(np.array((-8, -60 - r, z * s)))
        m, way = (ends[0] + ends[1]) / 2, unit(ends[1] - ends[0]); up = np.cross(way, (1, 0, 0)); up = up if up[1] < 0 else -up
        ids = [point(m + way * l * 21 + np.array((1, 0, 0)) * x * 12 + up * o, up + np.array((x * .4, 0, 0)) + way * l * .4, CHEST) for o in (3.5, -2) for l in (-1, 1) for x in (-1, 1)]
        u = [on('board', 0, 0), on('board', 1, 0), on('board', 0, 1), on('board', 1, 1)]; quad(ids[:4], u)
        for a, b in ((0, 1), (1, 3), (3, 2), (2, 0)): quad((ids[a], ids[b], ids[a + 4], ids[b + 4]), [on('board', .3, .6)] * 4)

    for p, d, _ in V: p[2], d[2] = -p[2], -d[2]
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'sturmkeiler_model.h')
    # the renderer has little room for directions (see model.c): points that look nearly the same way share one
    ways, way_of = {}, []
    for _, d, b in V:
        key = (*(int(round(c * 5)) for c in d), b); way_of.append(ways.setdefault(key, len(ways)))
    with open(path, 'w') as f:
        f.write('// Made by icons/sturmkeiler_model.py\n')
        f.write('#define JACKET_TOP %d\n#define JACKET_BOTTOM %d\n#define FACE_FRONT %d\n' % (*JACKET, FACE_FRONT))
        for name, box in sorted(PLACES.items()):
            if name in ('jacket', 'sleeve', 'leg', 'boot', 'laces', 'sole', 'head', 'ear', 'hand', 'canvas', 'rubber'): f.write('static const BYTE on_%s[4] = { %d, %d, %d, %d };\n' % (name, *(min(255, v) for v in box)))
        f.write('typedef struct { float x, y, z; BYTE bone; WORD direction; } PART_POINT;       // from the middle of the figure\n')
        f.write('static const PART_POINT part_points[%d] = {\n' % len(V))
        for i in range(0, len(V), 5): f.write(' '.join('{%.1ff,%.1ff,%.1ff,%d,%d},' % (*p, b, w) for (p, _, b), w in zip(V[i:i + 5], way_of[i:i + 5])) + '\n')
        keys = [(*(round(100 * c) for c in unit(k[:3])), k[3]) for k in ways]
        f.write('};\nstatic const struct { signed char x, y, z; BYTE bone; } part_directions[%d] = {          // in hundredths\n' % len(keys))
        for i in range(0, len(keys), 10): f.write(' '.join('{%d,%d,%d,%d},' % k for k in keys[i:i + 10]) + '\n')
        f.write('};\nstatic const struct { WORD point[3]; BYTE uv[6]; } part_triangles[%d] = {\n' % len(T))
        for i in range(0, len(T), 6): f.write(' '.join('{{%d,%d,%d},{%d,%d,%d,%d,%d,%d}},' % (*p, *u) for p, u in T[i:i + 6]) + '\n')
        f.write('};\n')
    print(len(V), 'points', len(ways), 'directions', len(T), 'triangles')
if __name__ == '__main__': main(sys.argv[1])
