// The three displays of gauges.c: what they show and how they look, after the templates. The pictures come from
// plugin/icons/gauges.py with everything that moves taken out; positions here are those of the templates.
#include "draw.h"
#include "names.h"

enum { WEAPON, POWER, CLOCK, GAUGES };
#define PULSE 8             // steps of the warning in the last seconds
#define NO_SHOT 999        // as WEAPON_VIEW.last: no angle to mark
typedef struct { BOOL on; int weapon, ammo, gauge, aims, angle, field, last; } WEAPON_VIEW;  // gauge: can be aimed up and down, aims: just now; angle in degrees, up is positive; field: see aim_field
typedef struct { BOOL on; int permille, last; } POWER_VIEW;      // last: power of the last shot, 0 none
typedef struct { BOOL on, running; int seconds, whole, warn; } CLOCK_VIEW;      // whole: at the start of the turn; warn: 0 no, else the step of the pulse, 1 to PULSE
typedef struct { WEAPON_VIEW weapon; POWER_VIEW power; CLOCK_VIEW clock; } VIEW;

// the part of each template that is shown, how large its picture is stored, and its width at 2560 x 1440
static const SIZE gauge_size[GAUGES] = { { 970, 810 }, { 1850, 430 }, { 1025, 845 } };
static const POINT gauge_from[GAUGES] = { { 125, 15 }, { 60, 50 }, { 95, 20 } };
static const REAL gauge_stored[GAUGES] = { .55f, .65f, .45f };
static const int gauge_width[GAUGES] = { 370, 880, 280 };

#define PINK  0xFFFF2E93
#define LIME  0xFFB4CC78
enum { FILL = GAUGES, LAMPS, CHARGING, PICTURES };

static GP picture[PICTURES], icon_sheet;
static BOOL load_gauges(HMODULE self) {
    if (!load_fonts(self) || !load_picture(self, 15, &icon_sheet)) return FALSE;
    for (int i = 0; i < PICTURES; i++) if (!load_picture(self, 30 + i, &picture[i])) return FALSE;
    return TRUE;
}
// The display without what moves
static void plate(int which) {
    REAL w = gauge_size[which].cx, h = gauge_size[which].cy, s = gauge_stored[which];
    put(picture[which], 0, 0, w * s, h * s, 0, 0, w, h, 1);
}

static void stroke(DWORD colour, REAL width, REAL x1, REAL y1, REAL x2, REAL y2) {
    GP pen; if (GdipCreatePen1(colour, width, 0, &pen)) return;
    GdipSetPenStartCap(pen, 2); GdipSetPenEndCap(pen, 2);
    GdipDrawLine(g, pen, x1, y1, x2, y2); GdipDeletePen(pen);
}
static void disc(REAL x, REAL y, REAL r, DWORD fill) {
    GP brush; if (!GdipCreateSolidFill(fill, &brush)) { GdipFillEllipse(g, brush, x - r, y - r, 2 * r, 2 * r); GdipDeleteBrush(brush); }
}
static void polygon(DWORD fill, const PointF *p, int n) {
    GP brush; if (!GdipCreateSolidFill(fill, &brush)) { GdipFillPolygon2(g, brush, p, n); GdipDeleteBrush(brush); }
}
// Text with a soft light of its own colour around it
static void shining(REAL size, DWORD colour, DWORD light, REAL x, REAL y, REAL w, REAL h, const WCHAR *s) {
    RectF b = { x, y, w, h };
    for (int r = 1; r < 4; r++)
        for (int k = 0; k < 8; k++) {
            static const REAL dx[8] = { 1, .7f, 0, -.7f, -1, -.7f, 0, .7f }, dy[8] = { 0, .7f, 1, .7f, 0, -.7f, -1, -.7f };
            RectF c = b; c.x += dx[k] * r * size / 36; c.y += dy[k] * r * size / 36;
            text(BOLD, size, (light & 0x00FFFFFF) | 0x12000000, centred, c, s);
        }
    text(BOLD, size, colour, centred, b, s);
}

