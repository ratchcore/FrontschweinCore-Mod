// The modern look of the nine classes. The game's figure stays as the game loaded it; we draw it in two goes:
//   its eyes, mouth and tail with the game's own faces and texture page, so that it blinks and pulls faces as before,
//   then our copy of everything else: each face cut into four (rounder), laid on our texture page (assets/modern.png),
//   hats taken off, and the class's gear (modern_model.h, made by icons/modern_model.py) behind.
// Free of the game: tests run it alone.
#include "modern.h"
#include "modern_model.h"

#define BONES       15
#define HEAD_BONE   2
#define EYES        118
#define MOUTH       119
// The renderer's tables (see model.c): 6846 points, 2000 directions, never checked
#define MOST_POINTS     6800
#define MOST_DIRECTIONS 1990
#define MOST_FACES      9000
#define MOST_GAME       1000            // points or faces of one figure of the game

typedef struct { float x, y, z, bone; } POINT4;
typedef struct { BYTE uv[6]; WORD point[3], direction[3]; WORD pad; int page, tile; DWORD light; } TRIANGLE;      // 0x20 bytes
typedef struct { BYTE uv[8]; WORD point[4], direction[4]; int page, tile; DWORD light; } QUAD;                             // 0x24 bytes
typedef struct { POINT4 *points; BYTE *faces; POINT4 *directions; int direction_count, point_count; BYTE rest[0x80]; } PARTS;
typedef struct { BYTE head[0x40]; int point_count; PARTS *parts; int kind; DWORD light, light_before; BYTE rest[8]; } MESH;
typedef struct { DWORD head[4]; int count; TRIANGLE triangle[]; } FACES;

static const short rest[BONES][3] = { { 0, 0, 0 }, { 0, -21, 1 }, { 6, -198, 3 }, { -3, -122, 89 }, { 0, -122, 199 }, { -3, -122, 310 },
    { -2, -122, -86 }, { -3, -122, -193 }, { -2, -122, -303 }, { 2, 44, 58 }, { 2, 120, 56 }, { -2, 233, 56 }, { 2, 44, -55 }, { 2, 120, -50 }, { -2, 233, -50 } };
enum { GRUNT, HEAVY, SAPPER, MEDIC, SCOUT, COMMANDO, SPY, ACE, LEGEND };

typedef struct { float x, y, z; } VECTOR;
typedef struct {                        // one figure of one level of detail, built once
    const PARTS *from; const BYTE *faces; int points, directions; BOOL good;
    MESH face_mesh, mesh; PARTS face_parts, parts;
    POINT4 point[MOST_POINTS], direction[MOST_DIRECTIONS];
    int triangles, quads;
    FACES *body, *own;                  // our faces; the game's eyes, mouth and tail
    BYTE body_room[24 + MOST_FACES * sizeof(TRIANGLE)];
    BYTE own_room[24 + MOST_GAME * (sizeof(TRIANGLE) + sizeof(QUAD)) / 2];
} FIGURE;
#define SLOTS 32           // nine classes in three figures each, and some to spare
static FIGURE *slot[SLOTS];

// while a figure is built
static struct {
    VECTOR at[MOST_POINTS], normal[MOST_POINTS];     // from the middle of the figure; the direction of each point
    int same[MOST_POINTS];                            // the first point at the same place
    BYTE bone[MOST_POINTS];
    int points, directions;
    struct { int a, b, c, d, point; } middle[MOST_POINTS]; int middles;
    struct { int a, b; } edge[2048]; int edges;       // edges shared with faces that are not cut or not rounded
    struct { int x, y, z, bone; } key[MOST_DIRECTIONS]; int step;
    TRIANGLE triangle[MOST_FACES]; int triangles;
    QUAD quad[MOST_GAME * 4]; int quads;
    BYTE triangle_is[MOST_FACES], quad_is[MOST_GAME * 4];   // the material of each
    BOOL full;
} w;

static float magnitude(float v) { return v < 0 ? -v : v; }
static float root(float v) {
    if (v <= 0) return 0;
    union { float f; DWORD u; } g = { v };
    g.u = (g.u >> 1) + 0x1FC00000;
    for (int i = 0; i < 3; i++) g.f = .5f * (g.f + v / g.f);
    return g.f;
}
static VECTOR unit(VECTOR v) {
    float n = root(v.x * v.x + v.y * v.y + v.z * v.z);
    return n > 1e-6f ? (VECTOR){ v.x / n, v.y / n, v.z / n } : (VECTOR){ 1, 0, 0 };
}
static void copy(void *to, const void *from, DWORD n) { BYTE *t = to; const BYTE *f = from; while (n--) *t++ = *f++; }
static int nearest(float v) { return (int)(v < 0 ? v - .5f : v + .5f); }

