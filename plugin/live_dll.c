// FrontschweinSchweine.dll: modern.c and its pictures, and water_depth.c, on their own, for live.c. Built by build-live.sh.
#include "modern.h"
#include "crates.h"
#include "hud.h"
#include "water.h"
#include "music.h"
#include "water_look.h"
#define TILES 0x1EC1180             // the renderer's table of tiles, as in skin.c
void *memset(void *to, int v, size_t n) { BYTE *t = to; while (n--) *(volatile BYTE *)t++ = (BYTE)v; return to; }     // no C library here
void *memcpy(void *to, const void *from, size_t n) { BYTE *t = to; const BYTE *f = from; while (n--) *(volatile BYTE *)t++ = *f++; return to; }
void note(const char *text) {       // a line in the plugin's log
    char path[MAX_PATH + 24], line[220]; SYSTEMTIME t; DWORD n = GetModuleFileNameA(NULL, path, MAX_PATH), put;
    while (n && path[n - 1] != '\\') n--;
    lstrcpyA(path + n, "FrontschweinCore.log");
    HANDLE f = CreateFileA(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    GetLocalTime(&t);
    wsprintfA(line, "%02u:%02u:%02u.%03u  %.180s\r\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, text);
    WriteFile(f, line, lstrlenA(line), &put, NULL);
    CloseHandle(f);
}
void modern_free(void);
__declspec(dllexport) DWORD fc_stamp(void) { return FC_STAMP; }
__declspec(dllexport) BOOL fc_figure(DWORD mesh, const BYTE *tiles, DWORD *face, DWORD *body) {
    crates_look((BYTE *)tiles - TILES);
    return modern_figure(mesh, tiles, face, body);
}
__declspec(dllexport) BOOL fc_paint(const BYTE *picture, const BYTE *mask, DWORD *to, int pixels, const char *file) {
    return modern_paint(picture, mask, to, pixels, file);
}
__declspec(dllexport) float fc_depth(const char *path, DWORD map, DWORD pig) { return water_depth(path, map, pig); }
__declspec(dllexport) int fc_turn(void *s, int n, int v, int a, int b, int c) { return music_turn(s, n, v, a, b, c); }
__declspec(dllexport) int fc_after(void *s, int n, int v, int a, int b, int c) { return music_after(s, n, v, a, b, c); }
__declspec(dllexport) void fc_step(const BYTE *keys) { music_step(keys); }
__declspec(dllexport) void fc_quiet(void) { music_quiet(); }
__declspec(dllexport) void fc_water(DWORD *body, DWORD *shine, DWORD t, WATER_SPAN *span) { water_look(body, shine, t, span); }
__declspec(dllexport) void fc_free(void) { modern_free(); }
BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID reserved) { return TRUE; }
