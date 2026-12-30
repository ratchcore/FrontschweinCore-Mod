// The ground of a battle with textures four times as fine. The game's tiles are 32 x 32 pixels in 16 colours. The renderer
// (_d3d.dll) collects them on pages of 256 x 256, in a grid of 33 x 34 pixels, in ordinary memory; afUploadGroundTextures
// then copies every page to a surface of the graphics card. After it we put a surface of 1024 x 1024 in that place: the
// places of the tiles on a page are fractions, so nothing else changes. The pictures are made from the player's own game
// while it runs. Water is one of these tiles too. FrontschweinCore.ini, [Grafik] HDBoden=0 switches it off.
#include "hud.h"
#include "sheet.h"
#include "skin.h"
#include "terrain.h"
#include "remake.h"
#include "remake_paint.h"

#define U32(a) (*(volatile DWORD *)(a))
#define UPLOAD_GROUND 0x7530        // afUploadGroundTextures: mov eax, [page count]; sub esp, 0x7C
#define GROUND_PAGES  0x4CF90       // for each page, 0xD4 bytes: the card's surface, the one in memory
#define PAGE_BYTES    0xD4
#define GROUND_COUNT  0x1AB94B0
#define CURRENT       0x1AB9490
#define DEVICE        0x1AB9470
#define METHOD(object, offset, ...) ((HRESULT (WINAPI *)(__VA_ARGS__))(*(DWORD **)(object))[(offset) / 4])
#define TILE 32
#define STEP_X 33
#define STEP_Y 34
#define GRID 7
#define SCALE 4                     // SHEET_SIZE / 256

typedef struct {                    // DDSURFACEDESC2
    DWORD size, flags, height, width; LONG pitch; DWORD back, levels, alpha_depth, reserved; BYTE *pixels;
    DWORD keys[8]; struct { DWORD size, flags, fourcc, bits, red, green, blue, alpha; } format; DWORD caps, caps2, caps3, caps4, stage;
} DESC;

static BYTE *d3d;

static DWORD take(DWORD value, DWORD mask) {                 // the 8 bits at the place of the mask
    int low = 0, bits = 0;
    if (!mask) return 0;
    while (!(mask >> low & 1)) low++;
    while (low + bits < 32 && mask >> (low + bits) & 1) bits++;
    DWORD v = (value & mask) >> low;
    return bits >= 8 ? v >> (bits - 8) : v * 255 / ((1u << bits) - 1);
}
// the page in ordinary memory, as 32 bit pixels. Shores have places to see through, to the water below: the alpha of each
// pixel is kept in the top byte
BOOL terrain_read_page(void *surface, DWORD *to) {
    DESC d; ZeroMemory(&d, sizeof d); d.size = sizeof d;
    if (METHOD(surface, 0x64, void *, void *, DESC *, DWORD, HANDLE)(surface, NULL, &d, 0x11, NULL)) return FALSE;     // Lock, wait, to read
    BOOL ok = d.width == 256 && d.height == 256 && d.pixels && (d.format.bits == 32 || d.format.bits == 16);
    for (int y = 0; ok && y < 256; y++) for (int x = 0; x < 256; x++) {
        DWORD v = d.format.bits == 32 ? ((DWORD *)(d.pixels + y * d.pitch))[x] : ((WORD *)(d.pixels + y * d.pitch))[x];
        DWORD a = d.format.alpha ? take(v, d.format.alpha) : 255;
        to[y * 256 + x] = a << 24 | take(v, d.format.red) << 16 | take(v, d.format.green) << 8 | take(v, d.format.blue);
    }
    if (ok) {
        static int told;
        DWORD clear = 0, part = 0;
        for (int i = 0; i < 256 * 256; i++) { DWORD a = to[i] >> 24; if (!a) clear++; else if (a < 255) part++; }
        if (told++ < 8) {
            char text[140];
            wsprintfA(text, "Boden: Seite %u Bit, Masken %X %X %X %X, durchsichtig %u, halb %u",
                      d.format.bits, d.format.red, d.format.green, d.format.blue, d.format.alpha, clear, part);
            note(text);
        }
    }
    METHOD(surface, 0x80, void *, RECT *)(surface, NULL);
    return ok;
}

