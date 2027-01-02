// FrontschweinCore.asi: starts the game with the settings of the FC Launcher instead of the game's own start dialog.
//
// The launcher passes FC_START="<width> <height> <detail>" in the environment. Without that variable the plugin does
// nothing, so starting warhogs_.exe directly still shows the dialog. No game file is changed: the one call of
// DialogBoxParamA is replaced in memory. If anything is not as expected, the original dialog appears.
#include "hud.h"
#include "terrain.h"
#include "remake.h"

#define TIMESTAMP   0x3A069F75      // GOG warhogs_.exe
#define IMAGESIZE   0x15E000
#define DIALOG_CALL 0x4812A9        // call DialogBoxParamA("LauncherBox")
#define DISPLAY_PTR 0x51C1F4        // -> +0x14 modes, +0x18 number of modes (0x7C bytes each: +8 height, +0xC width, +0x54 bpp)
#define SETTINGS    0x520668        // -> +0x48C detail, +0x4EC adapter, +0x4F0 width, +0x4F4 height
#define MAX_SIZE    2048            // limit of Windows' Direct3D 7 for 3D rendering

#define U32(a) (*(volatile DWORD *)(a))

// The plugin is built without a C library; the compiler and windows.h still expect these two.
void *memset(void *to, int value, size_t n) { void *p = to; __asm__ volatile("rep stosb" : "+D"(p), "+c"(n) : "a"(value) : "memory"); return to; }
void *memcpy(void *to, const void *from, size_t n) { void *p = to; __asm__ volatile("rep movsb" : "+D"(p), "+S"(from), "+c"(n) : : "memory"); return to; }

int english;
static DWORD width, height, detail;
static BOOL title_on;       // our start screen is wanted
static char log_path[MAX_PATH + 32];