// the table of directions holds few: points share them
static int direction_for(FIGURE *s, VECTOR n, int bone) {
    int x = nearest(n.x * w.step), y = nearest(n.y * w.step), z = nearest(n.z * w.step);
    for (int i = 0; i < w.directions; i++)
        if (w.key[i].x == x && w.key[i].y == y && w.key[i].z == z && w.key[i].bone == bone) return i;
    if (w.directions >= MOST_DIRECTIONS) { w.full = TRUE; return 0; }
    w.key[w.directions].x = x; w.key[w.directions].y = y; w.key[w.directions].z = z; w.key[w.directions].bone = bone;
    VECTOR u = unit((VECTOR){ (float)x, (float)y, (float)z });
    s->direction[w.directions] = (POINT4){ u.x, u.y, u.z, (float)bone };
    return w.directions++;
}
static int new_point(FIGURE *s, VECTOR at, VECTOR normal, int bone) {
    if (w.points >= MOST_POINTS) { w.full = TRUE; return 0; }
    int i = w.points++;
    w.at[i] = at; w.normal[i] = normal; w.bone[i] = (BYTE)bone; w.same[i] = i;
    s->point[i] = (POINT4){ at.x - rest[bone][0], at.y - rest[bone][1], at.z - rest[bone][2], (float)bone };
    return i;
}
static BOOL stays(int a, int b) {
    for (int i = 0; i < w.edges; i++) if ((w.edge[i].a == a && w.edge[i].b == b) || (w.edge[i].a == b && w.edge[i].b == a)) return TRUE;
    return FALSE;
}
// the point in the middle of two or four of the game's, pushed out as their directions curve (rounder figure)
static int middle(FIGURE *s, const int *id, int n) {
    int k[4] = { -1, -1, -1, -1 };
    for (int i = 0; i < n; i++) k[i] = w.same[id[i]];
    for (int i = 1; i < n; i++) for (int j = i; j && k[j - 1] > k[j]; j--) { int t = k[j]; k[j] = k[j - 1]; k[j - 1] = t; }
    for (int i = 0; i < w.middles; i++)
        if (w.middle[i].a == k[0] && w.middle[i].b == k[1] && w.middle[i].c == k[2] && w.middle[i].d == k[3]) return w.middle[i].point;
    VECTOR q = { 0, 0, 0 }, sum = { 0, 0, 0 }, pushed = { 0, 0, 0 };
    for (int i = 0; i < n; i++) { q.x += w.at[id[i]].x / n; q.y += w.at[id[i]].y / n; q.z += w.at[id[i]].z / n; }
    for (int i = 0; i < n; i++) {
        VECTOR p = w.at[id[i]], m = w.normal[id[i]];
        float d = (q.x - p.x) * m.x + (q.y - p.y) * m.y + (q.z - p.z) * m.z;
        pushed.x += (q.x - d * m.x) / n; pushed.y += (q.y - d * m.y) / n; pushed.z += (q.z - d * m.z) / n;
        sum.x += m.x; sum.y += m.y; sum.z += m.z;
    }
    float round = n == 2 && stays(k[0], k[1]) ? 0 : .6f;
    q.x += round * (pushed.x - q.x); q.y += round * (pushed.y - q.y); q.z += round * (pushed.z - q.z);
    int made = new_point(s, q, unit(sum), w.bone[id[0]]);
    if (w.middles < MOST_POINTS) {
        w.middle[w.middles].a = k[0]; w.middle[w.middles].b = k[1]; w.middle[w.middles].c = k[2]; w.middle[w.middles].d = k[3];
        w.middle[w.middles++].point = made;
    }
    return made;
}

