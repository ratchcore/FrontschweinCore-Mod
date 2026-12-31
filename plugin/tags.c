// What stands over the pigs (class, name, health) in the look of FrontschweinCore, started by FC_TAGS=1.
//
// The game still decides which label is shown, where (it moves them out of each other's way) and how strongly (it fades
// them in once a pig stands still). Only the one call that paints a label is replaced: it notes what the label says, and
// a thread of its own shows it in a small window above the game, one window for each label. With the display switched
// off, or if anything is not as expected, the original is painted.
//
// 0x459B20 lays out the labels and calls 0x45A5C0 (thiscall with the HUD) for each: place on the screen (4 WORDs: x, y,
// width, height; 16 bytes further on the side of the arrow, 1 to 4), pig, red, green, blue of the team, and whether it
// is shown in full whatever the fading (HUD+0xC94) says. For a label beside its pig it then calls 0x45A8E0 for the
// curved arrow (place, red, green, blue); that one is replaced too.
// While the pig whose turn it is walks, no label is shown.
#include "hud.h"
#include "draw.h"

#define U32(a) (*(volatile DWORD *)(a))
#define U16(a) (*(volatile WORD *)(a))
#define U8(a)  (*(volatile BYTE *)(a))
#define GAME        U32(0x537F24)
#define DISPLAY     U32(0x520668)       // +0x44C width, +0x450 height of the picture
#define CAMERA      U32(0x537F98)
#define TEAMS_PLAYING U32(0x5206F0)     // 1: campaign
#define ENEMY_HP    U8(0x51F17B)        // campaign: the health is shown
#define CALL_SITE   0x45A41F            // call 0x45A5C0
#define DRAW_LABEL  0x45A5C0
#define TEXT_OF     0x480CF0            // cdecl(number) -> the game's word of this number, in its letters
#define CAMPAIGN_CLASSES 0x4CF008       // numbers of the words
#define CLASSES     0x4CF050
#define VEHICLES_3  0x4CF0B0
#define VEHICLES_4  0x4CF098
#define STATUS      0x4CF2A0            // 3 DWORDs each: colour of the heart for healthy and the three ailments
#define NO_HEALTH   0x10F               // the word shown instead of 0

#define ARROW_SITE  0x45A43F            // call 0x45A8E0: the game's arrow of a label that stands beside its pig
#define DRAW_ARROW  0x45A8E0
#define STILL       600                 // ms the pig whose turn it is has to stand before the labels come back
#define FADE        250

typedef void (__attribute__((thiscall)) *ARROW)(BYTE *, void *, DWORD, DWORD, DWORD);
typedef void (__attribute__((thiscall)) *PAINT)(BYTE *, const short *, BYTE *, DWORD, DWORD, DWORD, DWORD);

typedef struct {
    BYTE *pig; DWORD seen;
    int x, y;                       // bottom middle, in the game's picture
    int alpha, health, most, shows_health, current, distant, arrow, pop, pop_left, only_pop;
    int pig_x, pig_y, pig_half;     // its pig in the game's picture: the middle and half the width
    DWORD team, heart;
    WCHAR rank[28], name[28];
} TAG;

#define MOST_TAGS 24
static CRITICAL_SECTION lock;
static TAG tags[MOST_TAGS];
static HANDLE changed;
static volatile LONG ready;
static int far_from = 5000;         // further from the camera the label is a little smaller
static volatile DWORD moved_at;     // when the pig whose turn it is last changed its place

static void watch_pig(void) {       // in the game's thread
    static BYTE *who; static float last[3];
    DWORD game = GAME, player = game ? U32(game + 0x4FC) : 0;
    BYTE *pig = player ? (BYTE *)U32(player + 0x10) : NULL, *place = pig ? (BYTE *)U32(pig + 0x18) : NULL;
    if (!place) return;
    float now[3], d = 0;
    for (int i = 0; i < 3; i++) { now[i] = *(float *)(place + 4 + i * 4); float v = now[i] - last[i]; d += v < 0 ? -v : v; }
    if (pig != who) { who = pig; CopyMemory(last, now, sizeof now); }         // a new turn is not a step
    else if (d > 3) { moved_at = GetTickCount(); CopyMemory(last, now, sizeof now); }
}
// 0 while it walks, then up to 255
static int stillness(DWORD time) {
    int since = (int)(time - moved_at) - STILL;
    return since <= 0 ? 0 : since >= FADE ? 255 : since * 255 / FADE;
}

