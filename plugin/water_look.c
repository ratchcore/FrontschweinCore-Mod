// The water's own colour comes from a picture of clear water with its net of light, given by the project's owner as free
// to use (2.1.2027), made flat and repeating (assets/water.raw, 128 x 128, BGRA). It is bent by slow waves so that it
// moves; on top lie the bright threads once more, drifting the other way, and small glints.
#include "water_look.h"

static int lattice(int x, int y) {
    unsigned n = (unsigned)x * 374761393u + (unsigned)y * 668265263u;
    n = (n ^ (n >> 13)) * 1274126177u;
    return (int)((n ^ (n >> 16)) & 255);
}
// smooth noise 0..255 that repeats with the picture: cells of the given width and height (powers of two), moved by sx, sy
// in 1/256 of a dot
static int noise(int x, int y, int wide, int high, int sx, int sy, int seed) {
    int X = (x * 256 + sx) & (WATER_PICTURE * 256 - 1), Y = (y * 256 + sy) & (WATER_PICTURE * 256 - 1), cw = wide * 256, ch = high * 256;
    int nx = WATER_PICTURE / wide, ny = WATER_PICTURE / high;
    int cx = (X / cw) & (nx - 1), cy = (Y / ch) & (ny - 1);
    int fx = (X % cw) * 256 / cw, fy = (Y % ch) * 256 / ch;
    fx = fx * fx * (768 - 2 * fx) >> 16; fy = fy * fy * (768 - 2 * fy) >> 16;
    int a = lattice(cx + seed, cy), b = lattice(((cx + 1) & (nx - 1)) + seed, cy);
    int c = lattice(cx + seed, (cy + 1) & (ny - 1)), d = lattice(((cx + 1) & (nx - 1)) + seed, (cy + 1) & (ny - 1));
    int top = a + ((b - a) * fx >> 8), low = c + ((d - c) * fx >> 8);
    return top + ((low - top) * fy >> 8);
}
static int mix(int a, int b, int part) { return a + (b - a) * part / 256; }
// our own picture, out of the module this code is in
static const DWORD *photo(void) {
    static const DWORD *bits;
    if (!bits) {
        MEMORY_BASIC_INFORMATION m;
        if (!VirtualQuery(&bits, &m, sizeof m)) return NULL;
        HMODULE own = (HMODULE)m.AllocationBase;
        HRSRC found = FindResourceA(own, MAKEINTRESOURCEA(73), (LPCSTR)RT_RCDATA);
        if (found && SizeofResource(own, found) == WATER_PICTURE * WATER_PICTURE * 4) bits = LockResource(LoadResource(own, found));
    }
    return bits;
}
// the colour between the dots, x and y in 1/256 of a dot
static void sample(const DWORD *from, int x, int y, int *r, int *g, int *b) {
    int fx = x & 255, fy = y & 255, X = (x >> 8) & (WATER_PICTURE - 1), Y = (y >> 8) & (WATER_PICTURE - 1);
    int X1 = (X + 1) & (WATER_PICTURE - 1), Y1 = (Y + 1) & (WATER_PICTURE - 1);
    DWORD a = from[Y * WATER_PICTURE + X], c = from[Y * WATER_PICTURE + X1], d = from[Y1 * WATER_PICTURE + X], e = from[Y1 * WATER_PICTURE + X1];
#define PART(k) mix(mix((int)(a >> k & 255), (int)(c >> k & 255), fx), mix((int)(d >> k & 255), (int)(e >> k & 255), fx), fy)
    *r = PART(16); *g = PART(8); *b = PART(0);
}
static int up_to(int v, int most) { return v < 0 ? 0 : v > most ? most : v; }
void water_look(DWORD *body, DWORD *shine, DWORD milliseconds, WATER_SPAN *span) {
    int t = (int)(milliseconds % 4096000u);                 // every drift below comes round to its start in this time
    const DWORD *from = photo();
    span->body = 1150; span->body_x = .012f; span->body_y = .006f;
    span->shine = 1900; span->shine_x = -.009f; span->shine_y = .007f;
    for (int y = 0; y < WATER_PICTURE; y++)
        for (int x = 0; x < WATER_PICTURE; x++) {
            int at = y * WATER_PICTURE + x;
            if (!from) { body[at] = 0xFF14607Cu; shine[at] = 0; continue; }
            // two slow waves push the picture about, up to some two dots
            int dx = noise(x, y, 32, 32, t, t / 4, 11) - 128, dy = noise(x, y, 32, 32, -t / 2, t * 3 / 4, 29) - 128;
            int r, g, b, r2, g2, b2;
            sample(from, x * 256 + dx * 4, y * 256 + dy * 4, &r, &g, &b);
            // glints: where two fine layers peak at once
            int p = noise(x, y, 4, 4, t * 4, t, 503), q = noise(x, y, 4, 4, -(t * 5), t * 2, 601);
            int glint = up_to((p + q - 452) * 5, 200);
            r = mix(r, 225, glint); g = mix(g, 245, glint); b = mix(b, 255, glint);
            body[at] = 0xFF000000u | (DWORD)r << 16 | (DWORD)g << 8 | (DWORD)b;
            sample(from, x * 256 - dy * 10 + 16384, y * 256 + dx * 10 + 8192, &r2, &g2, &b2);
            int light = up_to(g2 - 140, 24);
            shine[at] = (DWORD)light << 24 | 0xC0F0F0;
        }
}