// ---- laying a face on the page ----
static float within(float v, float low, float high) { v = (v - low) / (high - low); return v < 0 ? 0 : v > 1 ? 1 : v; }
// from 0 to 1 once around a box, from the middle of the back over the figure's right side; the front is `front` wide, the
// back `back`. x to the front, z to the right: -1 to 1 on the box (as in model.c)
static float around(float x, float z, float front, float back) {
    float ax = magnitude(x), az = magnitude(z), side = (1 - front - back) / 2;
    if (ax < .001f && az < .001f) return .5f;
    if (x > 0 && ax >= az) return .5f - z / ax * front / 2;
    if (ax >= az) return z > 0 ? back / 2 * (1 - z / ax) : 1 - back / 2 * (1 + z / ax);
    return z > 0 ? back / 2 + side * (1 + x / az) / 2 : 1 - back / 2 - side * (1 + x / az) / 2;
}
enum { M_DROP, M_KEEP, M_BODY, M_COAT, M_PACK, M_SLEEVE, M_COATSLEEVE, M_HAND, M_GLOVE, M_LEG, M_TROUS, M_BLACKLEG, M_BOOT, M_BLACKBOOT,
       M_BROWNBOOT, M_SKIN, M_EAR, M_HOOD, M_VEST, M_BLACKVEST, M_BELT,
       M_BLACKBODY, M_PLAINLEG, M_WHITEPACK, M_BROWNPACK, M_DARKPACK, M_TABARD, M_APRON };
