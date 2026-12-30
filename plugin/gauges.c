// Weapon with its aim, power of a shot and time of the turn in the look of FrontschweinCore, started by FC_GAUGES = sum of
// 1, 2 and 4. Works like inventory.c: the game calculates everything as before, only its drawing is replaced by windows
// above the game.
//
// The three functions of the game also move its own counters, so they still run, but with an empty function in place of the
// one that takes their polygons. HogsFix draws several pictures per step of the game: nothing may be counted here per call.
#include "hud.h"
#include "gauges.h"

#define U32(a) (*(volatile DWORD *)(a))
#define U8(a)  (*(volatile BYTE *)(a))
#define GAME        U32(0x537F24)
#define HUD         0x51D38C
#define ADD_POLYGON U32(0x54C5C8)   // cdecl(polygons, number)
#define NEEDLE      U32(0x51D394)   // aim - 0x400, 4096 = once around
#define SYMBOL_CALL 0x44E5BD        // the weapon's picture, every time; thiscall without arguments like the three below
#define SWITCH_CALL 0x459A9C        // the same when the weapon changes, or the cursor of the original menu; removes 5 arguments
#define DRAW_SWITCH 0x44D4D0

typedef void (__attribute__((thiscall)) *METHOD)(BYTE *);
typedef struct { DWORD site, target; BYTE next[7], start[12]; } CALL;
static const CALL calls[GAUGES] = {
    { 0x4578BD, 0x4584E0, { 0x8B, 0xCE, 0xE8, 0xB7, 0x11, 0x00, 0x00 }, { 0xA1, 0x24, 0x7F, 0x53, 0x00, 0x83, 0xEC, 0x40, 0x8B, 0x90, 0x58, 0x04 } },
    { 0x4578D2, 0x457FB0, { 0x8B, 0xCE, 0xE8, 0x12, 0x0A, 0x00, 0x00 }, { 0x51, 0x8A, 0x81, 0x68, 0x0C, 0x00, 0x00, 0x53, 0x56, 0x57, 0x84, 0xC0 } },
    { 0x4578C4, 0x458A80, { 0x8B, 0xCE, 0xE8, 0xE0, 0x05, 0x00, 0x00 }, { 0x83, 0xEC, 0x34, 0x53, 0x55, 0x56, 0x8B, 0xF1, 0x33, 0xDB, 0x57, 0x8A } } };
static const CALL symbol = { SYMBOL_CALL, 0x459AC0, { 0xFF, 0x15, 0xD0, 0x80, 0x53, 0x00, 0xFF }, { 0x53, 0x8B, 0xD9, 0x57, 0x8A, 0x83, 0xB4, 0x0C, 0x00, 0x00, 0x84, 0xC0 } };
static const CALL change = { SWITCH_CALL, DRAW_SWITCH, { 0x8B, 0x87, 0xA8, 0x0C, 0x00, 0x00, 0x83 }, { 0x81, 0xEC, 0x8C, 0x00, 0x00, 0x00, 0x56, 0x8B, 0xB4, 0x24, 0x98, 0x00 } };

// ---- in the game's thread ----
static CRITICAL_SECTION lock;
static VIEW shown;                          // guarded by lock
static volatile DWORD last_call[GAUGES];    // no more calls: the battle is over or loading
static __attribute__((used)) volatile LONG ready[GAUGES];       // the window can show it, so the original is not drawn
static HANDLE changed;

static DWORD real_polygons, drawing_thread;
static void __cdecl no_polygons(void *polygons, int number) {       // only the game's drawing is left out, whoever else calls this
    if (GetCurrentThreadId() != drawing_thread) ((void (__cdecl *)(void *, int))real_polygons)(polygons, number);
}
static void run_unseen(int which, BYTE *hud) {
    real_polygons = ADD_POLYGON; drawing_thread = GetCurrentThreadId();
    ADD_POLYGON = (DWORD)no_polygons;
    ((METHOD)calls[which].target)(hud);
    ADD_POLYGON = real_polygons;
}
static void publish(int which, void *to, const void *from, int size) {
    EnterCriticalSection(&lock);
    BOOL differs = !same(to, from, size) || GetTickCount() - last_call[which] > 150;
    CopyMemory(to, from, size);
    last_call[which] = GetTickCount();
    LeaveCriticalSection(&lock);
    if (differs) SetEvent(changed);
}

