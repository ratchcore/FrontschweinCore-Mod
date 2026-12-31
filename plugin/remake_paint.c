// The new ground of the remake of "Schweineruecken": from one page of the game's tiles (only where which kind of ground
// lies is taken from it) and our own materials (assets/remake-ground.png) to a page four times as fine. No Windows in
// here, so that the preview in icons/remake_preview.py runs the very same code.
#include "remake_paint.h"

#define TILE 32
#define STEP_X 33
#define STEP_Y 34
#define GRID 7
#define SCALE 4
#define BIG (TILE * SCALE)
#define PAGE_BIG (256 * SCALE)
enum { GRASS, ROCK, EARTH, WATER, KINDS };

// the typical colours of the four kinds of ground of this map
static const int typical[KINDS][3] = { { 90, 115, 5 }, { 84, 84, 74 }, { 92, 92, 30 }, { 45, 74, 60 } };

static int limit(int v, int most) { return v < 0 ? 0 : v > most ? most : v; }
static float part(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static int noise(int x, int y) {                                // 0..255
    unsigned v = (unsigned)x * 374761393u + (unsigned)y * 668265263u;
    v = (v ^ (v >> 13)) * 1274126177u;
    return (int)((v ^ (v >> 16)) & 255);
}
static float smooth(int x, int y, int step, int seed) {         // noise of the given grain, -1..1
    int x0 = x / step, y0 = y / step;
    float fx = (float)(x % step) / step, fy = (float)(y % step) / step;
    float a = noise(x0 + seed, y0), b = noise(x0 + 1 + seed, y0), c = noise(x0 + seed, y0 + 1), d = noise(x0 + 1 + seed, y0 + 1);
    float top = a + (b - a) * fx, low = c + (d - c) * fx;
    return (top + (low - top) * fy) / 127.5f - 1;
}
static int kind_of(unsigned c) {
    int best = GRASS, apart = 1 << 30;
    for (int k = 0; k < KINDS; k++) {
        int r = (int)(c >> 16 & 255) - typical[k][0], g = (int)(c >> 8 & 255) - typical[k][1], b = (int)(c & 255) - typical[k][2];
        int d = r * r + g * g + b * b;
        if (d < apart) { apart = d; best = k; }
    }
    return best;
}

typedef struct { float share[KINDS][TILE][TILE], holes[TILE][TILE]; } COVER;     // holes: how much water is near

// how much of each kind lies around each pixel of the tile
static void cover(const unsigned *page, int left, int top, COVER *to) {
    unsigned char kind[TILE][TILE];
    for (int y = 0; y < TILE; y++) for (int x = 0; x < TILE; x++) kind[y][x] = (unsigned char)kind_of(page[(top + y) * 256 + left + x]);
    for (int y = 0; y < TILE; y++) for (int x = 0; x < TILE; x++) {
        int count[KINDS] = { 0, 0, 0, 0 };
        for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++)
            count[kind[limit(y + j, TILE - 1)][limit(x + i, TILE - 1)]] += (i ? 1 : 2) * (j ? 1 : 2);
        for (int k = 0; k < KINDS; k++) to->share[k][y][x] = count[k] / 16.0f;
        int clear = 0;
        for (int j = -2; j <= 2; j++) for (int i = -2; i <= 2; i++)
            clear += !(page[(top + limit(y + j, TILE - 1)) * 256 + left + limit(x + i, TILE - 1)] >> 24);
        to->holes[y][x] = clear / 25.0f;
    }
}
static float at(float grid[TILE][TILE], float x, float y) {     // between the four pixels around
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x > TILE - 1) x = TILE - 1;
    if (y > TILE - 1) y = TILE - 1;
    int x0 = (int)x, y0 = (int)y, x1 = limit(x0 + 1, TILE - 1), y1 = limit(y0 + 1, TILE - 1);
    float fx = x - x0, fy = y - y0;
    float a = grid[y0][x0] + (grid[y0][x1] - grid[y0][x0]) * fx, b = grid[y1][x0] + (grid[y1][x1] - grid[y1][x0]) * fx;
    return a + (b - a) * fy;
}

