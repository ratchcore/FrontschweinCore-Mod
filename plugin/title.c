// The start screen ("press a key") in the look of FrontschweinCore, part of FC_MENU=1. The game keeps its own title loop and
// its keys; while that loop draws, a window above the game shows ours. The loop (GOG's exe, 0x45D030) draws title.bmp and
// the words "press any key" through one call at 0x45D229, which HogsFix already redirects to make the words transparent.
// We put our own function in front of whatever stands there, note the time and pass the call on. If the call is not there,
// the original screen stays.
//
// The picture is the game's own: Language\Tims\Title\title.bmp is read from the installation while the game runs (it is
// never part of the mod), cut out of its white ground, its red turned into our pink, and set on a dark ground with a glow
// and the word "CORE". Without that file the launcher's helmet stands there instead.
#include "hud.h"
#include "draw.h"

#define TITLE_CALL 0x45D229
#define EMBERS     90

typedef int (__stdcall *BLIT)(void *to, void *from, int x, int y, DWORD flags);
static BLIT below;
static volatile DWORD last_picture, last_words, pictures;

static int __stdcall title_blit(void *to, void *from, int x, int y, DWORD flags) {
    DWORD d[31] = { 124 };                      // DDSURFACEDESC2: a narrow picture is one of the three words
    DWORD now = GetTickCount();
    if (from && !((HRESULT (__stdcall *)(void *, DWORD *))(*(DWORD **)from)[22])(from, d)) {
        if (d[3] < 320) last_words = now; else { last_picture = now; pictures++; }
    }
    return below(to, from, x, y, flags);
}

// Called when the game asks for its start dialog: by then HogsFix has patched the call, whatever the order of loading.
void hook_title(void) {
    BYTE *site = (BYTE *)TITLE_CALL; DWORD old;
    if (below) return;
    if (*site != 0xE8 || !VirtualProtect(site, 5, PAGE_EXECUTE_READWRITE, &old)) { note("Startbildschirm: Aufruf nicht gefunden, das Original bleibt"); return; }
    below = (BLIT)(TITLE_CALL + 5 + *(DWORD *)(site + 1));
    *(DWORD *)(site + 1) = (DWORD)title_blit - (TITLE_CALL + 5);
    VirtualProtect(site, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, 5);
}

// ---- painting ----
static SHEET page, art, back, prompt;
static int prompt_top;

static DWORD random_state = 0x2F6B1C35;
static float chance(void) { random_state = random_state * 1664525 + 1013904223; return (random_state >> 8) / 16777216.0f; }
static struct { float x, y, speed, drift, size, phase; DWORD colour; } ember[EMBERS];
static void new_ember(int i, BOOL anywhere) {
    static const DWORD colour[4] = { 0xFF1F8A, 0xFF6FB1, 0xFF9A3C, 0xFFC56B };
    ember[i].x = 260 + chance() * 1400;
    ember[i].y = anywhere ? chance() * 1080 : 1090;
    ember[i].speed = 28 + chance() * 90;
    ember[i].drift = chance() * 40 - 20;
    ember[i].size = 2 + chance() * chance() * 7;
    ember[i].phase = chance();
    ember[i].colour = colour[(int)(chance() * 4) & 3];
}

static DWORD add_light(DWORD p, DWORD colour, int strength) {      // strength 0..256
    int r = (p >> 16 & 255) + ((colour >> 16 & 255) * strength >> 8), g_ = (p >> 8 & 255) + ((colour >> 8 & 255) * strength >> 8),
        b = (p & 255) + ((colour & 255) * strength >> 8);
    return 0xFF000000u | (DWORD)(r > 255 ? 255 : r) << 16 | (DWORD)(g_ > 255 ? 255 : g_) << 8 | (DWORD)(b > 255 ? 255 : b);
}
static void disc(SHEET *to, float cx, float cy, float radius, DWORD colour, float strength) {
    int x0 = (int)(cx - radius), x1 = (int)(cx + radius) + 1, y0 = (int)(cy - radius), y1 = (int)(cy + radius) + 1;
    for (int y = y0 < 0 ? 0 : y0; y < y1 && y < to->size.cy; y++)
        for (int x = x0 < 0 ? 0 : x0; x < x1 && x < to->size.cx; x++) {
            float dx = x - cx, dy = y - cy, t = 1 - (dx * dx + dy * dy) / (radius * radius);
            if (t <= 0) continue;
            to->bits[y * to->size.cx + x] = add_light(to->bits[y * to->size.cx + x], colour, (int)(t * t * strength * 256));
        }
}

