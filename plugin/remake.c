// The remake of the map "Schweineruecken" (Ridge), started by FC_REMAKE=1, for battles of several players only:
//   - the ground is painted anew when the game gives it to the graphics card (terrain.c, remake_paint.c)
//   - the two layers of the water, which the game puts on the first ground page, too
//   - new light with shadows and more trees on the rim
// The game's files stay as they are: the game opens them through CreateFileA, which we give other files of our own, made
// from the player's ones into the folder for passing files.
#include "hud.h"
#include "remake.h"
#include "remake_paint.h"
#include "gdip.h"
#include "water.h"
#include "campaign.h"

#define U32(a) (*(volatile DWORD *)(a))
#define TEAMS          0x5206F0     // 1: the campaign

typedef struct { UINT w, h; INT stride, format; BYTE *pixels; UINT_PTR reserved; } BITS;
G(GdipBitmapLockBits, GP, const void *, UINT, INT, BITS *) G(GdipBitmapUnlockBits, GP, BITS *)
typedef HANDLE (WINAPI *OPEN)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
static OPEN open_file;              // the real one
static BOOL take_over(HMODULE module);
static HMODULE us;
static int on;
static int ridge;                   // the map loaded last is ours, in a battle of several players

int remake_on(void) { return on; }
// the renderer loads after the start and may open a map's textures itself
void remake_watch_renderer(void) { if (open_file) take_over(GetModuleHandleA("_d3d.dll")); }
int remake_ground(void) { return ridge; }

// ---- the materials ----
const unsigned *remake_atlas(void) {
    static unsigned *atlas; static BOOL tried;
    if (tried) return atlas;
    tried = TRUE;
    HRSRC r = FindResourceA(us, MAKEINTRESOURCEA(60), (LPCSTR)RT_RCDATA); IStream *stream; HGLOBAL mem; GP picture; BITS bits = { 0 };
    ULONG_PTR token; struct { UINT32 version; void *callback; BOOL a, b; } in = { 1, NULL, FALSE, FALSE };
    UINT w = 0, h = 0;
    if (GdiplusStartup(&token, &in, NULL) || !r || !(mem = GlobalAlloc(GMEM_MOVEABLE, SizeofResource(us, r)))) return NULL;
    CopyMemory(GlobalLock(mem), LockResource(LoadResource(us, r)), SizeofResource(us, r)); GlobalUnlock(mem);
    if (CreateStreamOnHGlobal(mem, TRUE, &stream)) { GlobalFree(mem); return NULL; }
    int failed = GdipCreateBitmapFromStream(stream, &picture);
    stream->lpVtbl->Release(stream);
    if (failed) return NULL;
    GdipGetImageWidth(picture, &w); GdipGetImageHeight(picture, &h);
    if (w == 512 && h == 2176 && !GdipBitmapLockBits(picture, NULL, 1, 0x26200A, &bits)) {
        if (bits.stride == 512 * 4 && (atlas = VirtualAlloc(NULL, 512 * 2176 * 4, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)))
            for (int i = 0; i < 512 * 2176; i++) atlas[i] = ((unsigned *)bits.pixels)[i];
        GdipBitmapUnlockBits(picture, &bits);
    }
    GdipDisposeImage(picture);
    return atlas;
}