static int limit(int v, int most) { return v < 0 ? 0 : v > most ? most : v; }
// The 16 colours are mixed with dots: each pixel takes part of the mean of those around it that are much like it
static void calm(const DWORD *page, int left, int top, int out[TILE][TILE][3]) {
    for (int y = 0; y < TILE; y++) for (int x = 0; x < TILE; x++) {
        DWORD c = page[(top + y) * 256 + left + x];
        int sum[3] = { 0, 0, 0 }, n = 0;
        for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) {
            DWORD o = page[(top + limit(y + j, TILE - 1)) * 256 + left + limit(x + i, TILE - 1)];
            int apart = 0;
            for (int k = 0; k < 24; k += 8) { int d = (int)(c >> k & 255) - (int)(o >> k & 255); apart += d < 0 ? -d : d; }
            if (apart > 72) continue;                                         // an edge stays one
            for (int k = 0; k < 3; k++) sum[k] += o >> (16 - 8 * k) & 255;
            n++;
        }
        for (int k = 0; k < 3; k++) out[y][x][k] = ((int)(c >> (16 - 8 * k) & 255) + sum[k] / n) / 2;
    }
}
static int noise(int x, int y) {                            // -128..127
    unsigned v = (unsigned)x * 374761393u + (unsigned)y * 668265263u;
    v = (v ^ (v >> 13)) * 1274126177u;
    return (int)((v ^ (v >> 16)) & 255) - 128;
}
// Structure the small pictures do not have, one pattern for each kind of ground. A pattern repeats exactly after the width
// of a tile, so it goes on from one tile to the next. Values are added to the brightness.
#define BIG (TILE * SCALE)
enum { GRASS, EARTH, SNOW, WATER, KINDS };
static signed char pattern[KINDS][BIG][BIG];

