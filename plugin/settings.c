// Sizes of the new HUD and what of it is shown. Set in the launcher and, during a battle, next to the pause menu; both use
// FrontschweinCore.ini in the game's folder, section [Start].
#include "hud.h"

static char ini[MAX_PATH + 32];
static volatile LONG value[SETTINGS_COUNT];
static const char *const key[SETTINGS_COUNT] = { "HudGroesse", "KartenGroesse", "FpsGroesse", "BalkenGroesse", "NeuesHud", "NeueKarte", "FpsAnzeige", "NeuerBalken", "ZeitWarnung", "LetzterSchuss", "NeuesVisier", "Sprint", "MusikLautstaerke" };

static int size_of(int v) { return v < 50 ? 50 : v > 150 ? 150 : v; }

int setting(int which) { return value[which]; }

void change_setting(int which, int to) {
    char v[12];
    to = which <= SIZE_BAR ? size_of(to) : which == SIZE_MUSIC ? (to < 0 ? 0 : to > 100 ? 100 : to) : to != 0;
    if (InterlockedExchange(&value[which], to) == to) return;
    wsprintfA(v, "%d", to);
    if (ini[0]) WritePrivateProfileStringA("Start", key[which], v, ini);
}

// Before anything that draws is started
void load_settings(HMODULE self) {
    char v[8]; DWORD n = GetModuleFileNameA(self, ini, MAX_PATH); int hud = 0;
    while (n && ini[n - 1] != '\\') n--;
    lstrcpyA(ini + n, "FrontschweinCore.ini");
    n = GetEnvironmentVariableA("FC_SCALE", v, sizeof v);
    for (DWORD i = 0; n < sizeof v && i < n && v[i] >= '0' && v[i] <= '9'; i++) hud = hud * 10 + v[i] - '0';
    value[SIZE_HUD] = hud >= 50 && hud <= 150 ? hud : 100;
    value[SIZE_MAP] = size_of(GetPrivateProfileIntA("Start", key[SIZE_MAP], 100, ini));
    value[SIZE_FPS] = size_of(GetPrivateProfileIntA("Start", key[SIZE_FPS], value[SIZE_HUD], ini));    // until now it followed the HUD
    value[SIZE_BAR] = size_of(GetPrivateProfileIntA("Start", key[SIZE_BAR], 100, ini));
    for (int i = SHOW_HUD; i < SETTINGS_COUNT; i++) value[i] = GetPrivateProfileIntA("Start", key[i], 1, ini) != 0;
    int music = GetPrivateProfileIntA("Start", key[SIZE_MUSIC], 100, ini);
    value[SIZE_MUSIC] = music < 0 || music > 100 ? 100 : music;
}

int hud_scale(void) { return value[SIZE_HUD]; }