static BOOL has(const char *path, const char *part) {       // without regard to case and to the kind of slash
    for (; *path; path++) {
        int i = 0;
        for (; part[i]; i++) {
            char c = path[i];
            if (c >= 'A' && c <= 'Z') c += 32;
            if (c == '/') c = '\\';
            if (c != part[i]) break;
        }
        if (!part[i]) return TRUE;
    }
    return FALSE;
}
// ---- the files ----
static BYTE *whole(const char *path, DWORD *size) {
    HANDLE f = open_file(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); DWORD got = 0;
    if (f == INVALID_HANDLE_VALUE) return NULL;
    *size = GetFileSize(f, NULL);
    BYTE *data = *size && *size < 0x100000 ? VirtualAlloc(NULL, *size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE) : NULL;
    if (data && (!ReadFile(f, data, *size, &got, NULL) || got != *size)) { VirtualFree(data, 0, MEM_RELEASE); data = NULL; }
    CloseHandle(f);
    return data;
}
static BOOL keep(const char *name, const BYTE *data, DWORD size, char *path) {
    DWORD n = GetTempPathA(MAX_PATH - 40, path), got = 0;
    if (!n || n >= MAX_PATH - 40) return FALSE;
    lstrcpyA(path + n, "FrontschweinCore-"); lstrcatA(path, name);
    HANDLE f = open_file(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return FALSE;
    BOOL ok = WriteFile(f, data, size, &got, NULL) && got == size;
    CloseHandle(f);
    return ok;
}
// the two files of the map that change, from the player's own; `path` names one of them
static BOOL remade(const char *path, BOOL things_wanted, char *to) {
    char pmg_path[MAX_PATH], pog_path[MAX_PATH];
    int n = lstrlenA(path);
    if (n < 4 || n >= MAX_PATH) return FALSE;
    lstrcpyA(pmg_path, path); lstrcpyA(pmg_path + n - 3, "PMG");
    lstrcpyA(pog_path, path); lstrcpyA(pog_path + n - 3, "POG");
    DWORD pmg_size, pog_size, room;
    BYTE *pmg = whole(pmg_path, &pmg_size), *pog = whole(pog_path, &pog_size), *more = NULL;
    BOOL ok = FALSE;
    if (pmg && pog && pmg_size == 256 * 368) {
        room = pog_size + REMAKE_MOST * 94;
        more = VirtualAlloc(NULL, room, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        int size = more ? remake_things(pmg, pog, pog_size, more, room) : 0;
        const BYTE *things = size ? more : pog; DWORD things_size = size ? (DWORD)size : pog_size;
        remake_light(pmg, things, things_size);
        ok = things_wanted ? keep("Ridge.POG", things, things_size, to) : keep("Ridge.PMG", pmg, pmg_size, to);
        char text[100]; wsprintfA(text, "Remake: %s neu (%u Bytes)%s", things_wanted ? "Gegenstaende" : "Gelaende", things_wanted ? things_size : pmg_size, ok ? "" : ", nicht geschrieben"); note(text);
    }
    if (pmg) VirtualFree(pmg, 0, MEM_RELEASE);
    if (pog) VirtualFree(pog, 0, MEM_RELEASE);
    if (more) VirtualFree(more, 0, MEM_RELEASE);
    return ok;
}
static HANDLE WINAPI opened(LPCSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES security, DWORD how, DWORD flags, HANDLE like) {
    char other[MAX_PATH], campaign[MAX_PATH];
    if (path && how == OPEN_EXISTING && !(access & GENERIC_WRITE)) {
        const char *instead = campaign_path(path, campaign, open_file);     // a map of the campaign in place of a level
        if (instead) path = instead;
        if (!on) {
            if (instead) {
                char text[80]; int end = lstrlenA(instead); while (end && instead[end - 1] != '\\') end--;
                wsprintfA(text, "Kampagnenkarte: geoeffnet %.40s", instead + end); note(text);
            }
            if (has(path, "maps\\") && has(path, ".pmg")) water_map(path);
            return open_file(path, access, share, security, how, flags, like);
        }
        BOOL map = has(path, "maps\\"), pmg = map && has(path, ".pmg"), pog = map && has(path, ".pog");
        if (pmg) water_map(path);
        if (pmg || pog || (map && has(path, ".ptg"))) {
            ridge = has(path, "maps\\ridge.") && U32(TEAMS) != 1;
        }
        if (map) {
            static int told; const char *name = path;           // without the folders: they may name the user
            for (const char *p = path; *p; p++) if (*p == '\\' || *p == '/') name = p + 1;
            if (told++ < 40) { char text[140]; wsprintfA(text, "Remake: geoeffnet %.80s%s", name, ridge ? " (Remake)" : ""); note(text); }
        }
        if (ridge && (pmg || pog) && remade(path, pog, other)) path = other;
    }
    return open_file(path, access, share, security, how, flags, like);
}

// the entry of CreateFileA in the list of imported functions of a module
static BOOL take_over(HMODULE module) {
    BYTE *base = (BYTE *)module;
    if (!base) return FALSE;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    DWORD at = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress, old; BOOL found = FALSE;
    void *real = (void *)GetProcAddress(GetModuleHandleA("kernel32.dll"), "CreateFileA");
    for (IMAGE_IMPORT_DESCRIPTOR *d = (IMAGE_IMPORT_DESCRIPTOR *)(base + at); at && d->Name; d++)
        for (void **slot = (void **)(base + d->FirstThunk); *slot; slot++)
            if (*slot == real && VirtualProtect(slot, 4, PAGE_READWRITE, &old)) {
                *slot = (void *)opened; VirtualProtect(slot, 4, old, &old); found = TRUE;
            }
    return found;
}
void start_remake(HMODULE self) {
    char v[4];
    us = self; on = GetEnvironmentVariableA("FC_REMAKE", v, sizeof v) == 1 && v[0] == '1';
    // the hook is also needed without the remake: campaign.c and water.c
    open_file = (OPEN)(void *)GetProcAddress(GetModuleHandleA("kernel32.dll"), "CreateFileA");
    int taken = take_over(GetModuleHandleA(NULL));
    taken += take_over(GetModuleHandleA("msvcrt.dll"));
    if (on) note(taken ? "Remake: Schweineruecken ist an" : "Remake: CreateFileA nicht gefunden, Licht und Baeume bleiben alt");
}