static void decode(const BYTE *from, WCHAR *to) {       // the game's letters, as in menu.c
    int i = 0;
    for (; from && i < 27 && from[i]; i++) {
        BYTE c = from[i];
        to[i] = c == 1 ? L' ' : c <= 0x3B ? c + 31 : c == 0x54 ? L'Ä' : c == 0x63 ? L'Ö' : c == 0x67 ? L'Ü' : L'?';
    }
    to[i] = 0;
}
static void game_word(DWORD number, WCHAR *to) {
    decode(((const BYTE *(__cdecl *)(DWORD))TEXT_OF)(number), to);
}
static DWORD channel(DWORD v) { return v > 255 ? 255 : v; }

// ---- in the game's thread ----
static void read_tag(BYTE *hud, const short *rect, BYTE *pig, DWORD red, DWORD green, DWORD blue, DWORD full, TAG *t) {
    ZeroMemory(t, sizeof *t);
    t->pig = pig;
    t->x = rect[0] + rect[2] / 2;
    t->y = rect[1] + rect[3];
    // the game keeps the square it put around the pig behind the label's own place
    t->pig_x = rect[4] + rect[6] / 2;
    t->pig_y = rect[5] + rect[7] / 2;
    t->pig_half = rect[6] / 2;
    int arrow = rect[9];                        // rect + 0x12
    t->arrow = arrow >= 1 && arrow <= 4;
    DWORD alpha = full & 0xFF ? 255 : U32(hud + 0xC94);
    t->alpha = alpha > 255 ? 255 : (int)alpha;
    t->team = 0xFF000000 | channel(red) << 16 | channel(green) << 8 | channel(blue);

    BYTE flags = U8(pig + 0x3A4);
    int status = flags & 1 ? 1 : flags & 2 ? 2 : flags & 8 ? 3 : 0;
    const volatile DWORD *h = (const volatile DWORD *)(STATUS + status * 12);
    t->heart = status ? 0xFF000000 | channel(h[0]) << 16 | channel(h[1]) << 8 | channel(h[2]) : 0xFFFF2F73;

    DWORD movement = U32(pig + 0x2EC), vehicle = U32(pig + 0x170);
    int health, most;
    if ((movement == 3 || movement == 4) && vehicle) {
        game_word(U32((movement == 3 ? VEHICLES_3 : VEHICLES_4) + U32(vehicle + (movement == 3 ? 0xA4 : 0xD4)) * 4), t->rank);
        health = (int)U32(vehicle + 0x4C) >> 7;
        most = 0;                               // not known: the most that was seen
    } else {
        game_word(U32((TEAMS_PLAYING == 1 ? CAMPAIGN_CLASSES : CLASSES) + U32(pig + 0x19C) * 4), t->rank);
        health = (int)U32(pig + 0x4C) >> 7;
        most = (int)U32(pig + 0x3B8) >> 7;
    }
    BYTE *info = (BYTE *)U32(pig + 0x3CC);
    if (info) decode(info + 0x30, t->name);
    t->health = health;
    t->most = most > health ? most : health;
    t->shows_health = TEAMS_PLAYING != 1 || ENEMY_HP;
    if (t->shows_health && health <= 0) game_word(NO_HEALTH, t->name);

    DWORD game = GAME, player = game ? U32(game + 0x4FC) : 0;
    t->current = player && U32(player + 0x10) == (DWORD)pig;

    BYTE *camera = (BYTE *)CAMERA;
    BYTE *eye = camera ? (BYTE *)U32(camera + 0x18) : NULL, *place = (BYTE *)U32(pig + 0x18);
    if (eye && place) {
        float d = 0;
        for (int i = 0; i < 3; i++) { float v = *(float *)(eye + 4 + i * 4) - *(float *)(place + 4 + i * 4); d += v * v; }
        t->distant = !t->current && d > (float)far_from * far_from;
    }
}

