// Maps of the campaign in battles of several players. The menu (menu.c) starts an ordinary battle on a level of the game
// and sets campaign_chosen; when the game then opens the files of that level, it gets those of the campaign's map (remake.c
// has the hook). A campaign map has only the pigs of its mission, so the game would not know where to put the teams: the
// file of the things (.POG) is copied into the folder for passing files with 20 starting places in place of those pigs.
// The player's files stay as they are.
//
// .POG: WORD count, then 94 bytes for each thing: name 16, second name 16, place x/y/z (WORD each, from byte 32), number
// (38), angles (40..45), then further values. A starting place of a battle of several players is a "GR_ME" whose WORD at 58
// is 0x3F | 0x100 << team, with 1 at 88 (as in the multiplayer maps of the game).
#include "hud.h"
#include "campaign.h"

#define U32(a) (*(volatile DWORD *)(a))
#define TEAMS  0x5206F0                 // 1: the campaign
#define RECORD 94
#define PLACES 5                        // for each team

typedef struct { short x, y, z; } PLACE;
// y: 160 above the ground.
// Estu: teams A and B have the three starts of the mission's own two sides, the rest is spread over land.
static const PLACE estu[4][PLACES] = {
    { { 7424, 640, -8000 }, { -4864, 480, -10496 }, { 6400, 632, 2880 }, { -10496, 1632, 11008 }, { 256, 544, 12544 } },
    { { 11392, 1624, -10944 }, { 6912, 1044, -11584 }, { 11264, 1824, -6208 }, { -8448, 320, 6912 }, { 4352, 976, 12032 } },
    { { 10496, 656, 12544 }, { 1280, 464, -9472 }, { -9984, 1968, 2816 }, { 1792, 768, 768 }, { 1792, 672, 7424 } },
    { { -13056, 320, -8960 }, { 11520, 480, 7424 }, { -4864, 288, 9472 }, { -2816, 400, 1280 }, { -5888, 288, 3840 } } };
// The last mission: a corner of the map for each team, opposite ones for two
static const PLACE final[4][PLACES] = {
    { { -8192, 1616, 9088 }, { -11520, 2880, 11008 }, { -5376, 1472, 10496 }, { -9984, 2736, 11520 }, { -11520, 2896, 9984 } },
    { { 8704, 1584, -8832 }, { 4352, 1344, -10496 }, { 10496, 1344, -5376 }, { 11520, 2768, -10496 }, { 10496, 2800, -11520 } },
    { { 9920, 1520, 8320 }, { 10944, 2464, 11264 }, { 6912, 1584, 11008 }, { 11008, 1440, 6400 }, { 10496, 1536, 7424 } },
    { { -7808, 1642, -9024 }, { -10944, 2787, -10816 }, { -9984, 1360, -5376 }, { -11520, 2880, -11520 }, { -8448, 1584, -8448 } } };

const CAMPAIGN_MAP campaign_maps[] = { { "ESTU", L"ESTU" }, { "FINAL", L"FINAL" } };
static const PLACE (*const places[])[PLACES] = { estu, final };
const int campaign_count = sizeof campaign_maps / sizeof *campaign_maps;
int campaign_chosen = -1;

static void put(BYTE *at, int v) { at[0] = (BYTE)v; at[1] = (BYTE)(v >> 8); }
// the pigs of a mission are named by their class: GR_ME, AC_ME, HV_ME and so on
static BOOL is_pig(const BYTE *record) { return record[0] && record[1] && same(record + 2, (const BYTE *)"_ME", 4); }
static BOOL is_grunt(const BYTE *record) { return same(record, (const BYTE *)"GR_ME", 6); }

static BOOL with_places(const char *from, const char *to, const PLACE (*team)[PLACES], CAMPAIGN_OPEN open_file) {
    static BYTE file[2 + 600 * RECORD + 2], made[2 + 640 * RECORD + 2];
    HANDLE f = open_file(from, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); DWORD got = 0;
    if (f == INVALID_HANDLE_VALUE) return FALSE;
    BOOL read = ReadFile(f, file, sizeof file, &got, NULL);
    CloseHandle(f);
    int n = got >= 2 ? file[0] | file[1] << 8 : 0, count = 0;
    // the game's files end with two further bytes of zero after the last thing
    if (!read || !n || n > 600 || got < 2u + n * RECORD || got > 4u + n * RECORD) return FALSE;
    const BYTE *pig = NULL;
    for (int k = 0; k < n; k++) {
        const BYTE *r = file + 2 + k * RECORD;
        if (is_pig(r)) { if (!pig && is_grunt(r)) pig = r; continue; }
        for (int i = 0; i < RECORD; i++) made[2 + count * RECORD + i] = r[i];
        put(made + 2 + count * RECORD + 38, count + 1); count++;
    }
    if (!pig) return FALSE;
    for (int p = 0; p < PLACES; p++) for (int t = 0; t < 4; t++) {
        BYTE *r = made + 2 + count * RECORD;
        for (int i = 0; i < RECORD; i++) r[i] = pig[i];
        put(r + 32, team[t][p].x); put(r + 34, team[t][p].y); put(r + 36, team[t][p].z); put(r + 38, count + 1);
        put(r + 40, 0); put(r + 42, 0); put(r + 44, 0);
        put(r + 58, 0x3F | 0x100 << t); put(r + 88, 1);
        count++;
    }
    put(made, count);
    DWORD size = 2 + count * RECORD, tail = got - 2 - n * RECORD;
    for (DWORD i = 0; i < tail; i++) made[size++] = file[2 + n * RECORD + i];
    f = open_file(to, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return FALSE;
    BOOL ok = WriteFile(f, made, size, &got, NULL) && got == size;
    CloseHandle(f);
    return ok;
}

const char *campaign_path(const char *path, char *other, CAMPAIGN_OPEN open_file) {
    if (campaign_chosen < 0 || U32(TEAMS) == 1) return NULL;
    int n = lstrlenA(path), name = n;
    while (name && path[name - 1] != '\\' && path[name - 1] != '/') name--;
    if (name < 5 || n < 5 || n > MAX_PATH - 24 || path[n - 4] != '.') return NULL;
    if (lstrcmpiA(path + n - 3, "PMG") && lstrcmpiA(path + n - 3, "POG") && lstrcmpiA(path + n - 3, "PTG") &&
        lstrcmpiA(path + n - 3, "MAD") && lstrcmpiA(path + n - 3, "MTD")) return NULL;
    char folder[6];                     // only the maps
    lstrcpynA(folder, path + name - 5, 5);
    if (lstrcmpiA(folder, "Maps")) return NULL;
    lstrcpynA(other, path, name + 1);
    lstrcatA(other, campaign_maps[campaign_chosen].file); lstrcatA(other, path + n - 4);
    if (GetFileAttributesA(other) == INVALID_FILE_ATTRIBUTES) { note("Kampagnenkarte: Datei fehlt, die Karte des Spiels bleibt"); return NULL; }
    if (!lstrcmpiA(path + n - 3, "POG")) {
        char made[MAX_PATH]; DWORD room = GetTempPathA(MAX_PATH - 40, made);
        if (room && room < MAX_PATH - 40) {
            lstrcatA(made, "FrontschweinCore-Kampagne.POG");
            if (with_places(other, made, places[campaign_chosen], open_file)) { lstrcpyA(other, made); note("Kampagnenkarte: Startplaetze gesetzt"); }
            else note("Kampagnenkarte: Startplaetze nicht gesetzt");
        }
    }
    return other;
}
