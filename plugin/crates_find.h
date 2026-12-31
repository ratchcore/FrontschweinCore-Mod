// Finding the game's bomb crate on a texture page and painting ours in its place. Free of Windows: tests run it alone.
#define CRATE_W 64          // the game's picture (CRATE1A in a map's .mtd)
#define CRATE_H 51
#define CRATE_HITS 4

static unsigned crate_u32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (unsigned)p[3] << 24; }
static unsigned crate_u16(const unsigned char *p) { return p[0] | p[1] << 8; }
// The picture out of a map's .mtd (names of 16 bytes, place, size; then PlayStation TIMs), 5 bits a colour. 0: not there
static int crate_pattern(const unsigned char *mtd, unsigned size, unsigned short out[CRATE_W * CRATE_H]) {
    unsigned first = size, at = 0, from = 0, length = 0;
    for (; at + 24 <= first && at + 24 <= size; at += 24) {
        const char *name = (const char *)mtd + at, *want = "CRATE1A.TIM"; int i = 0;
        unsigned place = crate_u32(mtd + at + 16);
        if (place < first) first = place;
        while (i < 12 && name[i] == want[i] && want[i]) i++;
        if (!want[i] && !name[i]) { from = place; length = crate_u32(mtd + at + 20); break; }
    }
    if (!length || from > size || length > size - from || length < 20) return 0;
    const unsigned char *t = mtd + from, *end = t + length, *colours = 0;
    unsigned flags = crate_u32(t + 4), mode = flags & 7, count = 0;
    t += 8;
    if (flags & 8) {
        unsigned block = crate_u32(t); count = crate_u16(t + 8) * crate_u16(t + 10);
        if (block > (unsigned)(end - t) || 12 + 2 * count > block) return 0;
        colours = t + 12; t += block;
    }
    if (end - t < 12) return 0;
    unsigned w = crate_u16(t + 8), h = crate_u16(t + 10);
    const unsigned char *data = t + 12;
    if (mode > 1 || !colours || w * (mode ? 2 : 4) != CRATE_W || h != CRATE_H || data + 2 * w * h > end) return 0;
    for (int i = 0; i < CRATE_W * CRATE_H; i++) {
        unsigned index = mode ? data[i] : (data[i / 2] >> (i & 1) * 4) & 15;
        if (index >= count) return 0;
        out[i] = (unsigned short)(crate_u16(colours + 2 * index) & 0x7FFF);
    }
    return 1;
}
static int crate_like(unsigned argb, unsigned short five) {        // the page may hold the colour a step off
    for (int k = 0; k < 3; k++) {
        int d = (int)(argb >> (19 - 8 * k) & 31) - (int)(five >> (5 * k) & 31);
        if (d < -1 || d > 1) return 0;
    }
    return 1;
}
// where on a page of 256 x 256 the picture lies: up to CRATE_HITS places (x, y)
static int crate_find(const unsigned *page, const unsigned short *pattern, int hit[CRATE_HITS][2]) {
    int hits = 0;
    for (int y = 0; y <= 256 - CRATE_H; y++) for (int x = 0; x <= 256 - CRATE_W; x++) {
        int probe = 0;                                                  // a few points first: most places end here
        for (int i = 0; i < 24; i++) { int k = (i * 397 + 101) % (CRATE_W * CRATE_H); probe += crate_like(page[(y + k / CRATE_W) * 256 + x + k % CRATE_W], pattern[k]); }
        if (probe < 20) continue;
        int good = 0;
        for (int k = 0; k < CRATE_W * CRATE_H; k++) good += crate_like(page[(y + k / CRATE_W) * 256 + x + k % CRATE_W], pattern[k]);
        if (good * 100 < CRATE_W * CRATE_H * 92) continue;
        int close = 0;
        for (int i = 0; i < hits; i++) close |= x > hit[i][0] - 32 && x < hit[i][0] + 32 && y > hit[i][1] - 25 && y < hit[i][1] + 25;
        if (close) continue;
        hit[hits][0] = x; hit[hits][1] = y;
        if (++hits == CRATE_HITS) return hits;
    }
    return hits;
}
// the page four times as large, ours where the crate was. art: 4 * CRATE_W x 4 * CRATE_H
static void crate_paint(const unsigned *page, const unsigned *art, int hit[CRATE_HITS][2], int hits, unsigned *big) {
    for (int y = 0; y < 1024; y++) for (int x = 0; x < 1024; x++) big[y * 1024 + x] = page[(y / 4) * 256 + x / 4];
    for (int i = 0; i < hits; i++)
        for (int y = 0; y < 4 * CRATE_H; y++) for (int x = 0; x < 4 * CRATE_W; x++)
            big[(hit[i][1] * 4 + y) * 1024 + hit[i][0] * 4 + x] = art[y * 4 * CRATE_W + x];
}
