// The team's battle music also for a person's turn. The game has six nations with four short tunes each on its CD
// (tracks 3 to 26) and plays one of them when a turn begins, but only if the computer has that turn.
//
// Three places begin a turn. Each asks the player for its kind (virtual +0x18, 2 = computer) and jumps over the music
// for everybody else. That jump is taken out, so the game chooses the tune the same way for every turn. The call of the
// game's random number next to it goes too: its result is not used, and a person's turn must not draw one more than in
// the game without the mod (network games).
//
// The computer's tune plays to its end. A person's tune stops when the pig says its line for what ends the turn (a shot,
// the charging of one, passing). The game opens the file of a line when it is spoken, so the mod listens to the files
// that are opened. The retreat after a shot and the end of the turn stop it in any case, and with speech switched off the
// letting go of the power bar does. The calls that start the tune tell when there is one to stop: a turn does not always
// go through "ready" first.
//
// After the tune a person's turn can go on with a piece of the player's own: MUSIC\Feld.mp3 in the game folder, repeated
// until the pig has fired or the turn ends in another way. The mod brings no such file; without it nothing plays.
#include "hud.h"
#include "debug.h"
#include <mmsystem.h>
#include "live.h"

#define U32(a) (*(volatile DWORD *)(a))
#define GAME       U32(0x537F24)
#define MAIN_MENU  U32(0x51F120)
#define SOUND      U32(0x51BBD4)
#define HUD        U32(0x51D38C)    // +0xC68 power bar shown
#define PLAY_TUNE  0x43B4C0         // thiscall(SOUND, number, volume, 0, 0, 0)
#define STOP_MUSIC 0x43C680         // thiscall(SOUND)
#define READ_KEYS  0x44CBB0         // as in controls.c

enum { TURN_RUNS = 6, PAUSE = 8, JUMPING = 11, ASKING = 0, WEAPON_MENU = 10, RETREAT = 12, FIRE = 5, FIRE_BIT = 1 << FIRE, COMPUTER = 2 };

typedef void (__attribute__((thiscall)) *STOP)(void *);
typedef int (__attribute__((thiscall)) *PLAY)(void *, int, int, int, int, int);
typedef int (__attribute__((thiscall)) *KIND)(void *);

#ifndef FC_DLL
static BOOL active;
static BYTE (__cdecl *read_keys)(BYTE *);
#endif

static BOOL armed;              // a person's turn with its tune

// ---- the pig's lines ----
// speech\\sku1\\pig08\\08RU0202.wav: pig, language, kind of line (01: the turn begins), which one. The count of the other
// kinds goes into the environment, where a later copy of this code (live.h) finds it too.
typedef HANDLE (WINAPI *OPENW)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
static OPENW open_next;

static BOOL like(const WCHAR *a, const char *b) {
    for (; *b; a++, b++) if ((*a | 32) != (*b | 32)) return FALSE;
    return TRUE;
}
static DWORD number_of(const char *name) {
    char text[16]; DWORD n = GetEnvironmentVariableA(name, text, sizeof text), value = 0;
    for (DWORD i = 0; i < n && n < sizeof text; i++) value = value * 10 + text[i] - '0';
    return value;
}
static void number_to(const char *name, DWORD value) {
    char text[16]; wsprintfA(text, "%u", (unsigned)value); SetEnvironmentVariableA(name, text);
}
static HANDLE WINAPI file_opened(LPCWSTR path, DWORD a, DWORD b, LPSECURITY_ATTRIBUTES c, DWORD d, DWORD e, HANDLE f) {
    int n = path ? lstrlenW(path) : 0;
    // ...\pigNN\NNxxKKVV.wav
    if (n > 19 && like(path + n - 4, ".wav") && path[n - 13] == '\\' && like(path + n - 18, "pig") &&
        !(path[n - 8] == '0' && path[n - 7] == '1'))
        number_to("FC_SPRUCH", number_of("FC_SPRUCH") + 1);
    return open_next(path, a, b, c, d, e, f);
}
// Once per process, by whichever copy comes first
static void hear_lines(void) {
    static BOOL tried; DWORD old;
    if (tried) return;
    tried = TRUE;
    if (number_of("FC_HOERT") == GetCurrentProcessId()) return;
    static const BYTE first[] = { 0x8B, 0xFF, 0x55, 0x8B, 0xEC };
    BYTE *site = (BYTE *)GetProcAddress(GetModuleHandleA("kernelbase.dll"), "CreateFileW");
    if (!site) return;
    if (*site == 0xE9) open_next = (OPENW)(site + 5 + *(DWORD *)(site + 1));        // somebody listens already: go in front
    else {
        for (int i = 0; i < 5; i++) if (site[i] != first[i]) return;
        BYTE *start = VirtualAlloc(NULL, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        if (!start) return;
        CopyMemory(start, site, 5); start[5] = 0xE9; *(DWORD *)(start + 6) = (DWORD)site + 5 - (DWORD)start - 10;
        open_next = (OPENW)start;
    }
    // this code stays for as long as the game runs
    HMODULE self;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, (LPCSTR)file_opened, &self)) return;
    if (!VirtualProtect(site, 5, PAGE_EXECUTE_READWRITE, &old)) return;
    BYTE jump[5] = { 0xE9 }; *(DWORD *)(jump + 1) = (DWORD)file_opened - (DWORD)site - 5;
    CopyMemory(site, jump, 5);
    VirtualProtect(site, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, 5);
    number_to("FC_HOERT", GetCurrentProcessId());
    note("Kampfmusik: hoert auf die Sprueche der Schweine");
}