// ---- weapon and aim ----
#define AIM_X 507           // the hub of the needle
#define AIM_Y 426
// Where the weapon can be aimed at, as the green and red parts of the original: lowest and highest angle
static void aim_field(int field, int *low, int *high) {
    *low = field == 1 ? 45 : field == 2 || field == 3 ? 0 : field == 5 ? -45 : -90;
    *high = field == 3 || field == 5 ? 45 : 90;
}
static void needle(int angle) {
    static const PointF edge[7] = { { -340, 0 }, { -258, -46 }, { -270, -17 }, { -40, -17 }, { -40, 17 }, { -270, 17 }, { -258, 46 } };
    static const PointF core[7] = { { -323, 0 }, { -268, -30 }, { -277, -9 }, { -40, -9 }, { -40, 9 }, { -277, 9 }, { -268, 30 } };
    PointF shade[7];
    GdipTranslateWorldTransform(g, AIM_X, AIM_Y, 0); GdipRotateWorldTransform(g, (REAL)angle, 0);
    for (int i = 0; i < 7; i++) { shade[i] = edge[i]; shade[i].x *= 1.03f; shade[i].y *= 1.35f; }
    polygon(0x50200010, shade, 7); polygon(0xFFC9A35C, edge, 7); polygon(0xFFFF4F9A, core, 7);
    stroke(0xFFFFE3F0, 7, -305, 0, -130, 0);
    GdipRotateWorldTransform(g, (REAL)-angle, 0); GdipTranslateWorldTransform(g, -AIM_X, -AIM_Y, 0);
}
static void draw_weapon(const WEAPON_VIEW *v) {
    WCHAR s[32]; GP brush;
    int low, high; aim_field(v->field, &low, &high);
    if (!v->aims) {
        if (!GdipCreateSolidFill(0x99140A16, &brush)) { GdipFillPie(g, brush, 492 - 340, AIM_Y - 340, 680, 680, 90, 180); GdipDeleteBrush(brush); }
    } else for (int part = 0; part < 4; part++) {       // -90 to -45 first; GDI+ counts clockwise from the right
        int d = -90 + part * 45;
        if (d >= low && d < high) continue;
        if (!GdipCreateSolidFill(0xA8B4142C, &brush)) { GdipFillPie(g, brush, 492 - 340, AIM_Y - 340, 680, 680, 180.0f + d, 45); GdipDeleteBrush(brush); }
    }
    if (v->gauge) needle(v->aims ? v->angle : 0);
    if (v->gauge && v->last != NO_SHOT) {           // the angle of the last shot, at the rim
        static const PointF mark[3] = { { -292, 0 }, { -352, -30 }, { -352, 30 } }, rim[3] = { { -278, 0 }, { -362, -44 }, { -362, 44 } };
        GdipTranslateWorldTransform(g, AIM_X, AIM_Y, 0); GdipRotateWorldTransform(g, (REAL)v->last, 0);
        polygon(0xE0140C16, rim, 3); polygon(0xFF4FE8FF, mark, 3);
        GdipRotateWorldTransform(g, (REAL)-v->last, 0); GdipTranslateWorldTransform(g, -AIM_X, -AIM_Y, 0);
    }
    // the hub lies over the needle
    GP hub = rounded(AIM_X - 65, AIM_Y - 65, 130, 130, 65);
    GdipSetClipPath(g, hub, 0);
    put(picture[WEAPON], (AIM_X - 70 - 125) * .55f, (AIM_Y - 70 - 15) * .55f, 140 * .55f, 140 * .55f, AIM_X - 70, AIM_Y - 70, 140, 140, 1);
    GdipResetClip(g); GdipDeletePath(hub);
    if (v->weapon <= 0 || v->weapon > 64) return;
    int n = v->weapon - 1;
    put(icon_sheet, (REAL)(n % 8 * 320), (REAL)(n / 8 * 194), 320, 194, 775 - 170, 430 - 103, 340, 206, 1);
    if (v->aims) { wsprintfW(s, v->angle > 0 ? L"+%d°" : L"%d°", v->angle); shining(52, 0xFFFFD6E6, PINK, 570, 312, 150, 60, s); }
    if (v->ammo >= 0 && v->ammo <= 99) { wsprintfW(s, L"×%d", v->ammo); shining(58, v->ammo ? LIME : PINK, v->ammo ? LIME : PINK, 815, 292, 130, 66, s); }
    REAL size = 48; RectF b = { 560, 520, 420, 66 };
    lstrcpynW(s, weapon_names[v->weapon], 32); CharUpperW(s);
    while (size > 28 && text(BOLD, size, 0, centred, b, s) > 330) size -= 2;
    shining(size, 0xFFFFEAF2, PINK, b.x, b.y, b.w, b.h, s);
}

