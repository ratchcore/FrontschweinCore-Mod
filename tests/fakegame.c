// Stand-in for warhogs_.exe: same header values, fills the addresses the plugin uses, loads the plugin and writes the
// outcome to started.txt. Built by fakegame.py.
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#ifndef PADN
#define PADN 1000000
#endif
char pad[PADN];
#define P(a) (*(DWORD *)(a))
typedef INT_PTR (WINAPI *dlg_t)(HINSTANCE, LPCSTR, HWND, DLGPROC, LPARAM);
static int heard;       // times the game was told that it lost the focus
static WNDPROC game_proc;
static LRESULT CALLBACK window(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_KILLFOCUS || (m == WM_ACTIVATEAPP && !w)) heard++;
    return DefWindowProcA(h, m, w, l);
}
static LRESULT CALLBACK wrapper(HWND h, UINT m, WPARAM w, LPARAM l) { return CallWindowProcA(game_proc, h, m, w, l); }
static int presented, bad; static HWND w;
static int __cdecl present(HWND h) { presented++; if (h != w) bad = 1; return 0; }
// ---- weapon menu: the same code bytes and addresses as in the game ----
static DWORD game_obj[0x200], player[8], player_vt[8], menu_seen[3];    // drawn while open / while closed / closing call
static void put(DWORD at, const void *code, int n) { memcpy((void *)at, code, n); }
static void __cdecl menu_original(DWORD draw) {
    if (!draw) menu_seen[2]++; else menu_seen[game_obj[0x460 / 4] ? 0 : 1]++;
}
static int human(void) { return 0; }
static void jump(DWORD at, DWORD arg) {     // push arg; call menu_original; add esp,4; ret
    BYTE c[13] = { 0x68, 0, 0, 0, 0, 0xE8, 0, 0, 0, 0, 0x59, 0xC3 };
    *(DWORD *)(c + 1) = arg; *(DWORD *)(c + 6) = (DWORD)menu_original - at - 10; put(at, c, 12);
}
static void menu_setup(void) {
    // the first bytes are compared by the plugin and must also run: mov eax,[G]; sub esp,6C / mov dl,[ecx+C6E]; sub esp,10
    static const BYTE call[] = { 0x8B, 0x0D, 0x8C, 0xD3, 0x51, 0x00, 0xE8, 0x7B, 0xAC, 0x00, 0x00, 0xC3 };
    static const BYTE a[] = { 0xA1, 0x24, 0x7F, 0x53, 0x00, 0x83, 0xEC, 0x6C, 0x83, 0xC4, 0x6C }, b[] = { 0x8A, 0x91, 0x6E, 0x0C, 0, 0, 0x83, 0xEC, 0x10, 0x83, 0xC4, 0x10 };
    static DWORD hud[0x400];
    static const int list[][3] = { { 5, -1, 2 }, { 7, -1, 2 }, { 29, -1, 2 }, { 50, 3, 2 }, { 19, 12, 2 }, { 35, 0, 1 }, { 58, 351, 2 } };
    DWORD old; VirtualProtect((void *)0x44E000, 0xF000, PAGE_EXECUTE_READWRITE, &old);
    put(0x44E56A, call, sizeof call); put(0x4591F0, a, sizeof a); jump(0x4591F0 + sizeof a, 1); put(0x45C130, b, sizeof b); jump(0x45C130 + sizeof b, 0);
    P(0x537F24) = (DWORD)game_obj; P(0x51D38C) = (DWORD)hud;
    player_vt[6] = (DWORD)human; player[0] = (DWORD)player_vt; player[4] = 1; game_obj[0x4FC / 4] = (DWORD)player;
    for (int i = 0; i < 7; i++) memcpy(game_obj + i * 3, list[i], 12);
    game_obj[45] = 65; game_obj[46] = -1; game_obj[47] = 2;
}
static void menu_frame(int ms) {            // opens after 1 s: first weapon, blocked one, skip; closes, pauses
    static const int at[] = { 1000, 2500, 4000, 5500 }, sel[] = { 0, 4, 15 };
    int step = 0; while (step < 4 && ms >= at[step]) step++;
    game_obj[0x460 / 4] = step >= 1 && step <= 3; game_obj[0x510 / 4] = game_obj[0x460 / 4] ? 10 : 1;
    if (step >= 1 && step <= 3) { game_obj[0x464 / 4] = sel[step - 1] / 4; game_obj[0x468 / 4] = sel[step - 1] % 4; }
    ((void (*)(void))0x44E56A)();
}
// ---- keyboard, pig and camera, "-mouse": a small battle that is played with xdotool (tests/controls.sh) ----
static DWORD pig[0x400], camera[0x40], settings_keys[0x80]; static FILE *events;
// G and H: the animations and the sound the game would play
static void __attribute__((thiscall)) fake_anim(DWORD *p, int animation, int start, int mode, int blend) {
    p[0x36C / 4] = animation; fprintf(events, "animation %X mode %X\n", animation, mode); fflush(events);
}
static void __attribute__((thiscall)) fake_sound(void *s, int id, int volume, int pitch, int a, int b, int c, int d, int e, DWORD xy, DWORD z) {
    fprintf(events, "sound %d volume %d\n", id, volume); fflush(events);
}
static BYTE __cdecl fake_keys(BYTE *keys) {
    static const BYTE dik[] = { 0x11, 0x1E, 0x1F, 0x20, 0x39, 0x0F, 0x1C, 0x01, 0x38, 0x22, 0x23 }, vk[] = { 'W', 'A', 'S', 'D', VK_SPACE, VK_TAB, VK_RETURN, VK_ESCAPE, VK_MENU, 'G', 'H' };
    ZeroMemory(keys, 256);
    for (int i = 0; i < 11; i++) if (GetAsyncKeyState(vk[i]) & 0x8000) keys[dik[i]] = 0x80;
    return GetForegroundWindow() == w;
}
static void __attribute__((thiscall)) fake_turn(DWORD *p, int d) { p[0x174 / 4] = (p[0x174 / 4] - d) & 0xFFF; }
static void __attribute__((thiscall)) fake_aim(DWORD *p, int d) { short *a = (short *)((BYTE *)p + 0x304); int v = *a + d; *a = v > 0x3FF ? 0x3FF : v < -0x3FF ? -0x3FF : v; }
static BYTE __attribute__((thiscall)) fake_can(DWORD *p) { return p[0x2F4 / 4] != 0; }
static short placed[3]; static BOOL snapped; static void __cdecl fake_place(void *c, short *at, short *target) { memcpy(placed, at, 6); snapped = ((DWORD *)c)[0x60 / 4] && !((BYTE *)c)[0x5C]; }
static void code_then(DWORD at, const char *code, int n, void *next) { BYTE j[5] = { 0xE9 }; put(at, code, n); *(DWORD *)(j + 1) = (DWORD)next - at - n - 5; put(at + n, j, 5); }
// ---- pause menu: drawn through the same two calls, texts through the same one ----
static BYTE sound[0x40]; static DWORD drawn_original; static char said[64];
static void __cdecl pause_original(void) { drawn_original++; }
static void __cdecl add_text(char *record) { lstrcpynA(said, record + 4, sizeof said); }
static void __attribute__((thiscall)) set_all(BYTE *s, int v) { *(WORD *)(s + 0x14) = v; }
static void __attribute__((thiscall)) set_effects(BYTE *s, int v) { *(WORD *)(s + 0x1A) = v; }
static void pause_setup(void) {
    static struct { DWORD x; char text[60]; } record = { 0, " - PAUSE - " };
    static const BYTE one[] = { 0xE8, 0xDB, 0xEA, 0xFF, 0xFF, 0x8B, 0x0D, 0x24, 0x7F, 0x53, 0x00, 0xC3 };
    static const BYTE two[] = { 0xE8, 0x56, 0xEA, 0xFF, 0xFF, 0x83, 0x3D, 0x44, 0x07, 0x52, 0x00, 0x01, 0xC3 };
    static const BYTE text[] = { 0xFF, 0x15, 0x88, 0x81, 0x53, 0x00, 0x83, 0xC4, 0x04, 0xC3 };
    BYTE push[10] = { 0x68, 0, 0, 0, 0, 0xE9, 0, 0, 0, 0 };
    DWORD old; VirtualProtect((void *)0x431000, 0x1000, PAGE_EXECUTE_READWRITE, &old); VirtualProtect((void *)0x43D000, 0x2000, PAGE_EXECUTE_READWRITE, &old);
    VirtualProtect((void *)0x45A000, 0x2000, PAGE_EXECUTE_READWRITE, &old);
    put(0x45BED0, one, sizeof one); put(0x45BF55, two, sizeof two); put(0x431290, text, sizeof text);
    *(DWORD *)(push + 1) = (DWORD)&record; *(DWORD *)(push + 6) = 0x431290 - (0x431280 + 10); put(0x431280, push, 10);
    code_then(0x45A9B0, "\x81\xEC\xCC\x00\x00\x00\x53\x55\x56\x5E\x5D\x5B\x81\xC4\xCC\x00\x00\x00", 18, pause_original);
    BYTE jump[5] = { 0xE9 };
    *(DWORD *)(jump + 1) = (DWORD)set_all - 0x43DE45; put(0x43DE40, jump, 5);
    *(DWORD *)(jump + 1) = (DWORD)set_effects - 0x43DE95; put(0x43DE90, jump, 5);
    P(0x538188) = (DWORD)add_text; P(0x51BBD4) = (DWORD)sound; P(0x5206F0) = 1;
    sound[0xD] = 1; sound[0x18] = 1; set_all(sound, 80); set_effects(sound, 60);
}
// ---- weapon, power and time: the block of calls in the game's drawing of the HUD, and what they call ----
static DWORD polygons[5];       // drawn by the original: frame of the weapon, power, time, weapon, weapon when it changes
static void __cdecl add_polygon(void *p, int n) { polygons[n]++; }
static void draw_polygon(int n) { ((void (__cdecl *)(void *, int))P(0x54C5C8))(NULL, n); }
static void __attribute__((thiscall)) fake_frame(BYTE *hud) {
    int aim = *(short *)((BYTE *)pig + 0x304);
    static int calls; hud[0xCB4] = ++calls % 40 != 0;          // sometimes missing for one picture
    P(hud + 0xCB0) = game_obj[0x458 / 4] ? game_obj[0x458 / 4] : (DWORD)-1; P(0x51D394) = (aim - 0x400) & 0xFFF; draw_polygon(0);
}
static void __attribute__((thiscall)) fake_power(BYTE *hud) { if (hud[0xC68]) draw_polygon(1); }
static void __attribute__((thiscall)) fake_clock(BYTE *hud) { draw_polygon(2); }
static void __attribute__((thiscall)) fake_symbol(BYTE *hud) { draw_polygon(3); }
static void __stdcall fake_switch(int a, int b, int c, int d, int e) { if (a + b + c + d + e == 5) draw_polygon(4); }
static DWORD ret_at = 0x457EB0; static DWORD __cdecl give_ret(void) { return ret_at; }
static void gauges_setup(void) {
    static DWORD give = (DWORD)give_ret;
    static const BYTE block[] = { 0x56, 0x8B, 0xF1, 0x90, 0xE8, 0x1E, 0x0C, 0, 0, 0x8B, 0xCE, 0xE8, 0xB7, 0x11, 0, 0, 0x8B, 0xCE, 0xE8, 0xE0, 0x05, 0, 0,
        0x8B, 0xCE, 0xE8, 0xD9, 0x06, 0, 0, 0x8B, 0xCE, 0xE8, 0x12, 0x0A, 0, 0, 0x5E, 0xC3 };
    static const BYTE symbol[] = { 0xE8, 0xFE, 0xB4, 0, 0, 0xFF, 0x15, 0xD0, 0x80, 0x53, 0, 0xFF, 0xE0 };
    static const BYTE change[] = { 0x6A, 1, 0x6A, 1, 0x6A, 1, 0x6A, 1, 0x6A, 1, 0xE8, 0x2F, 0x3A, 0xFF, 0xFF, 0x8B, 0x87, 0xA8, 0x0C, 0, 0, 0x83, 0xC0, 0, 0xC3 };
    DWORD old; VirtualProtect((void *)0x44D000, 0x1000, PAGE_EXECUTE_READWRITE, &old);
    put(0x4578B9, block, sizeof block); put(0x457EB0, "\xC3", 1); put(0x4582F0, "\xC3", 1);
    put(0x44E5BD, symbol, sizeof symbol); P(0x5380D0) = give; put(0x459A92, change, sizeof change);
    code_then(0x4584E0, "\xA1\x24\x7F\x53\x00\x83\xEC\x40\x8B\x90\x58\x04\x00\x00\x83\xC4\x40", 17, fake_frame);
    code_then(0x457FB0, "\x51\x8A\x81\x68\x0C\x00\x00\x53\x56\x57\x84\xC0\x5F\x5E\x5B\x59", 16, fake_power);
    code_then(0x458A80, "\x83\xEC\x34\x53\x55\x56\x8B\xF1\x33\xDB\x57\x8A\xC0\x5F\x5E\x5D\x5B\x83\xC4\x34", 20, fake_clock);
    code_then(0x459AC0, "\x53\x8B\xD9\x57\x8A\x83\xB4\x0C\x00\x00\x84\xC0\x5F\x5B", 14, fake_symbol);
    code_then(0x44D4D0, "\x81\xEC\x8C\x00\x00\x00\x56\x8B\xB4\x24\x98\x00\x00\x00\x5E\x81\xC4\x8C\x00\x00\x00", 21, fake_switch);
    P(0x54C5C8) = (DWORD)add_polygon;
}
static void gauges_drawn(void) {
    BYTE *hud = (BYTE *)P(0x51D38C); void *symbol = (void *)0x44E5BD, *block = (void *)0x4578B9, *change = (void *)0x459A92;
    ((void (__attribute__((thiscall)) *)(void *))block)(hud); ((void (__attribute__((thiscall)) *)(void *))symbol)(hud);
    __asm__ volatile("call *%1" : "+a"(change) : "r"(change), "D"(hud) : "ecx", "edx", "memory", "cc");
}
// "-gauges": some situations one after the other, 2 s each; tests/gauges.sh takes the pictures
static void gauges_scenes(void) {
    static const struct { int weapon, aim, field, power, left, state, menu; } s[] = { { 28, 100, 1, 1, 2500, 6, 0 }, { 14, -228, 0, 0, 900, 6, 0 },
        { 19, 1023, 2, 1, 430, 6, 0 }, { 5, 0, 0, 0, 4500, 8, 0 }, { 0, 0, 0, 0, 3000, 5, 0 }, { 29, 512, 1, 0, 1200, 6, 1 } };
    BYTE *hud = (BYTE *)P(0x51D38C); FILE *f = fopen("gauges.txt", "w"); MSG msg;
    hud[0xC6B] = 1; game_obj[0x490 / 4] = game_obj[0x494 / 4] = 4500;
    for (int i = 0; i < 6; i++) {
        ZeroMemory(polygons, sizeof polygons);
        for (DWORD t = GetTickCount(), n = 0; GetTickCount() - t < 2000; n++) {
            while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
            game_obj[0x458 / 4] = s[i].weapon; *(short *)((BYTE *)pig + 0x304) = s[i].aim; hud[0xC6E] = s[i].weapon != 5 && i != 5; hud[0xC7C] = s[i].field;
            hud[0xC68] = s[i].power; game_obj[0x4E4 / 4] = s[i].power ? n * 60 % 4096 : 0; game_obj[0x510 / 4] = s[i].state; game_obj[0x460 / 4] = s[i].menu;
            game_obj[0x4F0 / 4] = i == 5 ? 1000 : 0;        // retreat: 12 s left at first, must be shown as 10
            game_obj[0x4CC / 4] = 4500 - s[i].left + (s[i].state == 6 ? n * 2 : 0);
            gauges_drawn(); ((void (*)(void))0x44E56A)();
            Sleep(20);
        }
        fprintf(f, "scene %d: original drew weapon %lu, power %lu, time %lu, symbol %lu, change %lu\n", i, polygons[0], polygons[1], polygons[2], polygons[3], polygons[4]); fflush(f);
    }
    fprintf(f, "polygon function %s\n", P(0x54C5C8) == (DWORD)add_polygon ? "restored" : "WRONG"); fclose(f);
}
static void battle_setup(void) {        // the game's first bytes, then undone, then the function above
    static const BYTE c1[] = { 0xE8, 0x50, 0xE6, 0xFF, 0xFF }, c2[] = { 0xE8, 0xE8, 0xE8, 0xFF, 0xFF };
    static const WORD keys[16] = { 0xC8, 0xD0, 0xCB, 0xCD, 0x0E, 0x39, 0x36, 0x1C, 0x9D, 0x47, 0xD1, 0xC9, 0xB5, 0x37, 0x01, 0x53 };
    DWORD old; VirtualProtect((void *)0x44C000, 0x2000, PAGE_EXECUTE_READWRITE, &old); VirtualProtect((void *)0x467000, 0x5000, PAGE_EXECUTE_READWRITE, &old);
    VirtualProtect((void *)0x4A0000, 0x3000, PAGE_EXECUTE_READWRITE, &old);
    code_then(0x44CBB0, "\xA1\xD0\xC1\x51\x00\x56\x85\xC0\x5E", 9, fake_keys);
    code_then(0x46AF30, "\x83\xEC\x08\x53\x56\x8B\xF1\x57\x5F\x5E\x5B\x83\xC4\x08", 14, fake_turn);
    code_then(0x46A7F0, "\x53\x56\x57\x8B\x7C\x24\x10\x32\xDB\x5F\x5E\x5B", 12, fake_aim);
    code_then(0x467A10, "\x53\x56\x8B\xF1\x8B\x0D\x24\x7F\x53\x00\x8B\xCE\x5E\x5B", 14, fake_can);
    VirtualProtect((void *)0x43A000, 0x1000, PAGE_EXECUTE_READWRITE, &old); VirtualProtect((void *)0x471000, 0x1000, PAGE_EXECUTE_READWRITE, &old);
    code_then(0x471EF0, "\x8B\x44\x24\x04\x56\x8B\x54\x24\x10\x5E", 10, fake_anim);
    code_then(0x43A9D0, "\x83\xEC\x38\x53\x55\x56\x8B\xF1\x5E\x5D\x5B\x83\xC4\x38", 14, fake_sound);
    { static float body[4] = { 0, 100, 200, 300 }; pig[0x18 / 4] = (DWORD)body; } pig[0x2FC / 4] = 0; pig[0x170 / 4] = 0; pig[0x2EC / 4] = 0; pig[0x36C / 4] = 0x1B;
    code_then(0x4A0B50, "\x83\xEC\x28\x55\x56\x8B\x74\x24\x34\x5E\x5D\x83\xC4\x28", 14, fake_place);
    put(0x4A24FB, c1, 5); put(0x4A2263, c2, 5);
    memcpy(settings_keys, player, sizeof player); memcpy((BYTE *)settings_keys + 0x108, keys, 32);
    settings_keys[4] = (DWORD)pig; game_obj[0x4FC / 4] = (DWORD)settings_keys; game_obj[0x510 / 4] = 6;
    camera[0x84 / 4] = 4; camera[0x54 / 4] = (DWORD)pig; P(0x537F98) = (DWORD)camera;
}
static void battle_tick(void) {         // 25 times per second; writes a line whenever something changes
    static DWORD before; static char last[300]; BYTE keys[256]; char line[300]; DWORD mask = 0, edge, *state = &game_obj[0x510 / 4];
    if (((BYTE (__cdecl *)(BYTE *))0x44CBB0)(keys)) for (int i = 0; i < 16; i++) if (keys[((WORD *)((BYTE *)settings_keys + 0x108))[i]] & 0x80) mask |= 1 << i;
    edge = mask & ~before; before = mask;
    int cell = game_obj[0x464 / 4] * 4 + game_obj[0x468 / 4];
    if (*state == 6) {
        if (edge & 0x4000) *state = 8;
        else if (edge & 0x80) { *state = 10; game_obj[0x460 / 4] = 1; }
        camera[0x84 / 4] = mask & 0x100 ? 0x12 : 4;
    } else if (*state == 8) {       // as in the game: 5 rows, the question before leaving, volume while a direction is held
        BYTE *g = (BYTE *)game_obj, *row = g + 0x475, *asking = g + 0x474, *yes = g + 0x476;
        if (*asking) {
            if (edge & 4) *yes = 1; if (edge & 8) *yes = 0;
            if (edge & 0x20) { if (*yes) *state = 17; *asking = 0; }
        } else {
            if ((edge & 1) && *row) --*row; if ((edge & 2) && *row < 4) ++*row;
            if (*row == 1 || *row == 2) { WORD *v = (WORD *)(sound + (*row == 1 ? 0x14 : 0x1A)); if ((mask & 4) && *v) *v -= 5; if ((mask & 8) && *v < 100) *v += 5; }
            if (*row == 3) { if (edge & 4) sound[0x18] = 0; if (edge & 8) sound[0x18] = 1; }
            if (edge & 0x20) { if (*row == 0) *state = 6; else if (*row == 4) { *asking = 1; *yes = 0; } }
            if (edge & 0x4000) *state = 6;
        }
    }
    else if (*state == 10) {
        if ((edge & 0x20) && game_obj[cell * 3 + 2] > 1) { pig[0x2F4 / 4] = game_obj[cell * 3]; ((BYTE *)pig)[0x2FD] = 1; *state = 6; game_obj[0x460 / 4] = 0; }
        else if (edge & 0x10) { *state = 6; game_obj[0x460 / 4] = 0; }
    }
    double h = pig[0x174 / 4] * 6.283185 / 4096; short target[3] = { 1000, 200, -3000 }, at[3];
    at[0] = 1000 - 1500 * cos(h); at[1] = 900; at[2] = -3000 - 1500 * sin(h);
    if (snapped) {      // as the game: its place comes from where the camera is, brought to 1500 away in a way that overshoots
        double x = placed[0] - target[0], y = placed[1] - target[1], z = placed[2] - target[2], flat = sqrt(x * x + z * z), e = sqrt(flat * flat + y * y) - 1500;
        at[0] = placed[0] - (short)(e * x / flat); at[2] = placed[2] - (short)(e * z / flat); at[1] = placed[1] - (short)(2 * e * sin(atan2(y, flat)));
    }
    ((void (__cdecl *)(void *, short *, short *))(0x4A2500 + P(0x4A24FC)))(camera, at, target);
    sprintf(line, "state=%lu mask=%lX cell=%d weapon=%lu heading=%lu aim=%d look=%d,%d camera=%d,%d,%d", *state, mask, cell, pig[0x2F4 / 4], pig[0x174 / 4],
            *(short *)((BYTE *)pig + 0x304), *(short *)((BYTE *)camera + 0x78), *(short *)((BYTE *)camera + 0x76), placed[0], placed[1], placed[2]);
    if (*state == 8) sprintf(line + strlen(line), " row=%d asking=%d yes=%d volume=%d effects=%d speech=%d", ((BYTE *)game_obj)[0x475],
            ((BYTE *)game_obj)[0x474], ((BYTE *)game_obj)[0x476], *(WORD *)(sound + 0x14), *(WORD *)(sound + 0x1A), sound[0x18]);
    if (snapped) strcat(line, " sofort");
    if (strcmp(line, last)) { fprintf(events, "%s\n", line); fflush(events); strcpy(last, line); }
}
// ---- map: the call of the drawing in _d3d.dll and the data it draws from, "-map" ----
static DWORD map_originals;         // drawn by the original
static BYTE *map_dll;
static void count_map(void) { map_originals++; }
static void map_setup(void) {
    static const BYTE caller[] = { 0x8B, 0x54, 0x24, 0x04, 0x52, 0xE8, 0, 0, 0, 0, 0x83, 0xC4, 0x04, 0xC3 };
    static const BYTE drawing[] = { 0xB8, 0x68, 0x26, 0x00, 0x00, 0xE8, 0, 0, 0, 0, 0xC3 };
    static float body[4];
    BYTE *d = (BYTE *)LoadLibraryA("_d3d.dll"); DWORD old; if (!d) return;
    VirtualProtect(d + 0x1000, 0xA000, PAGE_EXECUTE_READWRITE, &old);
    memcpy(d + 0x4AE9, caller, sizeof caller); *(DWORD *)(d + 0x4AEF) = 0x9810 - 0x4AF3;
    memcpy(d + 0x9810, drawing, sizeof drawing); *(DWORD *)(d + 0x9816) = (DWORD)count_map - (DWORD)(d + 0x981A);
    for (int i = 0; i < 4096; i++) { ((float *)(d + 0x1ADA2E0))[i] = cos(i * 6.283185 / 4096); ((float *)(d + 0x1B66050))[i] = sin(i * 6.283185 / 4096); }
    static const BYTE copy[] = { 0xE9, 0, 0, 0, 0, 0xC3 }; memcpy(d + 0x3140, copy, sizeof copy);     // one call per picture, for the FPS display
    // an island with hills, a lake, a road and a minefield; a file ground.bin (65 x 65 heights and kinds) replaces it
    FILE *f = fopen("ground.bin", "rb");
    for (int x = 0; x < 65; x++)
        for (int z = 0; z < 65; z++) {
            double r = hypot(x - 32, z - 32), lake = hypot(x - 42, z - 24);
            struct { float height; DWORD kind; } point = { 400 * sin(x * .21) * cos(z * .17) + 300 - r * 9, 1 };
            if (r > 29 || lake < 7) point.kind = 4; else if (r > 26 || lake < 9) point.kind = 7;
            else if (abs(x - z + 6) < 2) point.kind = 3; else if (hypot(x - 20, z - 44) < 9) point.kind = 6;
            if (hypot(x - 22, z - 20) < 4) point.kind |= 0x40;
            if (f) fread(&point, 8, 1, f);
            BYTE *p = d + 0x1AFAA38 + (x * 65 + z) * 104; *(float *)p = point.height; p[0x30] = point.kind;
        }
    if (f) fclose(f);
    static const short at[][3] = { { -5000, 0, -4000 }, { -2500, 0, 3500 }, { 6000, 0, 2000 }, { 2000, 0, -7000 }, { 800, 0, 600 }, { -8000, 0, 800 }, { 4000, 0, 7000 } };
    static const DWORD kind[] = { 0, 0, 0, 0, 4, 0x104, 0x304 };
    for (int i = 0; i < 7; i++) {
        memcpy(d + 0x1AB8F20 + i * 8, at[i], 6); *(DWORD *)(d + 0x13E4C0 + i * 4) = kind[i];
        *(DWORD *)(d + 0x1AB8B18 + i * 4) = i < 2 ? 0x4C8CFF : 0xE83C32;
    }
    *(DWORD *)(d + 0x1AB94C0) = 7; *(DWORD *)(d + 0x2C530) = 600;
    body[1] = -5000; body[3] = -4000; pig[0x18 / 4] = (DWORD)body;
    map_dll = d;
}
static void map_tick(void) {
    if (!map_dll) return;
    ((void (__cdecl *)(DWORD))(map_dll + 0x4AE9))(0x0100A0FF); ((void (*)(void))(map_dll + 0x3140))();
}
// ---- menu before a battle, "-menu": two pages at the same addresses as in the game, a picture of 640 x 480 ----
static DWORD *pages, *shade, told[8];       // the game's picture, 32 bit; not static arrays: pad must cover the game's addresses
static void say(const char *text, int a, int b) { fprintf(events, text, a, b); fputc('\n', events); fflush(events); }
#define PAGE(i) (pages + (i) * 0x12)
static void open_page(int i) { P(0x51AAD8) = (DWORD)PAGE(i); P(0x51AADC) = (DWORD)PAGE(i); say("page %d row %d", i, PAGE(i)[3]); }
static int page_index(void) { return (P(0x51AAD8) - P(0x51AAE0)) / 0x48; }
static HRESULT WINAPI fake_blt(void *s, RECT *to, void *from, RECT *part, DWORD flags, DWORD *fx) {
    for (int y = to->top; y < to->bottom; y++) for (int x = to->left; x < to->right; x++) shade[y * 640 + x] = fx[20];
    if (!told[0]++) say("fill %d %d", to->left, to->top);
    return 0;
}
static HRESULT WINAPI fake_format(void *s, DWORD *f) { f[3] = 32; f[4] = 0xFF0000; f[5] = 0xFF00; f[6] = 0xFF; return 0; }
static void *surface_table[33]; static void **surface = surface_table;
static void block(int x0, int y0, int x1, int y1, DWORD c) { for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) shade[y * 640 + x] = c; }
static void __cdecl fake_figure(void) {     // a pedestal and a "pig"
    block(110, 370, 210, 400, 0x806040); block(130, 250, 190, 370, 0x60A040); block(125, 190, 195, 260, 0xF0A0B0);
}
static void __cdecl fake_frame_menu(void) {
    block(0, 0, 640, 480, 0x305070);        // the original background
    ((void (*)(void))0x41847D)();
    BITMAPINFO bi = { { sizeof(BITMAPINFOHEADER), 640, -480, 1, 32, BI_RGB, 0, 0, 0, 0, 0 }, { { 0 } } };
    RECT r; GetClientRect(w, &r); int width = r.bottom * 4 / 3;
    HDC dc = GetDC(w); StretchDIBits(dc, (r.right - width) / 2, 0, width, r.bottom, 0, 0, 640, 480, shade, &bi, DIB_RGB_COLORS, SRCCOPY); ReleaseDC(w, dc);
}
static void __cdecl fake_input(void) {
    static BOOL held[5]; static const int vk[5] = { VK_UP, VK_DOWN, VK_RETURN, VK_BACK, 0 };
    for (int i = 0; i < 4; i++) {
        BOOL down = GetAsyncKeyState(vk[i]) & 0x8000, edge = down && !held[i]; held[i] = down;
        if (!edge) continue;
        DWORD *p = (DWORD *)P(0x51AAD8);
        if (i < 2) { p[3] = (p[3] + p[0] + (i ? 1 : -1)) % p[0]; say("key row %d of %d", p[3], p[0]); }
        else if (i == 2) ((void (__cdecl *)(DWORD))0x4183A7)(P(0x51BA54));
        else ((void (__cdecl *)(void))0x4183BB)();
    }
}
static void __attribute__((thiscall)) fake_moved(DWORD *p, int before, int zero) { say("row %d was %d", p[3], before); }
static void code_name(BYTE *to, const char *s) { for (; *s; s++) *to++ = *s == ' ' ? 1 : *s - 31; *to = 0; }
static void fake_team(void) {
    static const char *const name[8] = { "SIR LLOYD", "006", "ARTI", "HAGGIS", "SISSY", "KONGO", "BEEFY", "SNOUT" };
    BYTE *team = (BYTE *)0x51F128; DWORD old; VirtualProtect((void *)0x51F000, 0x2000, PAGE_EXECUTE_READWRITE, &old);
    ZeroMemory(team, 0x2A8); P(0x51C560) = (DWORD)team; *(BYTE *)0x51C568 = 1; P(0x51ABC4) = 0;
    VirtualProtect((void *)0x4D1000, 0x2000, PAGE_EXECUTE_READWRITE, &old); VirtualProtect((void *)0x51A000, 0x1000, PAGE_EXECUTE_READWRITE, &old); VirtualProtect((void *)0x520000, 0x1000, PAGE_EXECUTE_READWRITE, &old);
    *(short *)(team + 0x50) = 2; team[0x53] = 0; P(0x4D17F0) = 10; for (int i = 0; i < 24; i++) { *(BYTE *)(0x51AAC0 + i) = 1; } *(BYTE *)0x4D2983 = 1;
    code_name(team + 0x270, "FISH");
    for (int i = 0; i < 8; i++) { BYTE *p = team + 0x70 + i * 0x40; p[0] = 1; p[1] = i == 1 ? 2 : i == 3 ? 11 : 0; code_name(p + 0x30, name[i]); }
}
static void __cdecl fake_confirm(DWORD argument) {
    DWORD *p = (DWORD *)P(0x51AAD8); say("confirm page %d row %d", page_index(), p[3]);
    if (argument != 0x1234) say("wrong argument %d %d", argument, 0);
    if (page_index() == 1 && p[3] == 1) open_page(16);
    else if (page_index() == 1) open_page(p[3] == 0 ? 14 : p[3] == 2 ? 2 : 43);
    else if (page_index() == 14) open_page(3);
    else if (page_index() == 3) { static BYTE old_name[] = { 4, 8, 16, 0 }; fake_team(); PAGE(12)[0x14 / 4] = -1; P(0x51AAF8) = (DWORD)old_name; *(BYTE *)0x51AAFC = 0; open_page(18); PAGE(18)[3] = 47; }
    else if (page_index() == 18 && p[3] == 47) open_page(12);
    else if (page_index() == 18) { BYTE *typed = (BYTE *)0x51A810; *(BYTE *)0x51AAFC = 1; typed[0] = p[3] + 34; typed[1] = 0; }
    else if (page_index() == 12 && p[3] >= 2) { *(BYTE *)0x51F128 = p[3] - 2; open_page(19); }
    else if (page_index() == 12) open_page(24);
    else if (page_index() == 19 && p[3] == 0) open_page(25);
    else if (page_index() == 25) open_page(12);
    else if (page_index() == 2 && p[3] == 0) open_page(20);
    else if (page_index() == 16 && p[3] == 4) {
        static BYTE text[] = { 44, 51, 54, 1, 0, 0 }; static short offsets[786]; static struct { DWORD a, b, c; } object;
        object.b = (DWORD)text; object.c = (DWORD)offsets; P(0x51BA54) = (DWORD)&object;
        P(0x51AB8C) = 0; *(BYTE *)0x5207A9 = 0; *(BYTE *)0x51C568 = 2;
        for (int i = 0; i < 10; i++) { P(0x4D2B10 + i * 32) = i < 6 ? 720 + i : 719; P(0x4D2B10 + i * 32 + 0x14) = i != 3; }
        open_page(31);
    }
}
static void __cdecl fake_back(void) { say("back from page %d row %d", page_index(), 0); open_page(page_index() == 19 || page_index() == 24 || page_index() == 25 ? 12 : page_index() == 20 ? 2 : page_index() == 31 ? 16 : 1); }
static int __cdecl fake_loop(int argument) {
    MSG msg;
    for (DWORD t = GetTickCount(); GetTickCount() - t < 60000 && GetFileAttributesA("stop.txt") == INVALID_FILE_ATTRIBUTES; ) {
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) { if (msg.message == WM_SETCURSOR) continue; DispatchMessageA(&msg); }
        SetCursor(NULL);
        ((void (*)(void))0x427648)();
        ((void (*)(void))0x4275F3)();
        Sleep(30);
    }
    return argument + 1;
}
static void jump_to(DWORD at, void *to) { BYTE j[5] = { 0xE9 }; *(DWORD *)(j + 1) = (DWORD)to - at - 5; put(at, j, 5); }
static void call_then_ret(DWORD at, DWORD to) { BYTE c[6] = { 0xE8, 0, 0, 0, 0, 0xC3 }; *(DWORD *)(c + 1) = to - at - 5; put(at, c, 6); }
static int __attribute__((thiscall)) fake_update(DWORD page, int argument) { return 0; }
static void front_setup(DWORD *display) {
    DWORD old; VirtualProtect((void *)0x418000, 0x2000, PAGE_EXECUTE_READWRITE, &old); VirtualProtect((void *)0x427000, 0x7000, PAGE_EXECUTE_READWRITE, &old);
    VirtualProtect((void *)0x42D000, 0x1000, PAGE_EXECUTE_READWRITE, &old);
    call_then_ret(0x4272AA, 0x427380); call_then_ret(0x4275F3, 0x418470); call_then_ret(0x427648, 0x418350); call_then_ret(0x41847D, 0x418C50);
    // confirm takes the caller's argument: push it again, call, drop it
    put(0x4183A7, "\xFF\x74\x24\x04", 4); call_then_ret(0x4183AB, 0x42BB00); put(0x4183B0, "\x59\xC3", 2); call_then_ret(0x4183BB, 0x42D790);
    call_then_ret(0x427756, 0x427770); jump_to(0x427770, fake_update);
    jump_to(0x427380, fake_loop); jump_to(0x418470, fake_frame_menu); jump_to(0x418350, fake_input); jump_to(0x418C50, fake_figure);
    jump_to(0x427C90, fake_moved); jump_to(0x42BB00, fake_confirm); jump_to(0x42D790, fake_back);
    surface_table[5] = (void *)fake_blt; surface_table[21] = (void *)fake_format; display[2] = (DWORD)&surface;
    pages = calloc(52 * 0x12, 4); shade = calloc(640 * 480, 4);
    P(0x51AAE0) = (DWORD)pages; *(BYTE *)0x512E48 = 1; P(0x51BA54) = 0x1234;
    static const int rows[][2] = { { 1, 4 }, { 3, 6 }, { 14, 2 }, { 2, 3 }, { 43, 2 }, { 12, 10 }, { 19, 3 }, { 24, 2 }, { 18, 48 }, { 25, 4 }, { 20, 4 }, { 16, 6 }, { 31, 10 } };
    for (int i = 0; i < 13; i++) { PAGE(rows[i][0])[0] = rows[i][1]; PAGE(rows[i][0])[0x30 / 4] = 1; }
}
// ---- start screen, "-title": the game's title loop draws a picture and three words through the call at 0x45D229 ----
static int title_blits;
static HRESULT WINAPI fake_desc(DWORD *surface, DWORD *d) { d[3] = surface[1]; return 0; }
static int __stdcall fake_title_blit(void *to, void *from, int x, int y, DWORD flags) { title_blits++; return 0; }
static void title_setup(void) {
    DWORD old; BYTE *at = (BYTE *)0x45D215; VirtualProtect((void *)0x45D000, 0x1000, PAGE_EXECUTE_READWRITE, &old);
    for (int i = 0; i < 5; i++) put(0x45D215 + i * 4, "\xFF\x74\x24\x14", 4);     // push the five arguments again
    at = (BYTE *)0x45D229; at[0] = 0xE8; *(DWORD *)(at + 1) = (DWORD)fake_title_blit - 0x45D22E;
    put(0x45D22E, "\xC2\x14\x00", 3);                                           // ret 20
}
static void title_loop(void) {
    static void *table[32]; static DWORD picture[2], word[2]; MSG msg;
    table[22] = (void *)fake_desc; picture[0] = word[0] = (DWORD)table; picture[1] = 640; word[1] = 64;
    BOOL (WINAPI *draw)(void *, void *, int, int, DWORD) = (void *)0x45D215;
    SetWindowPos(w, HWND_TOP, 0, 0, 1280, 720, 0); SetForegroundWindow(w);
    for (DWORD t = GetTickCount(); GetTickCount() - t < 9000;) {
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
        HDC dc = GetDC(w); RECT all = { 0, 0, 1280, 720 }; FillRect(dc, &all, GetStockObject(WHITE_BRUSH)); ReleaseDC(w, dc);
        if (GetTickCount() - t < 6000) { draw(NULL, picture, 0, 0, 0); for (int i = 0; i < 3; i++) draw(NULL, word, i * 80, 400, 0); }
        Sleep(20);
    }
    FILE *f = fopen("title.txt", "w"); fprintf(f, "passed on %d\n", title_blits); fclose(f);
}
int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show) {
    static DWORD display[16], set[0x200]; static BYTE modes[4 * 0x7C]; DWORD old; int r = -99;
    static const BYTE code[6] = { 0xFF, 0x15, 0x38, 0x02, 0x55, 0x00 };
    static const int m[4][3] = { { 640, 480, 16 }, { 1920, 1080, 16 }, { 1280, 720, 16 }, { 800, 600, 32 } };
    if ((DWORD)pad > 0x481000 || (DWORD)pad + PADN < 0x552000) return 99;
    for (int i = 0; i < 4; i++) { P(modes + i * 0x7C + 0xC) = m[i][0]; P(modes + i * 0x7C + 8) = m[i][1]; P(modes + i * 0x7C + 0x54) = m[i][2]; }
    display[5] = (DWORD)modes; display[6] = 4; P(0x51C1F4) = (DWORD)display; P(0x520668) = (DWORD)set;
    memcpy((void *)0x4812A9, code, 6);
    menu_setup(); battle_setup(); pause_setup(); gauges_setup();
    if (strstr(cmd, "-map") && !strstr(cmd, "-late")) map_setup();
    if (strstr(cmd, "-menu")) front_setup(display);
    if (strstr(cmd, "-title")) title_setup();
    HMODULE h = LoadLibraryA("FrontschweinCore.asi");
    BYTE *site = (BYTE *)0x4812A9;
    // a patched call is executed; the missing dialog template makes the original dialog return -1
    if (site[0] == 0xE8 && site[5] == 0x90) r = ((dlg_t)(0x4812AE + P(site + 1)))(inst, "LauncherBox", NULL, NULL, 0);
    // like dgVoodoo2: a small centred window grows past the size of the screen without moving
    WNDCLASSA wc = { 0 }; wc.lpfnWndProc = window; wc.hInstance = inst; wc.lpszClassName = "PigsWClass"; RegisterClassA(&wc);
    w = CreateWindowExA(0, "PigsWClass", "Ersatzspiel", WS_POPUP | WS_VISIBLE, 952, 460, 640, 480, NULL, NULL, inst, NULL);
    RECT rc[2]; MSG msg;
    if (strstr(cmd, "-title")) { title_loop(); return 0; }
    if (strstr(cmd, "-gauges")) {
        SetWindowPos(w, NULL, 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), SWP_NOZORDER);
        gauges_scenes(); return 0;
    }
    if (strstr(cmd, "-menu")) {
        events = fopen("events.txt", "w"); SetForegroundWindow(w);
        SetWindowPos(w, NULL, 0, 0, 1280, 720, SWP_NOZORDER);
        open_page(1);
        say("loop returned %d %d", ((int (__cdecl *)(int))0x4272AA)(41), 0);
        Sleep(1500); fclose(events);
        return 0;
    }
    if (strstr(cmd, "-mouse")) {
        events = fopen("events.txt", "w"); SetForegroundWindow(w);
        SetWindowPos(w, NULL, 0, 0, 1280, 720, SWP_NOZORDER);
        for (DWORD t = GetTickCount(), end = t + 60000; GetTickCount() < end && !(GetFileAttributesA("stop.txt") != INVALID_FILE_ATTRIBUTES); ) {
            while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) { if (msg.message == WM_SETCURSOR) continue; DispatchMessageA(&msg); }
            // like the game: the renderer comes after the window
            if (!map_dll && strstr(cmd, "-late") && GetTickCount() - t > 3000) map_setup();
            SetCursor(NULL); battle_tick(); ((void (*)(void))0x44E56A)(); map_tick();
            if (game_obj[0x510 / 4] == 8) ((void (*)(void))0x45BED0)();
            Sleep(40);
        }
        ((void (*)(void))0x431280)();
        if (map_dll) fprintf(events, "original map drawn %lu times\n", map_originals);
        fprintf(events, "text=[%s] original pause menu drawn %lu times\n", said, drawn_original); fclose(events);
        return 0;
    }
    for (int i = 0; i < 2; i++) {
        for (int t = 0; t < 60; t++) { while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg); Sleep(20); }
        GetWindowRect(w, &rc[i]);
        if (!i) SetWindowPos(w, NULL, 0, 0, GetSystemMetrics(SM_CXSCREEN) + 6, GetSystemMetrics(SM_CYSCREEN) + 29, SWP_NOMOVE | SWP_NOZORDER);
    }
    ShowWindow(w, SW_MINIMIZE);     // like a fullscreen game that loses the focus
    int iconic = IsIconic(w);
    // twice: the second time another procedure was put on top, as dgVoodoo2 does
    for (int i = 0; i < 2; i++) {
        SendMessageA(w, WM_ACTIVATEAPP, 0, 0); SendMessageA(w, WM_KILLFOCUS, 0, 0); SendMessageA(w, WM_NULL, 0, 0);
        if (!i) game_proc = (WNDPROC)SetWindowLongA(w, GWL_WNDPROC, (LONG)wrapper);
        for (int t = 0; t < 30; t++) { while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg); Sleep(20); }
    }
    char dir[300]; GetCurrentDirectoryA(300, dir);
    FILE *f = fopen("started.txt", "w");
    fprintf(f, "dir=%s plugin=%d result=%d %lux%lu detail=%lu adapter=%lu window=%ld,%ld then %ld,%ld %ldx%ld minimized=%d heard=%d\n", dir, h != NULL, r,
            set[0x4F0 / 4], set[0x4F4 / 4], set[0x48C / 4], set[0x4EC / 4],
            rc[0].left, rc[0].top, rc[1].left, rc[1].top, rc[1].right - rc[1].left, rc[1].bottom - rc[1].top, iconic, heard);
    fclose(f);
    // pictures at a known rate through the same address as in the game's _d3d.dll (dummy from fakegame.py)
    BYTE *d3d = (BYTE *)LoadLibraryA("_d3d.dll");
    if (d3d) {
        d3d += 0x3140; VirtualProtect(d3d, 5, PAGE_EXECUTE_READWRITE, &old);
        d3d[0] = 0xE9; *(DWORD *)(d3d + 1) = (DWORD)present - (DWORD)d3d - 5;
        int ms = strstr(cmd, "-fast") ? 6 : 25;
        DWORD menu_start = GetTickCount();
        for (DWORD t = GetTickCount(); GetTickCount() - t < (strstr(cmd, "-quick") ? 6000 : 25000);) {
            while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
            menu_frame(GetTickCount() - menu_start); ((int (__cdecl *)(HWND))d3d)(w); Sleep(ms + (presented % 90 < 4));
        }
        f = fopen("started.txt", "a"); fprintf(f, "presented=%d argument %s\n", presented, bad ? "wrong" : "ok"); fprintf(f, "menu: original drew open %lu closed %lu, closing calls %lu\n", menu_seen[0], menu_seen[1], menu_seen[2]); fclose(f);
    }
    if (strstr(cmd, "-crash")) *(volatile int *)0x1234 = 1;
    return 0;
}