static __attribute__((thiscall)) void label_painted(BYTE *hud, const short *rect, BYTE *pig, DWORD red, DWORD green, DWORD blue, DWORD full) {
    if (!ready || !pig) { ((PAINT)DRAW_LABEL)(hud, rect, pig, red, green, blue, full); return; }
    watch_pig();
    TAG t; read_tag(hud, rect, pig, red, green, blue, full, &t);
    // the number that rises from a pig after a hit or a cure: the original counts it down while it paints it
    DWORD value = U32(pig + 0x1C0);
    if (value) {
        if (!U16(pig + 0x1C4)) U16(pig + 0x1C4) = 0x20;
        int v = (int)value; if (v < 0) v = -v;
        t.pop = (v >> 7) & 0x1FF;
        t.pop_left = U16(pig + 0x1C4);
        U16(pig + 0x1C4) = (WORD)(t.pop_left - 1);
        if (!U16(pig + 0x1C4)) U32(pig + 0x1C0) = 0;
    }
    t.seen = GetTickCount();
    EnterCriticalSection(&lock);
    int to = -1, oldest = 0;
    for (int i = 0; i < MOST_TAGS; i++) {
        if (tags[i].pig == pig) { to = i; break; }
        if (to < 0 && (!tags[i].pig || t.seen - tags[i].seen > 500)) to = i;
        if (tags[i].seen < tags[oldest].seen) oldest = i;
    }
    if (to < 0) to = oldest;
    if (!t.most || (tags[to].pig == pig && !U32(pig + 0x3B8) && tags[to].most > t.most)) t.most = tags[to].pig == pig ? tags[to].most : t.health;
    CopyMemory(&tags[to], &t, sizeof t);
    LeaveCriticalSection(&lock);
    SetEvent(changed);
}

// Instead of the game's curved arrow nothing is painted here: ours is drawn with the labels and aims at the pig
static __attribute__((thiscall)) void arrow_painted(BYTE *hud, const short *place, DWORD red, DWORD green, DWORD blue) {
    if (!ready) ((ARROW)DRAW_ARROW)(hud, (void *)place, red, green, blue);
}
static BOOL redirect(DWORD from, DWORD to) {
    DWORD old;
    if (!VirtualProtect((void *)from, 5, PAGE_EXECUTE_READWRITE, &old)) return FALSE;
    U32(from + 1) = to - from - 5;
    VirtualProtect((void *)from, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)from, 5);
    return TRUE;
}

static BOOL replace_call(void) {
    static const BYTE next[] = { 0x66, 0x8B, 0x46, 0x10 }, start[] = { 0x83, 0xEC, 0x40, 0x53, 0x55, 0x56, 0x33, 0xED, 0x57 };
    BYTE *site = (BYTE *)CALL_SITE;
    if (site[0] != 0xE8 || U32(CALL_SITE + 1) != DRAW_LABEL - CALL_SITE - 5 || !same(site + 5, next, sizeof next)
        || !same((BYTE *)DRAW_LABEL, start, sizeof start)) return FALSE;
    if (!redirect(CALL_SITE, (DWORD)label_painted)) return FALSE;
    if (U8(ARROW_SITE) == 0xE8 && U32(ARROW_SITE + 1) == DRAW_ARROW - ARROW_SITE - 5) redirect(ARROW_SITE, (DWORD)arrow_painted);
    return TRUE;
}

// ---- drawing ---- a label is 440 x 190 units, its bottom middle at 220, 174
#define W 440
#define H 190
#define MIDDLE 220.0f
#define FOOT 174.0f
#define INK  0xFF17121A
#define PINK 0xFFFF3D93
#define GOLD 0xFFFFC629
#define RED  0xFFFF2130