// ---- power ----
#define DIAL_X 442.5f
#define DIAL_Y 256
#define BAR_LEFT 720
#define BAR_LENGTH 847      // as the scale
// sine of whole degrees; the plugin has no C library
static REAL sine(int d) {
    d %= 360; if (d > 180) d -= 360; if (d < -180) d += 360;
    d = d > 90 ? 180 - d : d < -90 ? -180 - d : d;
    double x = d * 3.14159265358979 / 180, q = x * x; return (REAL)(x * (1 - q / 6 * (1 - q / 20 * (1 - q / 42 * (1 - q / 72)))));
}
static void bolt(DWORD *seed, REAL x, REAL y, REAL to_x, REAL to_y, REAL spread) {
    PointF p[8];
    for (int i = 0; i < 8; i++) {
        *seed = *seed * 1103515245 + 12345;
        p[i].x = x + (to_x - x) * i / 7; p[i].y = y + (to_y - y) * i / 7;
        if (i && i < 7) p[i].y += ((int)(*seed >> 16 & 255) - 128) * spread / 128;
    }
    for (int i = 0; i < 7; i++) stroke(0x50FF5FA8, 9, p[i].x, p[i].y, p[i + 1].x, p[i + 1].y);
    for (int i = 0; i < 7; i++) stroke(0xF0FFF0F6, 2.6f, p[i].x, p[i].y, p[i + 1].x, p[i + 1].y);
}
static void draw_power(const POWER_VIEW *v) {
    WCHAR s[16]; REAL length = BAR_LENGTH * v->permille / 1000.0f, tip = BAR_LEFT + length;
    if (v->permille) {
        put(picture[FILL], 0, 0, (4 + length) * .65f, 62 * .65f, 716, 196, 4 + length, 62, 1);
        DWORD seed = (DWORD)v->permille * 2654435761u;
        REAL back = length < 190 ? length : 190;
        bolt(&seed, tip - back, 214, tip, 227, 30); bolt(&seed, tip - back * .8f, 242, tip, 227, 26);
        bolt(&seed, tip, 227, tip + 14, 180, 14); bolt(&seed, tip, 227, tip + 8, 280, 14);
        disc(tip, 227, 30, 0x38FF6FB4); disc(tip, 227, 18, 0x70FF9CCB); disc(tip, 227, 8, 0xFFFFFFFF);
        put(picture[CHARGING], 0, 0, 90, 22, 812, 88, 138, 34, 1);
    }
    if (v->permille >= 1000) { disc(1559, 122, 62, 0x30FF2E93); disc(1559, 122, 40, 0x30FF2E93); }
    if (v->last) {                                  // where the last shot was let go
        REAL at = BAR_LEFT + BAR_LENGTH * v->last / 1000.0f;
        PointF down[3] = { { at, 204 }, { at - 20, 168 }, { at + 20, 168 } };
        stroke(0xE0140C16, 14, at, 200, at, 258); stroke(0xFF4FE8FF, 6, at, 200, at, 258);
        polygon(0xFF4FE8FF, down, 3);
    }
    wsprintfW(s, L"%d%%", v->permille / 10);
    shining(38, 0xFFFFC4DC, PINK, 790, 122, 140, 42, s);
    // the needle of the round dial: a quarter past the top when full
    int turn = -135 + v->permille * 220 / 1000;             // clockwise from the top
    REAL dx = sine(turn), dy = -sine(turn + 90);
    stroke(0x60FF5FA8, 17, DIAL_X - dx * 24, DIAL_Y - dy * 24, DIAL_X + dx * 76, DIAL_Y + dy * 76);
    stroke(0xFFFFC8DC, 8, DIAL_X - dx * 24, DIAL_Y - dy * 24, DIAL_X + dx * 76, DIAL_Y + dy * 76);
    disc(DIAL_X, DIAL_Y, 17, 0xFFFFB4CF); disc(DIAL_X, DIAL_Y, 8, 0xFFC0204A);
}