// ---- the game's title picture, cut out and in our colours ----
#define PIG_W 640
#define PIG_H 480
static DWORD *pig;           // 640 x 480, not premultiplied; stays for the life of the GDI+ bitmap
static GP pig_picture;

static BYTE *read_title(void) {
    char path[MAX_PATH + 40]; DWORD n = GetModuleFileNameA(NULL, path, MAX_PATH), got = 0;
    while (n && path[n - 1] != '\\') n--;
    lstrcpyA(path + n, "Language\\Tims\\Title\\title.bmp");
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return NULL;
    DWORD size = GetFileSize(f, NULL);
    BYTE *data = size >= 54 + PIG_W * PIG_H * 3 && size < 4000000 ? VirtualAlloc(NULL, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE) : NULL;
    if (data && (!ReadFile(f, data, size, &got, NULL) || got != size)) got = 0;
    CloseHandle(f);
    if (data && (!got || data[0] != 'B' || data[1] != 'M' || *(LONG *)(data + 18) != PIG_W || *(LONG *)(data + 22) != PIG_H || *(WORD *)(data + 28) != 24
                 || *(DWORD *)(data + 10) > size - PIG_W * PIG_H * 3)) { VirtualFree(data, 0, MEM_RELEASE); return NULL; }
    return data;
}

static int lowest(DWORD p) { int r = p >> 16 & 255, gg = p >> 8 & 255, b = p & 255, m = r < gg ? r : gg; return m < b ? m : b; }
// white ground: everything nearly white that hangs together with the start point
static BOOL ground(int i) { return lowest(pig[i]) > (i / PIG_W > 455 ? 200 : i / PIG_W > 380 ? 240 : 228); }     // the tank has pale edges, the shadow below is grey
static int spread(int start, BYTE *seen, int *list, BOOL (*fits)(int)) {
    int count = 0, done = 0;
    seen[start] = 1; list[count++] = start;
    while (done < count) {
        int i = list[done++], x = i % PIG_W, y = i / PIG_W;
        const int next[4] = { x > 0 ? i - 1 : -1, x < PIG_W - 1 ? i + 1 : -1, y > 0 ? i - PIG_W : -1, y < PIG_H - 1 ? i + PIG_W : -1 };
        for (int k = 0; k < 4; k++) if (next[k] >= 0 && !seen[next[k]] && fits(next[k])) { seen[next[k]] = 1; list[count++] = next[k]; }
    }
    return count;
}
static BOOL pure(int i) { return lowest(pig[i]) > 244; }