// ---- the last shot of each person ----
// Aim and power are remembered while they are chosen and become "the last shot" when the retreat begins, which only a shot
// does. Per player and weapon: at one computer everybody sees their own, and a grenade says nothing about a bazooka.
#define PLAYERS 8
static struct { DWORD player; struct { short angle, power; BYTE has_angle; } weapon[65]; } shots[PLAYERS];
static struct { DWORD player; int weapon, angle, power; BOOL has_angle; } aiming;
static int held_weapon;                             // as the weapon display knows it

static int slot_of(DWORD player) {
    static int next;
    for (int i = 0; i < PLAYERS; i++) if (shots[i].player == player) return i;
    int i = next++ % PLAYERS;
    for (DWORD b = 0; b < sizeof shots[i]; b++) ((volatile BYTE *)&shots[i])[b] = 0;
    shots[i].player = player;
    return i;
}
// Called from every replaced drawing, so it works with any of the displays switched on
static void follow_shot(BYTE *hud) {
    static DWORD seen; static BOOL retreating;
    DWORD game = GAME, player = U32(game + 0x4FC), state = U32(game + 0x510), now = GetTickCount();
    if (seen && now - seen > 4000) {                // loading or the menu: another battle
        for (DWORD b = 0; b < sizeof shots; b++) ((volatile BYTE *)shots)[b] = 0;
        aiming.player = 0;
    }
    seen = now;
    BOOL retreat = state == 6 && U32(game + 0x4F0) && !U8(game + 0x516);
    if (retreat && !retreating && aiming.player == player && aiming.weapon > 0 && aiming.weapon <= 64) {
        int i = slot_of(player), w = aiming.weapon;
        shots[i].weapon[w].angle = (short)aiming.angle; shots[i].weapon[w].has_angle = (BYTE)aiming.has_angle;
        shots[i].weapon[w].power = (short)aiming.power;
    }
    retreating = retreat;
    if (retreat || !player || ((int (__attribute__((thiscall)) *)(void *))U32(U32(player) + 0x18))((void *)player)) return;    // not a computer's
    int weapon = U8(hud + 0xCB4) ? (int)U32(hud + 0xCB0) : 0;
    if (weapon <= 0 || weapon > 64) return;
    if (aiming.player != player || aiming.weapon != weapon) { aiming.player = player; aiming.weapon = weapon; aiming.power = 0; aiming.has_angle = FALSE; }
    if (U8(hud + 0xC68)) { DWORD power = U32(game + 0x4E4); if (power) aiming.power = power > 4095 ? 1000 : (int)(power * 1000 / 4095); }
}

