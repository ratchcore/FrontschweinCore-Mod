// A second, see-through surface on the river, so that a pig lying in it shows bluish below the water, as in the PlayStation
// version. The renderer draws its own water far below the river bed and before the pigs, so it never covers them. Ours is
// drawn after the pigs, a little under the bed: the solid ground hides it (z test), the holes of the bank pictures and the
// sunk part of a pig show through it. Right after the game's water the same pictures are laid over it without letting
// anything through, so that only ours is seen. Its pictures are painted by water_look.c. Everything here was read from
// _d3d.dll's file; nothing of the renderer is replaced but two of its calls. FrontschweinCore.ini, [Grafik]: WasserNeu=0 off, WasserDeckung (percent), WasserHoehe (units
// above the bed, may be negative), WasserWelle (units).
#define COBJMACROS
#include "hud.h"
#include "water.h"
#include "live.h"
#include <d3d.h>

#define U32(a) (*(volatile DWORD *)(a))
#define CALL_WATER 0x3505           // call 0xB440: the game's water
#define DRAW_WATER 0xB440           // cdecl()
#define CALL_MAP   0x4AEE           // call 0x9810 (or the mod's map in its place): after the pigs and objects
#define DEVICE     0x1AB9470        // -> IDirect3DDevice7
#define BOUND      0x1AB9490        // the texture the renderer thinks it has set
#define STATE      0x2BF4C          // what it thinks its states are set for
#define HAS_WATER  0x4D634
#define GRID       0x1ABE1A0        // 33 x 33 points: p + i * 0x68 + j * 0xD68
#define GROUND     0x1AFAA38        // 65 x 65 points of 104 bytes, +0 height
#define SINES      0x1B66050        // 4096 floats
#define CAMERA     0x2C524          // 3 floats
#define CENTRE     0x2C51C          // 2 ints
#define QUADS      (32 * 32)

typedef struct { float x, y, z, rhw; DWORD colour, specular; float u, v; } VERTEX;
static BYTE *base;
static void (__cdecl *map_next)(DWORD);
static VERTEX triangles[QUADS * 9];
static int covering = 75, above = -60, wave = 0, wanted = 1;

