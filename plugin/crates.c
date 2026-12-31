// The crate is a box with one picture on all sides, on one of the pages the renderer (_d3d.dll) holds for the map's things.
// We find the game's picture there (crates_find.h), make the page four times as large and put ours in its place
// (assets/crate.raw, from icons/crate_art.py). The page in ordinary memory stays as it is.
#include "hud.h"
#include "crates.h"
#include "crates_find.h"

#define U32(a) (*(volatile DWORD *)(a))
#define SURFACES    0x1A25D20       // as in sheet.c
#define CURRENT     0x1AB9490
#define DIRECTDRAW  0x1B6A2F0
#define PAGE_COUNT  0x1C948E0
#define METHOD(object, offset, ...) ((HRESULT (WINAPI *)(__VA_ARGS__))(*(DWORD **)(object))[(offset) / 4])

typedef struct {                    // DDSURFACEDESC2
    DWORD size, flags, height, width; LONG pitch; DWORD back, levels, alpha_depth, reserved; BYTE *pixels;
    DWORD keys[8]; struct { DWORD size, flags, fourcc, bits, red, green, blue, alpha; } format; DWORD caps, caps2, caps3, caps4, stage;
} DESC;

static DWORD take(DWORD value, DWORD mask) {
    int low = 0, bits = 0;
    if (!mask) return 0;
    while (!(mask >> low & 1)) low++;
    while (low + bits < 32 && mask >> (low + bits) & 1) bits++;
    DWORD v = (value & mask) >> low;
    return bits >= 8 ? v >> (bits - 8) : v * 255 / ((1u << bits) - 1);
}
static BOOL read_page(void *surface, DWORD *to) {
    DESC d; ZeroMemory(&d, sizeof d); d.size = sizeof d;
    if (METHOD(surface, 0x64, void *, void *, DESC *, DWORD, HANDLE)(surface, NULL, &d, 0x11, NULL)) return FALSE;
    BOOL ok = d.width == 256 && d.height == 256 && d.pixels && (d.format.bits == 32 || d.format.bits == 16);
    for (int y = 0; ok && y < 256; y++) for (int x = 0; x < 256; x++) {
        DWORD v = d.format.bits == 32 ? ((DWORD *)(d.pixels + y * d.pitch))[x] : ((WORD *)(d.pixels + y * d.pitch))[x];
        DWORD a = d.format.alpha ? take(v, d.format.alpha) : 255;
        to[y * 256 + x] = a << 24 | take(v, d.format.red) << 16 | take(v, d.format.green) << 8 | take(v, d.format.blue);
    }
    METHOD(surface, 0x80, void *, RECT *)(surface, NULL);
    return ok;
}
static void *make_page(BYTE *renderer, const DWORD *pixels) {       // a surface of 1024 x 1024, 32 bit, on the card
    void *dd = *(void **)(renderer + DIRECTDRAW), *made = NULL; DESC d;
    if (!dd) return NULL;
    ZeroMemory(&d, sizeof d);
    d.size = sizeof d; d.flags = 0x1007; d.width = d.height = 1024; d.caps = 0x5000;
    d.format.size = 32; d.format.flags = 0x41; d.format.bits = 32;
    d.format.red = 0xFF0000; d.format.green = 0xFF00; d.format.blue = 0xFF; d.format.alpha = 0xFF000000;
    if (METHOD(dd, 0x18, void *, DESC *, void **, void *)(dd, &d, &made, NULL) || !made) return NULL;
    ZeroMemory(&d, sizeof d); d.size = sizeof d;
    BOOL ok = !METHOD(made, 0x64, void *, void *, DESC *, DWORD, HANDLE)(made, NULL, &d, 0x21, NULL);
    if (ok) {
        ok = d.width == 1024 && d.height == 1024 && d.pixels && d.format.bits == 32 && d.format.red == 0xFF0000;
        for (int y = 0; ok && y < 1024; y++) CopyMemory(d.pixels + y * d.pitch, pixels + y * 1024, 4096);
        METHOD(made, 0x80, void *, RECT *)(made, NULL);
    }
    if (!ok) { METHOD(made, 0x08, void *)(made); return NULL; }
    return made;
}