static GP russo;

static BOOL load_russo(HMODULE self) {
    GP collection; INT found = 0; DWORD size; const void *data = resource(self, 22, &size);
    return data && !GdipNewPrivateFontCollection(&collection) && !GdipPrivateAddMemoryFont(collection, data, size)
        && !GdipGetFontCollectionFamilyList(collection, 1, &russo, &found) && found;
}
static DWORD faded(DWORD colour, int alpha) { return (colour & 0xFFFFFF) | (DWORD)(alpha < 0 ? 0 : alpha > 255 ? 255 : alpha) << 24; }
static DWORD mixed(DWORD a, DWORD b, float part) {
    DWORD out = 0xFF000000;
    for (int s = 0; s < 24; s += 8) out |= (DWORD)(int)(((a >> s) & 0xFF) * (1 - part) + ((b >> s) & 0xFF) * part) << s;
    return out;
}
static void fill(GP path, DWORD colour) { GP b; if (!GdipCreateSolidFill(colour, &b)) { GdipFillPath(g, b, path); GdipDeleteBrush(b); } }
static void stroke(GP path, DWORD colour, REAL width) {
    GP pen; if (GdipCreatePen1(colour, width, 2, &pen)) return;
    GdipSetPenLineJoin(pen, 2); GdipDrawPath(g, pen, path); GdipDeletePen(pen);
}
static void halo(GP path, DWORD colour, REAL reach, int strength) {
    for (int k = 4; k > 0; k--) stroke(path, faded(colour, strength / 4), reach * k / 2);
}
static GP slanted(REAL x, REAL y, REAL w, REAL h, REAL lean) {
    GP p = NULL; GdipCreatePath(0, &p);
    GdipAddPathLine(p, x + lean, y, x + w + lean, y);
    GdipAddPathLine(p, x + w, y + h, x, y + h);
    GdipClosePathFigure(p);
    return p;
}
static REAL width_of(GP family, int bold, REAL size, const WCHAR *s) {
    GP font; RectF box = { 0, 0, 2000, 2 * size }, used = { 0 }; INT a, b;
    if (GdipCreateFont(family, size, bold, 2, &font)) return 0;
    GdipMeasureString(g, s, -1, font, &box, centred, &used, &a, &b);
    GdipDeleteFont(font);
    return used.w;
}
// Words around x, their middle at y: dark edge, then the fill; glow != 0: a light around them
static void words(GP family, int bold, REAL size, REAL x, REAL y, REAL room, const WCHAR *s, DWORD colour, DWORD glow) {
    static const REAL dx[16] = { 1, .92f, .71f, .38f, 0, -.38f, -.71f, -.92f, -1, -.92f, -.71f, -.38f, 0, .38f, .71f, .92f },
        dy[16] = { 0, .38f, .71f, .92f, 1, .92f, .71f, .38f, 0, -.38f, -.71f, -.92f, -1, -.92f, -.71f, -.38f };
    REAL wide = width_of(family, bold, size, s);
    if (wide > room) size = size * room / wide;
    GP font, brush;
    if (GdipCreateFont(family, size, bold, 2, &font)) return;
    RectF box = { x - room, y - size, 2 * room, 2 * size };
    REAL edge = size / 15;
    for (int pass = 0; pass < 5; pass++) {          // three rings of light, the dark edge, the letters
        REAL reach = pass < 3 ? edge + (3 - pass) * size / 14 : pass == 3 ? edge : 0;
        DWORD c = pass < 3 ? faded(glow, 0x0A + pass * 4) : pass == 3 ? INK : colour;
        if ((pass < 3 && !glow) || GdipCreateSolidFill(c, &brush)) continue;
        for (int k = 0; k < (reach > 0 ? 16 : 1); k++) {
            RectF at = box; if (reach > 0) { at.x += dx[k] * reach; at.y += dy[k] * reach; }
            GdipDrawString(g, s, -1, font, &at, centred, brush);
        }
        GdipDeleteBrush(brush);
    }
    GdipDeleteFont(font);
}
static void heart(REAL x, REAL y, REAL r, DWORD colour, DWORD glow, int strength) {     // middle, half width
    PointF p[] = { { x, y + r * .95f }, { x - r, y - r * .1f }, { x - r * .92f, y - r * .72f }, { x - r * .45f, y - r * .9f },
        { x, y - r * .5f }, { x + r * .45f, y - r * .9f }, { x + r * .92f, y - r * .72f }, { x + r, y - r * .1f } };
    GP path; if (GdipCreatePath(0, &path)) return;
    for (int i = 0; i < 8; i++) GdipAddPathLine(path, p[i].x, p[i].y, p[(i + 1) % 8].x, p[(i + 1) % 8].y);
    GdipClosePathFigure(path);
    if (strength) halo(path, glow, r, strength);
    stroke(path, INK, 4);
    fill(path, colour);
    GdipDeletePath(path);
}

