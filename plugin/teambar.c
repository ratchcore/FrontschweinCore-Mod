// The bar at the top of a battle that shows how the health is shared between the teams, in the look of FrontschweinCore,
// started by FC_TEAMBAR=1. The game still decides when it appears, how far it has slid in and how fast a share shrinks; only
// its polygons are left out and a window above the game shows the same numbers.
//
// The panel of the game is at [0x51D3C4], drawn by 0x45E6A0 (called at 0x44E426). It holds a queue of entries of 0x118
// bytes from +0x20 on (+0x8E0 end, +0x8E4 the current one); an entry with +9 != 0 is this bar, the others are texts.
// +0x18 is the step of the slide (0 to 9, percent in 0x4D0190), from +0x8FC on the health that is shown, one per team in
// the order of the list [0x537F30] (+4 next, +8 -> -> team with its colour at +0x1E4). Colours: 0x4CF1E0, 16 bytes each.
#include "hud.h"
#include "draw.h"

#define U32(a) (*(volatile DWORD *)(a))
#define U8(a)  (*(volatile BYTE *)(a))
#define GAME        U32(0x537F24)
#define TEAM_LIST   U32(0x537F30)
#define PANEL       U32(0x51D3C4)
#define ADD_POLYGON U32(0x54C5C8)   // cdecl(polygons, number)
#define CALL_SITE   0x44E426        // call 0x45E6A0, thiscall with the panel, no arguments
#define DRAW_PANEL  0x45E6A0
#define SLIDE       0x4D0190
#define COLOURS     0x4CF1E0
#define FIRST_TEAM  0x51F128        // the teams of the menu: +0x270 name in the game's letters
#define TEAM_SIZE   0x2A8
#define TEAMS 8

typedef struct { int slide, count, names; struct { int health; DWORD colour; WCHAR name[24]; } team[TEAMS]; } BAR;
typedef void (__attribute__((thiscall)) *METHOD)(BYTE *);

// ---- in the game's thread ----
static CRITICAL_SECTION lock;
static BAR shown;                       // guarded by lock
static volatile DWORD last_call;        // no more calls: the bar is gone
static volatile LONG ready;             // the window can show it, so the original is not drawn
static HANDLE changed;

static DWORD real_polygons, drawing_thread;
static int left_out;
static void __cdecl no_polygons(void *polygons, int number) {
    if (GetCurrentThreadId() != drawing_thread) ((void (__cdecl *)(void *, int))real_polygons)(polygons, number);
    else left_out++;
}

static void decode(const BYTE *from, WCHAR *to) {       // as in menu.c
    int i = 0;
    for (; i < 23 && from[i]; i++) {
        BYTE c = from[i];
        to[i] = c == 1 ? L' ' : c <= 0x3B ? c + 31 : c == 0x54 ? L'Ä' : c == 0x63 ? L'Ö' : c == 0x67 ? L'Ü' : L'?';
    }
    to[i] = 0;
}

static void read_bar(const BYTE *panel, BAR *now) {
    DWORD step = U32(panel + 0x18), game = GAME;
    ZeroMemory(now, sizeof *now);
    now->slide = step < 10 ? (int)U32(SLIDE + step * 4) : 100;
    // in this mode the game writes the names below its bar itself
    now->names = game && !U8(game + 0x33D);
    DWORD node = TEAM_LIST;
    for (int i = 0; node && i < TEAMS; i++, node = U32(node + 4)) {
        int health = (int)U32(panel + 0x8FC + i * 4);
        DWORD link = U32(node + 8), team = link ? U32(link) : 0;
        if (health <= 0 || !team) continue;
        DWORD colour = U32(team + 0x1E4);
        if (colour > 6) colour = 3;
        now->team[now->count].health = health;
        now->team[now->count].colour = 0xFF000000 | (U32(COLOURS + colour * 16) & 255) << 16 | (U32(COLOURS + colour * 16 + 4) & 255) << 8
            | (U32(COLOURS + colour * 16 + 8) & 255);
        if (team >= FIRST_TEAM && team < FIRST_TEAM + TEAMS * TEAM_SIZE && !((team - FIRST_TEAM) % TEAM_SIZE))
            decode((const BYTE *)(team + 0x270), now->team[now->count].name);
        now->count++;
    }
}

static void __attribute__((thiscall)) panel_drawn(BYTE *panel) {
    DWORD current = U32(panel + 0x8E4);
    BOOL bar = ready && current < 8 && U32(panel + 0x8E0) != current && U8(panel + 0x20 + current * 0x118 + 9);
    if (!bar) { ((METHOD)DRAW_PANEL)(panel); return; }
    real_polygons = ADD_POLYGON; drawing_thread = GetCurrentThreadId(); left_out = 0;
    ADD_POLYGON = (DWORD)no_polygons;
    ((METHOD)DRAW_PANEL)(panel);
    ADD_POLYGON = real_polygons;
    if (!left_out) return;              // the game drew nothing this time
    static BAR now; static int told;
    read_bar(panel, &now);
    if (told < 3) {
        char line[120]; told++;
        wsprintfA(line, "Teambalken: %d Teams, Gesundheit %d %d %d", now.count, now.team[0].health, now.team[1].health, now.team[2].health); note(line);
    }
    EnterCriticalSection(&lock);
    BOOL differs = !same((const BYTE *)&shown, (const BYTE *)&now, sizeof now) || GetTickCount() - last_call > 150;
    CopyMemory(&shown, &now, sizeof now);
    last_call = GetTickCount();
    LeaveCriticalSection(&lock);
    if (differs) SetEvent(changed);
}

