// The pause menu of a battle in the look of FrontschweinCore, started by FC_PAUSE=1. Works like inventory.c: the game keeps
// the keys and what they do, only its drawing is replaced by a window above the game.
//
// Also repairs an error of the game in its own texts: fix_texts().
#include "hud.h"
#include "draw.h"

#define U32(a) (*(volatile DWORD *)(a))
#define U16(a) (*(volatile WORD *)(a))
#define U8(a)  (*(volatile BYTE *)(a))
#define GAME        U32(0x537F24)
#define SOUND       U32(0x51BBD4)   // +0xD sound works, +0x14 volume, +0x18 speech, +0x1A effects
#define CAMPAIGN    U32(0x5206F0)
#define DRAW_PAUSE  0x45A9B0        // thiscall with the game's HUD object, no arguments
#define DRAW_CALL1  0x45BED0        // battle
#define DRAW_CALL2  0x45BF55        // menu of a network game, the battle goes on
#define TEXT_CALL   0x431290        // call [0x538188], cdecl(text record), text at + 4
#define TEXT_POINTER 0x538188

typedef struct { BOOL open; int row, volume, effects, speech, campaign, asking, yes, network, sound, music; } PAUSED;

volatile int pause_music_row;

// ---- in the game's thread ----
static CRITICAL_SECTION lock;
static PAUSED shown;                // guarded by lock
static volatile DWORD last_call;    // no more calls: the menu is closed
static volatile LONG ready;         // the window can show the menu
static HANDLE changed;

static void __attribute__((thiscall)) pause_drawn(void *hud) {
    static PAUSED now;
    DWORD game = GAME, sound = SOUND;
    if (!ready || !game || !sound) { ((void (__attribute__((thiscall)) *)(void *))DRAW_PAUSE)(hud); return; }
    ZeroMemory(&now, sizeof now);
    now.open = TRUE; now.row = U8(game + 0x475); now.asking = U8(game + 0x474) == 1; now.yes = U8(game + 0x476) == 1;
    now.network = U8(game + 0x320) != 0; now.campaign = CAMPAIGN == 1;
    now.sound = U8(sound + 0xD) != 0; now.volume = U16(sound + 0x14); now.effects = U16(sound + 0x1A); now.speech = U8(sound + 0x18) != 0;
    now.music = setting(SIZE_MUSIC);
    if (now.row != 1) pause_music_row = 0;              // the game chose something else
    if (pause_music_row) now.row = 5;                   // MUSIC below
    EnterCriticalSection(&lock);
    BOOL differs = !same((const BYTE *)&shown, (const BYTE *)&now, sizeof now) || GetTickCount() - last_call > 150;
    CopyMemory(&shown, &now, sizeof now);
    last_call = GetTickCount();
    LeaveCriticalSection(&lock);
    if (differs) SetEvent(changed);
}

// A text that ends with a space makes the game draw the 0 behind it as well, with a size from some other memory: a strip of
// characters across the screen, next to " - PAUSE - " and the bars of the volume. Without spaces at the end it does not happen.
static void __cdecl text_drawn(char *record) {
    char *start = record + 4, *end = start;
    while (*end) end++;
    while (end > start && end[-1] == ' ') *--end = 0;
    if (end > start) (*(void (__cdecl **)(char *))TEXT_POINTER)(record);
}
static void (__cdecl *text_function)(char *) = text_drawn;

static BOOL write_number(DWORD at, DWORD value) {
    DWORD old;
    if (!VirtualProtect((void *)at, 4, PAGE_EXECUTE_READWRITE, &old)) return FALSE;
    U32(at) = value;
    VirtualProtect((void *)at, 4, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)at, 4);
    return TRUE;
}
void fix_texts(void) {
    static const BYTE expected[] = { 0xFF, 0x15, 0x88, 0x81, 0x53, 0x00, 0x83, 0xC4, 0x04 };
    if (!same((BYTE *)TEXT_CALL, expected, sizeof expected) || !write_number(TEXT_CALL + 2, (DWORD)&text_function)) note("Texte: unerwarteter Code, nichts geaendert");
}
static BOOL replace_calls(void) {
    static const BYTE one[] = { 0xE8, 0xDB, 0xEA, 0xFF, 0xFF, 0x8B, 0x0D, 0x24, 0x7F, 0x53, 0x00 }, two[] = { 0xE8, 0x56, 0xEA, 0xFF, 0xFF, 0x83, 0x3D },
        draw[] = { 0x81, 0xEC, 0xCC, 0x00, 0x00, 0x00, 0x53, 0x55, 0x56 };
    if (!same((BYTE *)DRAW_CALL1, one, sizeof one) || !same((BYTE *)DRAW_CALL2, two, sizeof two) || !same((BYTE *)DRAW_PAUSE, draw, sizeof draw)) return FALSE;
    return write_number(DRAW_CALL1 + 1, (DWORD)pause_drawn - DRAW_CALL1 - 5) && write_number(DRAW_CALL2 + 1, (DWORD)pause_drawn - DRAW_CALL2 - 5);
}

