// The map of a battle in the look of FrontschweinCore, started by FC_MAP=1.
//
// The game's renderer (_d3d.dll) draws the map at the end of every picture from data it holds itself: the ground as 65 x 65
// points, the things on the map and the direction of the view. Its one call of that drawing goes through map_drawn(), which
// copies the data instead, and a thread of its own draws it into a window above the game. With the map switched off, or if
// anything is not as expected, the original is drawn.
#include "hud.h"
#include "draw.h"

#define U32(a) (*(volatile DWORD *)(a))
#define GAME      U32(0x537F24)
// all in _d3d.dll, from its start
#define DRAW_CALL 0x4AEE            // call 0x9810
#define DRAW_MAP  0x9810            // cdecl(place): 0 if the game shows no map, else where
#define GROUND    0x1AFAA38         // 65 x 65 points of 104 bytes, x first: +0 height (float), +0x30 kind, 0x40 = mine
#define VIEW_TURN 0x2C530           // 4096 = once around
#define COSINES   0x1ADA2E0         // 4096 floats
#define SINES     0x1B66050
#define THINGS    0x1AB94C0         // how many
#define PLACES    0x1AB8F20         // 4 WORDs each: x, height, z
#define KINDS     0x13E4C0          // DWORD each: low byte 0 = pig, 4 = something to pick up, which one in the next byte
#define COLOURS   0x1AB8B18         // DWORD each, of the pigs

#define SIDE     65
#define SPACING  512                // between two points; the middle of the map is 0, 0
#define HALF     20000              // shown around the middle: the ground (16384) and a margin
#define MOST     128
enum { PIG, CRATE, HEALTH, PROPAGANDA };

typedef struct { short x, z, kind; DWORD colour; } THING;
typedef struct {
    int turn, count, current;       // current: the pig whose turn it is, or -1
    THING thing[MOST];
} SCENE;
typedef struct { unsigned char kind[SIDE][SIDE], light[SIDE][SIDE]; } GROUND_COPY;

// ---- in the game's thread ----
static CRITICAL_SECTION lock;
static SCENE shown;                 // guarded by lock
static GROUND_COPY ground;          // guarded by lock
static volatile LONG ground_new;
static volatile DWORD last_call;    // no more calls: no battle
static volatile LONG ready;         // the window can show the map
static BYTE *d3d;
static void (__cdecl *original)(DWORD);

static void copy_ground(void) {
    static float height[SIDE][SIDE]; static GROUND_COPY now;
    float low = 1e9f, high = -1e9f;
    for (int x = 0; x < SIDE; x++)
        for (int z = 0; z < SIDE; z++) {
            const BYTE *p = d3d + GROUND + (x * SIDE + z) * 104;
            float h = *(const float *)p;
            if (!(h > -1e6f && h < 1e6f)) h = 0;
            height[x][z] = h; now.kind[x][z] = p[0x30] & 0x5F;
            if (h < low) low = h;
            if (h > high) high = h;
        }
    float scale = high > low ? 255 / (high - low) : 0;
    for (int x = 0; x < SIDE; x++)
        for (int z = 0; z < SIDE; z++) now.light[x][z] = (unsigned char)(int)((height[x][z] - low) * scale);
    if (same((const BYTE *)&now, (const BYTE *)&ground, sizeof now)) return;
    EnterCriticalSection(&lock); CopyMemory(&ground, &now, sizeof now); LeaveCriticalSection(&lock);
    InterlockedExchange(&ground_new, 1);
}
static void copy_scene(void) {
    static SCENE now;
    ZeroMemory(&now, sizeof now);
    now.turn = U32(d3d + VIEW_TURN) & 0xFFF; now.current = -1;
    DWORD n = U32(d3d + THINGS); if (n > 256) n = 0;
    for (DWORD i = 0; i < n && now.count < MOST; i++) {
        DWORD kind = U32(d3d + KINDS + i * 4); const short *p = (const short *)(d3d + PLACES + i * 8); int which;
        if ((kind & 0xFF) == 0) which = PIG;
        else if ((kind & 0xFF) == 4 && (kind >> 8) < 4) which = (kind >> 8) == 1 ? HEALTH : (kind >> 8) == 3 ? PROPAGANDA : CRATE;
        else continue;
        THING *t = &now.thing[now.count++];
        t->x = p[0]; t->z = p[2]; t->kind = (short)which; t->colour = which == PIG ? U32(d3d + COLOURS + i * 4) | 0xFF000000 : 0;
    }
    // which of them has the turn: the one where the game's current pig stands
    DWORD game = GAME, player = game ? U32(game + 0x4FC) : 0, pig = player ? U32(player + 0x10) : 0, body = pig ? U32(pig + 0x18) : 0;
    if (body) {
        float x = *(const float *)(body + 4), z = *(const float *)(body + 12), best = 700.0f * 700.0f;
        for (int i = 0; i < now.count; i++) {
            float dx = now.thing[i].x - x, dz = now.thing[i].z - z, d = dx * dx + dz * dz;
            if (now.thing[i].kind == PIG && d < best) { best = d; now.current = i; }
        }
    }
    EnterCriticalSection(&lock); CopyMemory(&shown, &now, sizeof now); LeaveCriticalSection(&lock);
}
static void __cdecl map_drawn(DWORD place) {
    static DWORD ground_read;
    if (!ready) { original(place); return; }
    if (!place) return;             // the game shows no map now
    DWORD tick = GetTickCount();
    if (tick - ground_read > 500 || tick - last_call > 500) { copy_ground(); ground_read = tick; }
    copy_scene();
    last_call = tick;
}
static BOOL replace_call(void) {
    static const BYTE start[] = { 0xB8, 0x68, 0x26, 0x00, 0x00, 0xE8 };
    BYTE *site; DWORD old;
    site = d3d + DRAW_CALL;
    // the target may have been redirected by another fix: then that is what runs when the new map is off
    if (site[0] != 0xE8 || !same(d3d + DRAW_MAP, start, sizeof start)) return FALSE;
    original = (void (__cdecl *)(DWORD))(site + 5 + *(LONG *)(site + 1));
    if (!VirtualProtect(site, 5, PAGE_EXECUTE_READWRITE, &old)) return FALSE;
    InterlockedExchange((LONG *)(site + 1), (LONG)((BYTE *)map_drawn - site - 5));
    VirtualProtect(site, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, 5);
    return TRUE;
}