static void tile(const unsigned *page, int left, int top, const unsigned *atlas, int variant, unsigned *big) {
    static COVER c;
    cover(page, left, top, &c);
    for (int ty = 0; ty < BIG; ty++) for (int tx = 0; tx < BIG; tx++) {
        // ragged borders between the kinds, but none that moves at the edge of the tile: the neighbour must fit
        int edge = tx < ty ? tx : ty;
        if (BIG - 1 - tx < edge) edge = BIG - 1 - tx;
        if (BIG - 1 - ty < edge) edge = BIG - 1 - ty;
        float free = part(edge / 14.0f);
        float sx = (tx + 0.5f) / SCALE - 0.5f, sy = (ty + 0.5f) / SCALE - 0.5f;
        sx += free * (smooth(tx, ty, 16, 7 + variant * 31) * 1.7f + smooth(tx, ty, 6, 19 + variant * 31) * 0.8f);
        sy += free * (smooth(tx, ty, 16, 43 + variant * 31) * 1.7f + smooth(tx, ty, 6, 61 + variant * 31) * 0.8f);
        // where the game's tile is clear, its water shows. The coast follows the same ragged line as the grass
        float solid;
        {
            float px = sx < 0 ? 0 : sx > TILE - 1 ? TILE - 1 : sx, py = sy < 0 ? 0 : sy > TILE - 1 ? TILE - 1 : sy;
            int x0 = (int)px, y0 = (int)py, x1 = limit(x0 + 1, TILE - 1), y1 = limit(y0 + 1, TILE - 1);
            float fx = px - x0, fy = py - y0;
            #define SOLID(x, y) (page[(top + (y)) * 256 + left + (x)] >> 24 ? 1.0f : 0.0f)
            float a = SOLID(x0, y0) + (SOLID(x1, y0) - SOLID(x0, y0)) * fx, b = SOLID(x0, y1) + (SOLID(x1, y1) - SOLID(x0, y1)) * fx;
            solid = a + (b - a) * fy;
        }
        float share[KINDS], score[KINDS], best = -10, sum = 0, rgb[3] = { 0, 0, 0 }, height[KINDS];
        unsigned sample[KINDS];
        for (int k = 0; k < KINDS; k++) {
            share[k] = at(c.share[k], sx, sy);
            sample[k] = atlas[(k * 4 + variant / 4) * BIG * (4 * BIG) + ty * (4 * BIG) + (variant % 4) * BIG + tx];
            height[k] = (sample[k] >> 24) / 255.0f;
            score[k] = share[k] > 0.01f ? share[k] * 1.6f + height[k] * 0.55f : -10;
            if (score[k] > best) best = score[k];
        }
        for (int k = 0; k < KINDS; k++) {                       // the higher ground stands over the lower one
            float w = score[k] - best + 0.14f;
            if (w <= 0 || score[k] <= -10) { score[k] = 0; continue; }
            score[k] = w; sum += w;
        }
        for (int k = 0; k < KINDS; k++) {
            float w = score[k] / sum;
            if (w <= 0) continue;
            rgb[0] += w * (sample[k] >> 16 & 255); rgb[1] += w * (sample[k] >> 8 & 255); rgb[2] += w * (sample[k] & 255);
        }
        float land = score[GRASS] + score[ROCK] + score[EARTH], water = sum > 0 ? score[WATER] / sum : 0;
        float light = 1;
        // rock throws a soft shadow on what lies at its foot, and its own rim catches light
        if (share[ROCK] > 0.02f && share[ROCK] < 0.5f && land > 0) light -= 0.42f * part(share[ROCK] * 2.6f) * (1 - score[ROCK] / sum);
        if (share[ROCK] >= 0.5f && share[ROCK] < 0.8f) light += 0.16f * (score[ROCK] / sum) * part((0.8f - share[ROCK]) * 4);
        // the shore: dark wet ground, then a line of foam, then light shallow water
        float wet = share[WATER];
        if (wet > 0.04f && wet < 0.93f) {
            if (water < 0.5f) {
                float d = part(wet * 2.4f);
                light -= 0.34f * d;
                rgb[0] += (112 - rgb[0]) * d * 0.45f; rgb[1] += (94 - rgb[1]) * d * 0.45f; rgb[2] += (62 - rgb[2]) * d * 0.45f;
            } else {
                float shallow = part((0.93f - wet) * 2.4f);
                rgb[0] += (78 - rgb[0]) * shallow * 0.55f; rgb[1] += (150 - rgb[1]) * shallow * 0.55f; rgb[2] += (140 - rgb[2]) * shallow * 0.55f;
                float foam = part(1 - (wet - 0.52f < 0 ? 0.52f - wet : wet - 0.52f) / 0.2f);
                foam *= part(0.8f + smooth(tx, ty, 5, 97 + variant) * 0.7f);
                for (int k = 0; k < 3; k++) rgb[k] += (236 - rgb[k]) * foam * 0.85f;
            }
        }
        unsigned alpha = solid >= 0.5f ? 255 : 0;
        float near = at(c.holes, sx, sy);
        if (alpha && near > 0.01f) {                        // towards the water: wet sand, and foam at the very edge
            float d = part(near * 3.2f);
            rgb[0] += (128 - rgb[0]) * d * 0.55f; rgb[1] += (108 - rgb[1]) * d * 0.55f; rgb[2] += (70 - rgb[2]) * d * 0.55f;
            float foam = part((near - 0.28f) * 4.5f);
            if (solid < 0.9f) foam = 1;
            foam *= part(0.6f + smooth(tx, ty, 6, 131 + variant) * 0.9f);
            for (int k = 0; k < 3; k++) rgb[k] += (232 - rgb[k]) * foam * 0.82f;
        }
        unsigned out = alpha << 24;
        for (int k = 0; k < 3; k++) out |= (unsigned)limit((int)(rgb[k] * light), 255) << (16 - 8 * k);
        big[(top * SCALE + ty) * PAGE_BIG + left * SCALE + tx] = out;
    }
}