// ---- drawing ---- positions are those of assets/pause.jpg
#define WIDTH  1100
#define HEIGHT 998
#define ROW_X  86
#define ROW_W  928
#define BAR_X  122                  // 20 parts of the volume, 5 % each
#define BAR_STEP 34.8f
enum { GO_ON, VOLUME, EFFECTS, SPEECH, QUIT, MUSIC, ROWS };   // the first five as the game numbers them
static const struct { REAL y, h; } row[ROWS] = { { 196, 92 }, { 296, 136 }, { 584, 136 }, { 728, 92 }, { 828, 92 }, { 440, 136 } }, answer = { 560, 150 };
#define ANSWER_W 446
static REAL answer_x(int yes) { return yes ? ROW_X : ROW_X + ROW_W - ANSWER_W; }

static void box_shape(REAL x, REAL y, REAL w, REAL h, DWORD fill, DWORD line, REAL width) {
    GP path = rounded(x, y, w, h, 14), brush, pen;
    if (fill && !GdipCreateSolidFill(fill, &brush)) { GdipFillPath(g, brush, path); GdipDeleteBrush(brush); }
    if (!GdipCreatePen1(line, width, 0, &pen)) { GdipDrawPath(g, pen, path); GdipDeletePen(pen); }
    GdipDeletePath(path);
}
static void line(DWORD colour, REAL width, REAL x1, REAL y1, REAL x2, REAL y2) {
    GP pen; if (!GdipCreatePen1(colour, width, 0, &pen)) { GdipDrawLine(g, pen, x1, y1, x2, y2); GdipDeletePen(pen); }
}
// full: filled with pink like the bar of the weapon menu; else only the frame glows
static void field(REAL x, REAL y, REAL w, REAL h, BOOL selected, BOOL full) {
    if (selected) {
        for (int i = 5; i > 0; i--) box_shape(x, y, w, h, 0, 0x16FF2E93, (REAL)i * 6);
        box_shape(x, y, w, h, full ? 0xFFFF1F88 : 0xFF3A1230, full ? 0xFFFF6FB1 : 0xFFFF2E93, 4);
        return;
    }
    box_shape(x, y, w, h, 0xFF281629, 0xFF4E2C4A, 3);
    for (int i = 0; i < 4; i++) {                       // the corners of the cells
        REAL cx = i & 1 ? x + w - 12 : x + 12, cy = i & 2 ? y + h - 12 : y + 12, dx = i & 1 ? -14 : 14, dy = i & 2 ? -14 : 14;
        line(0xFF8A4F78, 3, cx, cy, cx + dx, cy); line(0xFF8A4F78, 3, cx, cy, cx, cy + dy);
    }
}
static void label(REAL size, REAL x, REAL y, REAL w, REAL h, BOOL selected, DWORD colour, const WCHAR *s) {
    RectF b = { x, y, w, h };
    if (selected) glowing(size, b, s); else text(BOLD, size, colour, centred, b, s);
}
static void draw_volume(int i, int value, const PAUSED *p) {
    BOOL selected = p->row == i; WCHAR s[16]; REAL y = row[i].y, w; RectF b = { BAR_X - 6, y + 16, 640, 60 }, r = { ROW_X + ROW_W - 330, y + 20, 296, 60 };
    static GP left; if (!left && !GdipCreateStringFormat(0x1000, 0, &left)) GdipSetStringFormatLineAlign(left, 0);
    field(ROW_X, y, ROW_W, row[i].h, selected, FALSE);
    text(BOLD, 42, selected ? 0xFFFFFFFF : 0xFFC58BB0, left, b, i == VOLUME ? TR(L"LAUTSTÄRKE GESAMT", L"MASTER VOLUME") : i == MUSIC ? TR(L"MUSIK", L"MUSIC") : TR(L"EFFEKTE", L"EFFECTS"));
    if (p->sound || i == MUSIC) wsprintfW(s, L"%d %%", value); else lstrcpyW(s, TR(L"KEIN TON", L"NO SOUND"));
    text(SEMI, 38, selected ? 0xFFB4CC78 : 0xFF8FA65A, right, r, s);
    w = BAR_STEP - 9;
    for (int k = 0; k < 20; k++) {
        GP path = rounded(BAR_X + k * BAR_STEP * 856 / 696, y + 82, w * 856 / 696, 38, 5), brush;
        BOOL on = (p->sound || i == MUSIC) && value >= (k + 1) * 5;
        if (!GdipCreateSolidFill(on ? selected ? 0xFFFF2E93 : 0xFFA82A68 : 0xFF43263F, &brush)) { GdipFillPath(g, brush, path); GdipDeleteBrush(brush); }
        GdipDeletePath(path);
    }
}
static void draw_page(const PAUSED *p) {
    RectF title = { 160, 115, 600, 52 }, tag = { 854, 98, 161, 46 }; const WCHAR *quit = p->campaign ? TR(L"MISSION ABBRECHEN", L"ABORT MISSION") : TR(L"KAMPF ABBRECHEN", L"ABORT BATTLE");
    static GP left; if (!left && !GdipCreateStringFormat(0x1000, 0, &left)) GdipSetStringFormatLineAlign(left, 1);
    text(BOLD, 42, 0xFFF77BB0, left, title, p->asking ? TR(L"ABBRECHEN", L"ABORT") : L"PAUSE");
    text(SEMI, 28, 0xFFA8648F, centred, tag, p->network ? TR(L"NETZWERK", L"NETWORK") : L"ESC");
    if (p->asking) {
        label(40, ROW_X, 270, ROW_W, 70, FALSE, 0xFF8FA65A, quit);
        label(66, ROW_X, 370, ROW_W, 110, TRUE, 0, TR(L"BIST DU SICHER?", L"ARE YOU SURE?"));
        for (int yes = 0; yes < 2; yes++) {
            field(answer_x(yes), answer.y, ANSWER_W, answer.h, yes == p->yes, TRUE);
            label(58, answer_x(yes), answer.y, ANSWER_W, answer.h, yes == p->yes, 0xFFC58BB0, yes ? TR(L"JA", L"YES") : TR(L"NEIN", L"NO"));
        }
        return;
    }
    for (int pass = 0; pass < 2; pass++)                // the selected one last: its glow reaches over the neighbours
        for (int i = 0; i < ROWS; i++) {
            BOOL selected = i == p->row;
            if (selected != pass) continue;
            if (i == VOLUME || i == EFFECTS || i == MUSIC) { draw_volume(i, i == VOLUME ? p->volume : i == MUSIC ? p->music : p->effects, p); continue; }
            field(ROW_X, row[i].y, ROW_W, row[i].h, selected, TRUE);
            label(50, ROW_X, row[i].y, ROW_W, row[i].h, selected, i == SPEECH && p->network ? 0xFF6B4A64 : 0xFFC58BB0,
                  i == GO_ON ? TR(L"WEITER", L"CONTINUE") : i == QUIT ? quit : p->speech ? TR(L"SPRACHE: AN", L"SPEECH: ON") : TR(L"SPRACHE: AUS", L"SPEECH: OFF"));
        }
}