static IDirect3DDevice7 *device(void) { return (IDirect3DDevice7 *)U32(base + DEVICE); }
static void settings(void) {
    static DWORD looked; static char path[MAX_PATH]; DWORD now = GetTickCount();
    if (!path[0]) {
        DWORD n = GetModuleFileNameA(NULL, path, MAX_PATH - 24);
        while (n && path[n - 1] != '\\') n--;
        lstrcpyA(path + n, "FrontschweinCore.ini");
    } else if (now - looked < 1000) return;
    looked = now;
    wanted = GetPrivateProfileIntA("Grafik", "WasserNeu", 1, path) != 0;
    covering = GetPrivateProfileIntA("Grafik", "WasserDeckung", 75, path);
    above = (int)GetPrivateProfileIntA("Grafik", "WasserHoehe", -60, path);
    wave = GetPrivateProfileIntA("Grafik", "WasserWelle", 0, path);
    if (covering < 0 || covering > 100) covering = 75;
    if (above < -200 || above > 200) above = -60;
    if (wave < 0 || wave > 60) wave = 0;
}
// the height of the river bed: the commonest height near the lowest point of the map
static float bed(void) {
    static float level; static DWORD looked; static WORD count[1025]; DWORD now = GetTickCount();
    if (looked && now - looked < 2000) return level;
    looked = now;
    float low = 1e9f;
    for (int i = 0; i < 65 * 65; i++) { float h = *(const float *)(base + GROUND + i * 104); if (h > -1e6f && h < low) low = h; }
    for (int i = 0; i <= 1024; i++) count[i] = 0;
    for (int i = 0; i < 65 * 65; i++) { float d = *(const float *)(base + GROUND + i * 104) - low; if (d >= 0 && d <= 1024) count[(int)d]++; }
    int best = 0;
    for (int i = 1; i <= 1024; i++) if (count[i] > count[best]) best = i;
    return level = low + best;
}
// the renderer's own way from a point of the world to the screen: first as seen from the camera (across, up, deep) ...
typedef struct { float across, up, deep, u, v; } SEEN;
static void view(float x, float y, float height, SEEN *to) {
    const float *cam = (const float *)(base + CAMERA);
    float dx = x - cam[0], dy = y - cam[1], dz = height - cam[2];
#define M(a) (*(const float *)(base + (a)))
    to->across = dx * M(0x1ABD964) + dy * M(0x1ABD970) + dz * M(0x1ABE188);
    to->up = dx * M(0x1ABD968) + dy * M(0x1ABE178) + dz * M(0x1ABE18C);
    to->deep = dx * M(0x1ABD96C) + dy * M(0x1ABE180) + dz * M(0x1ABE190);
}
// ... then onto the screen (deep must be in front)
static void screen(const SEEN *from, VERTEX *to) {
    to->x = (float)*(const int *)(base + CENTRE) + from->across / from->deep;
    to->y = (float)*(const int *)(base + CENTRE + 4) - from->up / from->deep;
    to->z = from->deep * 2e-6f; to->rhw = 8 / from->deep;
    to->u = from->u; to->v = from->v;
}
static BOOL project(float x, float y, float height, VERTEX *to) {
    SEEN s = { 0 };
    view(x, y, height, &s);
    if (!(s.deep > 1)) return FALSE;
    screen(&s, to);
    return TRUE;
}
// a square of which a part is behind the camera is cut there, not left out: the water right in front of it stays
#define NEAREST 32.0f
static int cut(const SEEN *in, int n, SEEN *out) {
    int m = 0;
    for (int i = 0; i < n; i++) {
        const SEEN *a = &in[i], *b = &in[(i + 1) % n];
        if (a->deep >= NEAREST) out[m++] = *a;
        if ((a->deep >= NEAREST) != (b->deep >= NEAREST)) {
            float k = (NEAREST - a->deep) / (b->deep - a->deep);
            SEEN c = { a->across + (b->across - a->across) * k, a->up + (b->up - a->up) * k, NEAREST,
                       a->u + (b->u - a->u) * k, a->v + (b->v - a->v) * k };
            out[m++] = c;
        }
    }
    return m;
}
// once: our numbers must lead to where the renderer itself put the points of its water
static int agrees(void) {
    static int said; VERTEX v; int looked = 0, good = 0;
    if (said) return said > 0;
    for (int j = 0; j <= 32; j += 4)
        for (int i = 0; i <= 32; i += 4) {
            const BYTE *p = base + GRID + i * 0x68 + j * 0xD68;
            const float *w = (const float *)p, *s = (const float *)(p + 0x10);
            if (!project(w[0], w[1], w[2], &v) || v.x < 0 || v.x > 2000 || v.y < 0 || v.y > 1200) continue;
            looked++;
            float dx = v.x - s[0], dy = v.y - s[1];
            if (dx * dx + dy * dy < 16 * 16) good++;
        }
    if (looked < 4) return 0;               // the water is hardly in the picture: ask again
    said = good * 4 >= looked * 3 ? 1 : -1;
    char text[120]; wsprintfA(text, "Wasser: Flaeche %s (%d von %d Punkten passen), Bett %d", said > 0 ? "gezeichnet" : "bleibt aus", good, looked, (int)bed());
    note(text);
    return said > 0;
}
// ---- our two pictures ----
static IDirectDrawSurface7 *body, *shine;
static WATER_SPAN span;
static DWORD pixels[2][WATER_PICTURE * WATER_PICTURE];
static IDirectDrawSurface7 *picture_new(IDirectDraw7 *dd) {
    DDSURFACEDESC2 d; IDirectDrawSurface7 *made = NULL; BYTE *b = (BYTE *)&d;
    for (unsigned i = 0; i < sizeof d; i++) ((volatile BYTE *)b)[i] = 0;
    d.dwSize = sizeof d; d.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT | DDSD_PIXELFORMAT;
    d.dwWidth = d.dwHeight = WATER_PICTURE;
    d.ddsCaps.dwCaps = DDSCAPS_TEXTURE; d.ddsCaps.dwCaps2 = DDSCAPS2_TEXTUREMANAGE;
    d.ddpfPixelFormat.dwSize = sizeof d.ddpfPixelFormat; d.ddpfPixelFormat.dwFlags = DDPF_RGB | DDPF_ALPHAPIXELS;
    d.ddpfPixelFormat.dwRGBBitCount = 32;
    d.ddpfPixelFormat.dwRBitMask = 0xFF0000; d.ddpfPixelFormat.dwGBitMask = 0xFF00; d.ddpfPixelFormat.dwBBitMask = 0xFF;
    d.ddpfPixelFormat.dwRGBAlphaBitMask = 0xFF000000;
    return SUCCEEDED(IDirectDraw7_CreateSurface(dd, &d, &made, NULL)) ? made : NULL;
}
static BOOL fill(IDirectDrawSurface7 *to, const DWORD *from) {
    DDSURFACEDESC2 d;
    for (unsigned i = 0; i < sizeof d; i++) ((volatile BYTE *)&d)[i] = 0;
    d.dwSize = sizeof d;
    if (FAILED(IDirectDrawSurface7_Lock(to, NULL, &d, DDLOCK_WAIT | DDLOCK_WRITEONLY, NULL))) return FALSE;
    for (int y = 0; y < WATER_PICTURE; y++) {
        DWORD *row = (DWORD *)((BYTE *)d.lpSurface + y * d.lPitch);
        for (int x = 0; x < WATER_PICTURE; x++) row[x] = from[y * WATER_PICTURE + x];
    }
    IDirectDrawSurface7_Unlock(to, NULL);
    return TRUE;
}
// the pictures of this device, painted anew twenty times a second; FALSE: there are none
// the same picture for poisonous water: its light and dark, in a sickly green
static void poisoned(DWORD *picture) {
    for (int i = 0; i < WATER_PICTURE * WATER_PICTURE; i++) {
        DWORD c = picture[i];
        int light = (int)((c >> 16 & 255) + (c >> 8 & 255) + (c & 255)) / 3;
        int r = light * 7 / 10 - 8, g = light * 13 / 10 + 8, b = light / 5;
        r = r < 0 ? 0 : r > 255 ? 255 : r; g = g > 255 ? 255 : g;
        picture[i] = (c & 0xFF000000u) | (DWORD)r << 16 | (DWORD)g << 8 | (DWORD)b;
    }
}
static BOOL pictures(IDirect3DDevice7 *d) {
    static IDirect3DDevice7 *of; static DWORD painted; static BOOL failed;
    if (d != of) {                          // a new device (other resolution): the old pictures went with the old one
        of = d; body = shine = NULL; failed = FALSE; painted = 0;
        IDirectDrawSurface7 *target = NULL; void *dd = NULL;
        if (SUCCEEDED(IDirect3DDevice7_GetRenderTarget(d, &target)) && target) {
            if (SUCCEEDED(IDirectDrawSurface7_GetDDInterface(target, &dd)) && dd) {
                body = picture_new((IDirectDraw7 *)dd); shine = picture_new((IDirectDraw7 *)dd);
                IDirectDraw7_Release((IDirectDraw7 *)dd);
            }
            IDirectDrawSurface7_Release(target);
        }
        failed = !body || !shine;
        if (failed) note("Wasser: eigene Bilder nicht moeglich, keine zweite Flaeche");
    }
    if (failed) return FALSE;
    DWORD now = GetTickCount();
    if (!painted || now - painted >= 50) {
        painted = now;
        live_water(pixels[0], pixels[1], now, &span);
        if (water_poisonous()) { poisoned(pixels[0]); poisoned(pixels[1]); }
        if (!fill(body, pixels[0]) || !fill(shine, pixels[1])) return FALSE;
    }
    return TRUE;
}