static void __attribute__((thiscall)) weapon_drawn(BYTE *hud) {
    if (!ready[WEAPON] || !GAME) { ((METHOD)calls[WEAPON].target)(hud); return; }
    run_unseen(WEAPON, hud);
    follow_shot(hud);
    static int weapon; static DWORD seen;           // the game forgets the weapon for a moment when it changes
    WEAPON_VIEW now; DWORD game = GAME, player = U32(game + 0x4FC); int turn;
    ZeroMemory(&now, sizeof now);
    int id = U8(hud + 0xCB4) ? (int)U32(hud + 0xCB0) : 0;           // -1: none
    if (id > 0 && id <= 64) { weapon = id; seen = GetTickCount(); } else if (GetTickCount() - seen > 200) weapon = 0;
    now.weapon = weapon;
    now.on = weapon != 0;
    now.gauge = (weapon >= 6 && weapon <= 34) || (weapon >= 39 && weapon <= 50);
    now.ammo = -1;
    // the cells belong to the player whose turn it is; how much a computer has left is not shown, the original has no number
    if (player && !((int (__attribute__((thiscall)) *)(void *))U32(U32(player) + 0x18))((void *)player))
        for (int i = 0; i < 16; i++) if ((int)U32(game + i * 12) == now.weapon) { now.ammo = (int)U32(game + i * 12 + 4); break; }
    now.aims = now.gauge && U8(hud + 0xC6E);
    if (now.aims) {
        turn = (int)((NEEDLE + 0x400) & 0xFFF); if (turn >= 0x800) turn -= 0x1000;
        now.angle = (turn * 360 + (turn < 0 ? -2048 : 2048)) / 4096;
        now.angle = now.angle > 90 ? 90 : now.angle < -90 ? -90 : now.angle;
        now.field = (int)U32(hud + 0xC7C);
        if (now.field == 1 && now.angle < 45) now.angle = 45;       // as the needle of the original
        if (aiming.player == player && aiming.weapon == now.weapon) { aiming.angle = now.angle; aiming.has_angle = TRUE; }
    }
    held_weapon = now.weapon;
    now.last = NO_SHOT;
    if (setting(SHOW_LAST) && player && now.weapon > 0) {
        int i = slot_of(player);
        if (shots[i].weapon[now.weapon].has_angle) now.last = shots[i].weapon[now.weapon].angle;
    }
    publish(WEAPON, &shown.weapon, &now, sizeof now);
}
static void __attribute__((thiscall)) symbol_drawn(BYTE *hud) { if (!ready[WEAPON]) ((METHOD)symbol.target)(hud); }
// Skips the picture of the weapon, but not the cursor of the original menu
static const __attribute__((used)) DWORD draw_switch = DRAW_SWITCH;
static __attribute__((naked)) void switch_drawn(void) {
    __asm__("cmpl $0, _ready\n\tje 1f\n\tmovl 0x51D38C, %eax\n\tcmpl $0, 0xCA4(%eax)\n\tjne 1f\n\tret $20\n1:\tjmp *_draw_switch");
}
static void __attribute__((thiscall)) power_drawn(BYTE *hud) {
    if (!ready[POWER] || !GAME) { ((METHOD)calls[POWER].target)(hud); return; }
    run_unseen(POWER, hud);
    follow_shot(hud);
    POWER_VIEW now; DWORD power = U32(GAME + 0x4E4), player = U32(GAME + 0x4FC);
    ZeroMemory(&now, sizeof now);
    int weapon = U8(hud + 0xCB4) ? (int)U32(hud + 0xCB0) : held_weapon;
    if (setting(SHOW_LAST) && player && weapon > 0 && weapon <= 64) now.last = shots[slot_of(player)].weapon[weapon].power;
    now.on = U8(hud + 0xC68) != 0;
    now.permille = power > 4095 ? 1000 : (int)(power * 1000 / 4095);
    publish(POWER, &shown.power, &now, sizeof now);
}
static void __attribute__((thiscall)) clock_drawn(BYTE *hud) {
    if (!ready[CLOCK] || !GAME) { ((METHOD)calls[CLOCK].target)(hud); return; }
    run_unseen(CLOCK, hud);
    follow_shot(hud);
    CLOCK_VIEW now; DWORD game = GAME, state = U32(game + 0x510); int left = (int)(U32(game + 0x490) - U32(game + 0x4CC));
    BOOL retreat = state == 6 && U32(game + 0x4F0) && !U8(game + 0x516);    // after the shot a shorter time runs; +0x516: not yet
    int whole = (int)U32(retreat ? game + 0x4F0 : game + 0x494);
    if (retreat && whole > 0 && left > whole) left = whole;             // wrong for a moment when that begins
    ZeroMemory(&now, sizeof now);
    now.on = U8(hud + 0xC6B) != 0;
    now.seconds = left > 0 ? (left + 99) / 100 : 0;
    now.whole = (whole + 99) / 100;
    now.running = state > 4 && state != 8 && state != 9 && U8(game + 0x4D8) != 1;
    // not while retreating: there is no shot left to lose
    now.warn = setting(WARN_TIME) && now.running && !retreat && now.seconds > 0 && now.seconds <= 5;
    publish(CLOCK, &shown.clock, &now, sizeof now);
}