// ---- the player's own piece ----
static const WORD length[24] = {        // of the tunes, tracks 3 to 26, in tenths of a second
    131, 128, 127, 135, 115, 133, 134, 136, 120, 126, 124, 145, 134, 124, 139, 133, 137, 134, 126, 115, 132, 144, 152, 145 };
static int wait_ms = -1;        // until the piece starts; -1: none is due
static BOOL playing, paused;
static DWORD turn_player, turn_pig;     // whose turn it is, noted once it runs

static BOOL command(const char *text) { return !mciSendStringA(text, NULL, 0, NULL); }

static void piece_stop(void) {
    wait_ms = -1; turn_player = turn_pig = 0;
    if (playing) command("close fcfield");
    playing = paused = FALSE;
}

static void piece_start(void) {
    char path[MAX_PATH], text[MAX_PATH + 64];
    DWORD n = GetModuleFileNameA(NULL, path, MAX_PATH), sound = SOUND;
    while (n && path[n - 1] != '\\') n--;
    if (!n || n + 16 > MAX_PATH) return;
    lstrcpyA(path + n, "MUSIC\\Feld.mp3");
    if (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) return;
    wsprintfA(text, "open \"%s\" type mpegvideo alias fcfield", path);
    if (!command(text)) { note("Feldmusik: MUSIC\\Feld.mp3 laesst sich nicht oeffnen"); return; }
    // as loud as the game is set (0 to 100), but below the tunes
    int volume = sound ? *(const volatile WORD *)(sound + 0x14) : 100;
    wsprintfA(text, "setaudio fcfield volume to %d", (volume > 100 ? 100 : volume) * 4);
    command(text);
    playing = command("play fcfield from 0 repeat");
    if (playing) note("Feldmusik: laeuft"); else command("close fcfield");
}

// The turn or the pig's part in it is over
static void piece_end(DWORD state) {
    char line[64];
    if (playing) { wsprintfA(line, "Feldmusik: aus, Zustand %d", (int)state); note(line); }
    piece_stop();
}

// Once per tick in a person's turn or after it
static void piece_tick(DWORD state, DWORD player, int passed) {
    if (wait_ms < 0 && !playing) return;
    BOOL halted = state == PAUSE || state == ASKING;
    BOOL acting = state == TURN_RUNS || state == JUMPING || state == WEAPON_MENU;
    if (!turn_pig && state == TURN_RUNS) { turn_player = player; turn_pig = U32(player + 0x10); }
    // over: the turn does not run any more (time up, given up, the pig hurt itself), or it is somebody else's
    else if (turn_pig && ((!acting && !halted) || player != turn_player || U32(player + 0x10) != turn_pig)) {
        piece_end(state);
        return;
    }
    if (playing && halted != paused) { command(halted ? "pause fcfield" : "resume fcfield"); paused = halted; }
    if (wait_ms < 0 || halted) return;
    if (wait_ms > passed) wait_ms -= passed;
    else if (acting) { wait_ms = -1; piece_start(); }
}