// ---- time ----
static void draw_clock(const CLOCK_VIEW *v) {
    WCHAR s[4]; BOOL late = v->running && v->seconds <= 5;
    int lamp = !v->running ? 3 : late ? 2 : v->seconds <= 10 ? 1 : 0;
    put(picture[LAMPS], 0, lamp * 56.25f, 153, 56.25f, 440, 10, 340, 125, 1);
    // the warning: a red light behind the card and a red frame, once per second
    int beat = !v->warn ? 0 : v->warn <= PULSE / 2 ? v->warn : PULSE + 1 - v->warn;      // 1 to PULSE / 2 and back
    if (v->warn) {
        for (int i = 3; i >= 0; i--) {
            GP halo = rounded(402.0f - i * 14, 354.0f - i * 14, 426.0f + i * 28, 350.0f + i * 28, 40.0f + i * 14), pen;
            if (!GdipCreatePen1((DWORD)(beat * (i ? 16 : 60)) << 24 | 0x00FF1E28, i ? 16.0f : 10.0f, 0, &pen)) { GdipDrawPath(g, pen, halo); GdipDeletePen(pen); }
            GdipDeletePath(halo);
        }
    }
    DWORD colour = v->warn ? (beat > 2 ? 0xFFFF3038 : 0xFFFF8A8E) : late ? 0xFFFF7AB0 : v->running ? 0xFFFFDCEA : 0xFFB49AAE, light = v->warn ? 0xFFFF1E28 : v->running ? PINK : 0xFF7A5A74;
    int shown = v->seconds > 99 ? 99 : v->seconds;
    for (int i = 0; i < 2; i++) {
        REAL left = i ? 640 : 414, middle = i ? 729.5f : 503;
        wsprintfW(s, L"%d", i ? shown % 10 : shown / 10);
        shining(250, colour, light, middle - 200, 327, 400, 400, s);
        stroke(0xD8241824, 7, middle, 446, middle, 612);            // the gaps of the stencil
        stroke(0xE0140C16, 6, left + 4, 527, left + 172, 527);      // where the card folds
    }
    if (v->whole > 0 && v->seconds < v->whole) {                    // the lit marks go out from the top
        GP pen; REAL gone = 92.0f * (v->whole - v->seconds) / v->whole;
        if (!GdipCreatePen1(0xD81C101C, 30, 0, &pen)) { GdipDrawArc(g, pen, 615 - 373, 528 - 211, 746, 422, 224 - gone, gone); GdipDeletePen(pen); }
    }
}
static void draw_gauge(int which, const VIEW *v) {
    REAL x = (REAL)gauge_from[which].x, y = (REAL)gauge_from[which].y;
    GdipTranslateWorldTransform(g, -x, -y, 0);
    if (which == WEAPON) draw_weapon(&v->weapon); else if (which == POWER) draw_power(&v->power); else draw_clock(&v->clock);
    GdipTranslateWorldTransform(g, x, y, 0);
}