static BOOL load_pig(void) {
    BYTE *file = read_title();
    BYTE *work = file ? VirtualAlloc(NULL, PIG_W * PIG_H * (4 + 4 + 1 + 1), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE) : NULL;
    if (!work) return FALSE;
    pig = (DWORD *)work; int *list = (int *)(pig + PIG_W * PIG_H); BYTE *seen = (BYTE *)(list + PIG_W * PIG_H), *alpha = seen + PIG_W * PIG_H;
    const BYTE *bits = file + *(DWORD *)(file + 10);
    for (int y = 0; y < PIG_H; y++)
        for (int x = 0; x < PIG_W; x++) {
            const BYTE *p = bits + ((PIG_H - 1 - y) * PIG_W + x) * 3;
            pig[y * PIG_W + x] = 0xFF000000u | (DWORD)p[2] << 16 | (DWORD)p[1] << 8 | p[0];
        }
    VirtualFree(file, 0, MEM_RELEASE);
    for (int i = 0; i < PIG_W * PIG_H; i++) alpha[i] = 255;
    for (int i = 0; i < PIG_W * PIG_H; i++) {
        int x = i % PIG_W, y = i / PIG_W;
        if ((x && x < PIG_W - 1 && y && y < PIG_H - 1) || seen[i] || !ground(i)) continue;
        for (int n = spread(i, seen, list, ground); n--;) alpha[list[n]] = 0;
    }
    // white closed in by the letters, left and right of the pig
    for (int i = 0; i < PIG_W * PIG_H; i++) {
        if (seen[i] || !pure(i)) continue;
        int n = spread(i, seen, list, pure), sum = 0;
        for (int k = 0; k < n; k++) sum += list[k] % PIG_W;
        if (n > 150 && (sum / n < 150 || sum / n > 480)) while (n--) alpha[list[n]] = 0;
    }
    // the pale shadow under the tank would stand out as a bright rim on the dark ground
    for (int i = 436 * PIG_W; i < PIG_W * PIG_H; i++) {
        int light = lowest(pig[i]);
        if (light > 140 && (i / PIG_W >= 450 || (i % PIG_W > 275 && i % PIG_W < 370))) alpha[i] = light > 190 ? 0 : alpha[i] * (190 - light) / 50;
    }
    // red becomes pink; the cigar keeps its brown
    for (int y = 0; y < PIG_H; y++)
        for (int x = 0; x < PIG_W; x++) {
            DWORD p = pig[y * PIG_W + x];
            int r = p >> 16 & 255, gg = p >> 8 & 255, b = p & 255, off = gg > b ? gg - b : b - gg;
            if (r <= gg || r <= b || (x >= 255 && x <= 320 && y >= 172 && y <= 210)) continue;
            int d = r - (gg < b ? gg : b);
            float sat = (float)d / r, hue = 60.0f * off / d;                   // degrees away from pure red
            float t = (sat - 0.45f) / 0.12f, u = (16 - hue) / 6;
            t = t < 0 ? 0 : t > 1 ? 1 : t; t *= u < 0 ? 0 : u > 1 ? 1 : u;
            if (t <= 0) continue;
            float l = r / 255.0f, nr = l * 312, ng = l * l * 48, nb = l * 172;
            if (nr > 255) nr = 255;
            r = (int)(r + (nr - r) * t); gg = (int)(gg + (ng - gg) * t); b = (int)(b + (nb - b) * t);
            pig[y * PIG_W + x] = 0xFF000000u | (DWORD)r << 16 | (DWORD)gg << 8 | (DWORD)b;
        }
    // the edge: one pixel narrower (no white rim), then soft
    BYTE *narrow = (BYTE *)list;
    for (int y = 0; y < PIG_H; y++)
        for (int x = 0; x < PIG_W; x++) {
            int low = 255;
            for (int v = y - 1; v <= y + 1; v++)
                for (int u = x - 1; u <= x + 1; u++) if (u >= 0 && v >= 0 && u < PIG_W && v < PIG_H && alpha[v * PIG_W + u] < low) low = alpha[v * PIG_W + u];
            narrow[y * PIG_W + x] = low;
        }
    for (int y = 0; y < PIG_H; y++)
        for (int x = 0; x < PIG_W; x++) {
            int sum = 0;
            for (int v = y - 1; v <= y + 1; v++)
                for (int u = x - 1; u <= x + 1; u++) if (u >= 0 && v >= 0 && u < PIG_W && v < PIG_H) sum += narrow[v * PIG_W + u] * ((u == x ? 2 : 1) * (v == y ? 2 : 1));
            pig[y * PIG_W + x] = (pig[y * PIG_W + x] & 0xFFFFFF) | (DWORD)(sum / 16) << 24;
        }
    return !GdipCreateBitmapFromScan0(PIG_W, PIG_H, PIG_W * 4, 0x26200A, (BYTE *)pig, &pig_picture);
}

// the figure (pig and "CORE", or the helmet) at its place in the template
static void figure(SHEET *to, GP helmet, GP core, float s, float ox, float oy) {
    g = to->graphics;
    GdipResetWorldTransform(g); GdipTranslateWorldTransform(g, ox, oy, 0); GdipScaleWorldTransform(g, s, s, 0);
    if (!pig_picture) { put(helmet, 0, 0, 770, 600, 440, 20, 1040, 810, 1); }
    else {
        put(pig_picture, 0, 0, PIG_W, PIG_H, 410, 24, PIG_W * 1.72f, PIG_H * 1.72f, 1);
        put(core, 0, 0, 262, 112, 1090, 540, 262 * 1.8f, 112 * 1.8f, 1);
    }
    GdipFlush(g, 1);
}

