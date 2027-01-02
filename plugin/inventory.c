// The weapon menu of a battle in the look of FrontschweinCore, started by FC_INVENTORY=1.
//
// The game still does everything except the drawing: keys, order of the weapons, ammunition. The one call of its function
// for the background of the menu goes through menu_drawn(), which lets the game draw as if the menu was closed and copies
// what the menu shows. A thread of its own draws that into a window above the game, like the FPS display.
// If anything is missing, the call is left alone and the original menu appears.
#include "hud.h"
#include "live.h"
#include "draw.h"
#include "names.h"

#define U32(a) (*(volatile DWORD *)(a))
#define GAME        U32(0x537F24)
#define DRAW_CALL   0x44E570        // call 0x4591F0, thiscall with the game's HUD object, no arguments
#define DRAW_MENU   0x4591F0
#define MENU_CLOSED 0x45C130        // same convention
#define CELLS       16
#define BLOCKED     351             // as ammunition: the weapon cannot be used now
#define SKIP        65              // "weapon" of the last cell

typedef struct { int id, ammo, state; } CELL;       // state: 0 empty, 1 no ammunition, 2 can be chosen
typedef struct { BOOL open; int selected; CELL cell[CELLS]; } MENU;

// ---- in the game's thread ----
static CRITICAL_SECTION lock;
static MENU shown;                  // guarded by lock
static volatile DWORD last_call;    // no more calls: the battle is over or loading
static volatile LONG ready;         // the window can show the menu
static HANDLE changed;

typedef void (__attribute__((thiscall)) *METHOD)(void *);

static BOOL equal(const MENU *a, const MENU *b) { return same((const BYTE *)a, (const BYTE *)b, sizeof *a); }

static void __attribute__((thiscall)) menu_drawn(void *hud) {
    static BOOL was_open;
    static MENU now;                // only used by this thread
    DWORD game = GAME, player = game ? U32(game + 0x4FC) : 0;
    // The game asks the player the same before it draws the menu: 0 = a person at this computer
    BOOL here = player && !((int (__attribute__((thiscall)) *)(void *))U32(U32(player) + 0x18))((void *)player);
    DWORD open = here ? U32(game + 0x460) : 0;
    ZeroMemory(&now, sizeof now);
    if (open && ready) {
        DWORD row = U32(game + 0x464), column = U32(game + 0x468);
        now.open = TRUE;
        now.selected = row < 4 && column < 4 ? (int)(row * 4 + column) : -1;
        for (int i = 0; i < CELLS; i++) {
            now.cell[i].id = (int)U32(game + i * 12); now.cell[i].ammo = (int)U32(game + i * 12 + 4); now.cell[i].state = (int)U32(game + i * 12 + 8);
        }
        U32(game + 0x460) = 0;
        ((METHOD)DRAW_MENU)(hud);
        U32(game + 0x460) = open;
        was_open = TRUE;
    } else {
        ((METHOD)DRAW_MENU)(hud);
        // The game does this itself only after it has drawn the menu: values for aiming that depend on the weapon.
        // During a pause (state 8) the menu only seems to be closed.
        if (was_open && !open && here && U32(game + 0x510) != 8) {
            was_open = FALSE;
            if (U32(player + 0x10)) ((METHOD)MENU_CLOSED)(hud);
        }
    }
    last_call = GetTickCount();
    EnterCriticalSection(&lock);
    BOOL differs = !equal(&shown, &now);
    if (differs) CopyMemory(&shown, &now, sizeof now);
    LeaveCriticalSection(&lock);
    if (differs) SetEvent(changed);
}
static BOOL replace_call(void) {
    static const BYTE expected[] = { 0x8B, 0x0D, 0x8C, 0xD3, 0x51, 0x00, 0xE8, 0x7B, 0xAC, 0x00, 0x00 };
    static const BYTE draw[] = { 0xA1, 0x24, 0x7F, 0x53, 0x00, 0x83, 0xEC, 0x6C }, closed[] = { 0x8A, 0x91, 0x6E, 0x0C, 0x00, 0x00, 0x83, 0xEC };
    BYTE *site = (BYTE *)DRAW_CALL; DWORD old;
    if (!same(site - 6, expected, sizeof expected) || !same((BYTE *)DRAW_MENU, draw, sizeof draw) || !same((BYTE *)MENU_CLOSED, closed, sizeof closed)) return FALSE;
    if (!VirtualProtect(site, 5, PAGE_EXECUTE_READWRITE, &old)) return FALSE;
    *(DWORD *)(site + 1) = (DWORD)menu_drawn - (DRAW_CALL + 5);
    VirtualProtect(site, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, 5);
    return TRUE;
}