// ---- for the mouse ----
static RECT place;                  // guarded by lock, on the screen; right = left: not shown
static PAUSED visible;              // guarded by lock
static void place_menu(const RECT *r, const PAUSED *p) {
    EnterCriticalSection(&lock);
    if (r) { place = *r; CopyMemory(&visible, p, sizeof visible); } else SetRect(&place, 0, 0, 0, 0);
    LeaveCriticalSection(&lock);
}
BOOL pause_shown(void) {
    if (!changed) return FALSE;
    EnterCriticalSection(&lock); BOOL yes = place.right > place.left; LeaveCriticalSection(&lock);
    return yes;
}
int pause_hit(POINT at, int *percent) {
    if (!changed) return -1;
    EnterCriticalSection(&lock); RECT r = place; BOOL asking = visible.asking; LeaveCriticalSection(&lock);
    if (r.right <= r.left) return -1;
    REAL x = (REAL)(at.x - r.left) * WIDTH / (r.right - r.left), y = (REAL)(at.y - r.top) * HEIGHT / (r.bottom - r.top);
    int v = (int)((x - BAR_X) / 856 * 20 + 1) * 5;      // the part under the pointer is the last one that is lit
    *percent = x < BAR_X ? 0 : v > 100 ? 100 : v;
    if (asking) {
        for (int yes = 0; yes < 2; yes++) if (x >= answer_x(yes) && x < answer_x(yes) + ANSWER_W && y >= answer.y && y < answer.y + answer.h) return PAUSE_NO + yes;
        return -1;
    }
    for (int i = 0; i < ROWS; i++) if (x >= ROW_X && x < ROW_X + ROW_W && y >= row[i].y - 4 && y < row[i].y + row[i].h + 4) return i == MUSIC ? PAUSE_MUSIC : i;
    return -1;
}