// The first two tiles of the first page are not ground but the two layers the game lays over its water. Ours repeat on
// all sides, so their borders carry on from the other side
static void water_layer(const unsigned *atlas, int which, int left, unsigned *big) {
    for (int y = 0; y < STEP_Y * SCALE; y++) for (int x = 0; x < STEP_X * SCALE; x++)
        big[y * PAGE_BIG + left * SCALE + x] = atlas[16 * BIG * BIG + (y % BIG) * (4 * BIG) + which * BIG + x % BIG];
}

// The game lays one tile of its own over the minefields (Language/Tims/Mine.tim, a yellow and black checker). It is no
// ground: painted as ground the yellow would turn into grass and the black into water, so it stays as the game drew it
static int mine_marker(const unsigned *page, int left, int top) {
    int yellow = 0, black = 0;
    for (int y = 0; y < TILE; y++) for (int x = 0; x < TILE; x++) {
        unsigned c = page[(top + y) * 256 + left + x];
        int r = c >> 16 & 255, g = c >> 8 & 255, b = c & 255;
        if (c >> 24 && r > 180 && g > 140 && b < 90) yellow++;
        if (c >> 24 && r < 60 && g < 60 && b < 60) black++;
    }
    return yellow > TILE * TILE / 4 && black > TILE * TILE / 4;
}

// the whole page: every tile by itself, and its border carried on into the gap
void remake_paint(const unsigned *page, const unsigned *atlas, int number, unsigned *big) {
    for (int y = 0; y < PAGE_BIG; y++) for (int x = 0; x < PAGE_BIG; x++) big[y * PAGE_BIG + x] = page[(y / SCALE) * 256 + x / SCALE];
    for (int r = 0; r < GRID; r++) for (int c = 0; c < GRID; c++) {
        int left = c * STEP_X, top = r * STEP_Y, i = number * GRID * GRID + r * GRID + c;
        if (i < 2) { water_layer(atlas, i, left, big); continue; }
        if (mine_marker(page, left, top)) continue;                 // already there, four times as large
        tile(page, left, top, atlas, (i * 7 + i / 16) % 16, big);
        unsigned *t = big + top * SCALE * PAGE_BIG + left * SCALE;
        for (int y = 0; y < BIG; y++) for (int x = BIG; x < STEP_X * SCALE; x++) t[y * PAGE_BIG + x] = t[y * PAGE_BIG + BIG - 1];
        for (int y = BIG; y < STEP_Y * SCALE; y++) for (int x = 0; x < STEP_X * SCALE; x++) t[y * PAGE_BIG + x] = t[(BIG - 1) * PAGE_BIG + x];
    }
}

