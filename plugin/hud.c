// The FPS display in the upper left corner of the game, started by FC_OVERLAY="<version>".
//
// It is a window of its own, so it stays sharp at every resolution and no drawing code of the game is involved. It belongs
// to the game's window: always directly above it, never above other programs, and mouse clicks go through it.
// All values are measured. Only the "FC MODS AKTIV" badge is fixed: without the mod there is no display.
#include "hud.h"
#include "gdip.h"

// ---- measuring ----
#define COPY_TO_SCREEN 0x3140       // in _d3d.dll, called once for every picture; HogsFix has put a jump there
#define RING    8192                // power of two; 10 s at more than 800 FPS
#define WINDOW  10000000            // the statistics look at the last 10 s (microseconds)
#define PAUSE   1000000             // longer gaps are loading, not a slow picture
#define POINTS  44                  // of the curve

static volatile DWORD ring[RING];           // microseconds between two pictures, written by the game's thread only
static volatile LONG written;
static LARGE_INTEGER frequency, previous;
static __attribute__((used)) volatile DWORD next_copy;      // where the jump went before

static __attribute__((used)) void __cdecl frame(void) {
    LARGE_INTEGER now; QueryPerformanceCounter(&now);
    if (previous.QuadPart) {
        double us = (double)(now.QuadPart - previous.QuadPart) * 1000000.0 / (double)frequency.QuadPart;
        ring[written & (RING - 1)] = us > 60000000.0 ? 60000000 : (DWORD)(int)us;
        InterlockedIncrement(&written);
    }
    previous = now;
}
static __attribute__((naked)) void count_frame(void) {
    __asm__("pushal\n\tpushfl\n\tsubl $124, %esp\n\tfnsave (%esp)\n\tcall _frame\n\tfrstor (%esp)\n\taddl $124, %esp\n\tpopfl\n\tpopal\n\tjmp *_next_copy");
}
// The game loads _d3d.dll late, and HogsFix changes it right then, switching the protection of its pages as it goes.
// Changing it at the same moment loses the new map or crashes HogsFix, so wait: until it is there, has been there for a
// second, and HogsFix's jump at CopyToScreen is in place (after five seconds also without, if its display fixes are off).
BYTE *renderer(void) {
    static volatile DWORD seen;
    BYTE *d = (BYTE *)GetModuleHandleA("_d3d.dll");
    if (!d) { seen = 0; return NULL; }
    if (!seen) seen = GetTickCount() | 1;
    DWORD age = GetTickCount() - seen;
    return age >= 1000 && (d[COPY_TO_SCREEN] == 0xE9 || age >= 5000) ? d : NULL;
}
static BOOL count_frames(void) {
    BYTE *site = renderer(); DWORD old;
    if (!site) return FALSE;
    site += COPY_TO_SCREEN;
    if (site[0] != 0xE9) return FALSE;
    QueryPerformanceFrequency(&frequency);
    next_copy = (DWORD)site + 5 + *(DWORD *)(site + 1);
    if (!VirtualProtect(site, 5, PAGE_EXECUTE_READWRITE, &old)) return FALSE;
    // Only the target of the existing jump changes, in one step, so the game can be running
    InterlockedExchange((LONG *)(site + 1), (LONG)((DWORD)count_frame - (DWORD)site - 5));
    VirtualProtect(site, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, 5);
    return TRUE;
}

static struct {
    int fps, low1, low99;       // now; mean of the slowest 1 % of the pictures; reached by 99 % of the pictures
    int ms10, avg10;            // tenths of a millisecond: now, and over the whole curve
    int points; float curve[POINTS];
} v;