static HWND owner;                  // of the game

// ---- sizes and on/off, next to the menu ----
// A window of its own at the right edge, worked with the mouse. It reads the button itself: the game knows no mouse, and
// for controls.c a click outside of the menu does nothing.
#define SET_W 560
#define SET_H 804
#define SET_ROWS 4
static const struct { const WCHAR *name, *english; int size, show; } set[SET_ROWS] = {
    { L"NEUES HUD", L"NEW HUD", SIZE_HUD, SHOW_HUD }, { L"KARTE", L"MAP", SIZE_MAP, SHOW_MAP }, { L"FPS-ANZEIGE", L"FPS COUNTER", SIZE_FPS, SHOW_FPS },
    { L"TEAMBALKEN", L"TEAM BAR", SIZE_BAR, SHOW_BAR } };
#define SET_Y(i) (108 + (i) * 164)
#define BAR_LEFT 118
#define BAR_WIDTH 330
static void draw_settings(const int *v) {
    static GP left; if (!left && !GdipCreateStringFormat(0x1000, 0, &left)) GdipSetStringFormatLineAlign(left, 1);
    for (int i = 4; i > 0; i--) box_shape(8, 8, SET_W - 16, SET_H - 16, 0, 0x16FF2E93, 2 + i * 3.0f);
    box_shape(8, 8, SET_W - 16, SET_H - 16, 0xF4221624, 0xFFD62E80, 5);
    RectF title = { 40, 30, 480, 60 }; text(BOLD, 40, 0xFFF77BB0, left, title, TR(L"ANZEIGE", L"DISPLAY"));
    RectF hint = { 260, 30, 260, 60 }; text(SEMI, 22, 0xFFA58DA3, right, hint, TR(L"MIT DER MAUS", L"USE THE MOUSE"));
    for (int i = 0; i < SET_ROWS; i++) {
        REAL y = SET_Y(i); WCHAR s[16]; int size = v[set[i].size]; BOOL on = v[set[i].show], usable = i != 1 || v[SHOW_HUD];
        box_shape(28, y, SET_W - 56, 148, 0xFF281629, 0xFF4E2C4A, 3);
        RectF name = { 48, y + 14, 300, 46 }; text(BOLD, 32, usable ? 0xFFFFFFFF : 0xFF6B4A64, left, name, TR(set[i].name, set[i].english));
        box_shape(402, y + 18, 112, 42, on ? 0xFFC02A78 : 0xFF43263F, on ? 0xFFFF6FB1 : 0xFF8A4F78, 3);
        RectF pill = { 402, y + 18, 112, 42 }; text(BOLD, 26, 0xFFFFFFFF, centred, pill, on ? TR(L"AN", L"ON") : TR(L"AUS", L"OFF"));
        for (int plus = 0; plus < 2; plus++) {
            REAL x = plus ? 464 : 48; RectF b = { x, y + 80, 50, 50 };
            box_shape(x, y + 80, 50, 50, 0xFF3A1230, 0xFFC02A78, 3); text(BOLD, 36, 0xFFFFFFFF, centred, b, plus ? L"+" : L"–");
        }
        box_shape(BAR_LEFT, y + 96, BAR_WIDTH, 18, 0xFF43263F, 0xFF4E2C4A, 2);
        box_shape(BAR_LEFT, y + 96, 28 + (BAR_WIDTH - 28) * (size - 50) / 100.0f, 18, 0xFF8FA65A, 0xFF8FA65A, 2);
        wsprintfW(s, L"%d %%", size);
        RectF percent = { BAR_LEFT, y + 62, BAR_WIDTH, 32 }; text(SEMI, 24, 0xFFB4CC78, centred, percent, s);
    }
    RectF foot = { 28, SET_H - 40, SET_W - 56, 28 }; text(SEMI, 20, 0xFFA58DA3, centred, foot, TR(L"WIRD SOFORT ÜBERNOMMEN UND GESPEICHERT", L"APPLIED AND SAVED AT ONCE"));
}
// What a click or a held button at this place of the window does
static void use_settings(REAL x, REAL y, BOOL clicked, int *dragged) {
    if (clicked) {
        *dragged = -1;
        for (int i = 0; i < SET_ROWS; i++) {
            REAL top = SET_Y(i);
            if (x >= 402 && x < 514 && y >= top + 14 && y < top + 64) change_setting(set[i].show, !setting(set[i].show));
            if (y < top + 76 || y >= top + 136) continue;
            if (x >= 44 && x < 104) change_setting(set[i].size, (setting(set[i].size) - 1) / 5 * 5);
            else if (x >= 458 && x < 518) change_setting(set[i].size, setting(set[i].size) / 5 * 5 + 5);
            else if (x >= BAR_LEFT - 8 && x < BAR_LEFT + BAR_WIDTH + 8) *dragged = i;
        }
    }
    if (*dragged >= 0) {
        int v = (int)((x - BAR_LEFT - 14) * 100 / (BAR_WIDTH - 28) + 50 + 2.5f) / 5 * 5;
        change_setting(set[*dragged].size, v);
    }
}
static HWND side;
static LRESULT CALLBACK side_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
    if (m == WM_DESTROY) side = NULL;
    return DefWindowProcA(h, m, w, l);
}
static void show_settings(HMODULE self, const RECT *client, BOOL open) {
    static SHEET page; static int drawn[SETTINGS_COUNT], dragged = -1; static BOOL held = TRUE, valid;
    if (!open || !controls_on()) {      // without the new controls there is no pointer in the pause
        if (side && IsWindowVisible(side)) ShowWindow(side, SW_HIDE);
        held = TRUE; dragged = -1; return;
    }
    if (!side) {
        side = CreateWindowExA(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, "FCSettings", "", WS_POPUP, 0, 0, 10, 10, owner, NULL, self, NULL);
        if (!side) return;
        valid = FALSE;
    }
    SIZE size; POINT p = { 0, 0 }, at, zero = { 0, 0 };
    size.cy = client->bottom * 55 / 100; size.cx = size.cy * SET_W / SET_H;
    if (size.cx > client->right * 24 / 100) { size.cx = client->right * 24 / 100; size.cy = size.cx * SET_H / SET_W; }
    if (size.cx != page.size.cx || size.cy != page.size.cy) { valid = FALSE; if (!sheet_make(&page, size, SET_W, SET_H)) { page.size.cx = 0; return; } }
    ClientToScreen(owner, &p);
    p.x += client->right - size.cx - client->bottom / 90; p.y += (client->bottom - size.cy) / 2;
    DWORD pid = 0; GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    SHORT button = GetAsyncKeyState(GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON);
    BOOL down = pid == GetCurrentProcessId() && (button & 0x8000);
    BOOL clicked = !held && (down || (pid == GetCurrentProcessId() && (button & 1)));
    held = down;
    if (!down) dragged = -1;
    if ((clicked || dragged >= 0) && GetCursorPos(&at)) use_settings((REAL)(at.x - p.x) * SET_W / size.cx, (REAL)(at.y - p.y) * SET_H / size.cy, clicked, &dragged);
    int now[SETTINGS_COUNT];
    for (int i = 0; i < SETTINGS_COUNT; i++) now[i] = setting(i);
    if (!valid || !same((const BYTE *)now, (const BYTE *)drawn, sizeof now)) {
        g = page.graphics; ZeroMemory(page.bits, size.cx * size.cy * 4);
        draw_settings(now); GdipFlush(g, 1);
        CopyMemory(drawn, now, sizeof now); valid = TRUE;
    }
    BLENDFUNCTION blend = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    UpdateLayeredWindow(side, NULL, &p, &size, page.dc, &zero, 0, &blend, ULW_ALPHA);
    if (!IsWindowVisible(side)) ShowWindow(side, SW_SHOWNOACTIVATE);
}