static const BYTE *box_of(int m) {
    switch (m) {
    case M_BODY: return on_body; case M_COAT: case M_COATSLEEVE: return on_coat; case M_PACK: return on_pack; case M_SLEEVE: return on_sleeve;
    case M_HAND: return on_hand; case M_GLOVE: return on_strap; case M_LEG: return on_leg; case M_TROUS: return on_trous;
    case M_BLACKLEG: case M_HOOD: return on_black; case M_BOOT: return on_boot; case M_BLACKBOOT: return on_bootk; case M_BROWNBOOT: return on_brown;
    case M_BLACKBODY: return on_black; case M_PLAINLEG: return on_coat; case M_WHITEPACK: case M_TABARD: return on_white;
    case M_BROWNPACK: return on_brown; case M_DARKPACK: return on_helmetk; case M_APRON: return on_leather;
    case M_EAR: return on_ear; case M_VEST: return on_vest; case M_BLACKVEST: return on_vestk; case M_BELT: return on_pouch;
    default: return on_skin;
    }
}
// which of ours a face of the game gets, from its tile and its place
static int material(int class, int tile, VECTOR m, int bone, int holes) {
    if (tile == EYES || tile == MOUTH || tile == 117 || (holes && tile != 35 && tile != 112)) return M_KEEP;
    if (tile == 99 || tile == 35 || tile == 112) return M_DROP;                       // snout, binoculars
    if (tile == 100) return M_EAR;
    if (bone == HEAD_BONE) {
        if (tile == 33 || tile == 97) return M_SKIN;
        if (class == COMMANDO) return M_HOOD;                 // a balaclava; the eyes are the game's own faces and stay
        if ((class == SPY || class == SCOUT) && m.x > 150) return M_DROP;             // glasses
        return m.y < -295 ? M_DROP : M_SKIN;                                          // the hat goes
    }
    if (bone >= 3 && bone <= 8) {
        if (magnitude(m.z) > 300 || tile == 97 || tile == 107) {
            if (magnitude(m.z) > 355) return class == COMMANDO ? M_BLACKVEST : M_HAND;
            return class == COMMANDO ? M_BLACKVEST : class == MEDIC || class == SPY ? M_HAND : class == ACE || class == LEGEND ? M_BROWNBOOT : M_GLOVE;
        }
        return class == ACE || class == SPY || class == HEAVY || class == LEGEND || class == SCOUT ? M_COATSLEEVE : M_SLEEVE;
    }
    if (m.y > 191) return class == COMMANDO ? M_BLACKBOOT : class == ACE ? M_BROWNBOOT : M_BOOT;
    if (bone >= 9 || m.y > 20) {
        if (class == ACE) return tile == 1 || tile == 2 || tile == 3 || tile == 12 || tile == 21 ? M_COAT : m.y > 121 ? M_BROWNBOOT : M_TROUS;
        if (class == SPY) return m.y < 108 ? M_COAT : M_BLACKLEG;
        if (class == HEAVY || class == LEGEND || class == COMMANDO) return M_BLACKLEG;
        if (class == SAPPER || class == SCOUT) return M_TROUS;
        if (class == MEDIC) return M_PLAINLEG;
        return M_LEG;
    }
    if ((tile == 37 || tile == 106 || tile == 108 || tile == 109) && m.x < -55)
        return class == COMMANDO ? M_BLACKVEST : class == MEDIC ? M_WHITEPACK : class == SAPPER || class == ACE ? M_BROWNPACK
             : class == HEAVY || class == SPY ? M_DARKPACK : M_PACK;
    if (class == COMMANDO) return M_BLACKBODY;
    return class == ACE || class == SPY || class == HEAVY || class == LEGEND || class == SCOUT ? M_COAT : M_BODY;
}
static void lay(int m, const int *id, int n, BYTE *uv, int left, int top) {
    float u[4], v[4]; VECTOR mid = { 0, 0, 0 }, a = w.at[id[0]], b = w.at[id[1]], c = w.at[id[2]];
    for (int k = 0; k < n; k++) { mid.x += w.at[id[k]].x / n; mid.y += w.at[id[k]].y / n; mid.z += w.at[id[k]].z / n; }
    VECTOR e = { b.x - a.x, b.y - a.y, b.z - a.z }, f = { c.x - a.x, c.y - a.y, c.z - a.z };
    float up = magnitude(e.z * f.x - e.x * f.z), front = magnitude(e.y * f.z - e.z * f.y), aside = magnitude(e.x * f.y - e.y * f.x);
    BOOL turn = FALSE; const BYTE *box = box_of(m);
    float side = mid.z > 0 ? 1 : -1;
    for (int k = 0; k < n; k++) {
        VECTOR p = w.at[id[k]];
        switch (m) {
        case M_BODY: case M_BLACKBODY: case M_TABARD: case M_APRON: case M_VEST: case M_BLACKVEST: case M_BELT: case M_COAT:
            if (m == M_BLACKVEST && magnitude(mid.z) > 200) { u[k] = within(p.x, -42, 30); v[k] = within(magnitude(p.z), 300, 393); break; }
            u[k] = around((p.x + 5) / 95, -p.z / 118, .29f, .27f); turn = TRUE;
            v[k] = m == M_VEST || m == M_BLACKVEST ? within(p.y, -170, -40) : m == M_BELT ? within(p.y, -60, -20) : within(p.y, -200, m == M_COAT ? 125 : 86);
            break;
        case M_SLEEVE: case M_COATSLEEVE:
            u[k] = around(p.x + 5, p.y + 118, .25f, .25f) - .25f; v[k] = within(magnitude(p.z), 112, 312); turn = TRUE; break;
        case M_HAND: case M_GLOVE: u[k] = within(p.x, -42, 30); v[k] = within(magnitude(p.z), 300, 393); break;
        case M_LEG: case M_TROUS: case M_BLACKLEG: case M_PLAINLEG:
            u[k] = around((p.x + 5) / 48, -side * (p.z - side * 52) / 42, .4f, .3f); v[k] = within(p.y, -20, 196); turn = TRUE; break;
        case M_BOOT: case M_BLACKBOOT: case M_BROWNBOOT:
            u[k] = around((p.x - 20) / 62, -(p.z - side * 53) / 34, .3f, .3f); v[k] = within(p.y, 186, 268); turn = TRUE; break;
        case M_EAR: u[k] = 1 - within(magnitude(p.z), 40, 122); v[k] = within(p.y, -340, -272); break;
        case M_PACK: case M_WHITEPACK: case M_BROWNPACK: case M_DARKPACK: u[k] = front > aside ? within(-p.z, -67, 67) : within(p.x, -124, -57); v[k] = up > front && up > aside ? .2f : within(p.y, -168, -20); break;
        case M_HOOD: u[k] = within(p.x, -30, 150); v[k] = within(p.y, -340, -155); break;
        default:                        // skin: around the head
            u[k] = around((p.x - 60) / 100, -p.z / 95, .29f, .27f); v[k] = within(p.y, -342, -155); turn = TRUE; break;
        }
    }
    if (turn) {                                                 // a face over the seam ends there instead of going around
        if (m == M_SLEEVE || m == M_COATSLEEVE) for (int k = 0; k < n; k++) u[k] = u[k] < 0 ? u[k] + 1 : u[k];
        float low = 2, high = -2; int lows = 0;
        for (int k = 0; k < n; k++) { if (u[k] < low) low = u[k]; if (u[k] > high) high = u[k]; }
        if (high - low > .5f) {
            for (int k = 0; k < n; k++) lows += u[k] < low + .5f;
            for (int k = 0; k < n; k++) if ((u[k] < low + .5f) != (2 * lows >= n)) u[k] = 2 * lows >= n ? 0 : 1;
        }
    }
    for (int k = 0; k < n; k++) {
        uv[2 * k] = (BYTE)(box[0] + 1 + u[k] * (box[2] - 3) + .5f - left); uv[2 * k + 1] = (BYTE)(box[1] + 1 + v[k] * (box[3] - 3) + .5f - top);
    }
}

