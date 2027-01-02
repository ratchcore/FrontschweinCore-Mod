// Sprinting with stamina (test build). Shift held while the pig walks makes it cover more ground; a bar shows what is
// left. Every turn starts with a full bar, which comes back slowly while the pig does not sprint.
//
// Where the game keeps a pig's walking speed is not known. So the step the game has just taken is read back once per tick
// from the place of the pig's figure and a part of it is added; the game goes on from there. The legs: +0x360 of the pig is
// where its animation stands, 4096 for one round, and it is moved on by the same part.
#include "hud.h"
#include "draw.h"

#define U32(a) (*(volatile DWORD *)(a))
#define U8(a)  (*(volatile BYTE *)(a))

// FrontschweinCore.ini, [Sprint], looked at once a second, so that they can be tried while the game runs:
// Tempo: added to every step, in percent; Dauer: a full bar lasts this many ms; Erholung: and is full again after this many
#define RECOVER 200         // of 1000: after running empty it takes this much before the next sprint
#define LONGEST 95.0f       // an ordinary step is about 60 along an axis; never add more than a part of this
#define JUMP_LIMIT 200.0f   // a larger change in one tick is not a step
#define PHASE 0x360         // of the pig: its animation, 0 to 4095
#define PHASE_LIMIT 600     // about 225 in one tick of walking

// ---- in the game's thread ----
static volatile LONG left = 1000, running, tired;      // left: 0 to 1000
static volatile DWORD last_on;                         // tick of the last "show the bar", 0 none

static float positive(float v) { return v < 0 ? -v : v; }

static float extra = .6f; static int run_ms = 4000, refill_ms = 12000;
static void values(DWORD now) {
    static char path[MAX_PATH]; static DWORD looked;
    if (!path[0]) {
        DWORD n = GetModuleFileNameA(NULL, path, MAX_PATH - 24);
        while (n && path[n - 1] != '\\') n--;
        lstrcpyA(path + n, "FrontschweinCore.ini");
    } else if (now - looked < 1000) return;
    looked = now;
    int tempo = GetPrivateProfileIntA("Sprint", "Tempo", 60, path), run = GetPrivateProfileIntA("Sprint", "Dauer", 4000, path),
        refill = GetPrivateProfileIntA("Sprint", "Erholung", 12000, path);
    extra = (tempo < 0 || tempo > 200 ? 60 : tempo) / 100.0f;
    run_ms = run < 500 || run > 60000 ? 4000 : run;
    refill_ms = refill < 500 || refill > 60000 ? 12000 : refill;
}

void sprint_tick(DWORD game, DWORD pig, BOOL fresh_turn, BOOL may, BOOL walking, BOOL shift) {
    static DWORD last, known_pig; static int fill = 1000000;      // thousandths of the bar times 1000
    static float x, z; static int phase; static BOOL known;       // as left in the last tick
    DWORD now = GetTickCount(), passed = now - last; last = now;
    if (passed > 100) passed = 100;
    values(now);
    DWORD body = pig ? U32(pig + 0x18) : 0;
    if (pig != known_pig || fresh_turn) { fill = 1000000; tired = 0; }
    if (pig != known_pig) { known_pig = pig; known = FALSE; }
    if (!body || !may) { running = 0; last_on = 0; known = FALSE; left = fill / 1000; return; }
    last_on = now | 1;
    BOOL sprint = walking && shift && !tired && fill > 0;
    volatile float *at_x = (volatile float *)(body + 4), *at_z = (volatile float *)(body + 12);
    if (known && sprint) {
        float dx = *at_x - x, dz = *at_z - z, size = positive(dx) + positive(dz);
        if (size >= .5f && size < JUMP_LIMIT) {
            float part = size > LONGEST ? extra * LONGEST / size : extra;
            *at_x += dx * part; *at_z += dz * part;
        }
        int turned = (((int)U32(pig + PHASE) - phase + 2048) & 0xFFF) - 2048;
        if (turned && turned < PHASE_LIMIT && turned > -PHASE_LIMIT) U32(pig + PHASE) = (U32(pig + PHASE) + (int)(turned * extra)) & 0xFFF;
    }
    x = *at_x; z = *at_z; phase = (int)U32(pig + PHASE); known = TRUE;
    if (sprint) { fill -= (int)passed * (1000000 / run_ms); if (fill <= 0) { fill = 0; tired = 1; } }
    else { fill += (int)passed * (1000000 / refill_ms); if (fill > 1000000) fill = 1000000; }
    if (tired && fill >= RECOVER * 1000) tired = 0;
    running = sprint; left = fill / 1000;
    static BOOL told;
    if (sprint && !told) { told = TRUE; note("Sprint: laeuft"); }
}