static BOOL replace_call(void) {
    static const BYTE next[] = { 0x8B, 0x35, 0xBC, 0x7F, 0x53 }, start[] = { 0x83, 0xEC, 0x2C, 0x53, 0x55, 0x56, 0x8B, 0xF1, 0x57, 0x8B, 0x8E, 0xE4 };
    BYTE *site = (BYTE *)CALL_SITE; DWORD old;
    if (site[0] != 0xE8 || U32(CALL_SITE + 1) != DRAW_PANEL - CALL_SITE - 5 || !same(site + 5, next, sizeof next) || !same((BYTE *)DRAW_PANEL, start, sizeof start)) return FALSE;
    if (!VirtualProtect(site, 5, PAGE_EXECUTE_READWRITE, &old)) return FALSE;
    U32(CALL_SITE + 1) = (DWORD)panel_drawn - CALL_SITE - 5;
    VirtualProtect(site, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, 5);
    return TRUE;
}

// ---- drawing ----
#define WIDTH  1000
#define HEIGHT 132
#define BAR_X  40
#define BAR_W  920
#define BAR_Y  52
#define BAR_H  30
#define SLANT  14

// A strip with slanted ends
static GP slanted(REAL x, REAL y, REAL w, REAL h, REAL lean) {
    GP p = NULL; GdipCreatePath(0, &p);
    GdipAddPathLine(p, x + lean, y, x + w + lean, y);
    GdipAddPathLine(p, x + w, y + h, x, y + h);
    GdipClosePathFigure(p);
    return p;
}
static void fill(GP path, DWORD colour) { GP b; if (!GdipCreateSolidFill(colour, &b)) { GdipFillPath(g, b, path); GdipDeleteBrush(b); } }
static void stroke(GP path, DWORD colour, REAL width) { GP p; if (!GdipCreatePen1(colour, width, 0, &p)) { GdipDrawPath(g, p, path); GdipDeletePen(p); } }
static DWORD faded(DWORD colour, int alpha) { return (colour & 0xFFFFFF) | (DWORD)alpha << 24; }
static DWORD darker(DWORD colour) { return 0xFF000000 | ((colour >> 1) & 0x7F7F7F); }

static void draw_bar(const BAR *bar, DWORD time) {
    int total = 0, lead = -1, best = 0;
    for (int i = 0; i < bar->count; i++) {
        total += bar->team[i].health;
        if (bar->team[i].health > best) { best = bar->team[i].health; lead = i; } else if (bar->team[i].health == best) lead = -1;
    }
    if (total <= 0) return;

    GP plate = slanted(10, 6, WIDTH - 44, HEIGHT - 12, 24);
    fill(plate, 0xC8140C1A);
    stroke(plate, 0x30FF2E93, 9); stroke(plate, 0xB0FF2E93, 2);
    GdipDeletePath(plate);

    REAL x = BAR_X;
    for (int i = 0; i < bar->count; i++) {
        REAL w = (REAL)bar->team[i].health * BAR_W / total;
        DWORD colour = bar->team[i].colour;
        GP part = slanted(x + 2, BAR_Y, w > 6 ? w - 4 : 2, BAR_H, SLANT);
        int glow = i == lead ? 3 + (int)((time / 120) % 4) : 2;      // the leading team pulses
        for (int k = glow; k > 0; k--) stroke(part, faded(colour, 0x1C), k * 4.0f);
        fill(part, darker(colour));
        GdipSetClipPath(g, part, 0);
        for (REAL c = BAR_X; c < BAR_X + BAR_W + SLANT; c += 23) {        // cells of energy
            GP cell = slanted(c, BAR_Y, 19, BAR_H, SLANT); fill(cell, faded(colour, 0xD8)); GdipDeletePath(cell);
        }
        GP shine = slanted(x, BAR_Y, w, BAR_H * 0.4f, SLANT); fill(shine, 0x38FFFFFF); GdipDeletePath(shine);
        REAL sweep = BAR_X - 80 + (REAL)(time % 2200) * (BAR_W + 160) / 2200;
        GP light = slanted(sweep, BAR_Y, 46, BAR_H, SLANT); fill(light, 0x50FFFFFF); GdipDeletePath(light);
        GdipResetClip(g);
        stroke(part, colour, 2.5f);
        GdipDeletePath(part);

        WCHAR s[48];
        wsprintfW(s, L"%d %%", (bar->team[i].health * 100 + total / 2) / total);
        REAL room = w < 130 ? 130 : w, from = x + w / 2 - room / 2;
        if (from < BAR_X) from = BAR_X;
        if (from + room > BAR_X + BAR_W) from = BAR_X + BAR_W - room;
        // with more than two teams a narrow share has no room for a label of its own
        if (bar->count <= 2 || w >= 100) {
            RectF number = { from, BAR_Y + BAR_H + 6, room, 36 };
            text(BOLD, i == lead ? 32 : 27, i == lead ? 0xFFFFFFFF : 0xFFC9B8C6, centred, number, s);
            if (bar->names && bar->team[i].name[0]) {
                RectF name = { from, 12, room, 34 };
                text(SEMI, 27, colour, centred, name, bar->team[i].name);
            }
        }
        x += w;
    }
}