// ---- drawing ---- the panel is 600 x 690 units, the map 536 x 536 of them at 32, 88
#define PANEL_W 600
#define PANEL_H 690
#define KEYS_H 64             // more, for the line with the keys of the new controls
#define MAP_X 32
#define MAP_Y 88
#define MAP_W 536
#define PINK  0xFFFF2E93
#define OLIVE 0xFF8FA65A
#define WHITE 0xFFFFFFFF
#define INK   0xFF21141F

static void shape(REAL x, REAL y, REAL w, REAL h, REAL r, DWORD fill, DWORD line, REAL width) {
    GP path = rounded(x, y, w, h, r), brush, pen;
    if (fill && !GdipCreateSolidFill(fill, &brush)) { GdipFillPath(g, brush, path); GdipDeleteBrush(brush); }
    if (line && !GdipCreatePen1(line, width, 0, &pen)) { GdipDrawPath(g, pen, path); GdipDeletePen(pen); }
    GdipDeletePath(path);
}
static void disc(REAL x, REAL y, REAL r, DWORD fill) {
    GP brush; if (!GdipCreateSolidFill(fill, &brush)) { GdipFillEllipse(g, brush, x - r, y - r, 2 * r, 2 * r); GdipDeleteBrush(brush); }
}
static void words(int face, REAL size, DWORD colour, REAL x, REAL y, const WCHAR *s) {
    static GP left; if (!left && !GdipCreateStringFormat(0x1000, 0, &left)) GdipSetStringFormatLineAlign(left, 1);
    RectF b = { x, y - size, 400, 2 * size }; text(face, size, colour, left, b, s);
}
static void slanted(REAL x, REAL y, REAL w, REAL h, REAL lean) {
    PointF p[4] = { { x + lean, y }, { x + w + lean, y }, { x + w, y + h }, { x, y + h } }; GP brush;
    if (!GdipCreateSolidFill(OLIVE, &brush)) { GdipFillPolygon2(g, brush, p, 4); GdipDeleteBrush(brush); }
}
// A key on the keyboard with what it does
static REAL key_hint(REAL x, REAL y, const WCHAR *key, const WCHAR *does) {
    shape(x, y - 19, 38, 38, 8, 0xFF3A2440, 0xFFFF2E93, 3);
    RectF b = { x, y - 19, 38, 38 }; text(BOLD, 24, WHITE, centred, b, key);
    words(SEMI, 25, 0xFFE1D7E4, x + 50, y, does);
    return x + 260;
}
static void draw_plate(int tall) {
    for (int i = 4; i > 0; i--) shape(8, 8, PANEL_W - 16, tall - 16, 24, 0, 0x16FF2E93, 2 + i * 3.0f);
    shape(8, 8, PANEL_W - 16, tall - 16, 24, 0xF0221624, 0xFFD62E80, 5);
    shape(20, 20, PANEL_W - 40, tall - 40, 18, 0, 0xFF603E62, 2);
    for (int i = 0; i < 4; i++) slanted(48 + i * 22.0f, 2, 12, 14, 10);
    shape(160, 6, 340, 5, 2, PINK, 0, 0);
    slanted(PANEL_W - 114, tall - 18, 56, 14, 10);
    disc(47, 55, 7, OLIVE);
    words(BOLD, 38, WHITE, 66, 55, TR(L"KARTE", L"MAP"));
    RectF b = { 300, 40, 264, 30 }; text(SEMI, 22, 0xFFA58DA3, right, b, L"FrontschweinCore");
    if (tall > PANEL_H) {
        shape(46, 682, PANEL_W - 92, 2, 1, 0xFF603E62, 0, 0);
        key_hint(key_hint(70, 716, L"G", TR(L"= Denken", L"= Think")), 716, L"H", TR(L"= Treten", L"= Kick"));
    }
}

