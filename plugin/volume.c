// How loud the music is, set in the pause menu (FrontschweinCore.ini, [Start] MusikLautstaerke): the tunes of the game
// (its CD tracks) and the player's own piece (music.c). The game's own "master volume" changes its sounds, but not a tune
// that plays; here it counts for both.
//
// The game sets the volume of its CD with winmm's mixer, mixerSetControlDetails (with HogsFix.asi that call leads into
// its player of MUSIC\TrackNN.ogg). The mod stands in front of that entry of the game's import table and, for the control
// of the CD's line only, takes the chosen part of what the game asks for. The names of the table are read from the program's file: in memory they can be gone.
#include "hud.h"
#include <mmsystem.h>

#define U16(a) (*(volatile WORD *)(a))
#define SOUND      (*(volatile DWORD *)0x51BBD4)    // +0x14: the master volume, 0..100

typedef MMRESULT (WINAPI *SET)(HMIXEROBJ, LPMIXERCONTROLDETAILS, DWORD);
typedef MMRESULT (WINAPI *CONTROLS)(HMIXEROBJ, LPMIXERLINECONTROLSA, DWORD);
typedef MMRESULT (WINAPI *LINE)(HMIXEROBJ, LPMIXERLINEA, DWORD);
static SET next;
static DWORD *controls_slot, *line_slot;     // the game's own entries: whoever stands there knows the game's numbers
// what the game asked for last, to set it anew when the menu changes
static CRITICAL_SECTION lock;
static HMIXEROBJ mixer;
static MIXERCONTROLDETAILS asked;
static DWORD values[8], count, kind;
static volatile int master_then;    // the master volume at that moment
static volatile BOOL any;

static int master(void) { DWORD s = SOUND; int v = s ? U16(s + 0x14) : 100; return v > 100 ? 100 : v; }
static int music(void) {
    static char path[MAX_PATH];
    if (!path[0]) {
        DWORD n = GetModuleFileNameA(NULL, path, MAX_PATH - 24);
        while (n && path[n - 1] != '\\') n--;
        lstrcpyA(path + n, "FrontschweinCore.ini");
    }
    int v = GetPrivateProfileIntA("Start", "MusikLautstaerke", 100, path);
    return v < 0 || v > 100 ? 100 : v;
}
// is this the volume of the CD? Asked once per control
static BOOL of_the_cd(HMIXEROBJ m, DWORD control, DWORD how) {
    static DWORD known[16], cd[16]; static int used;
    for (int i = 0; i < used; i++) if (known[i] == control) return cd[i];
    MIXERCONTROLA c; MIXERLINECONTROLSA q; MIXERLINEA l; char text[96];
    BYTE *p = (BYTE *)&l;
    for (unsigned i = 0; i < sizeof l; i++) ((volatile BYTE *)p)[i] = 0;
    for (unsigned i = 0; i < sizeof q; i++) ((volatile BYTE *)&q)[i] = 0;
    q.cbStruct = sizeof q; q.dwControlID = control; q.cControls = 1; q.cbmxctrl = sizeof c; q.pamxctrl = &c;
    DWORD of = how & 0xF0000000u;               // whether the handle is a number or an opened mixer
    MMRESULT one = ((CONTROLS)*controls_slot)(m, &q, of | MIXER_GETLINECONTROLSF_ONEBYID), two = 1;
    if (!one) { l.cbStruct = sizeof l; l.dwLineID = q.dwLineID; two = ((LINE)*line_slot)(m, &l, of | MIXER_GETLINEINFOF_LINEID); }
    BOOL yes = !two && l.dwComponentType == MIXERLINE_COMPONENTTYPE_SRC_COMPACTDISC;
    wsprintfA(text, "Musiklautstaerke: Regler %u, Leitung %x (%u/%u)", (unsigned)control, two ? 0 : (unsigned)l.dwComponentType, one, (unsigned)two);
    note(text);
    if (used < 16) { known[used] = control; cd[used] = yes; used++; }
    return yes;
}
// the game's values, as much of them as the menu says
static MMRESULT pass(int now) {
    DWORD part[8]; MIXERCONTROLDETAILS d = asked; int m = music();
    for (DWORD i = 0; i < count; i++) {
        DWORD v = values[i] * m / 100;
        if (master_then > 0) v = v * now / master_then;
        part[i] = v > 0xFFFF ? 0xFFFF : v;
    }
    d.paDetails = part;
    return next(mixer, &d, kind);
}
static MMRESULT WINAPI volume_set(HMIXEROBJ m, LPMIXERCONTROLDETAILS d, DWORD how) {
    DWORD n = d ? d->cChannels * (d->cMultipleItems ? d->cMultipleItems : 1) : 0;
    if (!n || n > 8 || d->cbDetails != 4 || !d->paDetails || !of_the_cd(m, d->dwControlID, how)) return next(m, d, how);
    EnterCriticalSection(&lock);
    mixer = m; asked = *d; kind = how; count = n; master_then = master(); any = TRUE;
    for (DWORD i = 0; i < n; i++) values[i] = ((DWORD *)d->paDetails)[i];
    MMRESULT r = pass(master_then);
    LeaveCriticalSection(&lock);
    return r;
}
// what is changed in the menu counts at once
static DWORD WINAPI follow(LPVOID unused) {
    int given_music = -1, given_master = -1;
    for (;;) {
        Sleep(150);
        if (!any) continue;
        int m = music(), now = master();
        if (m == given_music && now == given_master) continue;
        given_music = m; given_master = now;
        EnterCriticalSection(&lock);
        pass(now);
        LeaveCriticalSection(&lock);
    }
    return 0;
}