static DWORD sorted[RING];
static void sort(int n) {       // Shell sort, largest first
    static const int gaps[] = { 3548, 1577, 701, 301, 132, 57, 23, 10, 4, 1 };
    for (int g = 0; g < 10; g++)
        for (int i = gaps[g]; i < n; i++) {
            DWORD x = sorted[i]; int j = i;
            for (; j >= gaps[g] && sorted[j - gaps[g]] < x; j -= gaps[g]) sorted[j] = sorted[j - gaps[g]];
            sorted[j] = x;
        }
}
static void measure(void) {
    int end = written, n = 0, recent = 0; double total = 0, half = 0;
    for (int i = end - 1; i >= 0 && end - i < RING - 64 && total < WINDOW; i--) {
        DWORD d = ring[i & (RING - 1)];
        if (d >= PAUSE) { if (!n) half = 0; continue; }
        if (!d) d = 1;
        if (half < 500000) { half += d; recent++; }
        total += d; sorted[n++] = d;
    }
    v.fps = v.low1 = v.low99 = v.points = 0;
    if (n < 5) return;
    v.fps = (int)(recent * 1000000.0 / half + 0.5);
    v.ms10 = (int)(half / recent / 100 + 0.5);
    v.avg10 = (int)(total / n / 100 + 0.5);
    // curve: sorted[] still runs from the newest picture to the oldest
    v.points = n < POINTS ? n : POINTS;
    for (int p = 0; p < v.points; p++) {
        int a = (int)((double)n * p / v.points), b = (int)((double)n * (p + 1) / v.points); double sum = 0;
        for (int i = a; i < b; i++) sum += sorted[i];
        v.curve[v.points - 1 - p] = (float)(sum / (b - a));
    }
    sort(n);
    int slow = (n + 99) / 100; double sum = 0;
    for (int i = 0; i < slow; i++) sum += sorted[i];
    v.low1 = (int)(slow * 1000000.0 / sum + 0.5);
    v.low99 = (int)(1000000.0 / sorted[slow < n ? slow : n - 1] + 0.5);
}

// ---- drawing ----
#define WIDTH  601              // size of the drawing in its own units, those of the template
#define HEIGHT 225
#define PINK   0xFFFF2E93
#define ROSE   0xFFF07CB8
#define GREEN  0xFF8FA65A
#define DIM    0xFFA58DA3
#define WHITE  0xFFFFFFFF
enum { SEMI, MEDIUM };

static GP g, family[2], format;
static int style[2];
static REAL ascent[2];
static WCHAR version[24];

static BOOL load_fonts(HMODULE self) {
    ULONG_PTR token; struct { UINT32 version; void *callback; BOOL a, b; } in = { 1, NULL, FALSE, FALSE };
    if (GdiplusStartup(&token, &in, NULL)) return FALSE;
    for (int i = 0; i < 2; i++) {
        GP collection; INT found = 0; UINT16 up, em; BOOL ok;
        HRSRC r = FindResourceA(self, MAKEINTRESOURCEA(i + 1), (LPCSTR)RT_RCDATA);
        if (!r || GdipNewPrivateFontCollection(&collection)) return FALSE;
        if (GdipPrivateAddMemoryFont(collection, LockResource(LoadResource(self, r)), SizeofResource(self, r))) return FALSE;
        if (GdipGetFontCollectionFamilyList(collection, 1, &family[i], &found) || !found) return FALSE;
        for (style[i] = 0; style[i] < 4; style[i]++) if (!GdipIsStyleAvailable(family[i], style[i], &ok) && ok) break;
        if (GdipGetCellAscent(family[i], style[i], &up) || GdipGetEmHeight(family[i], style[i], &em) || !em) return FALSE;
        ascent[i] = (REAL)up / em;
    }
    return !GdipStringFormatGetGenericTypographic(&format);
}
// Draws with the baseline at y and returns where the text ends. Colour 0 only measures.
static REAL text(REAL x, REAL y, int face, REAL size, DWORD colour, const WCHAR *s) {
    GP font, brush; RectF at = { x, y - ascent[face] * size, 0, 0 }, box = { 0 }; INT a, b;
    if (GdipCreateFont(family[face], size, style[face], 2, &font)) return x;        // 2: in units of the drawing
    GdipMeasureString(g, s, -1, font, &at, format, &box, &a, &b);
    if (colour && !GdipCreateSolidFill(colour, &brush)) { GdipDrawString(g, s, -1, font, &at, format, brush); GdipDeleteBrush(brush); }
    GdipDeleteFont(font);
    return x + box.w;
}
static GP rounded(REAL x, REAL y, REAL w, REAL h, REAL r) {
    GP p = NULL; GdipCreatePath(0, &p);
    GdipAddPathArc(p, x, y, 2 * r, 2 * r, 180, 90); GdipAddPathArc(p, x + w - 2 * r, y, 2 * r, 2 * r, 270, 90);
    GdipAddPathArc(p, x + w - 2 * r, y + h - 2 * r, 2 * r, 2 * r, 0, 90); GdipAddPathArc(p, x, y + h - 2 * r, 2 * r, 2 * r, 90, 90);
    GdipClosePathFigure(p);
    return p;
}
static void outline(GP path, DWORD colour, REAL width) {
    GP pen; if (GdipCreatePen1(colour, width, 0, &pen)) return;
    GdipDrawPath(g, pen, path); GdipDeletePen(pen);
}
// Frame that runs from one colour at the top left to the other at the bottom right, with a glow around it
static void frame_line(GP path, DWORD from, DWORD to) {
    POINT a = { 0, 0 }, b = { WIDTH, HEIGHT };
    static const struct { REAL width; DWORD alpha; } step[] = { { 9, 0x14 }, { 6, 0x20 }, { 3.6f, 0x38 }, { 1.6f, 0xFF } };
    for (int i = 0; i < 4; i++) {
        GP brush, pen; DWORD m = step[i].alpha << 24 | 0xFFFFFF;
        if (GdipCreateLineBrushI(&a, &b, from & m, to & m, 3, &brush)) continue;
        if (!GdipCreatePen2(brush, step[i].width, 0, &pen)) { GdipDrawPath(g, pen, path); GdipDeletePen(pen); }
        GdipDeleteBrush(brush);
    }
}
static void line(DWORD colour, REAL width, REAL x1, REAL y1, REAL x2, REAL y2) {
    GP pen; if (GdipCreatePen1(colour, width, 0, &pen)) return;
    GdipDrawLine(g, pen, x1, y1, x2, y2); GdipDeletePen(pen);
}
static REAL dot(REAL x, REAL y) {
    GP b; if (!GdipCreateSolidFill(0xFF6E5A70, &b)) { GdipFillEllipse(g, b, x + 10, y - 2.5f, 5, 5); GdipDeleteBrush(b); }
    return x + 25;
}
static void number(WCHAR *to, int value, const WCHAR *unit) { if (value > 0) wsprintfW(to, L"%d%s", value, unit); else wsprintfW(to, L"-%s", unit); }