// The ground, straight into the pixels of the page: the view looks up, as in the original
typedef struct { int r, g, b; } RGBI;
// mud, grass, metal, wood, water, stone, rock, sand, ice, snow, quagmire, lava
static const RGBI kinds[13] = { { 112, 90, 68 }, { 92, 112, 56 }, { 122, 118, 132 }, { 134, 96, 58 }, { 66, 94, 156 }, { 104, 96, 110 },
    { 96, 84, 100 }, { 176, 150, 100 }, { 176, 214, 222 }, { 208, 210, 224 }, { 88, 76, 50 }, { 226, 108, 46 }, { 72, 62, 74 } };
#define WATER 4
#define LAVA 11
static void draw_ground(const GROUND_COPY *map, int turn, DWORD *bits, int stride, int left, int top, int side) {
    static RGBI colour[SIDE][SIDE];
    for (int x = 0; x < SIDE; x++)
        for (int z = 0; z < SIDE; z++) {
            int k = map->kind[x][z] & 0x1F; if (k > 12) k = 12;
            RGBI c = kinds[k]; int light = k == WATER || k == LAVA ? 256 : 190 + map->light[x][z] * 130 / 255;
            colour[x][z].r = c.r * light >> 8; colour[x][z].g = c.g * light >> 8; colour[x][z].b = c.b * light >> 8;
        }
    float c = ((const float *)(d3d + COSINES))[turn], s = ((const float *)(d3d + SINES))[turn];
    float unit = 2.0f * HALF / side;
    int corner = side * 16 / MAP_W;                                                 // round corners, as the frame
    for (int py = 0; py < side; py++) {
        float v = HALF - (py + .5f) * unit;                                         // up on the screen
        for (int px = 0; px < side; px++) {
            int cx = px < corner ? corner - px : px >= side - corner ? px - (side - corner - 1) : 0, cy = py < corner ? corner - py : py >= side - corner ? py - (side - corner - 1) : 0;
            if (cx && cy && cx * cx + cy * cy > corner * corner) continue;
            float u = (px + .5f) * unit - HALF;                                     // to the right
            float gx = (u * s + v * c + 16384) / SPACING, gz = (-u * c + v * s + 16384) / SPACING;
            int r = 56, gr = 46, b = 60;
            if (gx >= 0 && gz >= 0 && gx < SIDE - 1 && gz < SIDE - 1) {
                int x = (int)gx, z = (int)gz, fx = (int)((gx - x) * 256), fz = (int)((gz - z) * 256);
                int w[4] = { (256 - fx) * (256 - fz), (256 - fx) * fz, fx * (256 - fz), fx * fz };       // together 65536
                int water = 0, mine = 0; r = gr = b = 0;
                for (int i = 0; i < 4; i++) {
                    int ax = x + (i >> 1), az = z + (i & 1), k = map->kind[ax][az];
                    if ((k & 0x1F) == WATER) water += w[i];
                    if (k & 0x40) mine += w[i];
                    r += colour[ax][az].r * (w[i] >> 8); gr += colour[ax][az].g * (w[i] >> 8); b += colour[ax][az].b * (w[i] >> 8);
                }
                r >>= 8; gr >>= 8; b >>= 8;
                if (water > 32768) { r = 66; gr = 94; b = 156; }
                else if (water > 14000) { r = 214; gr = 190; b = 150; }             // the shore
                if (mine > 26000) { if ((px + py) * 2 / (corner / 2 + 2) & 1) { r = 255; gr = 46; b = 147; } else { r = 120; gr = 28; b = 66; } }
            }
            bits[(top + py) * stride + left + px] = 0xFF000000u | r << 16 | gr << 8 | b;
        }
    }
}