static void put_face(FIGURE *s, const int *id, int n, int m, int tile, DWORD light, int left, int top) {
    if (n == 3) {
        if (w.triangles >= MOST_FACES) { w.full = TRUE; return; }
        TRIANGLE *t = &w.triangle[w.triangles++];
        lay(m, id, 3, t->uv, left, top);
        w.triangle_is[w.triangles - 1] = (BYTE)m;
        for (int k = 0; k < 3; k++) { t->point[k] = (WORD)id[k]; t->direction[k] = (WORD)direction_for(s, w.normal[id[k]], w.bone[id[k]]); }
        t->pad = 0; t->page = 0; t->tile = tile; t->light = light;
    } else {
        if (w.quads >= MOST_GAME * 4) { w.full = TRUE; return; }
        QUAD *q = &w.quad[w.quads++];
        lay(m, id, 4, q->uv, left, top);
        w.quad_is[w.quads - 1] = (BYTE)m;
        for (int k = 0; k < 4; k++) { q->point[k] = (WORD)id[k]; q->direction[k] = (WORD)direction_for(s, w.normal[id[k]], w.bone[id[k]]); }
        q->page = 0; q->tile = tile; q->light = light;
    }
}
// a face of the game in four, or three and one, smaller ones
static void cut(FIGURE *s, const int *id, int n, int m, int tile, DWORD light, int left, int top) {
    int edge[4], two[2];
    for (int i = 0; i < n; i++) { two[0] = id[i]; two[1] = id[(i + 1) % n]; edge[i] = middle(s, two, 2); }
    if (n == 3) {
        for (int i = 0; i < 3; i++) { int f[3] = { id[i], edge[i], edge[(i + 2) % 3] }; put_face(s, f, 3, m, tile, light, left, top); }
        put_face(s, edge, 3, m, tile, light, left, top);
    } else {
        int c = middle(s, id, 4);
        for (int i = 0; i < 4; i++) { int f[4] = { id[i], edge[i], c, edge[(i + 3) % 4] }; put_face(s, f, 4, m, tile, light, left, top); }
    }
}
static BOOL on_torso(int m) { return m == M_BODY || m == M_BLACKBODY || m == M_COAT; }
// the torso's faces once more, pushed out: what the class wears over its jacket, and the belt
static void shell(FIGURE *s, int class, int tile, DWORD light, int left, int top) {
    // what goes over the jacket: each class its own, or nothing
    int over = class == GRUNT ? M_VEST : class == HEAVY || class == COMMANDO ? M_BLACKVEST : class == MEDIC ? M_TABARD : class == SAPPER || class == SCOUT ? M_APRON : 0;
    static int twin[MOST_POINTS];
    int quads = w.quads, triangles = w.triangles, made = w.points;
    if (class == ACE || class == SPY) return;
    for (int i = 0; i < made; i++) twin[i] = -1;
    for (int pass = 0; pass < 2; pass++) {
        int count = pass ? triangles : quads, n = pass ? 3 : 4;
        for (int f = 0; f < count; f++) {
            const WORD *from = pass ? w.triangle[f].point : w.quad[f].point;
            int id[4]; float x = 0, y = 0; BOOL torso = TRUE;
            for (int k = 0; k < n; k++) {
                int p = from[k]; id[k] = p; x += w.at[p].x / n; y += w.at[p].y / n;
                torso = torso && p < made && (w.bone[p] == 0 || w.bone[p] == 1) && magnitude(w.at[p].z) < 122;
            }
            if (!torso || !on_torso(pass ? w.triangle_is[f] : w.quad_is[f]) || y > -22 || y < -170) continue;
            BOOL belt = y >= -52;
            if (!belt && (!over || x < (class == SAPPER ? 30 : -30))) continue;      // nothing around the backpack
            float out = belt ? 9 : 8;
            int put[4];
            for (int k = 0; k < n; k++) {
                int p = id[k], key = w.same[p];
                if (p >= made) return;
                if (twin[key] < 0) {
                    VECTOR a = w.at[key], m = w.normal[key];
                    twin[key] = new_point(s, (VECTOR){ a.x + m.x * out, a.y + m.y * out, a.z + m.z * out }, m, w.bone[key]);
                }
                put[k] = twin[key];
            }
            put_face(s, put, n, belt ? (class == LEGEND ? M_APRON : M_BELT) : over, tile, light, left, top);     // the hero's is of leather
        }
    }
}

static int tile_place(const BYTE *tiles, int tile, int axis) { return tiles[tile * 40 + axis]; }
static int first_tile(const BYTE *tiles) {
    for (int i = 0; i < 118; i++) {
        const BYTE *e = tiles + i * 40;
        if (e[0] <= 1 && e[1] <= 1 && !*(const int *)(e + 0x1C) && !*(const int *)(e + 0x20)) return i;
    }
    return -1;
}

