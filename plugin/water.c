// Pigs in the water are drawn lower, so that only their upper part looks out, as in the PlayStation version. Only the
// picture changes: the game goes on with the pig where it was. FrontschweinCore.ini, [Grafik] SchwimmTiefe is how far
// down, in the units of the figure (a pig is about 600 high); 0 switches it off.
//
// The renderer draws a figure from 15 bone matrices in the view's own coordinates (the pointer at _d3d.dll + 0x1CC0C50,
// 12 floats each: three axes and the place). They are moved along the root bone's own "down" for one draw and put back.
// The draw call does not say which pig it is for, so the callers' registers and stack are searched for one of the pigs
// or figures of the battle. The log tells whether and where one was found.
#include "hud.h"
#include "water.h"
#include "live.h"

#define U32(a) (*(volatile DWORD *)(a))
#define GAME     U32(0x537F24)
#define MATRICES 0x1CC0C50          // in _d3d.dll: -> the matrices of the figure being drawn
#define BONES    15
#define MOST     64

static DWORD pigs[MOST];
static int count, next;

void water_pig(DWORD pig) {
    for (int i = 0; i < count; i++) if (pigs[i] == pig) return;
    pigs[next] = pig; next = (next + 1) % MOST;
    if (count < MOST) count++;
}
BOOL water_wanted(void) {
    static int wanted = -1;
    if (wanted < 0) {
        char path[MAX_PATH]; DWORD n = GetModuleFileNameA(NULL, path, MAX_PATH - 24);
        while (n && path[n - 1] != '\\') n--;
        lstrcpyA(path + n, "FrontschweinCore.ini");
        wanted = GetPrivateProfileIntA("Grafik", "SchwimmTiefe", 660, path) != 0;
    }
    return wanted;
}

// ---- the map being played ----
static char map_path[MAX_PATH];
static DWORD map_number;            // one more for every map the game loads
void water_map(const char *path) {
    if (lstrlenA(path) >= MAX_PATH) return;
    lstrcpyA(map_path, path); map_number++;
}

// A square of a map (Maps/*.PMG, see water_depth.c) carries at +6 its kind of ground in the low five bits, and 32 if it
// is water. Kind 4 is water, kind 11 the poisonous one. A map counts as poisonous if more of its water is of that kind.
BOOL water_poisonous(void) {
    static DWORD looked; static BOOL yes; static BYTE pmg[256 * 368];
    if (looked == map_number) return yes;
    looked = map_number; yes = FALSE;
    HANDLE f = CreateFileA(map_path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); DWORD got = 0;
    if (f == INVALID_HANDLE_VALUE) return yes;
    if (!ReadFile(f, pmg, sizeof pmg, &got, NULL)) got = 0;
    CloseHandle(f);
    if (got != sizeof pmg) return yes;
    int clean = 0, poison = 0;
    for (int block = 0; block < 256; block++)
        for (int square = 0; square < 16; square++) {
            BYTE kind = pmg[block * 368 + 112 + square * 16 + 6];
            if (!(kind & 32)) continue;
            if ((kind & 31) == 11) poison++; else clean++;
        }
    yes = poison > clean;
    if (yes) note("Wasser: Giftwasser, gruen");
    return yes;
}

static DWORD stack_end(void) { DWORD end; __asm__("movl %%fs:4, %0" : "=r"(end)); return end; }
// the battle's pig that the callers of the draw are busy with, or 0
static DWORD whose(const DWORD *stack, int *where) {
    static DWORD figure[MOST];
    for (int i = 0; i < count; i++) figure[i] = IsBadReadPtr((void *)pigs[i], 0x400) ? 0 : U32(pigs[i] + 0x64);
    int words = (int)((stack_end() - (DWORD)stack) / 4);
    if (words > 512) words = 512;
    for (int w = 0; w < words; w++) {
        if (w == 9 || w == 10) continue;                    // the draw's own two arguments
        DWORD v = stack[w];
        if (v < 0x10000) continue;
        for (int i = 0; i < count; i++)
            if (figure[i] && (v == pigs[i] || v == figure[i])) { *where = w; return pigs[i]; }
    }
    return 0;
}
// how far down this pig is drawn now
static float sink(const DWORD *stack) {
    static int missed;
    if (!GAME || !count || !map_number) return 0;
    int where; DWORD pig = whose(stack, &where);
    if (!pig) {
        if (missed < 3) { missed++; note("Wasser: beim Zeichnen kein Schwein erkannt"); }
        return 0;
    }
    return live_depth(map_path, map_number, pig);
}
void water_draw(BYTE *renderer, const DWORD *stack, void (*draw)(DWORD, DWORD), DWORD mesh, DWORD flags) {
    if (GAME && map_number) surface_hook(renderer);
    float down = sink(stack), kept[BONES][3];
    float *m = down > 0 ? *(float **)(renderer + MATRICES) : NULL;
    if (!m || IsBadWritePtr(m, BONES * 48)) { draw(mesh, flags); return; }
    float axis[3] = { m[3], m[4], m[5] };                       // the root bone's y: down
    for (int b = 0; b < BONES; b++) for (int k = 0; k < 3; k++) { kept[b][k] = m[b * 12 + 9 + k]; m[b * 12 + 9 + k] += axis[k] * down; }
    draw(mesh, flags);
    for (int b = 0; b < BONES; b++) for (int k = 0; k < 3; k++) m[b * 12 + 9 + k] = kept[b][k];
}