static void draw_things(const SCENE *m) {
    float c = ((const float *)(d3d + COSINES))[m->turn], s = ((const float *)(d3d + SINES))[m->turn];
    for (int pass = 0; pass < 3; pass++)            // things, pigs, the one whose turn it is
        for (int i = 0; i < m->count; i++) {
            const THING *t = &m->thing[i];
            if (pass != (i == m->current ? 2 : t->kind == PIG)) continue;
            float u = t->x * s - t->z * c, v = t->x * c + t->z * s;
            REAL x = MAP_X + MAP_W / 2 + u * MAP_W / (2 * HALF), y = MAP_Y + MAP_W / 2 - v * MAP_W / (2 * HALF);
            if (x < MAP_X + 12 || x > MAP_X + MAP_W - 12 || y < MAP_Y + 12 || y > MAP_Y + MAP_W - 12) continue;
            if (t->kind == CRATE) {
                shape(x - 13, y - 13, 26, 26, 4, 0xFFECB856, INK, 4);
                shape(x - 10, y - 2, 20, 4, 1, 0xFF78501E, 0, 0); shape(x - 2, y - 10, 4, 20, 1, 0xFF78501E, 0, 0);
            } else if (t->kind == HEALTH) {
                disc(x, y, 16, INK); disc(x, y, 13, WHITE);
                shape(x - 9, y - 3, 18, 6, 1, 0xFFE8325A, 0, 0); shape(x - 3, y - 9, 6, 18, 1, 0xFFE8325A, 0, 0);
            } else if (t->kind == PROPAGANDA) {
                shape(x - 10, y - 13, 20, 26, 3, 0xFFDB8835, INK, 4);
                shape(x - 5, y - 6, 10, 3, 1, INK, 0, 0); shape(x - 5, y + 2, 10, 3, 1, INK, 0, 0);
            } else {
                if (pass == 2) {                                        // what the camera looks at is up
                    GP brush; if (!GdipCreateSolidFill(0x48FFFFFF, &brush)) { GdipFillPie(g, brush, x - 90, y - 90, 180, 180, 240, 60); GdipDeleteBrush(brush); }
                    GP pen; if (!GdipCreatePen1(WHITE, 5, 0, &pen)) { GdipDrawArc(g, pen, x - 27, y - 27, 54, 54, 0, 360); GdipDeletePen(pen); }
                }
                disc(x, y, 19, INK); disc(x, y, 15, t->colour);
                GP brush; if (!GdipCreateSolidFill(0xA0211422, &brush)) { GdipFillEllipse(g, brush, x - 7, y - 2, 14, 10); GdipDeleteBrush(brush); }
                disc(x - 2.8f, y + 3, 1.6f, t->colour); disc(x + 2.8f, y + 3, 1.6f, t->colour);
            }
        }
}
// Below the map: the colour of the team whose turn it is, of another one, and the crates
static void draw_legend(const SCENE *m) {
    DWORD own = m->current >= 0 ? m->thing[m->current].colour : 0, other = 0; BOOL health = FALSE;
    for (int i = 0; i < m->count; i++) {
        if (own && !other && m->thing[i].kind == PIG && m->thing[i].colour != own) other = m->thing[i].colour;
        if (m->thing[i].kind == HEALTH) health = TRUE;
    }
    REAL x = 46, y = 653;
    if (own) { disc(x + 10, y, 11, own); words(SEMI, 24, 0xFFE1D7E4, x + 28, y, L"TEAM"); x += 116; }
    if (other) { disc(x + 10, y, 11, other); words(SEMI, 24, 0xFFE1D7E4, x + 28, y, TR(L"GEGNER", L"ENEMY")); x += 150; }
    shape(x, y - 11, 22, 22, 4, 0xFFECB856, 0, 0); words(SEMI, 24, 0xFFE1D7E4, x + 28, y, TR(L"KISTE", L"CRATE")); x += 114;
    if (health) { disc(x + 11, y, 11, WHITE); shape(x + 4, y - 2.5f, 14, 5, 1, 0xFFE8325A, 0, 0); shape(x + 8.5f, y - 7, 5, 14, 1, 0xFFE8325A, 0, 0); words(SEMI, 24, 0xFFE1D7E4, x + 28, y, TR(L"HILFE", L"HEALTH")); }
}