// A pink glow around whatever is opaque on "shape", laid onto "to": the alpha at a quarter of the size, blurred three times
static void halo(SHEET *to, const SHEET *shape, float s) {
    int w = to->size.cx, h = to->size.cy, sw = w / 4 + 2, sh = h / 4 + 2, r = (int)(9 * s) > 2 ? (int)(9 * s) : 2;
    int *a = VirtualAlloc(NULL, sw * sh * 2 * sizeof(int), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!a) return;
    int *b = a + sw * sh;
    for (int y = 0; y < h; y += 2)
        for (int x = 0; x < w; x += 2) a[(y / 4) * sw + x / 4] += (shape->bits[y * w + x] >> 24) / 4;
    for (int pass = 0; pass < 3; pass++) {
        for (int y = 0; y < sh; y++)
            for (int x = 0, sum = 0; x < sw + r; x++) {
                if (x < sw) sum += a[y * sw + x];
                if (x - 2 * r - 1 >= 0) sum -= a[y * sw + x - 2 * r - 1];
                if (x - r >= 0) b[y * sw + x - r] = sum / (2 * r + 1);
            }
        for (int x = 0; x < sw; x++)
            for (int y = 0, sum = 0; y < sh + r; y++) {
                if (y < sh) sum += b[y * sw + x];
                if (y - 2 * r - 1 >= 0) sum -= b[(y - 2 * r - 1) * sw + x];
                if (y - r >= 0) a[(y - r) * sw + x] = sum / (2 * r + 1);
            }
    }
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int u = x / 4, v = y / 4, fx = x & 3, fy = y & 3;
            const int *p = a + v * sw + u;
            int k = ((p[0] * (4 - fx) + p[1] * fx) * (4 - fy) + (p[sw] * (4 - fx) + p[sw + 1] * fx) * fy) / 16;
            if (k > 0) to->bits[y * w + x] = add_light(to->bits[y * w + x], 0xFF1F8A, k > 255 ? 200 : k * 200 / 255);
        }
    VirtualFree(a, 0, MEM_RELEASE);
}

// dark plum with a pink light behind the helmet, the fine grid of the menu and dark corners
static void paint_back(float s, float ox, float oy) {
    int w = back.size.cx, h = back.size.cy, step = (int)(48 * s) > 8 ? (int)(48 * s) : 8;
    float cx = ox + 960 * s, cy = oy + 440 * s, rx = 900 * s, ry = 640 * s;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            float dx = (x - cx) / rx, dy = (y - cy) / ry, t = 1 - (dx * dx + dy * dy);
            float vx = (x - w * 0.5f) / (w * 0.5f), vy = (y - h * 0.5f) / (h * 0.5f), edge = 1 - 0.22f * (vx * vx + vy * vy);
            float glow = t > 0 ? t * t : 0;
            int noise = ((x * 7 + y * 13) ^ (x * y >> 3)) & 1;       // against steps in the soft light
            int r = (int)((20 + 62 * glow) * edge) + noise, g_ = (int)((8 + 9 * glow) * edge), b = (int)((22 + 45 * glow) * edge) + noise;
            if (!(x % step) || !(y % step)) { r += 6; g_ += 2; b += 6; }
            back.bits[y * w + x] = 0xFF000000u | (DWORD)r << 16 | (DWORD)g_ << 8 | (DWORD)b;
        }
}