static void draw(int screen_w, int screen_h, int hz) {
    WCHAR s[64]; GP p, b; REAL x;
    p = rounded(10, 10, 581, 205, 13);
    if (!GdipCreateSolidFill(0xE61C1220, &b)) { GdipFillPath(g, b, p); GdipDeleteBrush(b); }
    frame_line(p, 0xFFFF2E93, 0xFFC02A78); GdipDeletePath(p);
    p = rounded(17, 17, 567, 191, 8); frame_line(p, 0xFF8FA65A, 0xFF5E7038); GdipDeletePath(p);
    for (int i = 0; i < 4; i++) {
        REAL cx = i & 1 ? 574 : 27, cy = i & 2 ? 198 : 27, dx = i & 1 ? -10 : 10, dy = i & 2 ? -10 : 10;
        line(0xB08FA65A, 1.2f, cx, cy, cx + dx, cy); line(0xB08FA65A, 1.2f, cx, cy, cx, cy + dy);
    }

    number(s, v.fps, L"");
    for (int r = 4; r > 0; r--)
        for (int k = 0; k < 8; k++) {
            static const REAL dx[8] = { 1, .7f, 0, -.7f, -1, -.7f, 0, .7f }, dy[8] = { 0, .7f, 1, .7f, 0, -.7f, -1, -.7f };
            text(42 + dx[k] * r * 1.4f, 103 + dy[k] * r * 1.4f, SEMI, 86, 0x0AFF2E93, s);
        }
    x = text(42, 103, SEMI, 86, WHITE, s);
    x = text(x + 11, 103, SEMI, 43, PINK, L"FPS") + 13;
    for (int i = 0; i < 3; i++) {
        REAL y = 76 + i * 9.5f; PointF c[6] = { { x, y }, { x + 10, y + 6 }, { x + 20, y }, { x + 20, y + 5.5f }, { x + 10, y + 11.5f }, { x, y + 5.5f } };
        if (!GdipCreateSolidFill(GREEN, &b)) { GdipFillPolygon2(g, b, c, 6); GdipDeleteBrush(b); }
    }

    if (v.fps) wsprintfW(s, L"%d.%d ms", v.ms10 / 10, v.ms10 % 10); else lstrcpyW(s, L"- ms");
    x = dot(text(42, 142, MEDIUM, 18, ROSE, s), 136);
    x = text(x, 142, MEDIUM, 18, DIM, L"1% LOW:"); number(s, v.low1, L" FPS"); x = dot(text(x + 5, 142, MEDIUM, 18, WHITE, s), 136);
    x = text(x, 142, MEDIUM, 18, DIM, L"99% LOW:"); number(s, v.low99, L" FPS"); text(x + 5, 142, MEDIUM, 18, WHITE, s);

    p = rounded(446, 124, 114, 24, 5);
    { POINT l = { 446, 0 }, r = { 560, 0 }; if (!GdipCreateLineBrushI(&l, &r, 0xA0405022, 0xA0701848, 3, &b)) { GdipFillPath(g, b, p); GdipDeleteBrush(b); } }
    outline(p, 0xFF8A5A6A, 1.2f); GdipDeletePath(p);
    if (!GdipCreateSolidFill(0xFFB4CC78, &b)) { GdipFillEllipse(g, b, 454, 133.5f, 5, 5); GdipDeleteBrush(b); }
    x = text(464, 140.5f, SEMI, 13, 0xFFB4CC78, L"FC MODS"); text(x + 4, 140.5f, SEMI, 13, PINK, TR(L"AKTIV", L"ACTIVE"));

    line(0x50A58DA3, 1, 42, 160, 560, 160);
    wsprintfW(s, L"%dx%d", screen_w, screen_h);
    x = text(42, 187, MEDIUM, 16, DIM, s);
    if (hz > 1) { x = dot(x - 2, 181.5f) - 2; wsprintfW(s, L"%dHz", hz); x = text(x, 187, MEDIUM, 16, DIM, s); }
    x += 18;
    if (v.points > 1) {
        // middle line = average, half the height = 60 % away from it
        PointF c[POINTS]; REAL avg = v.avg10 * 100.0f, w = 114;
        for (int i = 0; i < v.points; i++) {
            REAL d = avg > 0 ? (v.curve[i] - avg) / (avg * 0.6f) : 0; if (d > 1) d = 1; if (d < -1) d = -1;
            c[i].x = x + w * i / (v.points - 1); c[i].y = 181.5f - d * 11;
        }
        static const struct { REAL width; DWORD colour; } pens[] = { { 5, 0x30FF2E93 }, { 1.7f, 0xFFF58AC0 } };
        for (int i = 0; i < 2; i++) { GP pen; if (!GdipCreatePen1(pens[i].colour, pens[i].width, 0, &pen)) { GdipSetPenLineJoin(pen, 2); GdipDrawCurve(g, pen, c, v.points); GdipDeletePen(pen); } }
        x += w + 9;
        wsprintfW(s, L"%d.%d ms avg", v.avg10 / 10, v.avg10 % 10); text(x, 187, MEDIUM, 14, DIM, s);
    }
    wsprintfW(s, L"[ FC LAUNCHER %s ]", version);
    text(560 - (text(0, 187, MEDIUM, 14, 0, s)), 187, MEDIUM, 14, GREEN, s);
}