static BOOL make(FIGURE *s, int class, const MESH *mesh, const BYTE *tiles) {
    const PARTS *p = mesh->parts; const FACES *f = (const FACES *)p->faces;
    const MODERN_CLASS *c = &modern_class[class];
    int points = p->point_count, directions = p->direction_count, triangles = f->count, tile = first_tile(tiles);
    if (tile < 0 || mesh->kind != 3 || points <= 0 || points > MOST_GAME || directions <= 0 || triangles < 0 || triangles > MOST_GAME) return FALSE;
    int quads = *(const int *)&f->triangle[triangles]; const QUAD *quad = (const QUAD *)((const int *)&f->triangle[triangles] + 1);
    if (quads < 0 || triangles + quads > MOST_GAME) return FALSE;
    for (int i = 0; i < 4; i++) if (f->head[i]) return FALSE;
    int left = tile_place(tiles, tile, 0), top = tile_place(tiles, tile, 1);
    static short direction_of[MOST_GAME];
    for (int i = 0; i < points; i++) direction_of[i] = -1;
    for (int i = 0; i < triangles + quads; i++) {                                    // all as expected?
        int n = i < triangles ? 3 : 4;
        const WORD *point = n == 3 ? f->triangle[i].point : quad[i - triangles].point;
        const WORD *direction = n == 3 ? f->triangle[i].direction : quad[i - triangles].direction;
        int t = n == 3 ? f->triangle[i].tile : quad[i - triangles].tile;
        if (t < 0 || t >= 120) return FALSE;
        for (int k = 0; k < n; k++) {
            if (point[k] >= points || direction[k] >= directions || p->points[point[k]].bone < 0 || p->points[point[k]].bone >= BONES) return FALSE;
            direction_of[point[k]] = (short)direction[k];
        }
    }
    for (w.step = 6; w.step >= 2; w.step--) {                                         // fewer directions until they fit
        w.points = w.directions = w.middles = w.edges = w.triangles = w.quads = 0; w.full = FALSE;
        for (int i = 0; i < points; i++) {
            const POINT4 *q = &p->points[i]; int b = (int)q->bone;
            VECTOR n = { 1, 0, 0 };
            if (direction_of[i] >= 0) { const POINT4 *d = &p->directions[direction_of[i]]; n = unit((VECTOR){ d->x, d->y, d->z }); }
            new_point(s, (VECTOR){ q->x + rest[b][0], q->y + rest[b][1], q->z + rest[b][2] }, n, b);
        }
        for (int i = 0; i < points; i++) {                                            // one direction for one place
            for (int j = 0; j < i; j++)
                if (w.bone[i] == w.bone[j] && magnitude(w.at[i].x - w.at[j].x) + magnitude(w.at[i].y - w.at[j].y) + magnitude(w.at[i].z - w.at[j].z) < 1.5f) { w.same[i] = w.same[j]; break; }
        }
        static VECTOR sum[MOST_GAME];
        for (int i = 0; i < points; i++) sum[i] = (VECTOR){ 0, 0, 0 };
        for (int i = 0; i < points; i++) { VECTOR *t = &sum[w.same[i]]; t->x += w.normal[i].x; t->y += w.normal[i].y; t->z += w.normal[i].z; }
        for (int i = 0; i < points; i++) w.normal[i] = unit(sum[w.same[i]]);
        // the faces that stay the game's
        int own_triangles = 0, own_quads = 0;
        TRIANGLE *ot = s->own->triangle;
        for (int i = 0; i < 4; i++) s->own->head[i] = 0;
        static QUAD own_quad[MOST_GAME];
        static BYTE kind[MOST_GAME];
        for (int i = 0; i < triangles + quads; i++) {
            int n = i < triangles ? 3 : 4;
            const WORD *point = n == 3 ? f->triangle[i].point : quad[i - triangles].point;
            int t = n == 3 ? f->triangle[i].tile : quad[i - triangles].tile;
            VECTOR m = { 0, 0, 0 }; int votes[BONES] = { 0 }, bone = 0;
            for (int k = 0; k < n; k++) {
                m.x += w.at[point[k]].x / n; m.y += w.at[point[k]].y / n; m.z += w.at[point[k]].z / n;
                votes[w.bone[point[k]]]++;
            }
            for (int b = 1; b < BONES; b++) if (votes[b] > votes[bone]) bone = b;
            // a face from the body to an arm is sleeve: by majority the shoulder came out as a zigzag of jacket and sleeve
            for (int k = 0; k < n; k++) if (w.bone[point[k]] >= 3 && w.bone[point[k]] <= 8) bone = w.bone[point[k]];
            kind[i] = (BYTE)material(class, t, m, bone, *(const int *)(tiles + t * 40 + 0x20));
            if (kind[i] != M_KEEP) continue;
            if (n == 3) ot[own_triangles++] = f->triangle[i]; else own_quad[own_quads++] = quad[i - triangles];
            for (int k = 0; k < n && w.edges < 2048; k++) { w.edge[w.edges].a = w.same[point[k]]; w.edge[w.edges++].b = w.same[point[(k + 1) % n]]; }
        }
        // A face over a joint bends with two bones; a point in its middle could follow only one and would stick out
        // like a flap. Such faces stay whole, and their neighbours keep the shared edge straight. So does the backpack (a box).
        static BYTE whole[MOST_GAME];
        for (int i = 0; i < triangles + quads; i++) {
            int n = i < triangles ? 3 : 4;
            const WORD *point = n == 3 ? f->triangle[i].point : quad[i - triangles].point;
            whole[i] = 0;
            for (int k = 1; k < n; k++) if (w.bone[point[k]] != w.bone[point[0]]) whole[i] = 1;
            if (kind[i] == M_KEEP || !(whole[i] || kind[i] == M_PACK || kind[i] == M_WHITEPACK || kind[i] == M_BROWNPACK || kind[i] == M_DARKPACK)) continue;
            for (int k = 0; k < n && w.edges < 2048; k++) { w.edge[w.edges].a = w.same[point[k]]; w.edge[w.edges++].b = w.same[point[(k + 1) % n]]; }
        }
        s->own->count = own_triangles;
        *(int *)&ot[own_triangles] = own_quads;
        copy((int *)&ot[own_triangles] + 1, own_quad, own_quads * sizeof *own_quad);
        DWORD light = triangles ? f->triangle[0].light : quad[0].light;
        for (int i = 0; i < triangles + quads; i++) {
            if (kind[i] == M_KEEP || kind[i] == M_DROP) continue;
            int n = i < triangles ? 3 : 4, id[4];
            const WORD *point = n == 3 ? f->triangle[i].point : quad[i - triangles].point;
            for (int k = 0; k < n; k++) id[k] = point[k];
            if (whole[i]) put_face(s, id, n, kind[i], tile, light, left, top);
            else cut(s, id, n, kind[i], tile, light, left, top);
        }
        shell(s, class, tile, light, left, top);
        // the gear
        int first = w.points;
        for (int i = 0; i < c->points; i++) {
            const MODERN_POINT *q = &c->point[i];
            new_point(s, (VECTOR){ q->x, q->y, q->z }, unit((VECTOR){ q->nx, q->ny, q->nz }), q->bone);
        }
        for (int i = 0; i < c->triangles && !w.full; i++) {
            if (w.triangles >= MOST_FACES) { w.full = TRUE; break; }
            TRIANGLE *t = &w.triangle[w.triangles++];
            for (int k = 0; k < 3; k++) {
                int q = first + c->triangle[i].point[k];
                t->point[k] = (WORD)q; t->direction[k] = (WORD)direction_for(s, w.normal[q], w.bone[q]);
                t->uv[2 * k] = (BYTE)(c->triangle[i].uv[2 * k] - left); t->uv[2 * k + 1] = (BYTE)(c->triangle[i].uv[2 * k + 1] - top);
            }
            t->pad = 0; t->page = 0; t->tile = tile; t->light = light;
        }
        if (!w.full) break;
    }
    if (w.full || 24 + w.triangles * sizeof(TRIANGLE) + w.quads * sizeof(QUAD) > sizeof s->body_room) return FALSE;
    for (int i = 0; i < 4; i++) s->body->head[i] = 0;
    s->body->count = w.triangles;
    copy(s->body->triangle, w.triangle, w.triangles * sizeof *w.triangle);
    *(int *)&s->body->triangle[w.triangles] = w.quads;
    copy((int *)&s->body->triangle[w.triangles] + 1, w.quad, w.quads * sizeof *w.quad);
    s->triangles = w.triangles; s->quads = w.quads;
    s->parts = *p;
    s->parts.points = s->point; s->parts.faces = (BYTE *)s->body; s->parts.directions = s->direction;
    s->parts.point_count = w.points; s->parts.direction_count = w.directions;
    s->face_parts = *p;
    s->face_parts.faces = (BYTE *)s->own;
    return TRUE;
}