// ---- drawing ----
// the squares of the water at this height, the picture lying on the world as given
static int squares(float level, DWORD colour, float size, float drift_x, float drift_y) {
    static const int step[4] = { 0, 0x68, 0xDD0, 0xD68 };
    const float *sines = (const float *)(base + SINES);
    DWORD t = GetTickCount();
    float over_x = drift_x * (t % 4096000u) / 1000, over_y = drift_y * (t % 4096000u) / 1000;
    int used = 0;
    for (int j = 0; j < 32; j++)
        for (int i = 0; i < 32; i++) {
            const BYTE *p = base + GRID + i * 0x68 + j * 0xD68;
            SEEN corner[4], kept[8];
            for (int k = 0; k < 4; k++) {
                const float *w = (const float *)(p + step[k]);
                float swell = wave * sines[(int)(w[0] * 2.3f + t * 1.4f) & 4095] * sines[(int)(w[1] * 1.9f + t) & 4095];
                view(w[0], w[1], level + swell, &corner[k]);
                corner[k].u = w[0] / size + over_x; corner[k].v = w[1] / size + over_y;
            }
            int n = cut(corner, 4, kept);
            for (int k = 2; k < n; k++) {
                const SEEN *three[3] = { &kept[0], &kept[k - 1], &kept[k] };
                for (int c = 0; c < 3; c++) {
                    VERTEX *v = &triangles[used++];
                    screen(three[c], v);
                    v->colour = colour; v->specular = 0xFF000000;
                }
            }
        }
    return used;
}
#define STATES 6
#define STAGES 7
static void draw(IDirect3DDevice7 *d, float level, int alpha, BOOL shining) {
    static const D3DRENDERSTATETYPE state[STATES] = { D3DRENDERSTATE_ZWRITEENABLE, D3DRENDERSTATE_ALPHABLENDENABLE, D3DRENDERSTATE_SRCBLEND,
                                                      D3DRENDERSTATE_DESTBLEND, D3DRENDERSTATE_SHADEMODE, D3DRENDERSTATE_CULLMODE };
    static const DWORD value[STATES] = { 0, 1, D3DBLEND_SRCALPHA, D3DBLEND_INVSRCALPHA, D3DSHADE_GOURAUD, D3DCULL_NONE };
    static const D3DTEXTURESTAGESTATETYPE stage[STAGES] = { D3DTSS_COLOROP, D3DTSS_COLORARG1, D3DTSS_COLORARG2, D3DTSS_ALPHAOP,
                                                            D3DTSS_ALPHAARG1, D3DTSS_ALPHAARG2, D3DTSS_ADDRESS };
    static const DWORD set[STAGES] = { D3DTOP_MODULATE, D3DTA_TEXTURE, D3DTA_DIFFUSE, D3DTOP_MODULATE, D3DTA_TEXTURE, D3DTA_DIFFUSE,
                                       D3DTADDRESS_WRAP };
    DWORD before[STATES], staged[STAGES], colour = (DWORD)alpha << 24 | 0xFFFFFF;
    for (int i = 0; i < STATES; i++) { IDirect3DDevice7_GetRenderState(d, state[i], &before[i]); IDirect3DDevice7_SetRenderState(d, state[i], value[i]); }
    for (int i = 0; i < STAGES; i++) { IDirect3DDevice7_GetTextureStageState(d, 0, stage[i], &staged[i]); IDirect3DDevice7_SetTextureStageState(d, 0, stage[i], set[i]); }
    int used = squares(level, colour, span.body, span.body_x, span.body_y);
    if (used) {
        IDirect3DDevice7_SetTexture(d, 0, body);
        IDirect3DDevice7_DrawPrimitive(d, D3DPT_TRIANGLELIST, 0x1C4, triangles, used, 0);
    }
    if (used && shining) {                              // the light on top: only adds
        IDirect3DDevice7_SetRenderState(d, D3DRENDERSTATE_DESTBLEND, D3DBLEND_ONE);
        used = squares(level, 0xFFFFFFFF, span.shine, span.shine_x, span.shine_y);
        IDirect3DDevice7_SetTexture(d, 0, shine);
        IDirect3DDevice7_DrawPrimitive(d, D3DPT_TRIANGLELIST, 0x1C4, triangles, used, 0);
    }
    for (int i = 0; i < STATES; i++) IDirect3DDevice7_SetRenderState(d, state[i], before[i]);
    for (int i = 0; i < STAGES; i++) IDirect3DDevice7_SetTextureStageState(d, 0, stage[i], staged[i]);
    U32(base + BOUND) = 0; U32(base + STATE) = (DWORD)-1;
}
static BOOL ready(IDirect3DDevice7 *d) {
    settings();
    return wanted && d && U32(base + HAS_WATER) && agrees() && pictures(d);
}
static void __cdecl map_after(DWORD place) {
    IDirect3DDevice7 *d = device();
    if (ready(d)) draw(d, bed() + above, covering * 255 / 100, TRUE);
    map_next(place);
}
// the game's own water writes no depth any more: it must not cut off what is below our surface
static void __cdecl water_first(void) {
    IDirect3DDevice7 *d = device(); DWORD writes = 1;
    if (d) { IDirect3DDevice7_GetRenderState(d, D3DRENDERSTATE_ZWRITEENABLE, &writes); IDirect3DDevice7_SetRenderState(d, D3DRENDERSTATE_ZWRITEENABLE, 0); }
    ((void (__cdecl *)(void))(base + DRAW_WATER))();
    if (d) IDirect3DDevice7_SetRenderState(d, D3DRENDERSTATE_ZWRITEENABLE, writes);
    // below the ground and the pigs: hides the game's own pattern
    if (ready(d)) draw(d, bed() - 60, 255, FALSE);
}
static BOOL call_to(BYTE *site, void *target) {
    DWORD old;
    if (!VirtualProtect(site, 5, PAGE_EXECUTE_READWRITE, &old)) return FALSE;
    InterlockedExchange((LONG *)(site + 1), (LONG)((BYTE *)target - site - 5));
    VirtualProtect(site, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, 5);
    return TRUE;
}
// From the draw of a figure, in the game's thread: the map has taken its call by then (map.c), so ours goes in front of it
void surface_hook(BYTE *renderer_) {
    static BOOL tried;
    if (tried) return;
    tried = TRUE; base = renderer_;
    settings();
    BYTE *water = base + CALL_WATER, *map = base + CALL_MAP;
    if (!wanted || water[0] != 0xE8 || (BYTE *)(water + 5 + *(LONG *)(water + 1)) != base + DRAW_WATER || map[0] != 0xE8) {
        if (wanted) note("Wasser: unerwarteter Code, keine zweite Flaeche");
        return;
    }
    map_next = (void (__cdecl *)(DWORD))(map + 5 + *(LONG *)(map + 1));
    if (call_to(map, map_after)) call_to(water, water_first);
}