// ---- window ----
static HWND box, owner;

static LRESULT CALLBACK box_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
    if (m == WM_DESTROY) box = NULL;        // the game's window closes and takes the display with it
    return DefWindowProcA(h, m, w, l);
}
BOOL CALLBACK find_game(HWND h, LPARAM param) {
    DWORD pid; char name[32];
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(h) || !GetClassNameA(h, name, sizeof name) || lstrcmpA(name, "PigsWClass")) return TRUE;
    *(HWND *)param = h;
    return FALSE;
}
static int refresh_rate(void) {
    MONITORINFOEXA mi; DEVMODEA dm; mi.cbSize = sizeof mi; dm.dmSize = sizeof dm; dm.dmDriverExtra = 0;
    return GetMonitorInfoA(MonitorFromWindow(owner, MONITOR_DEFAULTTOPRIMARY), (MONITORINFO *)&mi)
        && EnumDisplaySettingsA(mi.szDevice, ENUM_CURRENT_SETTINGS, &dm) ? (int)dm.dmDisplayFrequency : 0;
}
static void paint(POINT at, SIZE size, int screen_w, int screen_h) {
    BITMAPINFO bi = { { sizeof(BITMAPINFOHEADER), size.cx, -size.cy, 1, 32, BI_RGB, 0, 0, 0, 0, 0 }, { { 0, 0, 0, 0 } } };
    void *bits; HDC dc = CreateCompatibleDC(NULL); GP image;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (bmp) {
        HGDIOBJ before = SelectObject(dc, bmp);
        if (!GdipCreateBitmapFromScan0(size.cx, size.cy, size.cx * 4, 0xE200B, bits, &image)) {     // 32 bpp, premultiplied alpha
            if (!GdipGetImageGraphicsContext(image, &g)) {
                GdipSetSmoothingMode(g, 4); GdipSetPixelOffsetMode(g, 4); GdipSetTextRenderingHint(g, 4);
                GdipScaleWorldTransform(g, (REAL)size.cx / WIDTH, (REAL)size.cy / HEIGHT, 0);
                draw(screen_w, screen_h, refresh_rate());
                GdipFlush(g, 1); GdipDeleteGraphics(g);
            }
            GdipDisposeImage(image);
        }
        POINT zero = { 0, 0 }; BLENDFUNCTION blend = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
        UpdateLayeredWindow(box, NULL, &at, &size, dc, &zero, 0, &blend, ULW_ALPHA);
        SelectObject(dc, before); DeleteObject(bmp);
    }
    DeleteDC(dc);
}