void note(const char *text) {
    HANDLE f = CreateFileA(log_path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, 0, NULL);
    char line[400]; SYSTEMTIME t; DWORD n;
    if (f == INVALID_HANDLE_VALUE) return;
    GetLocalTime(&t);
    n = wsprintfA(line, "%02u:%02u:%02u.%03u  ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    lstrcpynA(line + n, text, sizeof line - n - 2); lstrcatA(line, "\r\n");
    WriteFile(f, line, lstrlenA(line), &n, NULL);
    CloseHandle(f);
}

// ---- crashes ----
// "module.dll+offset" of an address in the program or a DLL, else the bare address
static void place(char *to, DWORD at) {
    MEMORY_BASIC_INFORMATION mi; char path[MAX_PATH]; const char *name = path;
    if (VirtualQuery((void *)at, &mi, sizeof mi) && mi.Type == MEM_IMAGE && GetModuleFileNameA((HMODULE)mi.AllocationBase, path, MAX_PATH)) {
        for (const char *c = path; *c; c++) if (*c == '\\') name = c + 1;
        wsprintfA(to, "%.60s+%X", name, at - (DWORD)mi.AllocationBase);
    } else wsprintfA(to, "%08X", at);
}
static void describe(const char *what, EXCEPTION_POINTERS *e) {
    static char line[400], where[100]; CONTEXT *c = e->ContextRecord; EXCEPTION_RECORD *r = e->ExceptionRecord; MEMORY_BASIC_INFORMATION mi;
    place(where, (DWORD)r->ExceptionAddress);
    wsprintfA(line, "%s: %08X bei %s, Thread %u", what, r->ExceptionCode, where, GetCurrentThreadId());
    if (r->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && r->NumberParameters >= 2)
        wsprintfA(line + lstrlenA(line), ", %s %08X", r->ExceptionInformation[0] ? "schreibt" : "liest", (DWORD)r->ExceptionInformation[1]);
    note(line);
    wsprintfA(line, "  eax %08X ebx %08X ecx %08X edx %08X esi %08X edi %08X ebp %08X esp %08X", c->Eax, c->Ebx, c->Ecx, c->Edx, c->Esi, c->Edi, c->Ebp, c->Esp);
    note(line);
    // what looks like a return address on the stack shows the way to the crash
    if (!VirtualQuery((void *)c->Esp, &mi, sizeof mi) || mi.State != MEM_COMMIT) return;
    DWORD end = (DWORD)mi.BaseAddress + mi.RegionSize; int found = 0;
    lstrcpyA(line, "  Aufrufe:");
    for (DWORD at = c->Esp & ~3u; at + 4 <= end && at < c->Esp + 4096 && found < 12; at += 4) {
        DWORD v = U32(at);
        if (v < 0x10000 || !VirtualQuery((void *)v, &mi, sizeof mi) || mi.Type != MEM_IMAGE || !(mi.Protect & 0xF0)) continue;     // not code
        place(where, v);
        if (lstrlenA(line) + lstrlenA(where) > 340) break;
        lstrcatA(line, " "); lstrcatA(line, where); found++;
    }
    note(line);
}
static BOOL serious(DWORD code) {
    return code == EXCEPTION_ACCESS_VIOLATION || code == EXCEPTION_ILLEGAL_INSTRUCTION || code == EXCEPTION_PRIV_INSTRUCTION
        || code == EXCEPTION_INT_DIVIDE_BY_ZERO || code == 0xC0000374;
}
// Sees every error first, also those the game or a DLL handles itself; the game may replace a filter for the unhandled ones,
// so the serious ones are written down here. The last one before the end of the log is the crash.
static LONG CALLBACK first_look(EXCEPTION_POINTERS *e) {
    static volatile LONG written, busy;
    if (serious(e->ExceptionRecord->ExceptionCode) && written < 20 && !InterlockedExchange(&busy, 1)) {
        written++; describe("Ausnahme", e); busy = 0;
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
static LPTOP_LEVEL_EXCEPTION_FILTER next_filter;
static LONG WINAPI unhandled(EXCEPTION_POINTERS *e) {
    describe("ABSTURZ", e);
    return next_filter ? next_filter(e) : EXCEPTION_CONTINUE_SEARCH;
}

static DWORD number(const char **s) {
    DWORD v = 0;
    while (**s == ' ') (*s)++;
    while (**s >= '0' && **s <= '9' && v < 100000) v = v * 10 + *(*s)++ - '0';
    return v;
}

// Replaces DialogBoxParamA: 1 = "Start", 0 = "Quit"
static INT_PTR CALLBACK start_dialog(HINSTANCE inst, LPCSTR name, HWND parent, DLGPROC proc, LPARAM param) {
    char line[160];
    DWORD display = U32(DISPLAY_PTR), settings = U32(SETTINGS), modes, count, i, shown = 0;
    BOOL found = FALSE;
    if (title_on) hook_title();
    if (display && settings) {
        modes = U32(display + 0x14); count = U32(display + 0x18);
        if (modes && count < 10000)
            for (i = 0; i < count; i++) {
                DWORD m = modes + i * 0x7C, w = U32(m + 0xC), h = U32(m + 8);
                if (U32(m + 0x54) != 16) continue;
                if (shown++ < 200) { wsprintfA(line, "Modus %ux%u", w, h); note(line); }
                if (w == width && h == height) found = TRUE;
            }
    }
    if (!found) {
        wsprintfA(line, "%ux%u wird nicht angeboten (%u Modi), Startfenster wird gezeigt", width, height, shown); note(line);
        return DialogBoxParamA(inst, name, parent, proc, param);
    }
    U32(settings + 0x4EC) = 0;
    U32(settings + 0x4F0) = width;
    U32(settings + 0x4F4) = height;
    U32(settings + 0x48C) = detail;
    wsprintfA(line, "Start mit %ux%u, Detailstufe %u", width, height, detail); note(line);
    return 1;
}

static HHOOK minimize_hook;

// The game asks for exclusive fullscreen, and such a window is minimized as soon as another one gets the focus. It should
// stay visible next to other windows, so nothing may minimize it.
static LRESULT CALLBACK keep_open(int code, WPARAM w, LPARAM l) {
    static int kept;
    int show = LOWORD(l);
    if (code == HCBT_MINMAX && !(GetWindowLongA((HWND)w, GWL_STYLE) & WS_CHILD)
        && (show == SW_MINIMIZE || show == SW_SHOWMINIMIZED || show == SW_SHOWMINNOACTIVE || show == SW_FORCEMINIMIZE)) {
        if (kept++ < 20) note("Minimieren verhindert");
        return 1;
    }
    return CallNextHookEx(minimize_hook, code, w, l);
}

// Without the focus dgVoodoo2 refuses every new picture (surface lost), as fullscreen games expect it, and the game stands
// still. So neither it nor the game hears that the focus is gone; tests/focus compares the ways to do this.
// dgVoodoo2 has its own window procedure and may set it again. Then the next slot goes on top of it: every slot keeps the
// procedure it was put on, so the calls can never run in a circle.
#define SLOTS 8
static WNDPROC below[SLOTS];
static LRESULT filter(int slot, HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_NCACTIVATE && !w) return TRUE;
    if ((m == WM_ACTIVATEAPP && !w) || (m == WM_ACTIVATE && LOWORD(w) == WA_INACTIVE) || m == WM_KILLFOCUS) return 0;
    return CallWindowProcA(below[slot], h, m, w, l);
}
#define SLOT(n) static LRESULT CALLBACK filter##n(HWND h, UINT m, WPARAM w, LPARAM l) { return filter(n, h, m, w, l); }
SLOT(0) SLOT(1) SLOT(2) SLOT(3) SLOT(4) SLOT(5) SLOT(6) SLOT(7)
static const WNDPROC filters[SLOTS] = { filter0, filter1, filter2, filter3, filter4, filter5, filter6, filter7 };

static void keep_running(HWND h) {
    static int used;
    LONG now = GetWindowLongA(h, GWL_WNDPROC);
    for (int i = 0; i < used; i++) if (now == (LONG)filters[i]) return;
    if (!now || used == SLOTS) return;
    below[used] = (WNDPROC)now;         // before the switch: the window's own thread can call the filter at once
    SetWindowLongA(h, GWL_WNDPROC, (LONG)filters[used++]);
    note("Spiel laeuft ohne Fokus weiter");
}

// FC_BORDERLESS=1 (2560 x 1440 through dgVoodoo2): the game centres a small window, dgVoodoo2 then makes it as large as
// the screen (plus a frame it no longer has) but leaves the corner where it is, so most of it is off the screen. Makes such
// a window cover the main monitor exactly.
static BOOL CALLBACK align_window(HWND h, LPARAM param) {
    static int moves, refused;
    char line[120]; DWORD pid, thread; RECT r; MONITORINFO mi; POINT zero = { 0, 0 };
    thread = GetWindowThreadProcessId(h, &pid);
    // Not our own windows: the menu is as large as the screen, and it took one filter after the other until none was left
    // for the game, which then stood still as soon as another program got the focus
    char name[3] = { 0 }; GetClassNameA(h, name, sizeof name);
    if (name[0] == 'F' && name[1] == 'C') return TRUE;
    if (pid != GetCurrentProcessId() || !IsWindowVisible(h) || IsIconic(h) || !GetWindowRect(h, &r)) return TRUE;
    mi.cbSize = sizeof mi;
    if (!GetMonitorInfoA(MonitorFromPoint(zero, MONITOR_DEFAULTTOPRIMARY), &mi)) return TRUE;
    int w = mi.rcMonitor.right - mi.rcMonitor.left, hh = mi.rcMonitor.bottom - mi.rcMonitor.top;
    if (r.right - r.left < w || r.bottom - r.top < hh) return TRUE;         // still small, dgVoodoo2 has not resized it yet
    if (!minimize_hook) {
        minimize_hook = SetWindowsHookExA(WH_CBT, keep_open, NULL, thread);
        note(minimize_hook ? "Fenster bleibt beim Wechseln offen" : "Minimieren kann nicht verhindert werden");
    }
    keep_running(h);
    BOOL placed = r.left == mi.rcMonitor.left && r.top == mi.rcMonitor.top;
    if (EqualRect(&r, &mi.rcMonitor)) { refused = 0; return TRUE; }
    if (placed && refused >= 10) return TRUE;                               // something keeps the size: do not fight over it
    refused = placed ? refused + 1 : 0;
    SetWindowPos(h, NULL, mi.rcMonitor.left, mi.rcMonitor.top, w, hh, SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
    if (moves++ < 20) { wsprintfA(line, "Fenster %d,%d %dx%d auf den Bildschirm gelegt", r.left, r.top, r.right - r.left, r.bottom - r.top); note(line); }
    return TRUE;
}
static DWORD WINAPI align_thread(LPVOID param) {
    for (;;) { EnumWindows(align_window, 0); Sleep(200); }      // dgVoodoo2 can resize again when a battle starts
    return 0;
}

static BOOL is_game(void) {
    BYTE *b = (BYTE *)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
    return (DWORD)b == 0x400000 && nt->FileHeader.TimeDateStamp == TIMESTAMP && nt->OptionalHeader.SizeOfImage == IMAGESIZE;
}

BOOL same(const BYTE *a, const BYTE *b, int n) { while (n--) if (*a++ != *b++) return FALSE; return TRUE; }

// The launcher has already shown the new intro: the game then leaves out its two intro films (FMV 01 and 02) by
// turning the jne that skips them once a key has ended a film into a jmp. If the launcher has shown the two logo
// films as well (all), it jumps over the whole run of films from its first instruction, a push.
static void skip_old_intro(BOOL all) {
    static const BYTE jne[2] = { 0x75, 0x23 }, push[2] = { 0x68, 0x00 };
    BYTE *jump = (BYTE *)(all ? 0x47DF20 : 0x47DF70);
    DWORD old;
    if (!same(jump, all ? push : jne, 2)) { note("Intro: unerwarteter Code, altes Intro bleibt"); return; }
    if (!VirtualProtect(jump, 2, PAGE_EXECUTE_READWRITE, &old)) return;
    if (all) { jump[1] = 0x73; }        // to 0x47DF95, where the run of films ends
    jump[0] = 0xEB;
    VirtualProtect(jump, 2, old, &old);
    FlushInstructionCache(GetCurrentProcess(), jump, 2);
}

static void install(HMODULE self) {
    static const BYTE by_calldll[6] = { 0xFF, 0x15, 0x38, 0x02, 0x55, 0x00 }, by_import[6] = { 0xFF, 0x15, 0x5C, 0xF5, 0x54, 0x00 };
    char v[64]; const char *s = v; DWORD n = GetEnvironmentVariableA("FC_START", v, sizeof v), old;
    BYTE *site = (BYTE *)DIALOG_CALL;
    if (!n || n >= sizeof v || !is_game()) return;

    n = GetModuleFileNameA(self, log_path, MAX_PATH);
    while (n && log_path[n - 1] != '\\') n--;
    lstrcpyA(log_path + n, "FrontschweinCore.log");
    // The launcher moves the old log away. HogsFix restarts the game once, so two starts in one log are normal.
    note("---- FrontschweinCore 3.1.0 ----");
    char lang[4];       // not v: it still holds FC_START
    english = GetEnvironmentVariableA("FC_LANG", lang, sizeof lang) == 2 && lang[0] == 'e' && lang[1] == 'n';
    AddVectoredExceptionHandler(1, first_look);
    next_filter = SetUnhandledExceptionFilter(unhandled);

    width = number(&s); height = number(&s); detail = number(&s);
    if (width < 640 || height < 480 || width > MAX_SIZE || height > MAX_SIZE || detail > 2) { note("FC_START ist ungueltig"); return; }
    if (GetEnvironmentVariableA("FC_BORDERLESS", v, sizeof v) == 1 && v[0] == '1') {
        HANDLE t = CreateThread(NULL, 0, align_thread, NULL, 0, NULL);
        if (t) CloseHandle(t);
    }
    load_settings(self);
    start_remake(self);
    start_terrain(self);
    if (GetEnvironmentVariableA("FC_MAP", v, sizeof v) == 1 && v[0] == '1') start_map(self);
    if (GetEnvironmentVariableA("FC_TEAMBAR", v, sizeof v) == 1 && v[0] == '1') start_teambar(self);
    if (GetEnvironmentVariableA("FC_TAGS", v, sizeof v) == 1 && v[0] == '1') start_tags(self);
    n = GetEnvironmentVariableA("FC_OVERLAY", v, 24);
    if (n && n < 24) start_hud(self, v);
    if (GetEnvironmentVariableA("FC_INVENTORY", v, sizeof v) == 1 && v[0] == '1') start_inventory(self);
    if (GetEnvironmentVariableA("FC_PAUSE", v, sizeof v) == 1 && v[0] == '1') start_pause(self);
    n = GetEnvironmentVariableA("FC_GAUGES", v, sizeof v);
    if (n == 1 && v[0] >= '1' && v[0] <= '7') start_gauges(self, v[0] - '0');
    if (GetEnvironmentVariableA("FC_MENU", v, sizeof v) == 1 && v[0] == '1') { start_menu(self); start_title(self); title_on = TRUE; }
    fix_texts();
    if (GetEnvironmentVariableA("FC_INTRO", v, sizeof v) == 1 && (v[0] == '1' || v[0] == '2')) skip_old_intro(v[0] == '2');
    n = GetEnvironmentVariableA("FC_MOUSE", v, sizeof v);
    s = v;
    if (n && n < 8 && (n = number(&s))) { start_controls(self, n); start_scope(self); }
    start_music();      // after the controls: with them it shares their place in the tick
    if (!same(site, by_calldll, 6) && !same(site, by_import, 6)) { note("Unerwarteter Code, Startfenster bleibt"); return; }
    if (!VirtualProtect(site, 6, PAGE_EXECUTE_READWRITE, &old)) { note("Startfenster konnte nicht ersetzt werden"); return; }
    site[0] = 0xE8; *(DWORD *)(site + 1) = (DWORD)start_dialog - (DIALOG_CALL + 5); site[5] = 0x90;
    VirtualProtect(site, 6, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, 6);
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID reserved) {
    if (reason == DLL_PROCESS_ATTACH) { DisableThreadLibraryCalls(h); install(h); }
    if (reason == DLL_PROCESS_DETACH && reserved && log_path[0]) note("Spiel beendet");      // missing after a crash or a forced end
    return TRUE;
}