// ---- the map's own files ----
// Ridge.PMG: 16 x 16 blocks of 368 bytes, the first block at the far left (x low, z high). Each has 5 x 5 points of
// height and light (WORD each) from byte 8 on. Ridge.POG: WORD count, then 94 bytes for each thing on the map.
#define SIDE 65
#define BLOCK 368
#define RECORD 94
#define CELL 512

static short word(const unsigned char *p) { return (short)(p[0] | p[1] << 8); }
static void put(unsigned char *p, int v) { p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); }
static int is(const unsigned char *record, const char *name) {
    while (*name && *record == (unsigned char)*name) { record++; name++; }
    return !*name && !*record;
}
static unsigned char *point(unsigned char *pmg, int row, int col) {      // row 0: z high
    int by = row / 4, bx = col / 4, vy = row % 4, vx = col % 4;
    if (by > 15) { by = 15; vy = 4; }
    if (bx > 15) { bx = 15; vx = 4; }
    return pmg + (by * 16 + bx) * BLOCK + 8 + (vy * 5 + vx) * 4;
}
static float heights[SIDE][SIDE];
static void read_heights(unsigned char *pmg) {
    for (int r = 0; r < SIDE; r++) for (int c = 0; c < SIDE; c++) heights[r][c] = word(point(pmg, r, c));
}
static float height_at(float col, float row) {
    if (col < 0) col = 0;
    if (row < 0) row = 0;
    if (col > SIDE - 1.001f) col = SIDE - 1.001f;
    if (row > SIDE - 1.001f) row = SIDE - 1.001f;
    int c = (int)col, r = (int)row;
    float fx = col - c, fy = row - r;
    float a = heights[r][c] + (heights[r][c + 1] - heights[r][c]) * fx;
    float b = heights[r + 1][c] + (heights[r + 1][c + 1] - heights[r + 1][c]) * fx;
    return a + (b - a) * fy;
}

// A low evening sun from the north west: what stands in its way casts a shadow, hollows and the feet of trees are darker.
// The game shades the ground with one number per point, so this is all there is to light it with.
void remake_light(unsigned char *pmg, const unsigned char *pog, unsigned pog_size) {
    static float factor[SIDE][SIDE], soft[SIDE][SIDE];
    read_heights(pmg);
    for (int r = 0; r < SIDE; r++) for (int c = 0; c < SIDE; c++) {
        float h = heights[r][c], shade = 0;
        for (int s = 1; s <= 24; s++) {                             // towards the sun: 0.75 west, 0.66 north per step
            float d = s * 0.5f, over = height_at(c - 0.75f * d, r - 0.66f * d) - (h + 40 + d * CELL * 0.55f);
            float v = part(over / 260);
            if (v > shade) shade = v;
        }
        float around = 0;
        for (int j = -2; j <= 2; j++) for (int i = -2; i <= 2; i++) around += heights[limit(r + j, SIDE - 1)][limit(c + i, SIDE - 1)];
        float hollow = part((around / 25 - h) / 700);
        float slope = (heights[r][limit(c + 1, SIDE - 1)] - heights[r][limit(c - 1, SIDE - 1)]) * 0.75f
                    + (heights[limit(r + 1, SIDE - 1)][c] - heights[limit(r - 1, SIDE - 1)][c]) * 0.66f;
        float facing = slope / 1500;                                // rises away from the sun: it faces it
        if (facing > 1) facing = 1;
        if (facing < -1) facing = -1;
        factor[r][c] = (1.03f + 0.15f * facing) * (1 - 0.38f * shade) * (1 - 0.24f * hollow);
    }
    for (int r = 0; r < SIDE; r++) for (int c = 0; c < SIDE; c++) {     // soft edges
        float sum = 0;
        for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++)
            sum += factor[limit(r + j, SIDE - 1)][limit(c + i, SIDE - 1)] * ((i ? 1 : 2) * (j ? 1 : 2));
        soft[r][c] = sum / 16;
    }
    int n = pog_size >= 2 ? (unsigned short)word(pog) : 0;
    for (int k = 0; k < n && 2 + (k + 1) * RECORD <= (int)pog_size; k++) {
        const unsigned char *o = pog + 2 + k * RECORD;
        float deep = o[0] == 'T' && o[1] == 'R' ? 0.34f : o[0] == 'B' && o[1] == 'U' ? 0.26f : o[0] == 'S' && o[1] == 'T' ? 0.22f : 0;
        if (!deep) continue;
        float col = (word(o + 32) + 16384) / (float)CELL, row = 64 - (word(o + 36) + 16384) / (float)CELL;
        for (int r = (int)row - 2; r <= (int)row + 3; r++) for (int c = (int)col - 2; c <= (int)col + 3; c++) {
            if (r < 0 || c < 0 || r >= SIDE || c >= SIDE) continue;
            float d = (c - col - 0.5f) * (c - col - 0.5f) + (r - row - 0.4f) * (r - row - 0.4f);
            if (d < 4) soft[r][c] *= 1 - deep * (1 - d / 4);
        }
    }
    for (int by = 0; by < 16; by++) for (int bx = 0; bx < 16; bx++) for (int v = 0; v < 25; v++) {
        unsigned char *p = pmg + (by * 16 + bx) * BLOCK + 8 + v * 4;
        int old = (unsigned short)word(p + 2);
        int now = (int)(old * soft[by * 4 + v / 5][bx * 4 + v % 5]);
        put(p + 2, now < 60 ? (old < 60 ? old : 60) : now > 255 ? 255 : now);
    }
}