static const DWORD *art(void) {                     // from this module's resources (hud.rc, live.rc)
    MEMORY_BASIC_INFORMATION m;
    if (!VirtualQuery((const void *)art, &m, sizeof m)) return NULL;
    HMODULE us = (HMODULE)m.AllocationBase;
    HRSRC r = FindResourceA(us, MAKEINTRESOURCEA(72), (LPCSTR)RT_RCDATA);
    return r && SizeofResource(us, r) == 64 * CRATE_W * CRATE_H ? LockResource(LoadResource(us, r)) : NULL;
}
static BOOL pattern_from_game(unsigned short *pattern) {
    char path[MAX_PATH + 24]; DWORD n = GetModuleFileNameA(NULL, path, MAX_PATH), got = 0;
    while (n && path[n - 1] != '\\') n--;
    lstrcpyA(path + n, "Maps\\ridge.mtd");
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return FALSE;
    DWORD size = GetFileSize(f, NULL);
    BYTE *data = size && size < 0x400000 ? VirtualAlloc(NULL, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE) : NULL;
    BOOL ok = data && ReadFile(f, data, size, &got, NULL) && got == size && crate_pattern(data, size, pattern);
    if (data) VirtualFree(data, 0, MEM_RELEASE);
    CloseHandle(f);
    return ok;
}

void crates_look(BYTE *renderer) {
    static DWORD last; static void *mine[32]; static unsigned short pattern[CRATE_W * CRATE_H]; static int known;   // 1 yes, -1 no
    static BOOL told_none, failed;
    DWORD now = GetTickCount();
    if (failed || (last && now - last < 3000)) return;
    last = now ? now : 1;
    if (!known) { known = pattern_from_game(pattern) ? 1 : -1; if (known < 0) note("Kisten: Bild der Kiste nicht gefunden (Maps\\ridge.mtd)"); }
    const DWORD *ours = art();
    if (known < 0 || !ours) return;
    DWORD count = U32(renderer + PAGE_COUNT);
    if (!count || count > 32) return;
    for (DWORD i = 0; i < count; i++) if (mine[i] && ((void **)(renderer + SURFACES))[2 * i] == mine[i]) return;     // done
    DWORD *page = VirtualAlloc(NULL, (256 * 256 + 1024 * 1024) * 4, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!page) return;
    DWORD *big = page + 256 * 256; int done = 0;
    for (DWORD i = 0; i < count && !failed; i++) {
        void **slot = (void **)(renderer + SURFACES) + 2 * i; int hit[CRATE_HITS][2];
        if (!slot[0] || !slot[1] || !read_page(slot[1], (DWORD *)page)) continue;
        int hits = crate_find((const unsigned *)page, pattern, hit);
        if (!hits) continue;
        crate_paint((const unsigned *)page, (const unsigned *)ours, hit, hits, (unsigned *)big);
        void *card = make_page(renderer, big);
        if (!card) { failed = TRUE; note("Kisten: neue Textur nicht angenommen, Kiste des Spiels"); break; }
        if (*(void **)(renderer + CURRENT) == slot[0]) *(void **)(renderer + CURRENT) = NULL;
        METHOD(slot[0], 0x08, void *)(slot[0]);
        slot[0] = mine[i] = card;                       // the renderer releases it with its own
        char text[100]; wsprintfA(text, "Kisten: neue Textur auf Seite %u bei %d, %d", i, hit[0][0], hit[0][1]); note(text);
        done++;
    }
    VirtualFree(page, 0, MEM_RELEASE);
    if (!done && !told_none) { told_none = TRUE; char text[100]; wsprintfA(text, "Kisten: auf %u Seiten keine Kiste gefunden", count); note(text); }
}