static BOOL expected(const CALL *c) {
    BYTE *site = (BYTE *)c->site;
    return site[0] == 0xE8 && U32(c->site + 1) == c->target - c->site - 5 && same(site + 5, c->next, sizeof c->next) && same((BYTE *)c->target, c->start, sizeof c->start);
}
static BOOL replace(const CALL *c, void *with) {
    DWORD old;
    if (!VirtualProtect((void *)c->site, 5, PAGE_EXECUTE_READWRITE, &old)) return FALSE;
    U32(c->site + 1) = (DWORD)with - c->site - 5;
    VirtualProtect((void *)c->site, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)c->site, 5);
    return TRUE;
}
// Until ready[] is set the replaced calls do exactly what they did before
static BOOL replace_calls(int which) {
    void *with[GAUGES] = { (void *)weapon_drawn, (void *)power_drawn, (void *)clock_drawn };
    if (which == WEAPON && (!expected(&symbol) || !expected(&change))) return FALSE;
    if (which == WEAPON && (!replace(&symbol, (void *)symbol_drawn) || !replace(&change, (void *)switch_drawn))) return FALSE;
    return replace(&calls[which], with[which]);
}

// ---- windows ----
static HWND box[GAUGES], owner;
static LRESULT CALLBACK box_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
    if (m == WM_DESTROY) for (int i = 0; i < GAUGES; i++) if (box[i] == h) { box[i] = NULL; ready[i] = 0; }
    return DefWindowProcA(h, m, w, l);
}
static BOOL is_on(int which, const VIEW *v) { return which == WEAPON ? v->weapon.on : which == POWER ? v->power.on : v->clock.on; }
static BOOL equal(int which, const VIEW *a, const VIEW *b) {
    if (which == WEAPON) return same((const BYTE *)&a->weapon, (const BYTE *)&b->weapon, sizeof a->weapon);
    if (which == POWER) return same((const BYTE *)&a->power, (const BYTE *)&b->power, sizeof a->power);
    return same((const BYTE *)&a->clock, (const BYTE *)&b->clock, sizeof a->clock);
}
static void show(int i, const VIEW *now, const RECT *r, BOOL fits, BOOL late) {
    static SHEET empty[GAUGES], page[GAUGES]; static VIEW drawn[GAUGES]; static BOOL valid[GAUGES], told[GAUGES];
    SIZE unit = gauge_size[i], size = { 0, 0 }; POINT p = { 0, 0 }, zero = { 0, 0 };
    if (fits) {
        int height = r->bottom < r->right * 9 / 16 ? r->bottom : r->right * 9 / 16;         // a narrow window: by its width
        size.cx = gauge_width[i] * height / 1440 * hud_scale() / 100; size.cy = size.cx * unit.cy / unit.cx;
        if (size.cx != page[i].size.cx || size.cy != page[i].size.cy) {
            valid[i] = FALSE;
            fits = sheet_make(&empty[i], size, unit.cx, unit.cy) && sheet_make(&page[i], size, unit.cx, unit.cy);
            if (fits) { g = empty[i].graphics; plate(i); GdipFlush(g, 1); } else page[i].size.cx = 0;
        }
    }
    if (!setting(SHOW_HUD)) fits = FALSE;       // switched off next to the pause menu: the original again
    ready[i] = fits;
    // enlarged, the weapon menu reaches into the corners
    if (!fits || late || !is_on(i, now) || (i != POWER && hud_scale() > 110 && inventory_shown())) { if (IsWindowVisible(box[i])) ShowWindow(box[i], SW_HIDE); return; }
    int edge = r->bottom / 90;
    ClientToScreen(owner, &p);
    p.x += i == POWER ? (r->right - size.cx) / 2 : r->right - size.cx - edge;
    p.y += i == WEAPON ? edge : r->bottom - size.cy - (i == CLOCK ? edge : 0);      // the pipes of the power tube end at the edge
    if (!valid[i] || !equal(i, now, &drawn[i])) {
        sheet_copy(&page[i], &empty[i]);
        g = page[i].graphics; draw_gauge(i, now); GdipFlush(g, 1);
        CopyMemory(&drawn[i], now, sizeof *now); valid[i] = TRUE;
    }
    BLENDFUNCTION blend = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    UpdateLayeredWindow(box[i], NULL, &p, &size, page[i].dc, &zero, 0, &blend, ULW_ALPHA);
    if (!IsWindowVisible(box[i])) {
        ShowWindow(box[i], SW_SHOWNOACTIVATE);
        if (!told[i]) { told[i] = TRUE; note(i == WEAPON ? "Waffenanzeige wird angezeigt" : i == POWER ? "Kraftleiste wird angezeigt" : "Zeitanzeige wird angezeigt"); }
    }
}