static DWORD WINAPI hud_thread(LPVOID self) {
    WNDCLASSA wc = { 0 }; MSG m; BOOL counting = FALSE; DWORD tick = 0, drawn = 0; SIZE size = { 0, 0 }; POINT at = { 0, 0 };
    if (!load_fonts(self)) { note("FPS-Anzeige: Schrift oder GDI+ fehlt"); return 0; }
    wc.lpfnWndProc = box_proc; wc.hInstance = self; wc.lpszClassName = "FCOverlay";
    RegisterClassA(&wc);
    for (;;) {
        MsgWaitForMultipleObjects(0, NULL, FALSE, 50, QS_ALLINPUT);
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
        if (GetTickCount() - tick < 50) continue;
        tick = GetTickCount();
        if (!counting) {
            if (!(counting = count_frames())) continue;
            note("FPS-Anzeige zaehlt");
        }
        if (!box) {
            owner = NULL; EnumWindows(find_game, (LPARAM)&owner);
            if (!owner) continue;
            box = CreateWindowExA(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, "FCOverlay", "", WS_POPUP, 0, 0, 10, 10, owner, NULL, self, NULL);
            if (!box) { note("FPS-Anzeige konnte nicht erstellt werden"); return 0; }
            drawn = 0;
        }
        RECT r; POINT p = { 0, 0 };
        if (!setting(SHOW_FPS) || IsIconic(owner) || !GetClientRect(owner, &r) || r.right < 320 || r.bottom < 240) { ShowWindow(box, SW_HIDE); continue; }
        ClientToScreen(owner, &p);
        // an eighth of the height; the small letters need a certain size, but at most half of the width is covered
        int h = r.bottom / 8; if (h < 118) h = 118; if (h * WIDTH / HEIGHT > r.right / 2) h = r.right / 2 * HEIGHT / WIDTH;
        h = h * setting(SIZE_FPS) / 100;
        SIZE s = { h * WIDTH / HEIGHT, h }; p.x += h / 20; p.y += h / 20;
        if (drawn && tick - drawn < 500 && s.cx == size.cx && s.cy == size.cy && p.x == at.x && p.y == at.y && IsWindowVisible(box)) continue;
        if (!drawn || tick - drawn >= 500) { measure(); drawn = tick; }
        size = s; at = p;
        paint(at, size, r.right, r.bottom);
        if (!IsWindowVisible(box)) ShowWindow(box, SW_SHOWNOACTIVATE);
    }
    return 0;
}

void start_hud(HMODULE self, const char *launcher_version) {
    MultiByteToWideChar(CP_ACP, 0, launcher_version, -1, version, 24);
    HANDLE t = CreateThread(NULL, 0, hud_thread, self, 0, NULL);
    if (t) CloseHandle(t);
}
