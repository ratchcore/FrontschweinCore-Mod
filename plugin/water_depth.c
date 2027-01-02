// How far down a pig in the water is drawn. On its own, so that a test build can take it from FrontschweinSchweine.dll
// while the game runs (live.h). FrontschweinCore.ini, [Grafik] SchwimmTiefe is looked at once a second.
#include "hud.h"
#include "water.h"

#define U32(a) (*(volatile DWORD *)(a))
#define GAME     U32(0x537F24)
#define BLOCK    368                // Maps/*.PMG: 16 x 16 blocks, z high first; in each 5 x 5 points from byte 8 (height,
#define BLOCKS   (16 * 16 * BLOCK)  // light: a WORD each) and 4 x 4 squares of 16 bytes from byte 112: +10 how the picture
#define TEXTURE  576                // lies, +11 which one. *.PTG: their number, then 32 x 32 pictures of 16 colours (TIM).
#define TEXTURES 256                // Colours with the top bit are holes: there the water shows

// ---- the map's own files ----
static char map_path[MAX_PATH];
static DWORD map_loaded;
static BYTE pmg[BLOCKS], ptg[4 + TEXTURES * TEXTURE];
static BOOL map_good;

static DWORD read_file(const char *path, BYTE *to, DWORD room) {
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); DWORD got = 0;
    if (f == INVALID_HANDLE_VALUE) return 0;
    if (!ReadFile(f, to, room, &got, NULL)) got = 0;
    CloseHandle(f);
    return got;
}
static void load_map(void) {
    char path[MAX_PATH], text[80]; int n = lstrlenA(map_path);
    map_good = FALSE;
    if (n < 4 || read_file(map_path, pmg, sizeof pmg) != BLOCKS) return;
    lstrcpyA(path, map_path); lstrcpyA(path + n - 3, "PTG");
    DWORD size = read_file(path, ptg, sizeof ptg), count = size >= 4 ? *(DWORD *)ptg : 0;
    map_good = count && count <= TEXTURES && size >= 4 + count * TEXTURE;
    wsprintfA(text, "Wasser: Karte gelesen, %u Bodenbilder%s", count, map_good ? "" : ", unbrauchbar");
    note(text);
}
// is the ground open to the water at this place? The picture of its square, turned as it lies, has a hole there
static BOOL wet(float x, float z) {
    // how the eight ways of lying read the picture: quarter turns, and from 4 on mirrored first
    static const BYTE way[8] = { 0, 4, 3, 5, 2, 6, 1, 7 };
    float fx = (x + 16384) / 16, fz = (16384 - z) / 16;        // 32 dots to a square, 0 at the far left
    if (!(fx >= 0 && fx < 2048 && fz >= 0 && fz < 2048)) return FALSE;
    int px = (int)fx, pz = (int)fz, c = px / 32, r = pz / 32, u = px % 32, v = pz % 32;
    const BYTE *square = pmg + (r / 4 * 16 + c / 4) * BLOCK + 112 + (r % 4 * 4 + c % 4) * 16;
    int turn = way[square[10] & 7], picture = square[11];
    if (picture >= (int)*(DWORD *)ptg) return FALSE;
    if (turn >= 4) u = 31 - u;
    int col = u, row = v;
    switch (turn & 3) {
    case 1: row = u; col = 31 - v; break;
    case 2: row = 31 - v; col = 31 - u; break;
    case 3: row = 31 - u; col = v; break;
    }
    const BYTE *tim = ptg + 4 + picture * TEXTURE;
    BYTE two = tim[64 + row * 16 + col / 2];
    int colour = col & 1 ? two >> 4 : two & 15;
    return (tim[20 + colour * 2 + 1] & 0x80) != 0;
}
static float height_at(float x, float z) {
    float fx = (x + 16384) / 512, fz = (16384 - z) / 512;
    if (!(fx >= 0 && fx < 64 && fz >= 0 && fz < 64)) return 0;
    int c = (int)fx, r = (int)fz; fx -= c; fz -= r;
    const BYTE *p = pmg + (r / 4 * 16 + c / 4) * BLOCK + 8 + (r % 4 * 5 + c % 4) * 4;
    float a = *(const short *)p, b = *(const short *)(p + 4), d = *(const short *)(p + 20), e = *(const short *)(p + 24);
    return (a + (b - a) * fx) * (1 - fz) + (d + (e - d) * fx) * fz;
}
// how far the pig is in the water, 0 to 1: 0 on ground, even at the very edge; 1 with water all around it
#define AROUND 170.0f
static float inside(float x, float y, float z) {
    static const float way[8][2] = { { 1, 0 }, { .71f, .71f }, { 0, 1 }, { -.71f, .71f }, { -1, 0 }, { -.71f, -.71f }, { 0, -1 }, { .71f, -.71f } };
    if (!map_good || !wet(x, z) || y - height_at(x, z) > 300) return 0;     // floating pigs are 160 above the ground
    int open = 0;
    for (int i = 0; i < 8; i++) open += wet(x + way[i][0] * AROUND, z + way[i][1] * AROUND);
    return open <= 3 ? .6f : .6f + (open - 3) * .08f;
}
static int depth_set(void) {
    static int depth; static DWORD looked; static char path[MAX_PATH];
    DWORD now = GetTickCount();
    if (!path[0]) {
        DWORD n = GetModuleFileNameA(NULL, path, MAX_PATH - 24);
        while (n && path[n - 1] != '\\') n--;
        lstrcpyA(path + n, "FrontschweinCore.ini");
    } else if (now - looked < 1000) return depth;
    looked = now;
    depth = GetPrivateProfileIntA("Grafik", "SchwimmTiefe", 660, path);
    if (depth < 0 || depth > 800) depth = 660;
    if (!GetPrivateProfileIntA("Grafik", "WasserNeu", 1, path)) depth = 0;
    return depth;
}
float water_depth(const char *path, DWORD map, DWORD pig) {
    if (!GAME || !depth_set()) return 0;
    DWORD body = U32(pig + 0x18), movement = U32(pig + 0x2EC);
    if (!body || movement == 3 || movement == 4) return 0;      // in a vehicle
    float x = *(const float *)(body + 4), y = *(const float *)(body + 8), z = *(const float *)(body + 12);
    if (map != map_loaded) { map_loaded = map; lstrcpynA(map_path, path, MAX_PATH); load_map(); }
    float in = movement == 5 ? 0 : inside(x, y, z);             // not in a jump
    if (in <= 0) return 0;
    // a slow bob, each pig in its own time
    DWORD t = (GetTickCount() + pig / 16) % 2000;
    float u = (t < 1000 ? t : 2000 - t) / 1000.0f;
    return in * (depth_set() + 30 * (u * u * (3 - 2 * u) - 0.5f));
}