static BOOL person(DWORD player) { return player && ((KIND)U32(U32(player) + 0x18))((void *)player) != COMPUTER; }

// In place of the three calls that start a turn's tune
int music_turn(void *sound, int number, int volume, int a, int b, int c) {
    DWORD game = GAME;
    piece_stop();
    armed = game && person(U32(game + 0x4FC));
    if (armed && number >= 0 && number < 24) wait_ms = length[number] * 100;
    if (armed) note("Kampfmusik: eigener Zug");
    return ((PLAY)PLAY_TUNE)(sound, number, volume, a, b, c);
}

// In place of the call that starts the tune after a battle
int music_after(void *sound, int number, int volume, int a, int b, int c) {
    armed = FALSE;
    piece_stop();
    return ((PLAY)PLAY_TUNE)(sound, number, volume, a, b, c);
}

// Once per tick, in the game's thread; keys: the keyboard as the game gets it, or NULL
void music_step(const BYTE *keys) {
    static BOOL charged;                 // the power bar has been up in this turn: the shot comes when it is let go
    static DWORD last_state, last_tick, lines;
    hear_lines();
    volume_tick();
    DWORD said = number_of("FC_SPRUCH");
    BOOL line_said = said != lines;
    lines = said;
    DWORD game = GAME, time = GetTickCount();
    int passed = time - last_tick > 500 ? 0 : (int)(time - last_tick);     // not the time a battle was loading
    last_tick = time;
    if (MAIN_MENU || !game) { armed = FALSE; piece_stop(); return; }
    DWORD state = U32(game + 0x510), player = U32(game + 0x4FC), hud = HUD;
    BOOL mine = person(player);
    BOOL fire = (U32(game + 0x440) & FIRE_BIT) != 0;
    if (mine && keys) {
        WORD key = *(const volatile WORD *)(player + 0x108 + 2 * FIRE);
        if (key < 256 && (keys[key] & 0x80)) fire = TRUE;
    }
    BOOL bar = hud && *(const volatile BYTE *)(hud + 0xC68);
    // With speech on the pig's line tells it. Without, a weapon with a power bar fires when fire is let go or the bar
    // goes (full), every other one shows it by the retreat that begins, or by the turn that is over.
    BOOL talks = SOUND && *(const volatile BYTE *)(SOUND + 0x18) && number_of("FC_HOERT") == GetCurrentProcessId();
    BOOL acting = state == TURN_RUNS || state == JUMPING;
    if (acting && bar) charged = TRUE;
    BOOL let_go = !talks && acting && charged && (!fire || !bar);
    BOOL spoken = talks && line_said;
    BOOL over = last_state == TURN_RUNS && !acting && state != WEAPON_MENU && state != PAUSE && state != ASKING;
    if (!mine) { armed = FALSE; charged = FALSE; piece_stop(); }
    else if (spoken || let_go || over || state == RETREAT) {
        if (armed && SOUND) {
            char line[96];
            const char *why = spoken ? "Spruch" : let_go ? "Kraft losgelassen" : "Rueckzug oder Zugende";
            ((STOP)STOP_MUSIC)((void *)SOUND);
            wsprintfA(line, "Kampfmusik: angehalten (%s, Zustand %u)", why, state);
            note(line);
        }
        armed = FALSE; charged = FALSE;
        piece_end(state);
    }
    if (mine) piece_tick(state, player, passed);
    last_state = state;
}

void music_quiet(void) { armed = FALSE; piece_stop(); }

#ifndef FC_DLL
static int __attribute__((thiscall)) turn_tune(void *sound, int number, int volume, int a, int b, int c) {
    return live_turn(sound, number, volume, a, b, c);
}
static int __attribute__((thiscall)) end_tune(void *sound, int number, int volume, int a, int b, int c) {
    return live_after(sound, number, volume, a, b, c);
}
void music_tick(const BYTE *keys) {
    debug_tick();
    if (active) live_step(keys);
}

static BYTE __cdecl keys_read(BYTE *keys) {
    BYTE ok = read_keys(keys);
    music_tick(ok ? keys : NULL);
    return ok;
}