static void dab(signed char at[BIG][BIG], int x, int y, int value) {
    signed char *p = &at[y & (BIG - 1)][x & (BIG - 1)];
    *p = (signed char)value;
}
static int smooth_noise(int x, int y, int step, int seed) {     // noise of the given grain, periodic over a tile
    int n = BIG / step, x0 = x / step, y0 = y / step, fx = x % step, fy = y % step;
    int a = noise(x0 % n + seed, y0 % n), b = noise((x0 + 1) % n + seed, y0 % n);
    int c = noise(x0 % n + seed, (y0 + 1) % n), d = noise((x0 + 1) % n + seed, (y0 + 1) % n);
    return ((a * (step - fx) + b * fx) * (step - fy) + (c * (step - fx) + d * fx) * fy) / (step * step);
}
static unsigned chance(unsigned *state) { *state = *state * 1103515245u + 12345u; return *state >> 16; }
static void make_patterns(void) {
    unsigned r = 7;
    for (int y = 0; y < BIG; y++) for (int x = 0; x < BIG; x++) {
        pattern[GRASS][y][x] = (signed char)(smooth_noise(x, y, 8, 11) / 12 - 6);
        pattern[EARTH][y][x] = (signed char)(smooth_noise(x, y, 16, 23) / 12 + smooth_noise(x, y, 4, 41) / 14);
        pattern[SNOW][y][x] = (signed char)(smooth_noise(x, y, 16, 57) / 16 + noise(x, y) / 24);
        pattern[WATER][y][x] = (signed char)(smooth_noise(x, y, 32, 71) / 14 + smooth_noise(x, y, 16, 89) / 18);
    }
    for (int i = 0; i < 700; i++) {                              // blades of grass, darker at the foot
        int x = chance(&r) % BIG, y = chance(&r) % BIG, length = 4 + chance(&r) % 7, lean = (int)(chance(&r) % 5) - 2;
        int bright = 8 + chance(&r) % 22;
        for (int k = 0; k < length; k++) {
            int at = x + lean * k / length;
            dab(pattern[GRASS], at, y - k, bright * (k + 2) / (length + 1));
            dab(pattern[GRASS], at + 1, y - k, -18);              // its shadow
        }
    }
    for (int i = 0; i < 160; i++) {                              // small stones and clods, lit from above
        int x = chance(&r) % BIG, y = chance(&r) % BIG, radius = 1 + chance(&r) % 3, bright = 8 + chance(&r) % 18;
        for (int j = -radius; j <= radius; j++) for (int k = -radius; k <= radius; k++) {
            if (j * j + k * k > radius * radius) continue;
            dab(pattern[EARTH], x + k, y + j, bright - (j + radius) * bright / radius);
        }
    }
    for (int i = 0; i < 26; i++) {                               // short glints lying on the water, thin at both ends
        int x = chance(&r) % BIG, y = chance(&r) % BIG, length = 8 + chance(&r) % 14, bright = 10 + chance(&r) % 16;
        for (int k = 0; k < length; k++) {
            int part = bright * 4 * k * (length - k) / (length * length), bend = 4 * k * (length - k) / (length * length) * 2;
            dab(pattern[WATER], x + k, y - bend, part);
            dab(pattern[WATER], x + k, y - bend + 1, part / 2);
        }
    }
}
// how much of each kind a colour is, in 1/256
static void kinds_of(int red, int green, int blue, int share[KINDS]) {
    int light = (red + green + blue) / 3;
    int snow = limit((light - 150) * 6, 256);
    int water = limit((blue - red - 10) * 8, 256) * (256 - snow) >> 8;
    int grass = limit((green - red + 4) * 12, 256) * (256 - snow - water) >> 8;
    share[SNOW] = snow; share[WATER] = water; share[GRASS] = grass; share[EARTH] = 256 - snow - water - grass;
}

// Catmull-Rom weights for the four places inside a source pixel, in 1/1024. Target pixel t lies at (t + 0.5) / 4 - 0.5
static const int curve[4][4] = { { -75, 399, 745, -45 }, { -11, 101, 987, -53 }, { -53, 987, 101, -11 }, { -45, 745, 399, -75 } };
static const int first[4] = { -2, -2, -1, -1 };             // where the four source pixels start

