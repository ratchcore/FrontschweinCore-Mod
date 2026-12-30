// The view through the sights of a rifle in the look of FrontschweinCore. The game keeps its picture: a round view, black
// around it, with a small cross in the middle. A window above the game puts a housing over the edge of the round view,
// fine lines and a new mark in the middle, and the angle of the aim. It covers only that: the displays in the corners and
// at the bottom stay free. controls.c says in every tick whether a person looks through the sights (scope_show).
#include "hud.h"
#include "draw.h"

#define SIDE 1000           // the template, 0.62 of the game's height on both axes
#define MIDDLE 500.0f
#define INNER 395.0f        // the round view shown; the game's own is a little larger and ends under the housing
#define OUTER 492.0f

static volatile LONG angle;             // degrees, up is positive
static volatile DWORD last_on;          // tick of the last "looks through the sights", 0 none
static HANDLE changed;
static HWND box, owner;

static void ring(DWORD colour, REAL width, REAL r, REAL from, REAL sweep) {
    GP pen; if (GdipCreatePen1(colour, width, 0, &pen)) return;
    GdipDrawArc(g, pen, MIDDLE - r, MIDDLE - r, 2 * r, 2 * r, from, sweep); GdipDeletePen(pen);
}
static void stroke(DWORD colour, REAL width, REAL x1, REAL y1, REAL x2, REAL y2) {
    GP pen; if (GdipCreatePen1(colour, width, 0, &pen)) return;
    GdipDrawLine(g, pen, MIDDLE + x1, MIDDLE + y1, MIDDLE + x2, MIDDLE + y2); GdipDeletePen(pen);
}
// a light line with a dark edge, readable on sky and ground; dir: 0 right, 1 down, 2 left, 3 up
static void arm(int dir, REAL from, REAL to, REAL width) {
    static const REAL x[4] = { 1, 0, -1, 0 }, y[4] = { 0, 1, 0, -1 };
    stroke(0x90101014, width + 3, x[dir] * from, y[dir] * from, x[dir] * to, y[dir] * to);
    stroke(0xF0F4F0F6, width, x[dir] * from, y[dir] * from, x[dir] * to, y[dir] * to);
}
static void draw_scope(int degrees) {
    for (int i = 0; i < 10; i++) ring((DWORD)(10 + i * 9) << 24, 10, INNER - 72 + i * 8, 0, 360);      // the glass darkens to its edge
    ring(0xFF0D0E12, OUTER - INNER, (OUTER + INNER) / 2, 0, 360);                                        // the housing
    ring(0xFF2A2D36, 26, INNER + 26, 0, 360);
    ring(0xFF5B606E, 3, INNER + 40, 0, 360);
    ring(0xFF777D8C, 3, INNER + 2, 0, 360);
    ring(0x60FFFFFF, 2, INNER + 12, 200, 80);                                                          // light on the glass
    for (int i = 0; i < 4; i++) ring(0xFFFF2E93, 7, INNER + 12, i * 90 - 12.0f, 24);
    for (int dir = 0; dir < 4; dir++) {
        arm(dir, 34, 230, 2);
        arm(dir, 230, INNER - 6, 8);
        for (int k = 1; k <= 4; k++) {                                                                  // marks along the lines
            REAL at = 34.0f + k * 39, half = k & 1 ? 6.0f : 11.0f;
            if (dir & 1) stroke(0xE0F4F0F6, 2, -half, dir == 1 ? at : -at, half, dir == 1 ? at : -at);
            else stroke(0xE0F4F0F6, 2, dir == 0 ? at : -at, -half, dir == 0 ? at : -at, half);
        }
    }
    ring(0xC0101014, 11, 14, 0, 360);                   // over the game's small cross
    ring(0xFFFF2E93, 4, 14, 0, 360);
    ring(0xFF101014, 5, 3, 0, 360); ring(0xFFFFFFFF, 3, 1.5f, 0, 360);
    WCHAR s[16]; wsprintfW(s, degrees > 0 ? L"+%d°" : L"%d°", degrees);
    RectF b = { MIDDLE + 40, MIDDLE + 212, 140, 44 }, under = { b.x + 2, b.y + 2, b.w, b.h };
    text(BOLD, 36, 0xD0000000, centred, under, s); text(BOLD, 36, 0xFFFFE3F0, centred, b, s);
}

void scope_show(BOOL on, int degrees) {
    DWORD before = last_on, now = GetTickCount(); BOOL differs = on && angle != degrees;
    // a single tick without the sights does not take the window away: it would blink
    if (!on && before && (LONG)(now - before) < 120) return;
    if (on) angle = degrees;
    last_on = on ? now | 1 : 0;
    if (changed && (on != (before != 0) || (on && differs))) SetEvent(changed);
}

static LRESULT CALLBACK box_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
    if (m == WM_DESTROY) box = NULL;
    return DefWindowProcA(h, m, w, l);
}
static DWORD WINAPI scope_thread(LPVOID self) {
    WNDCLASSA wc = { 0 }; MSG msg; static SHEET page; int drawn = 0x7FFF; BOOL told = FALSE;
    if (!load_fonts(self)) { note("Visier: Schrift oder GDI+ fehlt, das Original bleibt"); return 0; }
    wc.lpfnWndProc = box_proc; wc.hInstance = self; wc.lpszClassName = "FCScope";
    RegisterClassA(&wc);
    for (;;) {
        MsgWaitForMultipleObjects(1, &changed, FALSE, 50, QS_ALLINPUT);
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
        DWORD seen = last_on; BOOL on = seen && (LONG)(GetTickCount() - seen) < 300 && setting(SHOW_SCOPE);    // signed: may be 1 ahead
        if (!on) { if (box && IsWindowVisible(box)) ShowWindow(box, SW_HIDE); continue; }
        if (!box) {
            owner = NULL; EnumWindows(find_game, (LPARAM)&owner);
            if (!owner) continue;
            box = CreateWindowExA(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, "FCScope", "", WS_POPUP, 0, 0, 10, 10, owner, NULL, self, NULL);
            if (!box) { note("Visier: Fenster konnte nicht erstellt werden, das Original bleibt"); return 0; }
        }
        RECT r; POINT p = { 0, 0 }, zero = { 0, 0 };
        if (IsIconic(owner) || !GetClientRect(owner, &r) || r.right < 320 || r.bottom < 240) continue;
        int side = r.bottom * 62 / 100; SIZE size = { side, side };
        if (side != page.size.cx) { drawn = 0x7FFF; if (!sheet_make(&page, size, SIDE, SIDE)) { page.size.cx = 0; continue; } }
        int now = angle;
        if (now != drawn) { g = page.graphics; ZeroMemory(page.bits, side * side * 4); draw_scope(now); GdipFlush(g, 1); drawn = now; }
        ClientToScreen(owner, &p);
        p.x += (r.right - side) / 2; p.y += (r.bottom - side) / 2;
        BLENDFUNCTION blend = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
        UpdateLayeredWindow(box, NULL, &p, &size, page.dc, &zero, 0, &blend, ULW_ALPHA);
        if (!IsWindowVisible(box)) { ShowWindow(box, SW_SHOWNOACTIVATE); if (!told) { told = TRUE; note("Visier wird angezeigt"); } }
    }
    return 0;
}

void start_scope(HMODULE self) {
    changed = CreateEventA(NULL, FALSE, FALSE, NULL);
    HANDLE t = changed ? CreateThread(NULL, 0, scope_thread, self, 0, NULL) : NULL;
    if (t) CloseHandle(t);
}