// Only without the mod's own controls: they hold the same place and call music_tick() themselves
static BOOL hook_tick(void) {
    static const BYTE keys[] = { 0xA1, 0xD0, 0xC1, 0x51, 0x00, 0x56, 0x85, 0xC0 };
    BYTE *site = (BYTE *)READ_KEYS; DWORD old;
    if (!same(site, keys, sizeof keys)) return FALSE;
    BYTE *start = VirtualAlloc(NULL, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!start) return FALSE;
    CopyMemory(start, keys, 5); start[5] = 0xE9; *(DWORD *)(start + 6) = READ_KEYS + 5 - (DWORD)start - 10;
    read_keys = (BYTE (__cdecl *)(BYTE *))start;
    if (!VirtualProtect(site, 5, PAGE_EXECUTE_READWRITE, &old)) return FALSE;
    site[0] = 0xE9; *(DWORD *)(site + 1) = (DWORD)keys_read - READ_KEYS - 5;
    VirtualProtect(site, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, 5);
    return TRUE;
}

void start_music(void) {
    // cmp eax, 2 / jne past the music / call rand
    static const DWORD calls[] = { 0x48FC43, 0x490DD5, 0x491240 };
    static const BYTE first[] = { 0x83, 0xF8, 0x02, 0x75, 0x52, 0xE8, 0xC4, 0xE7, 0x01, 0x00 },
        second[] = { 0x83, 0xF8, 0x02, 0x0F, 0x85, 0xCC, 0x00, 0x00, 0x00, 0xE8, 0x35, 0xD6, 0x01, 0x00 },
        third[] = { 0x83, 0xF8, 0x02, 0x0F, 0x85, 0x72, 0x01, 0x00, 0x00, 0xE8, 0xCA, 0xD1, 0x01, 0x00 },
        stop[] = { 0x56, 0x8B, 0xF1, 0x8A, 0x46, 0x0D };
    static const struct { DWORD at; const BYTE *code; int size; } turn[] = {
        { 0x48FC12, first, sizeof first }, { 0x490D9D, second, sizeof second }, { 0x491208, third, sizeof third } };
    DWORD old;
    BOOL known = same((BYTE *)STOP_MUSIC, stop, sizeof stop);
    for (int i = 0; i < 3; i++) known = known && same((BYTE *)turn[i].at, turn[i].code, turn[i].size);
    for (int i = 0; i < 3; i++)
        known = known && *(const BYTE *)calls[i] == 0xE8 && U32(calls[i] + 1) == PLAY_TUNE - calls[i] - 5;
    // the controls put their own hook in later, from their thread
    if (!known || (!controls_on() && !hook_tick())) { note("Kampfmusik: unerwarteter Code, sie bleibt wie im Original"); return; }
    for (int i = 0; i < 3; i++) {
        BYTE *site = (BYTE *)turn[i].at + 3;        // behind the cmp
        int size = turn[i].size - 3;
        if (!VirtualProtect(site, size, PAGE_EXECUTE_READWRITE, &old)) continue;
        for (int k = 0; k < size; k++) site[k] = 0x90;
        VirtualProtect(site, size, old, &old);
        FlushInstructionCache(GetCurrentProcess(), site, size);
    }
    for (int i = 0; i < 3; i++) {
        BYTE *site = (BYTE *)calls[i];
        if (!VirtualProtect(site, 5, PAGE_EXECUTE_READWRITE, &old)) continue;
        *(DWORD *)(site + 1) = (DWORD)turn_tune - calls[i] - 5;
        VirtualProtect(site, 5, old, &old);
        FlushInstructionCache(GetCurrentProcess(), site, 5);
    }
    // the fourth start of a tune: the one after a battle
    if (*(const BYTE *)0x496C25 == 0xE8 && U32(0x496C26) == (DWORD)(PLAY_TUNE - 0x496C25 - 5) && VirtualProtect((void *)0x496C25, 5, PAGE_EXECUTE_READWRITE, &old)) {
        U32(0x496C26) = (DWORD)end_tune - 0x496C25 - 5;
        VirtualProtect((void *)0x496C25, 5, old, &old);
        FlushInstructionCache(GetCurrentProcess(), (void *)0x496C25, 5);
    }
    active = TRUE;
    note("Kampfmusik: auch im eigenen Zug");
}
#endif