// More trees and bushes on the rim around the battlefield, where nobody fights: copies of the map's own
int remake_things(unsigned char *pmg, const unsigned char *pog, unsigned pog_size, unsigned char *out, unsigned room) {
    if (pog_size < 2) return 0;
    int n = (unsigned short)word(pog), added = 0;
    if (2 + n * RECORD > (int)pog_size || pog_size + REMAKE_MOST * RECORD > room) return 0;
    for (unsigned i = 0; i < pog_size; i++) out[i] = pog[i];
    const unsigned char *tree = 0, *bush = 0;
    int id = 0;
    for (int k = 0; k < n; k++) {
        const unsigned char *o = pog + 2 + k * RECORD;
        if (!tree && is(o, "TREEG")) tree = o;
        if (!bush && is(o, "BUSH2")) bush = o;
        if ((unsigned short)word(o + 38) > id) id = (unsigned short)word(o + 38);
    }
    if (!tree || !bush) return 0;
    read_heights(pmg);
    unsigned char *end = out + 2 + n * RECORD;
    for (int i = 0; i < 400 && added < REMAKE_MOST; i++) {
        int x = noise(i, 11) * 100 + noise(i, 12) % 100 - 12800, z = noise(i, 23) * 100 + noise(i, 24) % 100 - 12800;
        x = x * 30600 / 25600; z = z * 30600 / 25600;
        int ax = x < 0 ? -x : x, az = z < 0 ? -z : z, far = ax > az ? ax : az;
        if (far < 12900 || far > 15400) continue;                  // only the rim
        float col = (x + 16384) / (float)CELL, row = 64 - (z + 16384) / (float)CELL;
        float h = height_at(col, row);
        if (h < 1200) continue;                                     // not in the river or at its banks
        int close = 0;
        for (int k = 0; k < n + added; k++) {
            const unsigned char *o = out + 2 + k * RECORD;
            int dx = word(o + 32) - x, dz = word(o + 36) - z;
            if (dx < 1300 && dx > -1300 && dz < 1300 && dz > -1300) close = 1;
        }
        if (close) continue;
        int is_tree = added % 3 != 2;
        const unsigned char *from = is_tree ? tree : bush;
        for (int b = 0; b < RECORD; b++) end[b] = from[b];
        put(end + 32, x); put(end + 34, (int)h + (is_tree ? 352 : 224)); put(end + 36, z);
        put(end + 38, ++id);
        put(end + 42, noise(i, 31) * 16);                           // turned: 4096 once around
        end += RECORD; added++;
    }
    put(out, n + added);
    return 2 + (n + added) * RECORD + (int)(pog_size - 2 - n * RECORD);
}
