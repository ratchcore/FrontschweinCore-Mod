// A figure's mesh in the renderer (_d3d.dll), as its loader makes it:
//   mesh, 0x5C bytes: +0x40 number of points, +0x44 -> parts, +0x4C and +0x50 brightness, kept from picture to picture
//   parts, 0x94 bytes: +0 -> points (float x, y, z, bone), +4 -> faces, +8 -> directions (the same form), +0xC and +0x10 their numbers
//   faces: 16 bytes, number of triangles, the triangles, number of quads, the quads
// Points are given from their bone, so whatever hangs on a bone follows it. We never change the game's own: each of the
// three levels of detail gets a copy. There the game's faces lie on our own texture page (icons/sturmkeiler_sheet.py), and
// our parts (icons/sturmkeiler_model.py) come behind them. Free of the game: tests run it alone.
#include "model.h"
#include "sturmkeiler_model.h"

#define HEAD_BONE  2
#define EYES       118              // these two tiles are the face, over which the renderer puts an expression; and they
#define MOUTH      119              // lie on the second page of a team's textures, which all teams share
#define EAR_IN     100              // the game's tiles tell the parts of the figure
#define EAR_OUT    33
#define SNOUT      99
#define HAND       107
#define PACK_A     106
#define PACK_B     108
#define BONES      15
#define POINTS     (sizeof part_points / sizeof *part_points)
#define TRIANGLES  (sizeof part_triangles / sizeof *part_triangles)
#define DIRECTIONS (sizeof part_directions / sizeof *part_directions)
// The renderer puts what it works out into fixed tables and never checks: 6846 points (0x1C7EEE8 to 0x1C92FD8, 12 bytes
// each) and 2000 directions (0x1CA77A0 to 0x1CAD568). Right behind the directions lie the meshes of hats and weapons.
#define MOST_POINTS     3200
#define MOST_DIRECTIONS 2000
#define MOST_BYTES      140000      // of all faces

typedef struct { float x, y, z, bone; } POINT4;
typedef struct { BYTE uv[6]; WORD point[3], direction[3]; WORD pad; int page, tile; DWORD light; } TRIANGLE;      // 0x20 bytes
typedef struct { BYTE uv[8]; WORD point[4], direction[4]; int page, tile; DWORD light; } QUAD;                             // 0x24 bytes
typedef struct { POINT4 *points; BYTE *faces; POINT4 *directions; int direction_count, point_count; BYTE rest[0x80]; } PARTS;
typedef struct { BYTE head[0x40]; int point_count; PARTS *parts; int kind; DWORD light, light_before; BYTE rest[8]; } MESH;
typedef struct { DWORD head[4]; int count; TRIANGLE triangle[]; } FACES;
typedef struct { float x, y, z; } VECTOR;

// where the bones start in the figure at rest: x to the front, y down, z to its left (seen from the front: to the right)
static const short rest[BONES][3] = { { 0, 0, 0 }, { 0, -21, 1 }, { 6, -198, 3 }, { -3, -122, 89 }, { 0, -122, 199 }, { -3, -122, 310 },
    { -2, -122, -86 }, { -3, -122, -193 }, { -2, -122, -303 }, { 2, 44, 58 }, { 2, 120, 56 }, { -2, 233, 56 }, { 2, 44, -55 }, { 2, 120, -50 }, { -2, 233, -50 } };

static struct {
    const PARTS *from; const BYTE *faces; int points, triangles;        // what it was made of
    BOOL good;
    MESH mesh; PARTS parts; DWORD face[MOST_BYTES / 4]; POINT4 point[MOST_POINTS], direction[MOST_DIRECTIONS];
} own[3];