// ---- window ----
static HWND box, owner;
static volatile LONG box_top;               // on the screen, while the map is shown; else LONG_MIN
static LRESULT CALLBACK box_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
    if (m == WM_DESTROY) { box = NULL; ready = 0; }
    return DefWindowProcA(h, m, w, l);
}
static BOOL wanted(void) { return setting(SHOW_HUD) && setting(SHOW_MAP); }
static DWORD WINAPI map_thread(LPVOID self) {
    WNDCLASSA wc = { 0 }; MSG msg; static SHEET empty, page; static SCENE drawn, now; static GROUND_COPY map; BOOL valid = FALSE, hooked = FALSE; int opened = 0;
    if (!load_fonts(self)) { note("Karte: Schrift oder GDI+ fehlt, das Original bleibt"); return 0; }
    wc.lpfnWndProc = box_proc; wc.hInstance = self; wc.lpszClassName = "FCMap";
    RegisterClassA(&wc);
    for (;;) {
        MsgWaitForMultipleObjects(0, NULL, FALSE, box && IsWindowVisible(box) ? 15 : 50, QS_ALLINPUT);
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
        if (!box) {
            owner = NULL; EnumWindows(find_game, (LPARAM)&owner);
            if (!owner) continue;
            // the game can have its window before the renderer is there and ready
            if (!hooked) { if (!(d3d = renderer())) continue; if (!replace_call()) { note("Karte: unerwarteter Code, das Original bleibt"); return 0; } hooked = TRUE; }
            box = CreateWindowExA(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, "FCMap", "", WS_POPUP, 0, 0, 10, 10, owner, NULL, self, NULL);
            if (!box) { note("Karte: Fenster konnte nicht erstellt werden, das Original bleibt"); return 0; }
            valid = FALSE;
        }
        RECT r; POINT p = { 0, 0 }; SIZE size = { 0, 0 };
        BOOL fits = wanted() && !IsIconic(owner) && GetClientRect(owner, &r) && r.right >= 320 && r.bottom >= 240;
        if (fits) {
            int height = r.bottom < r.right * 9 / 16 ? r.bottom : r.right * 9 / 16;
            size.cx = height * 26 / 100 * setting(SIZE_MAP) / 100; int tall = PANEL_H + (controls_on() ? KEYS_H : 0);
            size.cy = size.cx * tall / PANEL_W;
            if (size.cx != page.size.cx || size.cy != page.size.cy) {
                valid = FALSE;
                fits = sheet_make(&empty, size, PANEL_W, tall) && sheet_make(&page, size, PANEL_W, tall);
                if (fits) { g = empty.graphics; draw_plate(tall); GdipFlush(g, 1); } else page.size.cx = 0;
            }
        }
        ready = fits;           // from now on the original is not drawn any more
        if (!fits || GetTickCount() - last_call > 400) { box_top = LONG_MIN; if (IsWindowVisible(box)) ShowWindow(box, SW_HIDE); continue; }
        BOOL fresh = InterlockedExchange(&ground_new, 0);
        EnterCriticalSection(&lock); CopyMemory(&now, &shown, sizeof now); if (fresh) CopyMemory(&map, &ground, sizeof map); LeaveCriticalSection(&lock);
        int edge = r.bottom / 90;
        ClientToScreen(owner, &p);
        p.x += edge; p.y += r.bottom - size.cy - edge;
        if (!valid || fresh || !same((const BYTE *)&now, (const BYTE *)&drawn, sizeof now)) {
            sheet_copy(&page, &empty);
            GdipFlush(page.graphics, 1);
            int side = MAP_W * size.cx / PANEL_W;
            draw_ground(&map, now.turn, page.bits, size.cx, MAP_X * size.cx / PANEL_W, MAP_Y * size.cx / PANEL_W, side);
            g = page.graphics;
            shape(MAP_X, MAP_Y, MAP_W, MAP_W, 16, 0, OLIVE, 3);
            draw_things(&now); draw_legend(&now); GdipFlush(g, 1);
            CopyMemory(&drawn, &now, sizeof now); valid = TRUE;
        }
        POINT zero = { 0, 0 }; BLENDFUNCTION blend = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
        UpdateLayeredWindow(box, NULL, &p, &size, page.dc, &zero, 0, &blend, ULW_ALPHA);
        box_top = p.y;
        if (!IsWindowVisible(box)) { ShowWindow(box, SW_SHOWNOACTIVATE); if (opened++ < 5) note("Karte wird angezeigt"); }
    }
    return 0;
}

BOOL map_place(LONG *top) { LONG y = box_top; if (y == LONG_MIN) return FALSE; *top = y; return TRUE; }

void start_map(HMODULE self) {
    box_top = LONG_MIN;
    InitializeCriticalSection(&lock);
    HANDLE t = CreateThread(NULL, 0, map_thread, self, 0, NULL);
    if (t) CloseHandle(t);
}