static int wanted;
static DWORD WINAPI gauges_thread(LPVOID self) {
    WNDCLASSA wc = { 0 }; MSG msg; static VIEW now; BOOL late[GAUGES];
    if (!load_gauges(self)) { note("Anzeigen: Bilder oder GDI+ fehlen, das Original bleibt"); return 0; }
    // all are compared before the first one changes: they stand next to each other
    for (int i = 0; i < GAUGES; i++) if (!expected(&calls[i])) { note("Anzeigen: unerwarteter Code, das Original bleibt"); return 0; }
    for (int i = 0; i < GAUGES; i++) if (wanted >> i & 1 && !replace_calls(i)) { note("Anzeigen: unerwarteter Code, ein Original bleibt"); wanted &= ~(1 << i); }
    wc.lpfnWndProc = box_proc; wc.hInstance = self; wc.lpszClassName = "FCGauge";
    RegisterClassA(&wc);
    for (;;) {
        MsgWaitForMultipleObjects(1, &changed, FALSE, 50, QS_ALLINPUT);
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
        RECT r; BOOL missing = FALSE;
        for (int i = 0; i < GAUGES; i++) if (wanted >> i & 1 && !box[i]) missing = TRUE;
        if (missing) {
            owner = NULL; EnumWindows(find_game, (LPARAM)&owner);
            if (!owner) continue;
            for (int i = 0; i < GAUGES; i++) if (wanted >> i & 1 && !box[i]) {
                box[i] = CreateWindowExA(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, "FCGauge", "", WS_POPUP, 0, 0, 10, 10, owner, NULL, self, NULL);
                if (!box[i]) { note("Anzeigen: Fenster konnte nicht erstellt werden, das Original bleibt"); wanted &= ~(1 << i); }
            }
        }
        BOOL fits = !IsIconic(owner) && GetClientRect(owner, &r) && r.right >= 320 && r.bottom >= 240;
        EnterCriticalSection(&lock);
        CopyMemory(&now, &shown, sizeof now);
        for (int i = 0; i < GAUGES; i++) late[i] = GetTickCount() - last_call[i] > 400;
        LeaveCriticalSection(&lock);
        if (now.clock.warn) now.clock.warn = 1 + (int)(GetTickCount() % 1000 * PULSE / 1000);
        for (int i = 0; i < GAUGES; i++) if (wanted >> i & 1 && box[i]) show(i, &now, &r, fits, late[i]);
    }
    return 0;
}

void start_gauges(HMODULE self, int which) {
    wanted = which;
    InitializeCriticalSection(&lock);
    changed = CreateEventA(NULL, FALSE, FALSE, NULL);
    HANDLE t = changed ? CreateThread(NULL, 0, gauges_thread, self, 0, NULL) : NULL;
    if (t) CloseHandle(t);
}