static void copy(void *to, const void *from, DWORD n) { BYTE *t = to; const BYTE *f = from; while (n--) *t++ = *f++; }
static float size(float v) { return v < 0 ? -v : v; }
// a tile's entry in the renderer's table, 40 bytes: +0 and +1 its place, +0x1C the page, +0x20 whether it has holes.
// The renderer adds the place of the tile to the coordinates of a face, so we need one that starts at 0 or 1
static int tile_place(const BYTE *tiles, int tile, int axis) { return tiles[tile * 40 + axis]; }
static int first_tile(const BYTE *tiles) {
    for (int i = 0; i < 118; i++) {
        const BYTE *e = tiles + i * 40;
        if (e[0] <= 1 && e[1] <= 1 && !*(int *)(e + 0x1C) && !*(int *)(e + 0x20)) return i;
    }
    return -1;
}
static BOOL known(const WORD *point, const WORD *direction, int n, const POINT4 *points, int most, int directions) {
    while (n--) if (point[n] >= most || direction[n] >= directions || points[point[n]].bone < 0 || points[point[n]].bone >= BONES) return FALSE;
    return TRUE;
}
// from 0 to 1 once around a box, from the middle of the back over the figure's right side; the front is `front` wide, the
// back `back`. x to the front, z to the right: -1 to 1 on the box
static float around(float x, float z, float front, float back) {
    float ax = size(x), az = size(z), at, side = (1 - front - back) / 2;
    if (ax < .001f && az < .001f) return .5f;
    if (x > 0 && ax >= az) at = .5f - z / ax * front / 2;
    else if (ax >= az) at = z > 0 ? back / 2 * (1 - z / ax) : 1 - back / 2 * (1 + z / ax);
    else at = z > 0 ? back / 2 + side * (1 + x / az) / 2 : 1 - back / 2 - side * (1 + x / az) / 2;
    return at;
}
static float within(float v, float low, float high) { v = (v - low) / (high - low); return v < 0 ? 0 : v > 1 ? 1 : v; }

// lays one face of the game on our page; false: it stays as it is
static BOOL dress(const POINT4 *point, const WORD *corner, int n, int tile, BYTE *uv, int left, int top) {
    VECTOR w[4], m = { 0, 0, 0 }, normal; const BYTE *box = NULL; float u[4], v[4]; int head = 0, turn = 0;
    for (int k = 0; k < n; k++) {
        const POINT4 *p = &point[corner[k]]; int b = (int)p->bone;
        w[k] = (VECTOR){ p->x + rest[b][0], p->y + rest[b][1], p->z + rest[b][2] };
        m.x += w[k].x / n; m.y += w[k].y / n; m.z += w[k].z / n; head += b == HEAD_BONE;
    }
    VECTOR a = { w[1].x - w[0].x, w[1].y - w[0].y, w[1].z - w[0].z }, b = { w[2].x - w[0].x, w[2].y - w[0].y, w[2].z - w[0].z };
    normal = (VECTOR){ size(a.y * b.z - a.z * b.y), size(a.z * b.x - a.x * b.z), size(a.x * b.y - a.y * b.x) };
    BOOL up = normal.y > normal.x && normal.y > normal.z;
    if (tile == EYES || tile == MOUTH || tile == SNOUT) { box = on_rubber; for (int k = 0; k < n; k++) u[k] = v[k] = .5f; }
    else if (tile == EAR_IN || tile == EAR_OUT) {
        box = tile == EAR_IN ? on_ear : on_head;
        for (int k = 0; k < n; k++) { u[k] = 1 - within(size(w[k].z), 40, 122); v[k] = within(w[k].y, -340, -272); }
    } else if (head) {
        box = on_head;
        for (int k = 0; k < n; k++) { u[k] = within(w[k].x, -30, 150); v[k] = within(w[k].y, -325, -155); }
    } else if (tile == HAND) {
        box = on_hand;
        for (int k = 0; k < n; k++) { u[k] = within(w[k].x, -42, 30); v[k] = within(size(w[k].z), 300, 393); }
    } else if (tile == PACK_A || tile == PACK_B) {
        box = on_canvas;
        for (int k = 0; k < n; k++) { u[k] = up ? within(w[k].x, -124, -57) : normal.z > normal.x ? within(w[k].x, -124, -57) : within(-w[k].z, -67, 67); v[k] = up ? .2f : within(w[k].y, -168, -20); }
    } else if (size(m.z) > 117 && m.y < -40) {
        box = on_sleeve; turn = 1;
        for (int k = 0; k < n; k++) { u[k] = around(w[k].x + 5, (w[k].y + 118), .25f, .25f) - .25f; v[k] = within(size(w[k].z), 112, 312); }
    } else if (m.y > 191) {
        if (up && m.y > 258) { box = on_sole; for (int k = 0; k < n; k++) { u[k] = within(size(w[k].z), 20, 87); v[k] = 1 - within(w[k].x, -44, 101); } }
        else if ((up || normal.x > normal.z) && m.x > 10 && !(m.x > 85 && normal.x > normal.y)) {
            box = on_laces;
            for (int k = 0; k < n; k++) { u[k] = within(size(w[k].z), 18, 90); v[k] = within(w[k].x, 14, 104) * .72f + within(w[k].y, 190, 262) * .28f; }
        } else {
            box = on_boot;
            for (int k = 0; k < n; k++) { u[k] = normal.x > normal.z ? (m.x > 0 ? .8f : .05f) + .16f * within(size(w[k].z), 22, 86) : within(w[k].x, -44, 101); v[k] = within(w[k].y, 188, 267); }
        }
    } else if (m.y > 74) {
        float side = m.z > 0 ? 1 : -1; box = on_leg; turn = 1;
        for (int k = 0; k < n; k++) { u[k] = around((w[k].x + 5) / 48, -side * (w[k].z - side * 52) / 42, .4f, .3f); v[k] = within(w[k].y, 48, 196); }
    } else {
        box = on_jacket; turn = 1;
        for (int k = 0; k < n; k++) { u[k] = around((w[k].x + 5) / 95, -w[k].z / 118, .29f, .27f); v[k] = within(w[k].y, JACKET_TOP, JACKET_BOTTOM); }
    }
    if (turn) {                                                 // a face over the seam ends there instead of going around
        float middle = 0;
        for (int k = 0; k < n; k++) middle += u[k] / n;
        float low = 2, high = -2;
        for (int k = 0; k < n; k++) { if (u[k] < low) low = u[k]; if (u[k] > high) high = u[k]; }
        if (high - low > .5f) {
            int left_ones = 0;
            for (int k = 0; k < n; k++) left_ones += u[k] < low + .5f;
            for (int k = 0; k < n; k++) if ((u[k] < low + .5f) != (2 * left_ones >= n)) u[k] = 2 * left_ones >= n ? low < 0 ? low : 0 : 1;
        }
        for (int k = 0; k < n; k++) u[k] = u[k] < 0 && box == on_sleeve ? u[k] + 1 : u[k];
    }
    for (int k = 0; k < n; k++) {
        uv[2 * k] = (BYTE)(box[0] + 1 + u[k] * (box[2] - 2) + .5f - left); uv[2 * k + 1] = (BYTE)(box[1] + 1 + v[k] * (box[3] - 2) + .5f - top);
    }
    return TRUE;
}