static void pointer(DWORD colour) {       // down to the pig it belongs to
    GP tip = NULL; GdipCreatePath(0, &tip);
    GdipAddPathLine(tip, MIDDLE - 18, FOOT - 22, MIDDLE, FOOT - 11);
    GdipAddPathLine(tip, MIDDLE + 18, FOOT - 22, MIDDLE, FOOT + 4);
    GdipClosePathFigure(tip);
    halo(tip, colour, 10, 150); stroke(tip, INK, 5); fill(tip, colour);
    GdipDeletePath(tip);
}
static BOOL low(const TAG *t) { return t->shows_health && t->health > 0 && t->health * 4 <= t->most; }

// pulse: 0 to 1 while the health is low
static void draw_tag(const TAG *t, float pulse) {
    BOOL alarm = low(t), dead = t->shows_health && t->health <= 0;
    WCHAR number[16]; wsprintfW(number, L"%d", t->health);
    DWORD figure = alarm ? mixed(0xFFFFFFFF, 0xFFFF4B55, .45f + .55f * pulse) : 0xFFFFFFFF;

    if (t->only_pop) {
    } else {
        BOOL hero = t->rank[0] == L'H' && t->rank[1] == L'E' && (t->rank[2] == L'L' || t->rank[2] == L'R') && (t->rank[3] == L'D' || t->rank[3] == L'O') && !t->rank[4];
        if (t->current) {
            GP pill = rounded(MIDDLE - 56, 26, 112, 24, 5); fill(pill, PINK); GdipDeletePath(pill);
            RectF b = { MIDDLE - 70, 26, 140, 25 }; text(BOLD, 17, 0xFFFFFFFF, centred, b, TR(L"AM ZUG", L"YOUR TURN"));
        }
        words(russo, 0, 40, MIDDLE, 72, 400, t->rank, 0xFFFFFFFF, hero ? GOLD : t->team);
        words(font_family[BOLD], 1, 33, MIDDLE, 107, 380, t->name, 0xFFFFFFFF, 0);
        if (t->shows_health && !dead) {
            REAL bx = MIDDLE - 80, by = 130, bw = 156, bh = 17;
            heart(bx - 26, by + bh / 2, 15 * (alarm ? 1 + .3f * pulse : 1), t->heart, RED, alarm ? (int)(80 + 170 * pulse) : 0);
            GP back = slanted(bx, by, bw, bh, 6);
            if (alarm) halo(back, RED, 14 + 12 * pulse, (int)(110 + 140 * pulse));
            stroke(back, INK, 5); fill(back, 0xE61B131F);
            REAL part = (REAL)t->health / t->most;
            GP on = slanted(bx, by, bw * part < 7 ? 7 : bw * part, bh, 6);
            fill(on, alarm ? mixed(t->team, RED, pulse) : t->team);
            GdipDeletePath(on); GdipDeletePath(back);
            words(russo, 0, 34, bx + bw + 46, by + bh / 2, 68, number, figure, alarm && pulse > .2f ? RED : 0);
        }
    }
    if (!t->arrow && !t->only_pop) pointer(t->team);
    if (t->pop && t->pop_left > 0) {        // rises beside the label and fades
        WCHAR s[16]; wsprintfW(s, L"%d", t->pop);
        REAL y = 52 + t->pop_left * 2.0f, x = MIDDLE + 165;
        heart(x - 30, y, 12, 0xFFFF2F73, RED, 90);
        words(russo, 0, 38, x + 14, y, 60, s, 0xFFFF6B6B, RED);
    }
}