static void paint(GP helmet, GP core, SIZE size) {      // the still sheets and the pulsing line
    float s = size.cx / 1920.0f < size.cy / 1080.0f ? size.cx / 1920.0f : size.cy / 1080.0f;
    float ox = (size.cx - 1920 * s) / 2, oy = (size.cy - 1080 * s) / 2;
    paint_back(s, ox, oy);
    sheet_copy(&art, &back);
    static SHEET shape;
    if (sheet_make(&shape, size, size.cx, size.cy)) {
        GdipGraphicsClear(shape.graphics, 0);
        figure(&shape, helmet, core, s, ox, oy);
        halo(&art, &shape, s);
        sheet_free(&shape);
    }
    figure(&art, helmet, core, s, ox, oy);
    text(SEMI, 24, 0xFFC98FB5, centred, (RectF){ 40, 1010, 300, 40 }, TR(L"Mod von RatchCore", L"Mod by RatchCore"));
    text(SEMI, 24, 0xFF8A5A80, centred, (RectF){ 1580, 1010, 300, 40 }, TR(L"Inoffizielle Fan-Mod", L"Unofficial fan mod"));
    GdipFlush(g, 1);

    // the line that pulses, on a sheet of its own
    g = prompt.graphics;
    GdipGraphicsClear(g, 0);
    GdipResetWorldTransform(g); GdipTranslateWorldTransform(g, ox, 0, 0); GdipScaleWorldTransform(g, s, s, 0);
    const WCHAR *words = TR(L"BELIEBIGE TASTE DRÜCKEN", L"PRESS ANY KEY");
    RectF box = { 360, 20, 1200, 80 };
    float width = text(BOLD, 46, 0, centred, box, words);
    static const REAL dx[8] = { 1, .7f, 0, -.7f, -1, -.7f, 0, .7f }, dy[8] = { 0, .7f, 1, .7f, 0, -.7f, -1, -.7f };
    for (int r = 1; r < 4; r++)
        for (int k = 0; k < 8; k++) { RectF b = box; b.x += dx[k] * r * 3; b.y += dy[k] * r * 3; text(BOLD, 46, 0x10FF1F8A, centred, b, words); }
    text(BOLD, 46, 0xFFFFFFFF, centred, box, words);
    GP pen;
    for (int side = -1; side <= 1; side += 2) {
        float from = 960 + side * (width / 2 + 40), to = from + side * 160;
        if (!GdipCreatePen1(0xFFFF1F8A, 4, 2, &pen)) { GdipDrawLine(g, pen, from, 60, to, 60); GdipDeletePen(pen); }
        if (!GdipCreatePen1(0xFF6F7B3C, 4, 2, &pen)) { GdipDrawLine(g, pen, to + side * 12, 60, to + side * 44, 60); GdipDeletePen(pen); }
    }
    GdipFlush(g, 1);
    prompt_top = (int)(oy + 858 * s);
}

// One picture: the art (fading in from the empty background), embers, the pulsing line
static void compose(DWORD age, DWORD step, BOOL words, DWORD since_words) {
    int w = page.size.cx, h = page.size.cy;
    float s = w / 1920.0f < h / 1080.0f ? w / 1920.0f : h / 1080.0f, ox = (w - 1920 * s) / 2, oy = (h - 1080 * s) / 2;
    if (age < 800) {
        DWORD t = age * 256 / 800;
        for (int i = 0; i < w * h; i++) {
            DWORD a = back.bits[i], b = art.bits[i];
            DWORD rb = ((a & 0xFF00FF) * (256 - t) + (b & 0xFF00FF) * t) >> 8 & 0xFF00FF, gg = ((a & 0xFF00) * (256 - t) + (b & 0xFF00) * t) >> 8 & 0xFF00;
            page.bits[i] = 0xFF000000u | rb | gg;
        }
    } else sheet_copy(&page, &art);
    for (int i = 0; i < EMBERS; i++) {
        ember[i].y -= ember[i].speed * step / 1000.0f;
        ember[i].x += ember[i].drift * step / 1000.0f;
        if (ember[i].y < -10) new_ember(i, FALSE);
        ember[i].phase += step / 900.0f; if (ember[i].phase >= 1) ember[i].phase -= 1;
        float flicker = ember[i].phase < 0.5f ? ember[i].phase * 2 : 2 - ember[i].phase * 2;
        float height = ember[i].y / 1080.0f; if (height < 0) height = 0;
        disc(&page, ox + ember[i].x * s, oy + ember[i].y * s, ember[i].size * s * 1.6f, ember[i].colour, (0.35f + 0.65f * flicker) * height);
    }
    if (words && age > 500) {
        float t = (since_words % 1600) / 1600.0f; t = t < 0.5f ? t * 2 : 2 - t * 2; t = t * t * (3 - 2 * t);
        DWORD a = (DWORD)(256 * (0.4f + 0.6f * t));
        if (age < 1100) a = a * (age - 500) / 600;
        for (int y = 0; y < prompt.size.cy && y + prompt_top < h; y++) {
            DWORD *from = prompt.bits + y * w, *to = page.bits + (y + prompt_top) * w;
            for (int x = 0; x < w; x++) {
                DWORD p = from[x]; if (!(p >> 24)) continue;
                DWORD keep = 256 - ((p >> 24) * a >> 8), d = to[x];      // the sheet is premultiplied
                DWORD rb = (((p & 0xFF00FF) * a >> 8 & 0xFF00FF) + ((d & 0xFF00FF) * keep >> 8 & 0xFF00FF)),
                      gg = (((p & 0xFF00) * a >> 8 & 0xFF00) + ((d & 0xFF00) * keep >> 8 & 0xFF00));
                to[x] = 0xFF000000u | rb | gg;
            }
        }
    }
}