// The game has three figures for a class: two near ones (modern_class) and a plain one for far away (gr_hi, hv_hi, ...),
// told by its points. Scout and legend have 189 both: only the scout's carries binoculars (tile 35).
static int class_of(const PARTS *p) {
    static const short far_points[9] = { 174, 175, 190, 178, 189, 168, 186, 201, 189 };
    int points = p->point_count;
    for (int i = 0; i < 9; i++) if (points == modern_class[i].hi || points == modern_class[i].me) return i;
    for (int i = 0; i < 9; i++) {
        if (points != far_points[i]) continue;
        if (points != 189) return i;
        const FACES *f = (const FACES *)p->faces;
        if (f->count < 0 || f->count > MOST_GAME) return -1;
        for (int k = 0; k < f->count; k++) if (f->triangle[k].tile == 35) return SCOUT;
        return LEGEND;
    }
    return -1;
}

void modern_free(void) {
    for (int i = 0; i < SLOTS; i++) if (slot[i]) { HeapFree(GetProcessHeap(), 0, slot[i]); slot[i] = NULL; }
}
BOOL modern_figure(DWORD mesh, const BYTE *tiles, DWORD *face, DWORD *body) {
    const MESH *m = (const MESH *)mesh; const PARTS *p = m->parts;
    if (!p || !p->faces || !p->points || !p->directions || m->point_count != p->point_count) return FALSE;
    int class = class_of(p), at = 0;
    if (class < 0) return FALSE;
    static int next;
    while (at < SLOTS && !(slot[at] && slot[at]->from == p && slot[at]->faces == p->faces && slot[at]->points == p->point_count
                           && slot[at]->directions == p->direction_count)) at++;
    if (at == SLOTS) {                                  // a new figure or level of detail, or the game has loaded them again
        at = next; next = (next + 1) % SLOTS;
        if (!slot[at] && !(slot[at] = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(FIGURE)))) return FALSE;
        FIGURE *s = slot[at];
        s->from = p; s->faces = p->faces; s->points = p->point_count; s->directions = p->direction_count;
        s->body = (FACES *)s->body_room; s->own = (FACES *)s->own_room;
        s->good = make(s, class, m, tiles);
    }
    FIGURE *s = slot[at];
    if (!s->good) return FALSE;
    s->mesh = *m; s->mesh.parts = &s->parts; s->mesh.point_count = s->parts.point_count;
    s->face_mesh = *m; s->face_mesh.parts = &s->face_parts;
    *face = s->own->count || *(int *)&s->own->triangle[s->own->count] ? (DWORD)&s->face_mesh : 0;
    *body = (DWORD)&s->mesh;
    return TRUE;
}