// ---- windows ----
typedef struct { HWND box, tail; SHEET page, line; TAG drawn; int step; } VIEW;
static VIEW views[MOST_TAGS];
static HWND owner;

static LRESULT CALLBACK box_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
    if (m == WM_DESTROY) for (int i = 0; i < MOST_TAGS; i++) { if (views[i].box == h) views[i].box = NULL; if (views[i].tail == h) views[i].tail = NULL; }
    return DefWindowProcA(h, m, w, l);
}
static void hide_window(HWND h) { if (h && IsWindowVisible(h)) ShowWindow(h, SW_HIDE); }
static void hide(VIEW *v) { hide_window(v->box); hide_window(v->tail); }
static HWND window(HMODULE self) {
    return CreateWindowExA(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, "FCTag", "", WS_POPUP, 0, 0, 10, 10, owner, NULL, self, NULL);
}
// A straight arrow in the team's colour from the label to its pig, in the screen's pixels
static void draw_arrow(VIEW *v, HMODULE self, POINT from, POINT to, DWORD colour, int alpha, REAL unit) {
    REAL dx = (REAL)(to.x - from.x), dy = (REAL)(to.y - from.y), length = dx * dx + dy * dy, root = length > 1 ? length : 1;
    for (int i = 0; i < 20; i++) root = (root + length / root) / 2;          // no C library here
    if (root < 14 * unit) { hide_window(v->tail); return; }
    dx /= root; dy /= root;
    int edge = (int)(24 * unit) + 2;
    POINT at = { (from.x < to.x ? from.x : to.x) - edge, (from.y < to.y ? from.y : to.y) - edge };
    SIZE size = { (from.x < to.x ? to.x - from.x : from.x - to.x) + 2 * edge, (from.y < to.y ? to.y - from.y : from.y - to.y) + 2 * edge };
    if (!v->tail && !(v->tail = window(self))) return;
    if (v->line.size.cx != size.cx || v->line.size.cy != size.cy) {
        if (!sheet_make(&v->line, size, size.cx, size.cy)) { v->line.size.cx = 0; hide_window(v->tail); return; }
    }
    g = v->line.graphics; ZeroMemory(v->line.bits, size.cx * size.cy * 4);
    REAL ax = (REAL)(from.x - at.x), ay = (REAL)(from.y - at.y), bx = (REAL)(to.x - at.x), by = (REAL)(to.y - at.y);
    REAL head = 24 * unit, wing = 13 * unit, thick = 6 * unit;
    REAL mx = bx - dx * head, my = by - dy * head;
    GP path = NULL; GdipCreatePath(0, &path);                                // shaft and head as one outline
    GdipAddPathLine(path, ax - dy * thick / 2, ay + dx * thick / 2, mx - dy * thick / 2, my + dx * thick / 2);
    GdipAddPathLine(path, mx - dy * wing, my + dx * wing, bx, by);
    GdipAddPathLine(path, mx + dy * wing, my - dx * wing, mx + dy * thick / 2, my - dx * thick / 2);
    GdipAddPathLine(path, ax + dy * thick / 2, ay - dx * thick / 2, ax - dy * thick / 2, ay + dx * thick / 2);
    GdipClosePathFigure(path);
    stroke(path, INK, 6 * unit); fill(path, colour);
    GdipDeletePath(path); GdipFlush(g, 1);
    POINT zero = { 0, 0 }; BLENDFUNCTION blend = { AC_SRC_OVER, 0, (BYTE)alpha, AC_SRC_ALPHA };
    UpdateLayeredWindow(v->tail, NULL, &at, &size, v->line.dc, &zero, 0, &blend, ULW_ALPHA);
    if (!IsWindowVisible(v->tail)) ShowWindow(v->tail, SW_SHOWNOACTIVATE);
}