static BOOL make(int slot, const MESH *mesh, const BYTE *tiles) {
    const PARTS *p = mesh->parts; const FACES *f = (const FACES *)p->faces;
    int points = p->point_count, directions = p->direction_count, triangles = f->count, tile = first_tile(tiles);
    if (tile < 0 || mesh->kind != 3 || mesh->point_count != points || points <= 0 || points + POINTS > MOST_POINTS || directions <= 0
        || directions + DIRECTIONS > MOST_DIRECTIONS || triangles <= 0 || triangles > 5000) return FALSE;
    int quads = *(const int *)&f->triangle[triangles]; const QUAD *quad = (const QUAD *)((const int *)&f->triangle[triangles] + 1);
    if (quads < 0 || quads > 5000 || 24 + (triangles + TRIANGLES) * sizeof(TRIANGLE) + quads * sizeof(QUAD) > MOST_BYTES) return FALSE;
    for (int i = 0; i < 4; i++) if (f->head[i]) return FALSE;
    int left = tile_place(tiles, tile, 0), top = tile_place(tiles, tile, 1), faces = 0;
    POINT4 *point = own[slot].point, *direction = own[slot].direction; FACES *face = (FACES *)own[slot].face;
    copy(point, p->points, points * sizeof *point);
    copy(direction, p->directions, directions * sizeof *direction);
    copy(face, f, 20 + triangles * sizeof(TRIANGLE));
    int *quads_at = (int *)&face->triangle[triangles + TRIANGLES]; QUAD *q = (QUAD *)(quads_at + 1);
    *quads_at = quads; copy(q, quad, quads * sizeof *q);
    // `holes`: the tail. It stays the game's
    #define HOLES(t) (*(const int *)(tiles + (t) * 40 + 0x20) && (t) != EYES && (t) != MOUTH)
    for (int i = 0; i < triangles; i++) {
        TRIANGLE *t = &face->triangle[i];
        if (!known(t->point, t->direction, 3, point, points, directions) || t->tile < 0 || t->tile >= 120) return FALSE;
        if (HOLES(t->tile)) continue;
        faces += t->tile == EYES || t->tile == MOUTH;
        dress(point, t->point, 3, t->tile, t->uv, left, top); t->page = 0; t->tile = tile;
    }
    for (int i = 0; i < quads; i++) {
        if (!known(q[i].point, q[i].direction, 4, point, points, directions) || q[i].tile < 0 || q[i].tile >= 120) return FALSE;
        if (HOLES(q[i].tile)) continue;
        faces += q[i].tile == EYES || q[i].tile == MOUTH;
        dress(point, q[i].point, 4, q[i].tile, q[i].uv, left, top); q[i].page = 0; q[i].tile = tile;
    }
    if (!faces) return FALSE;                           // no face: another figure than we know
    // snout and cheeks go behind the mask; the ears stay
    for (int i = 0; i < points; i++) {
        float x = point[i].x + rest[HEAD_BONE][0], y = point[i].y + rest[HEAD_BONE][1], z = size(point[i].z + rest[HEAD_BONE][2]);
        if (point[i].bone != HEAD_BONE || x <= FACE_FRONT || (y < -285 && z > 55)) continue;
        point[i].x = FACE_FRONT + (x - FACE_FRONT) * .05f - rest[HEAD_BONE][0];
    }
    for (int i = 0; i < (int)POINTS; i++) {
        const PART_POINT *v = &part_points[i];
        point[points + i] = (POINT4){ v->x - rest[v->bone][0], v->y - rest[v->bone][1], v->z - rest[v->bone][2], v->bone };
    }
    for (int i = 0; i < (int)DIRECTIONS; i++)
        direction[directions + i] = (POINT4){ part_directions[i].x / 100.f, part_directions[i].y / 100.f, part_directions[i].z / 100.f, part_directions[i].bone };
    for (int i = 0; i < (int)TRIANGLES; i++) {
        TRIANGLE *t = &face->triangle[triangles + i];
        *t = face->triangle[0];
        for (int k = 0; k < 3; k++) {
            t->uv[2 * k] = part_triangles[i].uv[2 * k] - left; t->uv[2 * k + 1] = part_triangles[i].uv[2 * k + 1] - top;
            t->point[k] = (WORD)(points + part_triangles[i].point[k]); t->direction[k] = (WORD)(directions + part_points[part_triangles[i].point[k]].direction);
        }
        t->page = 0; t->tile = tile;
    }
    face->count = triangles + TRIANGLES;
    PARTS *parts = &own[slot].parts;
    *parts = *p;
    parts->points = point; parts->faces = (BYTE *)face; parts->directions = direction;
    parts->point_count = points + POINTS; parts->direction_count = directions + DIRECTIONS;
    return TRUE;
}

DWORD model_with_parts(DWORD mesh, const BYTE *tiles) {
    const MESH *m = (const MESH *)mesh; const PARTS *p = m->parts; const FACES *f = (const FACES *)p->faces;
    static int next; int slot = 0;
    while (slot < 3 && !(own[slot].from == p && own[slot].faces == p->faces && own[slot].points == p->point_count && own[slot].triangles == f->count)) slot++;
    if (slot == 3) {                                    // a new level of detail, or the game has loaded its figures again
        slot = next; next = (next + 1) % 3;
        own[slot].from = p; own[slot].faces = p->faces; own[slot].points = p->point_count; own[slot].triangles = f->count;
        own[slot].good = make(slot, m, tiles);
    }
    if (!own[slot].good) return mesh;
    own[slot].mesh = *m;
    own[slot].mesh.parts = &own[slot].parts; own[slot].mesh.point_count = own[slot].parts.point_count;
    return (DWORD)&own[slot].mesh;
}
void model_drawn(DWORD mesh, DWORD ours) {
    ((MESH *)mesh)->light = ((MESH *)ours)->light; ((MESH *)mesh)->light_before = ((MESH *)ours)->light_before;
}