// ---- window ----
static HWND box;
static LRESULT CALLBACK box_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
    if (m == WM_DESTROY) { box = NULL; ready = 0; }
    return DefWindowProcA(h, m, w, l);
}
static DWORD WINAPI pause_thread(LPVOID self) {
    WNDCLASSA wc = { 0 }; MSG msg; static SHEET page; static PAUSED drawn, now; static GP frame; BOOL valid = FALSE; int opened = 0;
    if (!load_fonts(self) || !load_picture(self, 16, &frame)) { note("Pausenmenue: Bilder oder GDI+ fehlen, das Original bleibt"); return 0; }
    if (!replace_calls()) { note("Pausenmenue: unerwarteter Code, das Original bleibt"); return 0; }
    wc.lpfnWndProc = box_proc; wc.hInstance = self; wc.lpszClassName = "FCPause";
    RegisterClassA(&wc);
    wc.lpfnWndProc = side_proc; wc.lpszClassName = "FCSettings"; RegisterClassA(&wc);
    for (;;) {
        MsgWaitForMultipleObjects(1, &changed, FALSE, box && IsWindowVisible(box) ? 15 : 50, QS_ALLINPUT);
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
        if (!box) {
            place_menu(NULL, NULL);
            owner = NULL; EnumWindows(find_game, (LPARAM)&owner);
            if (!owner) continue;
            box = CreateWindowExA(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, "FCPause", "", WS_POPUP, 0, 0, 10, 10, owner, NULL, self, NULL);
            if (!box) { note("Pausenmenue: Fenster konnte nicht erstellt werden, das Original bleibt"); return 0; }
            valid = FALSE;
        }
        RECT r; POINT p = { 0, 0 }; SIZE size = { 0, 0 };
        BOOL fits = !IsIconic(owner) && GetClientRect(owner, &r) && r.right >= 320 && r.bottom >= 240;
        if (fits) {         // 100 %: letters as large as in the weapon menu
            size.cy = r.bottom * 48 / 100 * hud_scale() / 100;
            if (size.cy > r.bottom * 95 / 100) size.cy = r.bottom * 95 / 100;
            size.cx = size.cy * WIDTH / HEIGHT;
            if (size.cx > r.right * 95 / 100) { size.cx = r.right * 95 / 100; size.cy = size.cx * HEIGHT / WIDTH; }
            if (size.cx != page.size.cx || size.cy != page.size.cy) { valid = FALSE; if (!(fits = sheet_make(&page, size, WIDTH, HEIGHT))) page.size.cx = 0; }
        }
        ready = fits;       // from now on the original is not drawn any more
        EnterCriticalSection(&lock); CopyMemory(&now, &shown, sizeof now); BOOL late = GetTickCount() - last_call > 150; LeaveCriticalSection(&lock);
        show_settings(self, &r, fits && now.open && !late);
        if (!fits || !now.open || late) { place_menu(NULL, NULL); if (IsWindowVisible(box)) ShowWindow(box, SW_HIDE); continue; }
        ClientToScreen(owner, &p);
        p.x += (r.right - size.cx) / 2; p.y += (r.bottom - size.cy) / 2;
        if (!valid || !same((const BYTE *)&now, (const BYTE *)&drawn, sizeof now)) {
            g = page.graphics; ZeroMemory(page.bits, size.cx * size.cy * 4);
            GP path = rounded(3, 3, WIDTH - 6, HEIGHT - 6, 44), pen;
            GdipSetClipPath(g, path, 0); put(frame, 0, 0, WIDTH, HEIGHT, 0, 0, WIDTH, HEIGHT, 1); GdipResetClip(g);
            if (!GdipCreatePen1(0xFF1A0E1C, 4, 0, &pen)) { GdipDrawPath(g, pen, path); GdipDeletePen(pen); }
            GdipDeletePath(path);
            draw_page(&now); GdipFlush(g, 1);
            CopyMemory(&drawn, &now, sizeof now); valid = TRUE;
        }
        POINT zero = { 0, 0 }; BLENDFUNCTION blend = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
        UpdateLayeredWindow(box, NULL, &p, &size, page.dc, &zero, 0, &blend, ULW_ALPHA);
        SetRect(&r, p.x, p.y, p.x + size.cx, p.y + size.cy); place_menu(&r, &now);
        if (!IsWindowVisible(box)) { ShowWindow(box, SW_SHOWNOACTIVATE); if (opened++ < 5) note("Pausenmenue wird angezeigt"); }
    }
    return 0;
}

void start_pause(HMODULE self) {
    InitializeCriticalSection(&lock);
    changed = CreateEventA(NULL, FALSE, FALSE, NULL);
    HANDLE t = changed ? CreateThread(NULL, 0, pause_thread, self, 0, NULL) : NULL;
    if (t) CloseHandle(t);
}