// ---- window ----
static HWND box, owner;
static LRESULT CALLBACK box_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
    if (m == WM_DESTROY) { box = NULL; ready = 0; }
    return DefWindowProcA(h, m, w, l);
}
static DWORD WINAPI bar_thread(LPVOID self) {
    WNDCLASSA wc = { 0 }; MSG msg; static SHEET page; static BAR now; int opened = 0;
    if (!load_fonts(self)) { note("Teambalken: Schrift oder GDI+ fehlt, das Original bleibt"); return 0; }
    if (!replace_call()) { note("Teambalken: unerwarteter Code, das Original bleibt"); return 0; }
    wc.lpfnWndProc = box_proc; wc.hInstance = self; wc.lpszClassName = "FCTeamBar";
    RegisterClassA(&wc);
    for (;;) {
        MsgWaitForMultipleObjects(1, &changed, FALSE, box && IsWindowVisible(box) ? 30 : 50, QS_ALLINPUT);     // 30: it glows
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
        if (!box) {
            owner = NULL; EnumWindows(find_game, (LPARAM)&owner);
            if (!owner) continue;
            box = CreateWindowExA(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, "FCTeamBar", "", WS_POPUP, 0, 0, 10, 10, owner, NULL, self, NULL);
            if (!box) { note("Teambalken: Fenster konnte nicht erstellt werden, das Original bleibt"); return 0; }
        }
        RECT r; POINT p = { 0, 0 }, zero = { 0, 0 }; SIZE size = { 0, 0 };
        BOOL fits = setting(SHOW_HUD) && setting(SHOW_BAR) && !IsIconic(owner) && GetClientRect(owner, &r) && r.right >= 320 && r.bottom >= 240;
        if (fits) {
            int height = r.bottom < r.right * 9 / 16 ? r.bottom : r.right * 9 / 16;
            size.cx = height * 62 / 100 * setting(SIZE_BAR) / 100;
            if (size.cx > r.right * 95 / 100) size.cx = r.right * 95 / 100;
            size.cy = size.cx * HEIGHT / WIDTH;
            if ((size.cx != page.size.cx || size.cy != page.size.cy) && !(fits = sheet_make(&page, size, WIDTH, HEIGHT))) page.size.cx = 0;
        }
        ready = fits;           // from now on the original is not drawn any more
        EnterCriticalSection(&lock); CopyMemory(&now, &shown, sizeof now); BOOL late = GetTickCount() - last_call > 200; LeaveCriticalSection(&lock);
        if (!fits || late || !now.count) { if (IsWindowVisible(box)) ShowWindow(box, SW_HIDE); continue; }
        ClientToScreen(owner, &p);
        p.x += (r.right - size.cx) / 2;
        p.y += (size.cy + r.bottom / 90) * now.slide / 100 - size.cy;       // slides in from above, as the original
        g = page.graphics; ZeroMemory(page.bits, size.cx * size.cy * 4);
        draw_bar(&now, GetTickCount()); GdipFlush(g, 1);
        BLENDFUNCTION blend = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
        // above the upper edge of the game nothing is shown
        POINT top = { 0, 0 }; ClientToScreen(owner, &top);
        if (p.y < top.y) { zero.y = top.y - p.y; size.cy -= zero.y; p.y = top.y; }
        if (size.cy <= 0) { if (IsWindowVisible(box)) ShowWindow(box, SW_HIDE); continue; }
        UpdateLayeredWindow(box, NULL, &p, &size, page.dc, &zero, 0, &blend, ULW_ALPHA);
        if (!IsWindowVisible(box)) { ShowWindow(box, SW_SHOWNOACTIVATE); if (opened++ < 3) note("Teambalken wird angezeigt"); }
    }
    return 0;
}

void start_teambar(HMODULE self) {
    InitializeCriticalSection(&lock);
    changed = CreateEventA(NULL, FALSE, FALSE, NULL);
    HANDLE t = changed ? CreateThread(NULL, 0, bar_thread, self, 0, NULL) : NULL;
    if (t) CloseHandle(t);
}