static DWORD WINAPI tag_thread(LPVOID self) {
    WNDCLASSA wc = { 0 }; MSG msg; static TAG now[MOST_TAGS]; int told = 0;
    if (!load_fonts(self) || !load_russo(self)) { note("Schweine-Anzeige: Schrift oder GDI+ fehlt, das Original bleibt"); return 0; }
    if (!replace_call()) { note("Schweine-Anzeige: unerwarteter Code, das Original bleibt"); return 0; }
    wc.lpfnWndProc = box_proc; wc.hInstance = self; wc.lpszClassName = "FCTag";
    RegisterClassA(&wc);
    for (;;) {
        DWORD shown = 0;
        for (int i = 0; i < MOST_TAGS; i++) if (views[i].box && IsWindowVisible(views[i].box)) shown++;
        MsgWaitForMultipleObjects(1, &changed, FALSE, shown ? 15 : 50, QS_ALLINPUT);
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
        if (!owner || !IsWindow(owner)) { owner = NULL; EnumWindows(find_game, (LPARAM)&owner); if (!owner) continue; }
        RECT r; POINT origin = { 0, 0 };
        BOOL fits = setting(SHOW_HUD) && !IsIconic(owner) && GetClientRect(owner, &r) && r.right >= 320 && r.bottom >= 240 && DISPLAY;
        int wide = fits ? (int)U32(DISPLAY + 0x44C) : 0, tall = fits ? (int)U32(DISPLAY + 0x450) : 0;
        fits = fits && wide > 0 && tall > 0;
        ready = fits;           // from now on the original is not painted any more
        if (!fits) { for (int i = 0; i < MOST_TAGS; i++) hide(&views[i]); continue; }
        ClientToScreen(owner, &origin);
        int height = r.bottom < r.right * 9 / 16 ? r.bottom : r.right * 9 / 16;
        int ch = height * H * setting(SIZE_HUD) / (1440 * 100) * 72 / 100;
        if (ch < 48) ch = 48;
        SIZE usual = { ch * W / H, ch };
        DWORD time = GetTickCount();
        int still = stillness(time);
        BOOL covered = pause_shown() || inventory_shown();
        EnterCriticalSection(&lock); CopyMemory(now, tags, sizeof now); LeaveCriticalSection(&lock);
        for (int i = 0; i < MOST_TAGS; i++) {
            VIEW *v = &views[i]; TAG t = now[i];
            // while the pig walks only the number of a hit or a cure stays
            t.only_pop = !still && t.pop_left > 0;
            if (covered || (!still && !t.only_pop) || !t.pig || !t.alpha || (int)(time - t.seen) > 120) { hide(v); continue; }
            SIZE size = usual;
            if (t.distant) { size.cx = usual.cx * 82 / 100; size.cy = usual.cy * 82 / 100; }
            if (!v->box) {
                v->box = window(self);
                if (!v->box) continue;
                v->step = -1;
            }
            int step = 0; float pulse = 0;
            if (low(&t)) {      // in and out every 0.9 s
                step = (int)(time % 900) / 45;
                float x = step < 10 ? step / 10.0f : (20 - step) / 10.0f;
                pulse = x * x * (3 - 2 * x);
            }
            POINT p = { origin.x + t.x * r.right / wide - size.cx / 2, origin.y + t.y * r.bottom / tall - (int)(size.cy * FOOT / H) };
            // beside its pig: the label keeps off the pig, an arrow leads to it
            BOOL beside = t.arrow && !t.only_pop;
            POINT pig = { origin.x + t.pig_x * r.right / wide, origin.y + t.pig_y * r.bottom / tall }, start = pig, tip = pig;
            int girth = t.pig_half * r.right / wide;
            int half = size.cx * 34 / 100;
            // at the sides of the picture the label stays whole
            int left = origin.x + half + size.cy / 8 - size.cx / 2, right = origin.x + r.right - half - size.cy / 8 - size.cx / 2;
            if (beside) {
                BOOL right_of_pig = t.arrow == 1 || t.arrow == 4;
                int middle = p.x + size.cx / 2, least = pig.x + (right_of_pig ? 1 : -1) * (half + girth);
                if (right_of_pig ? middle < least : middle > least) middle = least;
                p.x = middle - size.cx / 2;
                if (p.x > right) p.x = right;
                if (p.x < left) p.x = left;
                middle = p.x + size.cx / 2;
                int top = p.y + (int)(size.cy * 40 / H), foot = p.y + (int)(size.cy * 150 / H);
                start.x = pig.x < middle - half ? middle - half : pig.x > middle + half ? middle + half : pig.x;
                start.y = pig.y < top ? top : pig.y > foot ? foot : pig.y;
                // the point stops at the edge of the pig
                int dx = pig.x - start.x, dy = pig.y - start.y, ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
                int far_off = ax > ay ? ax + ay * 2 / 5 : ay + ax * 2 / 5;
                if (far_off > girth) { tip.x = pig.x - dx * girth / far_off; tip.y = pig.y - dy * girth / far_off; }
                else tip = start;
            }
            else {
                if (p.x > right) p.x = right;
                if (p.x < left) p.x = left;
            }
            int alpha = t.only_pop ? t.alpha : t.alpha * still / 255;
            if (!t.arrow) p.y -= size.cy * 35 / 100;      // clear of the head; beside the pig the place fits the game's arrow
            t.x = t.y = t.alpha = t.pig_x = t.pig_y = t.pig_half = 0; t.seen = 0;                // what is painted does not depend on these
            if (v->page.size.cx != size.cx || v->page.size.cy != size.cy) {
                if (!sheet_make(&v->page, size, W, H)) { v->page.size.cx = 0; hide(v); continue; }
                v->step = -1;
            }
            if (v->step != step || !same((const BYTE *)&t, (const BYTE *)&v->drawn, sizeof t)) {
                g = v->page.graphics; ZeroMemory(v->page.bits, size.cx * size.cy * 4);
                draw_tag(&t, pulse); GdipFlush(g, 1);
                CopyMemory(&v->drawn, &t, sizeof t); v->step = step;
            }
            POINT zero = { 0, 0 }; BLENDFUNCTION blend = { AC_SRC_OVER, 0, (BYTE)alpha, AC_SRC_ALPHA };
            if (beside) draw_arrow(v, self, start, tip, t.team, alpha, size.cy / (REAL)H * 1.0f); else hide_window(v->tail);
            UpdateLayeredWindow(v->box, NULL, &p, &size, v->page.dc, &zero, 0, &blend, ULW_ALPHA);
            if (!IsWindowVisible(v->box)) { ShowWindow(v->box, SW_SHOWNOACTIVATE); if (told < 3) { told++; note("Schweine-Anzeige wird angezeigt"); } }
        }
    }
    return 0;
}

void start_tags(HMODULE self) {
    char path[MAX_PATH]; DWORD n = GetModuleFileNameA(self, path, MAX_PATH);
    while (n && path[n - 1] != '\\') n--;
    if (n && n + 24 < MAX_PATH) {       // FrontschweinCore.ini, [Grafik] NeueAnzeige=0 keeps the game's own labels
        lstrcpyA(path + n, "FrontschweinCore.ini");
        if (!GetPrivateProfileIntA("Grafik", "NeueAnzeige", 1, path)) return;
        far_from = GetPrivateProfileIntA("Grafik", "AnzeigeKleinAb", far_from, path);
    }
    InitializeCriticalSection(&lock);
    changed = CreateEventA(NULL, FALSE, FALSE, NULL);
    HANDLE t = changed ? CreateThread(NULL, 0, tag_thread, self, 0, NULL) : NULL;
    if (t) CloseHandle(t);
}
