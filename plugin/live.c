// See live.h. The file is loaded through a copy, so that it can be replaced while the game runs.
#include "hud.h"
#include "live.h"

BOOL (*live_figure)(DWORD, const BYTE *, DWORD *, DWORD *) = modern_figure;
BOOL (*live_paint)(const BYTE *, const BYTE *, DWORD *, int, const char *) = modern_paint;
float (*live_depth)(const char *, DWORD, DWORD) = water_depth;
HMODULE live_module;
int (*live_turn)(void *, int, int, int, int, int) = music_turn;
int (*live_after)(void *, int, int, int, int, int) = music_after;
void (*live_step)(const BYTE *) = music_step;
void (*live_water)(DWORD *, DWORD *, DWORD, WATER_SPAN *) = water_look;
static void (*quiet)(void) = music_quiet;

static char folder[MAX_PATH];
static HMODULE before;              // the one before the current: kept until the next, the renderer may still draw from it
static void (*before_free)(void), (*current_free)(void);

static void start(void) {
    char name[MAX_PATH]; DWORD n = GetModuleFileNameA(NULL, folder, MAX_PATH - 48);
    while (n && folder[n - 1] != '\\') n--;
    folder[n] = 0;
    for (int i = 0; i < 200; i++) { wsprintfA(name, "%sFrontschweinSchweine.live%d.dll", folder, i); DeleteFileA(name); }
}
BOOL live_check(void) {
    static DWORD last; static FILETIME seen, tried; static int number; static BOOL started;
    DWORD now = GetTickCount(); char path[MAX_PATH], copy[MAX_PATH], text[96];
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (started && now - last < 1000) return FALSE;
    if (!started) { started = TRUE; start(); }
    last = now;
    wsprintfA(path, "%sFrontschweinSchweine.dll", folder);
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &a) || !CompareFileTime(&a.ftLastWriteTime, &seen)) return FALSE;
    // only when it has not changed since the last look: it may still be being written
    if (CompareFileTime(&a.ftLastWriteTime, &tried)) { tried = a.ftLastWriteTime; return FALSE; }
    wsprintfA(copy, "%sFrontschweinSchweine.live%d.dll", folder, number % 200);
    if (!CopyFileA(path, copy, FALSE)) return FALSE;
    HMODULE made = LoadLibraryA(copy);
    if (!made) return FALSE;
    number++; seen = a.ftLastWriteTime;
    DWORD (*stamp)(void) = (DWORD (*)(void))GetProcAddress(made, "fc_stamp");
    void *figure = (void *)GetProcAddress(made, "fc_figure"), *paint = (void *)GetProcAddress(made, "fc_paint");
    if (!stamp || !figure || !paint || stamp() <= FC_STAMP) {          // older than this plugin: left from an earlier test
        note("Live: Schweine-Datei ist aelter oder passt nicht, nicht benutzt");
        FreeLibrary(made);
        return FALSE;
    }
    if (before) { if (before_free) before_free(); FreeLibrary(before); }
    before = live_module; before_free = current_free;
    live_module = made; current_free = (void (*)(void))GetProcAddress(made, "fc_free");
    live_figure = (BOOL (*)(DWORD, const BYTE *, DWORD *, DWORD *))figure;
    live_paint = (BOOL (*)(const BYTE *, const BYTE *, DWORD *, int, const char *))paint;
    void *depth = (void *)GetProcAddress(made, "fc_depth");
    live_depth = depth ? (float (*)(const char *, DWORD, DWORD))depth : water_depth;
    void *look = (void *)GetProcAddress(made, "fc_water");
    live_water = look ? (void (*)(DWORD *, DWORD *, DWORD, WATER_SPAN *))look : water_look;
    void *turn = (void *)GetProcAddress(made, "fc_turn"), *after = (void *)GetProcAddress(made, "fc_after"),
         *step = (void *)GetProcAddress(made, "fc_step"), *hush = (void *)GetProcAddress(made, "fc_quiet");
    if (turn && after && step && hush) {
        quiet();                                    // a piece the old copy plays would not be stopped any more
        live_turn = (int (*)(void *, int, int, int, int, int))turn;
        live_after = (int (*)(void *, int, int, int, int, int))after;
        live_step = (void (*)(const BYTE *))step;
        quiet = (void (*)(void))hush;
    }
    wsprintfA(text, "Live: neue Schweine geladen (Stand %u)", stamp()); note(text);
    return TRUE;
}