// ---- pictures ----
// All positions are those of the template (2236 x 1792); its pictures are stored at 3/4 of that size.
#define WIDTH  2236
#define HEIGHT 1792
#define STORED 0.75f
#define PATCH_W 560                 // a selected cell with its glow; the cell itself begins at 38, 38
#define PATCH_H 360
enum { BACKGROUND, SELECTED, SKIPPING, SKIP_SELECTED, NUMBERS, ICONS, PICTURES };
// The weapon icons (plugin/icons): 8 in a row, weapon 1 first
#define ICON_W 320
#define ICON_H 194
static GP picture[PICTURES];

static BOOL load_pictures(HMODULE self) {
    if (!load_fonts(self)) return FALSE;
    for (int i = 0; i < PICTURES; i++) if (!load_picture(self, 10 + i, &picture[i])) return FALSE;
    return TRUE;
}

// ---- drawing ----
static void patch(int which, REAL x, REAL y) { put(picture[which], 0, 0, PATCH_W * STORED, PATCH_H * STORED, x - 38, y - 38, PATCH_W, PATCH_H, 1); }

static void upper(WCHAR *to, const WCHAR *from) { lstrcpynW(to, from, 32); CharUpperW(to); }

#define CELL_X(i) (112 + 511.7f * ((i) % 4) + ((i) % 4 == 3))
#define CELL_Y(i) (273 + 312 * ((i) / 4))
#define CELL_W 478
#define CELL_H 290
static void draw_cell(const MENU *m, int i) {
    const CELL *c = &m->cell[i];
    REAL x = CELL_X(i), y = CELL_Y(i), alpha;
    BOOL selected = i == m->selected, used = c->state && c->id > 0 && c->id <= SKIP;
    BOOL usable = c->state == 2 && c->ammo && c->ammo != BLOCKED;
    WCHAR name[32], count[8];
    alpha = usable ? 1 : .35f;
    if (used && c->id == SKIP) {
        if (selected && i == CELLS - 1) { patch(SKIP_SELECTED, 1648, 1208); return; }                  // exactly as in the template
        if (selected) patch(SELECTED, x, y);
        put(picture[SKIPPING], 0, 0, PATCH_W * STORED, PATCH_H * STORED, x - 38, y - 38, PATCH_W, PATCH_H, selected ? 1 : .8f);
        return;
    }
    if (selected) {
        patch(SELECTED, x, y);
        put(picture[NUMBERS], i * 62 * STORED, 0, 62 * STORED, 34, x + 18, y + 17, 62, 45, 1);
    }
    if (!used) return;
    upper(name, weapon_names[c->id]);
    if (c->id < SKIP) {
        int n = c->id - 1;
        put(picture[ICONS], (REAL)(n % 8 * ICON_W), (REAL)(n / 8 * ICON_H), ICON_W, ICON_H, x + 54, y + 33, 370, 224, alpha);
    }
    if (c->ammo >= 0 && c->ammo != BLOCKED) {
        RectF b = { x + 300, y + 22, 158, 60 };
        wsprintfW(count, L"×%d", c->ammo); text(BOLD, 44, c->ammo ? 0xFFB4CC78 : 0xFFFF2E93, right, b, count);
    }
    if (selected) {     // the small sign on the frame, as for "RUNDE AUSSETZEN"
        RectF b = { x, y + 255, 478, 44 }; GP path, brush, pen;
        REAL w = text(SEMI, 27, 0, centred, b, name) + 22;
        path = rounded(x + 239 - w / 2, y + 258, w, 37, 8);
        if (!GdipCreateSolidFill(0xFF3A1230, &brush)) { GdipFillPath(g, brush, path); GdipDeleteBrush(brush); }
        if (!GdipCreatePen1(0xFFC02A78, 3, 0, &pen)) { GdipDrawPath(g, pen, path); GdipDeletePen(pen); }
        GdipDeletePath(path);
        text(SEMI, 27, 0xFFFF9CCB, centred, b, name);
    }
}