BOOL modern_paint(const BYTE *picture, const BYTE *mask, DWORD *to, int pixels, const char *file) {
    // the teams' cloth and gear, from the uniforms the game gives them
    static const struct { char initial; BYTE cloth[3], gear[3]; } teams[7] = {
        { 'b', {  94,  88,  12 }, { 150, 128,  58 } }, { 'a', {  86, 138, 182 }, { 150, 178, 196 } },
        { 'f', {  36,  72, 120 }, {  96, 128, 166 } }, { 'g', {  68,  78,  68 }, { 112, 120, 108 } },
        { 'r', { 148,  36,   2 }, { 176,  96,  22 } }, { 'j', { 204, 160,  18 }, { 224, 184,  58 } },
        { 't', { 144,  52, 162 }, { 200, 112, 204 } } };
    const char *base = file; int team = 0;
    for (const char *p = file; *p; p++) if (*p == '\\' || *p == '/') base = p + 1;
    while (team < 7 && teams[team].initial != (*base | 32)) team++;
    if (team == 7) return FALSE;
    for (int i = 0; i < pixels; i++, picture += 4, mask += 4) {                 // both blue, green, red, alpha
        int cloth = mask[2], gear = mask[1];
        if (!(cloth | gear)) { to[i] = 0xFF000000 | picture[2] << 16 | picture[1] << 8 | picture[0]; continue; }
        const BYTE *c = cloth >= gear ? teams[team].cloth : teams[team].gear;
        int light = picture[1], out[3];
        for (int k = 0; k < 3; k++) { out[k] = c[k] * light / 128; if (out[k] > 255) out[k] = 255; }
        to[i] = 0xFF000000 | out[0] << 16 | out[1] << 8 | out[2];
    }
    return TRUE;
}