// ---- window ----
static DWORD WINAPI title_thread(LPVOID self) {
    WNDCLASSA wc = { 0 }; MSG msg; GP helmet, core; HWND owner = NULL, box = NULL;
    DWORD since = 0, before = 0, count = 0; BOOL shown = FALSE; SIZE painted = { 0, 0 };
    // Cheap while there is nothing to show; fonts and pictures are only loaded when the title screen really comes
    BOOL loaded = FALSE;
    for (;;) {
        MsgWaitForMultipleObjects(0, NULL, FALSE, shown ? 25 : 30, QS_ALLINPUT);
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
        DWORD last = last_picture, now = GetTickCount();
        BOOL up = last && now - last < 300;
        if (up && !loaded) {
            if (!load_fonts(self) || !load_picture(self, 42, &helmet) || !load_picture(self, 43, &core)) { note("Startbildschirm: Bild oder GDI+ fehlt, das Original bleibt"); return 0; }
            wc.lpfnWndProc = DefWindowProcA; wc.hInstance = self; wc.lpszClassName = "FCTitle"; RegisterClassA(&wc);
            if (!load_pig()) { pig_picture = NULL; note("Startbildschirm: Titelbild des Spiels nicht lesbar, Helm wird gezeigt"); }
            loaded = TRUE;
        }
        if (up && (!owner || !IsWindow(owner))) { owner = NULL; box = NULL; EnumWindows(find_game, (LPARAM)&owner); }
        RECT r = { 0 }; DWORD pid = 0; GetWindowThreadProcessId(GetForegroundWindow(), &pid);
        if (up && owner && !IsIconic(owner) && GetClientRect(owner, &r) && r.right >= 640 && r.bottom >= 480) {
            if (!box && !(box = CreateWindowExA(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, "FCTitle", "", WS_POPUP, 0, 0, 10, 10, owner, NULL, self, NULL))) {
                note("Startbildschirm: Fenster konnte nicht erstellt werden"); return 0;
            }
            SIZE size = { r.right, r.bottom };
            if (size.cx != painted.cx || size.cy != painted.cy) {
                float s = size.cx / 1920.0f < size.cy / 1080.0f ? size.cx / 1920.0f : size.cy / 1080.0f;
                SIZE strip = { size.cx, (int)(130 * s) + 1 };
                if (!sheet_make(&page, size, size.cx, size.cy) || !sheet_make(&art, size, size.cx, size.cy) || !sheet_make(&back, size, size.cx, size.cy)
                    || !sheet_make(&prompt, strip, strip.cx, strip.cy)) continue;
                paint(helmet, core, size); painted = size;
            }
            if (!shown) { since = before = GetTickCount(); for (int i = 0; i < EMBERS; i++) new_ember(i, TRUE); }
            now = GetTickCount();
            DWORD words = last_words;
            compose(now - since, now - before, words && now - words < 1500, now - since);
            before = now;
            POINT p = { 0, 0 }, zero = { 0, 0 }; ClientToScreen(owner, &p);
            BLENDFUNCTION blend = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
            UpdateLayeredWindow(box, NULL, &p, &size, page.dc, &zero, 0, &blend, ULW_ALPHA);
            if (!shown) { ShowWindow(box, SW_SHOWNOACTIVATE); shown = TRUE; if (count++ < 3) note("Startbildschirm wird angezeigt"); }
        } else if (shown) {
            ShowWindow(box, SW_HIDE); shown = FALSE;
            char line[120]; wsprintfA(line, "Startbildschirm vorbei nach %u ms, Titelbild %u mal gezeichnet", now - since, pictures);
            if (count <= 3) note(line);
            sheet_free(&page); sheet_free(&art); sheet_free(&back); sheet_free(&prompt); painted.cx = painted.cy = 0;    // about 25 MB, not needed again soon
        }
    }
}

void start_title(HMODULE self) {
    HANDLE t = CreateThread(NULL, 0, title_thread, self, 0, NULL);
    if (t) CloseHandle(t);
}