// A clear pixel has no colour of its own. It gets that of the nearest ones that have, or a dark rim would show
static void spread(const DWORD *page, int left, int top, int in[TILE][TILE][3]) {
    static BYTE has[TILE][TILE], next[TILE][TILE];
    for (int y = 0; y < TILE; y++) for (int x = 0; x < TILE; x++) has[y][x] = page[(top + y) * 256 + left + x] >> 24 != 0;
    for (int round = 0; round < 3; round++) {
        for (int y = 0; y < TILE; y++) for (int x = 0; x < TILE; x++) {
            next[y][x] = has[y][x];
            if (has[y][x]) continue;
            int sum[3] = { 0, 0, 0 }, n = 0;
            for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) {
                int a = limit(x + i, TILE - 1), b = limit(y + j, TILE - 1);
                if (has[b][a]) { for (int k = 0; k < 3; k++) sum[k] += in[b][a][k]; n++; }
            }
            if (n) { for (int k = 0; k < 3; k++) in[y][x][k] = sum[k] / n; next[y][x] = 1; }
        }
        for (int y = 0; y < TILE; y++) for (int x = 0; x < TILE; x++) has[y][x] = next[y][x];
    }
}
static void enlarge(const DWORD *page, int left, int top, DWORD *big) {
    int in[TILE][TILE][3];
    calm(page, left, top, in);
    spread(page, left, top, in);
    for (int ty = 0; ty < TILE * SCALE; ty++) for (int tx = 0; tx < TILE * SCALE; tx++) {
        const int *wx = curve[tx % SCALE], *wy = curve[ty % SCALE];
        int x0 = tx / SCALE + first[tx % SCALE], y0 = ty / SCALE + first[ty % SCALE], c[3] = { 0, 0, 0 };
        for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) {
            const int *p = in[limit(y0 + j, TILE - 1)][limit(x0 + i, TILE - 1)];
            for (int k = 0; k < 3; k++) c[k] += (p[k] * wx[i] >> 4) * wy[j] >> 6;          // in all: >> 10, twice
        }
        int rgb[3], share[KINDS], add = 0;
        for (int k = 0; k < 3; k++) rgb[k] = limit(c[k] >> 10, 255);
        kinds_of(rgb[0], rgb[1], rgb[2], share);
        for (int k = 0; k < KINDS; k++) add += pattern[k][ty][tx] * share[k];
        // darker ground gets less, and a little fine grain lies over all
        int light = (rgb[0] + rgb[1] + rgb[2]) / 3;
        add = (add >> 8) * (96 + light) / 224 + noise(left * SCALE + tx, top * SCALE + ty) / 40;
        // how clear: between the four source pixels around, then cut where the original has only clear or solid
        int sx = tx * 2 + 1 - SCALE, sy = ty * 2 + 1 - SCALE, ax = sx < 0 ? 0 : sx / (2 * SCALE), ay = sy < 0 ? 0 : sy / (2 * SCALE);
        int fx = sx < 0 ? 0 : sx % (2 * SCALE), fy = sy < 0 ? 0 : sy % (2 * SCALE), bx = limit(ax + 1, TILE - 1), by = limit(ay + 1, TILE - 1);
        #define ALPHA(x, y) ((int)(page[(top + (y)) * 256 + left + (x)] >> 24))
        int p = ALPHA(ax, ay), q = ALPHA(bx, ay), u = ALPHA(ax, by), w = ALPHA(bx, by);
        int alpha = ((p * (2 * SCALE - fx) + q * fx) * (2 * SCALE - fy) + (u * (2 * SCALE - fx) + w * fx) * fy) / (4 * SCALE * SCALE);
        if ((p == 0 || p == 255) && (q == 0 || q == 255) && (u == 0 || u == 255) && (w == 0 || w == 255)) alpha = alpha >= 128 ? 255 : 0;
        DWORD out = (DWORD)alpha << 24;
        for (int k = 0; k < 3; k++) out |= (DWORD)limit(rgb[k] + add * (k == 2 ? 3 : 4) / 4, 255) << (16 - 8 * k);
        big[(top * SCALE + ty) * SHEET_SIZE + left * SCALE + tx] = out;
    }
}
// the whole page: every tile by itself, so that none takes colour from its neighbour, and its border carried on into the gap
static void paint(const DWORD *page, DWORD *big) {
    for (int y = 0; y < SHEET_SIZE; y++) for (int x = 0; x < SHEET_SIZE; x++) {
        DWORD v = page[(y / SCALE) * 256 + x / SCALE];
        big[y * SHEET_SIZE + x] = v;
    }
    for (int r = 0; r < GRID; r++) for (int c = 0; c < GRID; c++) {
        int left = c * STEP_X, top = r * STEP_Y, w = TILE * SCALE;
        enlarge(page, left, top, big);
        DWORD *tile = big + top * SCALE * SHEET_SIZE + left * SCALE;
        for (int y = 0; y < w; y++) for (int x = w; x < STEP_X * SCALE; x++) tile[y * SHEET_SIZE + x] = tile[y * SHEET_SIZE + w - 1];
        for (int y = w; y < STEP_Y * SCALE; y++) for (int x = 0; x < STEP_X * SCALE; x++) tile[y * SHEET_SIZE + x] = tile[(w - 1) * SHEET_SIZE + x];
    }
}