// ---- the bar ----
// A panel in the look of the map and as wide as it, right above it
#define WIDE 600
#define HIGH 92
#define PINK  0xFFFF2E93
#define OLIVE 0xFF8FA65A
static HWND box, owner;

static void shape(REAL x, REAL y, REAL w, REAL h, REAL r, DWORD fill, DWORD line, REAL width) {
    GP path = rounded(x, y, w, h, r), brush, pen;
    if (fill && !GdipCreateSolidFill(fill, &brush)) { GdipFillPath(g, brush, path); GdipDeleteBrush(brush); }
    if (line && !GdipCreatePen1(line, width, 0, &pen)) { GdipDrawPath(g, pen, path); GdipDeletePen(pen); }
    GdipDeletePath(path);
}
static void polygon(DWORD fill, const PointF *p, int n) {
    GP brush; if (!GdipCreateSolidFill(fill, &brush)) { GdipFillPolygon2(g, brush, p, n); GdipDeleteBrush(brush); }
}
static void stroke(DWORD colour, REAL width, REAL x1, REAL y1, REAL x2, REAL y2) {
    GP pen; if (GdipCreatePen1(colour, width, 0, &pen)) return;
    GdipSetPenStartCap(pen, 2); GdipSetPenEndCap(pen, 2);
    GdipDrawLine(g, pen, x1, y1, x2, y2); GdipDeletePen(pen);
}
static void slant(REAL x, REAL y, REAL w, REAL h) {
    PointF p[4] = { { x + h, y }, { x + h + w, y }, { x + w, y + h }, { x, y + h } };
    polygon(OLIVE, p, 4);
}
// somebody running, with a flash behind
static void runner(void) {
    static const PointF flash[6] = { { 34, 30 }, { 24, 49 }, { 31, 49 }, { 26, 64 }, { 41, 43 }, { 34, 43 } };
    polygon(PINK, flash, 6);
    GP brush; if (!GdipCreateSolidFill(0xFFFFFFFF, &brush)) { GdipFillEllipse(g, brush, 54.0f, 26.0f, 9.0f, 9.0f); GdipDeleteBrush(brush); }
    stroke(0xFFFFFFFF, 5, 53, 39, 47, 50);                                      // body
    stroke(0xFFFFFFFF, 4, 52, 39, 43, 39); stroke(0xFFFFFFFF, 4, 52, 40, 62, 46);   // arms
    stroke(0xFFFFFFFF, 4.5f, 47, 50, 56, 55); stroke(0xFFFFFFFF, 4.5f, 56, 55, 54, 64);
    stroke(0xFFFFFFFF, 4.5f, 47, 50, 43, 58); stroke(0xFFFFFFFF, 4.5f, 43, 58, 35, 61);
}
static void draw_bar(int now, BOOL run, BOOL empty) {
    for (int i = 4; i > 0; i--) shape(8, 10, WIDE - 16, 70, 18, 0, 0x16FF2E93, 2 + i * 3.0f);
    shape(8, 10, WIDE - 16, 70, 18, 0xF0221624, 0xFFD62E80, 5);
    shape(17, 19, WIDE - 34, 52, 12, 0, 0xFF603E62, 2);
    for (int i = 0; i < 4; i++) slant(52.0f + i * 22, 3, 9, 10);
    slant(WIDE - 106.0f, 75, 56, 10);
    runner();
    RectF label = { 64, 28, 160, 36 };
    text(BOLD, empty && !english ? 21.0f : 25.0f, empty ? PINK : 0xFFFFFFFF, centred, label,
         empty ? (english ? L"WINDED" : L"AU\x00DF" L"ER ATEM") : (english ? L"STAMINA" : L"AUSDAUER"));
    shape(222, 34, 270, 23, 8, 0xFF3A2440, 0xFF7A5A80, 2);
    REAL w = 264.0f * now / 1000.0f;
    if (w >= 2) {
        GP clip = rounded(225, 37, 264, 17, 6);
        GdipSetClipPath(g, clip, 0);
        PointF all[4] = { { 225, 37 }, { 225 + w, 37 }, { 225 + w, 54 }, { 225, 54 } };
        polygon(empty ? 0xFF8A3A5A : run ? 0xFFFF6FB8 : PINK, all, 4);
        for (REAL x = 225; x < 225 + w; x += 34) {
            REAL a = x + 14 < 225 + w ? x + 14 : 225 + w, c = x + 26 < 225 + w ? x + 26 : 225 + w;
            PointF s[4] = { { a, 37 }, { c, 37 }, { c - 12 < x ? x : c - 12, 54 }, { x, 54 } };
            polygon(0x50FFFFFF, s, 4);
        }
        GdipResetClip(g); GdipDeletePath(clip);
    }
    shape(506, 27, 70, 37, 9, 0xFF2E1A30, PINK, 3);
    RectF key = { 506, 28, 70, 36 };
    text(BOLD, 22, 0xFFFFFFFF, centred, key, L"SHIFT");
}
static LRESULT CALLBACK box_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
    if (m == WM_DESTROY) box = NULL;
    return DefWindowProcA(h, m, w, l);
}
static DWORD WINAPI bar_thread(LPVOID self) {
    WNDCLASSA wc = { 0 }; MSG msg; static SHEET page; int drawn = -1;
    if (!load_fonts(self)) { note("Sprint: Schrift oder GDI+ fehlt, ohne Leiste"); return 0; }
    wc.lpfnWndProc = box_proc; wc.hInstance = self; wc.lpszClassName = "FCSprint";
    RegisterClassA(&wc);
    for (;;) {
        MsgWaitForMultipleObjects(0, NULL, FALSE, 30, QS_ALLINPUT);
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
        DWORD seen_on = last_on;
        if (!seen_on || (LONG)(GetTickCount() - seen_on) > 300) { if (box && IsWindowVisible(box)) ShowWindow(box, SW_HIDE); continue; }
        if (!box) {
            owner = NULL; EnumWindows(find_game, (LPARAM)&owner);
            if (!owner) continue;
            box = CreateWindowExA(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, "FCSprint", "", WS_POPUP, 0, 0, 10, 10, owner, NULL, self, NULL);
            if (!box) { note("Sprint: Fenster konnte nicht erstellt werden"); return 0; }
        }
        RECT r; POINT p = { 0, 0 }, zero = { 0, 0 };
        if (IsIconic(owner) || !GetClientRect(owner, &r) || r.right < 320 || r.bottom < 240) continue;
        // as wide as the map (map.c) and above it; without the map in its corner
        int height = r.bottom < r.right * 9 / 16 ? r.bottom : r.right * 9 / 16;
        SIZE size = { height * 26 / 100 * setting(SIZE_MAP) / 100, 0 }; size.cy = size.cx * HIGH / WIDE;
        if (size.cx != page.size.cx) { drawn = -1; if (!sheet_make(&page, size, WIDE, HIGH)) { page.size.cx = 0; continue; } }
        int now = left, run = running, empty = tired, state = now * 4 + run * 2 + empty;
        if (state != drawn) { g = page.graphics; ZeroMemory(page.bits, size.cx * size.cy * 4); draw_bar(now, run, empty); GdipFlush(g, 1); drawn = state; }
        ClientToScreen(owner, &p);
        LONG top, edge = r.bottom / 90;
        p.x += edge;
        if (map_place(&top)) p.y = top + size.cx * 4 / WIDE - size.cy;
        else p.y += r.bottom - size.cy - edge;
        BLENDFUNCTION blend = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
        UpdateLayeredWindow(box, NULL, &p, &size, page.dc, &zero, 0, &blend, ULW_ALPHA);
        if (!IsWindowVisible(box)) ShowWindow(box, SW_SHOWNOACTIVATE);
    }
    return 0;
}

void start_sprint(HMODULE self) {
    HANDLE t = CreateThread(NULL, 0, bar_thread, self, 0, NULL);
    if (t) CloseHandle(t);
}