// The empty menu with its round corners; only drawn again when the size changes
static void draw_background(void) {
    GP path = rounded(6, 6, WIDTH - 12, HEIGHT - 12, 64);
    // a clip has hard edges, so the corners are cut out afterwards with a soft line
    GdipSetClipPath(g, path, 0);
    put(picture[BACKGROUND], 0, 0, WIDTH * STORED, HEIGHT * STORED, 0, 0, WIDTH, HEIGHT, 1);
    GdipResetClip(g);
    GP pen; if (!GdipCreatePen1(0xFF1A0E1C, 6, 0, &pen)) { GdipDrawPath(g, pen, path); GdipDeletePen(pen); }
    GdipDeletePath(path);
}
static void draw_menu(const MENU *m) {
    for (int i = 0; i < CELLS; i++) if (i != m->selected) draw_cell(m, i);
    if (m->selected < 0) return;
    draw_cell(m, m->selected);          // last: its glow reaches over the neighbours
    const CELL *c = &m->cell[m->selected]; WCHAR name[32]; RectF bar = { 330, 1572, 1576, 140 };
    if (c->state && c->id > 0 && c->id <= SKIP) { upper(name, weapon_names[c->id]); glowing(88, bar, name); }
}

// ---- window ----
static HWND box, owner;
static LRESULT CALLBACK box_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
    if (m == WM_DESTROY) { box = NULL; ready = 0; }         // the game's window closes and takes the menu with it
    return DefWindowProcA(h, m, w, l);
}
// Where the menu is on the screen, for the mouse. Written by the menu's thread, right = left: not shown.
static RECT place;
static volatile int chosen = -1;
static RECT where(void) { RECT r; EnterCriticalSection(&lock); r = place; LeaveCriticalSection(&lock); return r; }
static void place_menu(int x, int y, int w, int h) { EnterCriticalSection(&lock); SetRect(&place, x, y, x + w, y + h); LeaveCriticalSection(&lock); }
BOOL inventory_shown(void) { if (!changed) return FALSE; RECT r = where(); return r.right > r.left; }
int inventory_cell(POINT p) {
    if (!inventory_shown()) return -1;
    RECT r = where();
    if (r.right <= r.left || !PtInRect(&r, p)) return -1;
    REAL x = (REAL)(p.x - r.left) * WIDTH / (r.right - r.left), y = (REAL)(p.y - r.top) * HEIGHT / (r.bottom - r.top);
    for (int i = 0; i < CELLS; i++) if (x >= CELL_X(i) - 17 && x < CELL_X(i) + CELL_W + 17 && y >= CELL_Y(i) - 11 && y < CELL_Y(i) + CELL_H + 11) return i;     // no gaps
    return -1;
}
BOOL inventory_middle(POINT *p) {
    if (!inventory_shown() || chosen < 0) return FALSE;
    RECT r = where();
    p->x = r.left + (int)((CELL_X(chosen) + CELL_W / 2) * (r.right - r.left) / WIDTH); p->y = r.top + (int)((CELL_Y(chosen) + CELL_H / 2) * (r.bottom - r.top) / HEIGHT);
    return TRUE;
}
// A running test build may bring new icons (live.h)
static BOOL new_icons(void) {
#ifdef FC_LIVE
    static HMODULE from; GP made; HMODULE now = live_module;
    if (now && now != from) { from = now; if (load_picture(now, 15, &made)) { picture[ICONS] = made; return TRUE; } }
#endif
    return FALSE;
}
static DWORD WINAPI inventory_thread(LPVOID self) {
    WNDCLASSA wc = { 0 }; MSG msg; static SHEET empty, page; static MENU drawn, now; BOOL valid = FALSE; int opened = 0;
    if (!load_pictures(self)) { note("Inventar: Bilder oder GDI+ fehlen, das Original bleibt"); return 0; }
    if (!replace_call()) { note("Inventar: unerwarteter Code, das Original bleibt"); return 0; }
    wc.lpfnWndProc = box_proc; wc.hInstance = self; wc.lpszClassName = "FCInventory";
    RegisterClassA(&wc);
    for (;;) {
        MsgWaitForMultipleObjects(1, &changed, FALSE, 50, QS_ALLINPUT);
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
        if (!box) {
            owner = NULL; EnumWindows(find_game, (LPARAM)&owner);
            if (!owner) continue;
            box = CreateWindowExA(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, "FCInventory", "", WS_POPUP, 0, 0, 10, 10, owner, NULL, self, NULL);
            if (!box) { note("Inventar: Fenster konnte nicht erstellt werden, das Original bleibt"); return 0; }
            valid = FALSE;
        }
        RECT r; POINT p = { 0, 0 };
        BOOL fits = !IsIconic(owner) && GetClientRect(owner, &r) && r.right >= 320 && r.bottom >= 240;
        // The right half, where the original is, so the pig in the middle stays visible
        SIZE size = { 0, 0 };
        if (fits) {
            // 100 %: 58 % of the height, at most half of the width
            size.cy = r.bottom * 58 / 100; size.cx = size.cy * WIDTH / HEIGHT;
            if (size.cx > r.right / 2) { size.cx = r.right / 2; size.cy = size.cx * HEIGHT / WIDTH; }
            size.cx = size.cx * hud_scale() / 100; size.cy = size.cx * HEIGHT / WIDTH;
            if (size.cy > r.bottom * 95 / 100) { size.cy = r.bottom * 95 / 100; size.cx = size.cy * WIDTH / HEIGHT; }
            if (size.cx > r.right * 95 / 100) { size.cx = r.right * 95 / 100; size.cy = size.cx * HEIGHT / WIDTH; }
            if (size.cx != empty.size.cx || size.cy != empty.size.cy) {
                valid = FALSE;
                fits = sheet_make(&empty, size, WIDTH, HEIGHT) && sheet_make(&page, size, WIDTH, HEIGHT);
                if (fits) { g = empty.graphics; draw_background(); GdipFlush(g, 1); } else empty.size.cx = 0;
            }
        }
        if (!setting(SHOW_HUD)) fits = FALSE;
        ready = fits;           // from now on the original is not drawn any more
        EnterCriticalSection(&lock); CopyMemory(&now, &shown, sizeof now); LeaveCriticalSection(&lock);
        if (!fits || !now.open || GetTickCount() - last_call > 400) { place_menu(0, 0, 0, 0); if (IsWindowVisible(box)) ShowWindow(box, SW_HIDE); continue; }
        ClientToScreen(owner, &p);
        p.x += r.right - size.cx - r.bottom / 40; p.y += (r.bottom - size.cy) / 2;
        if (new_icons()) valid = FALSE;
        if (!valid || !equal(&now, &drawn)) {
            sheet_copy(&page, &empty);
            g = page.graphics; draw_menu(&now); GdipFlush(g, 1);
            CopyMemory(&drawn, &now, sizeof now); valid = TRUE;
        }
        POINT zero = { 0, 0 }; BLENDFUNCTION blend = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
        UpdateLayeredWindow(box, NULL, &p, &size, page.dc, &zero, 0, &blend, ULW_ALPHA);
        chosen = now.selected; place_menu(p.x, p.y, size.cx, size.cy);
        if (!IsWindowVisible(box)) { ShowWindow(box, SW_SHOWNOACTIVATE); if (opened++ < 5) note("Inventar wird angezeigt"); }
    }
    return 0;
}

void start_inventory(HMODULE self) {
    InitializeCriticalSection(&lock);
    changed = CreateEventA(NULL, FALSE, FALSE, NULL);
    HANDLE t = changed ? CreateThread(NULL, 0, inventory_thread, self, 0, NULL) : NULL;
    if (t) CloseHandle(t);
}