static int plain;                   // the finer ground of every map is on
static void enhance(void) {
    DWORD count = U32(d3d + GROUND_COUNT), done = 0, start = GetTickCount();
    char text[100];
    if (!count || count > 32 || !U32(d3d + DEVICE)) return;
    static BOOL made; if (!made) { made = TRUE; make_patterns(); }
    DWORD *page = VirtualAlloc(NULL, 256 * 256 * 4 + SHEET_SIZE * SHEET_SIZE * 4, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!page) return;
    DWORD *big = page + 256 * 256;
    for (DWORD i = 0; i < count; i++) {
        void **slot = (void **)(d3d + GROUND_PAGES + i * PAGE_BYTES);
        if (!slot[0] || !slot[1] || !terrain_read_page(slot[1], page)) continue;
        const unsigned *atlas = remake_ground() ? remake_atlas() : NULL;
        if (atlas) remake_paint((const unsigned *)page, atlas, i, (unsigned *)big);
        else if (plain) paint(page, big);
        else continue;
        void *card = sheet_make(d3d, big);
        if (!card) break;                                                   // no memory left: the rest stays as it is
        if (*(void **)(d3d + CURRENT) == slot[0]) *(void **)(d3d + CURRENT) = NULL;
        sheet_drop(slot[0]);
        slot[0] = card;                                                     // the renderer releases it with its own
        done++;
    }
    VirtualFree(page, 0, MEM_RELEASE);
    void *device = *(void **)(d3d + DEVICE);
    if (done) METHOD(device, 0x94, void *, DWORD, DWORD, DWORD)(device, 0, 18, 3);          // blend the smaller sizes far away
    wsprintfA(text, "Boden: %u von %u Seiten mit feinen Texturen (%u ms)", done, count, GetTickCount() - start);
    note(text);
}

static DWORD (__cdecl *original)(void);
static DWORD __cdecl upload_ground(void) {
    DWORD result = original();
    enhance();
    return result;
}
static BOOL hook(void) {
    static BYTE back[16] __attribute__((aligned(16)));
    BYTE *p = d3d + UPLOAD_GROUND; DWORD old;
    if (p[0] != 0xA1 || U32(p + 1) != (DWORD)d3d + GROUND_COUNT || p[5] != 0x83 || p[6] != 0xEC || p[7] != 0x7C) return FALSE;
    // the first instruction moves to `back`, which then goes on in the original
    for (int i = 0; i < 5; i++) back[i] = p[i];
    back[5] = 0xE9; U32(back + 6) = (DWORD)(p + 5) - (DWORD)(back + 10);
    if (!VirtualProtect(back, sizeof back, PAGE_EXECUTE_READWRITE, &old)) return FALSE;
    original = (DWORD (__cdecl *)(void))back;
    if (!VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old)) return FALSE;
    p[0] = 0xE9; U32(p + 1) = (DWORD)upload_ground - (DWORD)(p + 5);
    VirtualProtect(p, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
    return TRUE;
}
static DWORD WINAPI wait_for_renderer(LPVOID param) {
    while (!(d3d = renderer())) Sleep(20);
    note(hook() ? "Boden: feine Texturen sind an" : "Boden: unerwarteter Code, das Original bleibt");
    return 0;
}
void start_terrain(HMODULE self) {
    char path[MAX_PATH + 24];
    DWORD n = GetModuleFileNameA(self, path, MAX_PATH);
    while (n && path[n - 1] != '\\') n--;
    lstrcpyA(path + n, "FrontschweinCore.ini");
    plain = GetPrivateProfileIntA("Grafik", "HDBoden", 1, path) != 0;
    if (!plain && !remake_on()) return;
    HANDLE t = CreateThread(NULL, 0, wait_for_renderer, NULL, 0, NULL);
    if (t) CloseHandle(t);
}