// where in memory the table entry for this function of winmm is, by the program's file
static DWORD *entry(const char *function) {
    char path[MAX_PATH];
    if (!GetModuleFileNameA(NULL, path, MAX_PATH)) return NULL;
    HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL), map = NULL;
    const BYTE *f = NULL; DWORD *found = NULL;
    if (file == INVALID_HANDLE_VALUE) return NULL;
    DWORD size = GetFileSize(file, NULL);
    map = CreateFileMappingA(file, NULL, PAGE_READONLY, 0, 0, NULL);
    if (map) f = MapViewOfFile(map, FILE_MAP_READ, 0, 0, 0);
    if (f) {
        const IMAGE_NT_HEADERS *nt = (const IMAGE_NT_HEADERS *)(f + ((const IMAGE_DOS_HEADER *)f)->e_lfanew);
        const IMAGE_SECTION_HEADER *s = IMAGE_FIRST_SECTION(nt);
        int sections = nt->FileHeader.NumberOfSections;
        // an address of the loaded program -> its place in the file
#define AT(rva) ({ DWORD r_ = (rva), o_ = 0; \
            for (int i_ = 0; i_ < sections; i_++) \
                if (r_ >= s[i_].VirtualAddress && r_ - s[i_].VirtualAddress < s[i_].SizeOfRawData) o_ = r_ - s[i_].VirtualAddress + s[i_].PointerToRawData; \
            o_ && o_ + 64 < size ? f + o_ : (const BYTE *)NULL; })
        DWORD imports = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
        for (int k = 0; imports && !found && k < 64; k++) {
            const IMAGE_IMPORT_DESCRIPTOR *d = (const IMAGE_IMPORT_DESCRIPTOR *)AT(imports + k * sizeof *d);
            if (!d || !d->Name) break;
            const char *library = (const char *)AT(d->Name);
            if (!library || lstrcmpiA(library, "winmm.dll")) continue;
            DWORD names = d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk;
            for (int i = 0; i < 256; i++) {
                const DWORD *n = (const DWORD *)AT(names + i * 4);
                if (!n || !*n) break;
                if (*n & 0x80000000) continue;
                const char *name = (const char *)AT(*n + 2);
                if (!name) continue;
                if (!lstrcmpA(name, function)) { found = (DWORD *)((BYTE *)GetModuleHandleA(NULL) + d->FirstThunk + i * 4); break; }
            }
        }
        UnmapViewOfFile(f);
    }
    if (map) CloseHandle(map);
    CloseHandle(file);
    return found;
}

// Once per process, by whichever copy of this code (live.h) comes first; that copy then stays
static void hook(void) {
    char text[16]; DWORD n = GetEnvironmentVariableA("FC_LAUT", text, sizeof text), of = 0, old;
    for (DWORD i = 0; i < n && n < sizeof text; i++) of = of * 10 + text[i] - '0';
    if (of == GetCurrentProcessId()) return;
    DWORD *slot = entry("mixerSetControlDetails");
    controls_slot = entry("mixerGetLineControlsA"); line_slot = entry("mixerGetLineInfoA");
    if (!slot || !controls_slot || !line_slot) { note("Musiklautstaerke: Aufruf des Spiels nicht in der Tabelle"); return; }
    HMODULE self;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, (LPCSTR)volume_set, &self)) return;
    if (!VirtualProtect(slot, 4, PAGE_READWRITE, &old)) return;
    InitializeCriticalSection(&lock);
    next = (SET)*slot;
    *slot = (DWORD)volume_set;
    VirtualProtect(slot, 4, old, &old);
    wsprintfA(text, "%u", (unsigned)GetCurrentProcessId()); SetEnvironmentVariableA("FC_LAUT", text);
    HANDLE t = CreateThread(NULL, 0, follow, NULL, 0, NULL);
    if (t) CloseHandle(t);
    note("Musiklautstaerke: bereit");
}

// Once per tick, in the game's thread
void volume_tick(void) {
    static BOOL tried; static DWORD looked;
    if (!tried) { tried = TRUE; hook(); }                   // late: everybody else has hooked what they want by now
    DWORD time = GetTickCount();
    if (time - looked < 300) return;
    looked = time;
    char text[48];                                          // the piece of music.c, if it is open: 0..1000
    wsprintfA(text, "setaudio fcfield volume to %d", master() * 4 * music() / 100);
    MCIERROR e = mciSendStringA(text, NULL, 0, NULL);
    static int said = -1; int now = e ? (int)e : 0;
    if (e != MCIERR_INVALID_DEVICE_NAME && now != said) {       // not open: nothing to say
        said = now;
        char line[80]; wsprintfA(line, "Musiklautstaerke: Feldmusik %s (%d)", text + 24, now); note(line);
    }
}
