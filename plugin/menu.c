// The main menu and the choice of the team in the look of FrontschweinCore, started by FC_MENU=1. A test for two pages of
// the menu before a battle: the game keeps its pages, rows and keys; a window above the game shows them, and a mouse is
// added. The pig of the team page is still drawn by the game: the window leaves a hole there, and the game's picture is
// filled with the colour of the window behind the pig. If anything is missing, the original menu appears.
#include "hud.h"
#include "draw.h"
#include "newclass.h"
#include "debug.h"
#include "skin.h"
#include "campaign.h"
#include "remake.h"

#define U32(a) (*(volatile DWORD *)(a))
#define U8(a)  (*(volatile BYTE *)(a))
#define PAGE_ACTIVE 0x51AAD8        // the page that takes the keys
#define PAGES       0x51AAE0        // 52 pages of 0x48 bytes: +0 rows, +0x0C chosen row, +0x30 = 1 faded in
#define STILL       0x512E48        // 1 while no animation runs
#define SCREEN      0x51C1F4        // -> +8 the surface the menu is drawn into, 640 x 480
#define ROW_CHANGED 0x427C90        // thiscall(page, row before, 0)
#define CONFIRM     0x42BB00        // cdecl(U32(CONFIRM_ARG))
#define CONFIRM_ARG 0x51BA54
#define BACK        0x42D790        // cdecl
#define LOOP        0x427380        // the whole menu, cdecl(argument)
#define LOOP_CALL   0x4272AA
#define FRAME_CALL  0x4275F3        // once per picture, thiscall 0x418470
#define INPUT_CALL  0x427648        // once per picture, cdecl 0x418350
#define ENTER_CALL  0x4183AB        // the keys of the menu call CONFIRM here
#define BACK_CALL   0x4183BB        // and BACK here
#define FIGURE_CALL 0x41847D        // draws pedestal and pig, 0x418C50
enum { GIVE_UP_NET = 0, MAIN = 1, OPTIONS = 2, TEAMS = 3, SQUAD = 12, SINGLE = 14, NAME_CODE = 11, NAME_PIG = 13, NAME_TEAMS = 15, NAME_TEAM = 18, PIG = 19, CAREER = 25, GIVE_UP = 24, PIG_MANY = 32, SQUAD_MANY = 34, TRAIN = 39, QUIT = 43 };
#define TEAM        0x51C560        // -> the team of the squad page: +0x270 name, +0x70 8 pigs of 0x40 bytes (+0 there, +1 class, +0x30 name)
#define FIRST_TEAM  0x51F128
#define TEAM_SIZE   0x2A8
#define ONE_PLAYER  0x51C568        // byte, with U32(0x51ABC4) == 0: the classes of the career
// The squad: the rows of the actions, then one row per pig
static int first_pig(int page) { return page == SQUAD ? 2 : 4; }
static BOOL all_ranks;    // multiplayer: every rank of the campaign
static BOOL debug_menu;   // FrontschweinCore.ini [Start] DebugKampf=1: the main menu has the line DEBUG-KAMPF
static BOOL sturm;        // and the Sturmkeiler, between the surgeon and the hero
static BOOL is_squad(int page) { return page == SQUAD || page == SQUAD_MANY; }
// The dialog of one pig lies above its squad page: both are shown as one
static int squad_of(int page) { return page == PIG || page == CAREER ? SQUAD : page == PIG_MANY ? SQUAD_MANY : page; }
// The pages of options and of the multiplayer setup: one line under the other, many with a value that left and right change.
// The names are those of the game (fetext 59 to 160, 276 to 360), the values are read from where the game keeps them.
enum { MANY = 16, SETUP = 17, AUDIO = 20, LEVELS = 28, GENERATE = 29, CONTROLS = 41, CUSTOM = 46, LEVEL_LIST = 31 };
typedef struct { int page, rows, valued; const WCHAR *title, *title_en, *label[12], *label_en[12]; } FORM;     // valued: a bit for each row with a value
static const FORM forms[] = {
    { AUDIO, 4, 0x00F, L"LAUTSTÄRKE", L"VOLUME CONTROL", { L"MODUS", L"MASTER", L"EFFEKTE", L"SPRACHE" }, { L"MODE", L"MASTER", L"SFX", L"VOICES" } },
    { CONTROLS, 12, 0xFFF, L"STEUERUNG", L"CONTROLS",
      { L"VOR", L"ZURÜCK", L"LINKS", L"RECHTS", L"BESTÄT. / ABBRUCH", L"FEUER / AUSWAHL", L"SPRUNG", L"WAFFENMENÜ", L"ZIELEN / SCHAUEN", L"TIEFER", L"HÖHER", L"PAUSE" },
      { L"FORWARD", L"BACK", L"LEFT", L"RIGHT", L"CONFIRM / CANCEL", L"FIRE / SELECT", L"JUMP", L"WEAPONS", L"AIM / LOOK", L"LOWER", L"HIGHER", L"PAUSE" } },
    { MANY, 6, 0x00F, L"MEHRERE SPIELER", L"MULTIPLAYER", { L"TEAM A", L"TEAM B", L"TEAM C", L"TEAM D", L"FERTIG", L"NETZWERK" }, { L"TEAM A", L"TEAM B", L"TEAM C", L"TEAM D", L"DONE", L"NETWORK" } },
    { LEVELS, 6, 0, L"LEVELAUSWAHL", L"LEVEL SELECT",
      { L"TEAM FRISCHLING", L"TEAM EXPERTE", L"TEAM METZGER", L"SCHLACHT", L"ERZEUGEN", L"LEVEL EINRICHTEN" },
      { L"TEAM NOVICE", L"TEAM EXPERT", L"TEAM STRATEGY", L"DEATH MATCH", L"GENERATE", L"LEVEL SETUP" } },
    { GENERATE, 6, 0, L"ERZEUGEN", L"GENERATE",
      { L"TEAM-EIGENBAU", L"TEAM-ZUFALL", L"TEAM-CODE", L"SCHLACHT-EIGENBAU", L"SCHLACHT-ZUFALL", L"SCHLACHT-CODE" },
      { L"TEAM CUSTOM", L"TEAM RANDOM", L"TEAM CODE", L"DEATH MATCH CUSTOM", L"DEATH MATCH RANDOM", L"DEATH MATCH CODE" } },
    { CUSTOM, 9, 0x0FF, L"EIGENBAU", L"CUSTOM LEVEL",
      { L"LANDMASSE", L"THEMA", L"MINEN", L"HÖHE", L"FAHRZEUGE", L"GESPIEGELT", L"HIMMEL", L"KISTEN", L"ERZEUGEN" },
      { L"LAND MASS", L"THEME", L"MINES", L"HEIGHT", L"VEHICLES", L"MIRRORED", L"SKY", L"CRATES", L"GENERATE" } },
    { SETUP, 6, 0x03F, L"LEVEL EINRICHTEN", L"LEVEL SETUP",
      { L"SCHWEINE", L"ZEIT PRO ZUG", L"SCHLACHT-LIMIT", L"GESUNDHEIT", L"SUDDEN DEATH", L"SCHWEIN WÄHLEN" },
      { L"PIGS", L"TURN TIME", L"BATTLE LIMIT", L"HEALTH", L"SUDDEN DEATH", L"CHOOSE PIG" } },
    { LEVEL_LIST, 10, 0, L"LEVEL WÄHLEN", L"CHOOSE A LEVEL", { 0 }, { 0 } } };     // the names are the game's
static const FORM *form_of(int page) { for (int i = 0; i < (int)(sizeof forms / sizeof *forms); i++) if (forms[i].page == page) return forms + i; return NULL; }
// Typing a name: 45 characters, then delete (45), space (46) and OK (47)
static BOOL is_name(int page) { return page == NAME_CODE || page == NAME_PIG || page == NAME_TEAM || page == NAME_TEAMS; }
static BOOL has_figure(int page) { return page == TEAMS || is_squad(squad_of(page)); }
// The pages that are lists of a few choices: rows as the game has them, and their names
static const struct { int page, rows; const WCHAR *title, *title_en, *name[4], *name_en[4], *question, *question_en; } list[] = {
    { MAIN, 4, L"HAUPTMENÜ", L"MAIN MENU", { L"KAMPAGNE", L"MEHRERE SPIELER", L"OPTIONEN", L"PROGRAMM BEENDEN" }, { L"CAMPAIGN", L"MULTIPLAYER", L"OPTIONS", L"QUIT GAME" }, NULL, NULL },
    { SINGLE, 2, L"KAMPAGNE", L"CAMPAIGN", { L"NEUES SPIEL", L"SPIEL LADEN" }, { L"NEW GAME", L"LOAD GAME" }, NULL, NULL },
    { OPTIONS, 3, L"OPTIONEN", L"OPTIONS", { L"AUDIO", L"STEUERUNG", L"CREDITS" }, { L"AUDIO", L"CONTROLS", L"CREDITS" }, NULL, NULL },
    { QUIT, 2, L"BEENDEN", L"QUIT", { L"JA", L"NEIN" }, { L"YES", L"NO" }, L"Programm wirklich beenden?", L"Really quit the game?" },
    { GIVE_UP, 2, L"AUFGEBEN", L"GIVE UP", { L"JA", L"NEIN" }, { L"YES", L"NO" }, L"Wirklich aufgeben?", L"Really give up?" },
    { GIVE_UP_NET, 2, L"AUFGEBEN", L"GIVE UP", { L"JA", L"NEIN" }, { L"YES", L"NO" }, L"Willst du wirklich aufgeben?", L"Do you really want to give up?" },
    { TRAIN, 2, L"TRAINIEREN", L"TRAINING", { L"JA", L"NEIN" }, { L"YES", L"NO" }, L"Trainieren?", L"Training?" } };
#define LISTS (int)(sizeof list / sizeof *list)
static int list_of(int page) { for (int i = 0; i < LISTS; i++) if (list[i].page == page) return i; return -1; }
static int items(int page) { int i = list_of(page); const FORM *f = form_of(page); return f ? f->rows : is_name(page) ? 48 : page == SQUAD ? 10 : page == SQUAD_MANY ? 9 : page == PIG ? 3 : page == CAREER ? 4 : page == PIG_MANY ? 2 : i < 0 ? 6 : list[i].rows; }
#define PANEL 0x211021              // exists exactly in 16 bit colour

// page 0: nothing of ours. The rest is only used by the squad.
// The table after a multiplayer battle is not a page of the menu: a screen with its own loop, shown here as page RESULT
enum { RESULT = 100 };
typedef struct { int teams, winner, best, button, net, hover, death; int cooked[4], own[4], won[4], bonus[4], total[4], kind[4], nation[4];
                 WCHAR name[4][24], pig[24], title[24]; } TABLE;
typedef struct { TABLE res; int camp, count, line[8]; int beta, page, row, pig, career, points, cost, mission, swapping, figure, waiting; WCHAR value[12][20]; WCHAR team[24]; struct { int there, job; WCHAR name[24]; } pigs[8]; } SHOWN;

static CRITICAL_SECTION lock;
// "no page" is -1: page 0 is a real one, the question whether to give up a multiplayer game
enum { NONE = -1 };
static SHOWN shown = { .page = NONE };      // guarded by lock
static struct { float x, y, s; int page; } place;   // guarded by lock: the layout on the screen; s = 0: not shown
static volatile DWORD last_call;
static volatile LONG ready, current = NONE;                // the window can show it / page that is shown
static HANDLE changed;
static volatile LONG hover = -1;                     // item under the pointer that is not chosen (squad)
static int holes[2][4] = { { 60, 150, 260, 420 }, { 246, 125, 394, 308 } }, stretched;     // the pig in the game's 640 x 480, for the teams
                                                                // and the squad; FrontschweinCore.ini [Menue]

static const int result_hole[4] = { 545, 278, 628, 418 };
#define RESULT_PIG_X 610             // where that pig stands, in the units of the game's figure call

// "Sturmkeiler Gameplay Beta": a further line on the level page, there for two players and one computer. It starts a
// battle with fixed teams on a fixed map: the mod walks through the game's own pages and confirms each of them. The five
// pigs of each team are set when the battle loads (newclass.c).
#define KINDS       0x520784        // for each of four teams: 0 player, 1 computer, else not there
#define LEVEL_TABLE 0x4D2B10        // five kinds of ten levels of 32 bytes, +0 the number of the name
#define RIDGE_NAME  730             // fetext: "SCHWEINERUECKEN" and its name in other languages
// "Debug-Kampf", a further line on the main menu (only with DebugKampf=1 in the ini): two players (Grunzkovski and Eisbeine) on Schweineruecken, five fixed
// pigs each, no time limit for a turn (debug.c). The walk starts on the main menu and also sets who plays.
static struct { int running, acted, acts, wait, page; DWORD since; } test;
static struct { int at, row, shown, page; } extra; // the chosen line including ours; the game's row; the page is open
static BOOL beta_fits(void) {
    int people = 0, computers = 0, others = 0;
    for (int i = 0; i < 4; i++) { DWORD kind = U32(KINDS + 4 * i); if (kind == 0) people++; else if (kind == 1) computers++; else others++; }
    return sturm && people == 2 && computers == 1;
}
// The lines of a page that has lines of ours: the game's row of each, or one of ours. Returns their number, 0 for a page as
// the game has it.
enum { LINE_TEST = -1, LINE_CAMPAIGN = -2 };
static int lines_of(int page, int *line) {
    int n = 0;
    if (page == MAIN && debug_menu && sturm && all_ranks) { for (int i = 0; i < 4; i++) line[n++] = i; line[n++] = LINE_TEST; }
    else if (page == LEVELS) {
        BOOL net = U32(0x51ABC4) != 0 || U32(0x51ABC8) != 0;        // the others would not have the map
        for (int i = 0; i < 6; i++) { if (i == 4 && !net) line[n++] = LINE_CAMPAIGN; line[n++] = i; }    // above "generate"
        if (beta_fits()) line[n++] = LINE_TEST;
        if (n == 6) n = 0;
    }
    return n;
}
// The list of the campaign's maps is the game's list of a level kind under another name: the game stays on one of its own
// levels, and its files are swapped when the battle loads (campaign.c).
static struct { int state, map, row; DWORD since; } camp;      // state: 0 off, 1 the list is being opened, 2 chosen there
static void end_campaign(void) { camp.state = 0; campaign_chosen = -1; }
static void choose(DWORD page, int row);
// Up and down move the game's cursor: the step is taken over for our list, and the cursor goes back to its level
static void camp_follow(DWORD page) {
    int row = U32(page + 0xC), rows = U32(page);
    if (row == camp.row || rows < 2 || row < 0 || row >= rows) return;
    int step = (row - camp.row + rows) % rows <= rows / 2 ? 1 : -1;
    camp.map = (camp.map + campaign_count + step) % campaign_count; campaign_chosen = camp.map;
    choose(page, camp.row);
}
// a level of the game that is there for this number of teams
static int host_row(void) {
    DWORD kind = U32(0x51AB8C), teams = U8(0x51C568);
    for (int i = 0; kind < 4 && i < 10; i++) {
        DWORD entry = LEVEL_TABLE + kind * 320 + i * 32, name = U32(entry);
        if (name == 719 || name >= 786 || name == RIDGE_NAME) continue;
        if (teams >= 2 && teams <= 4 && !U32(entry + 0x14 + 4 * (teams - 2))) continue;
        return i;
    }
    return 0;
}
static int page_index(DWORD p) {
    DWORD base = U32(PAGES);
    return p && base && p >= base && p - base < 52 * 0x48 && (p - base) % 0x48 == 0 ? (int)((p - base) / 0x48) : NONE;
}

// ---- in the game's thread ----
static void decode(const BYTE *from, WCHAR *to) {
    int i = 0;
    for (; i < 23 && from[i]; i++) {
        BYTE c = from[i];
        to[i] = c == 1 ? L' ' : c <= 0x3B ? c + 31 : c == 0x54 ? L'Ä' : c == 0x63 ? L'Ö' : c == 0x67 ? L'Ü' : L'?';
    }
    to[i] = 0;
}
static BOOL read_squad(SHOWN *now) {
    static int pig;                 // the last one that was chosen stays while an action is chosen
    DWORD team = U32(TEAM);
    if (team < FIRST_TEAM || team >= FIRST_TEAM + 8 * TEAM_SIZE || (team - FIRST_TEAM) % TEAM_SIZE) return FALSE;
    int squad = squad_of(now->page), row = now->row - first_pig(squad);
    if (squad != now->page) pig = U8(team);          // the dialog: the pig it is about
    else if (row >= 0) pig = row;
    now->pig = pig >= 0 && pig < items(squad) - first_pig(squad) ? pig : 0;
    now->points = *(volatile short *)(team + 0x50);
    DWORD job = U8(team + 0x70 + now->pig * 0x40 + 1);
    if (job < 64) now->cost = U8(0x4D2981 + 2 * U8(0x51AAC0 + job));
    DWORD mission = U8(team + 0x53);
    now->mission = mission < 64 ? (int)U32(0x4D17F0 + 4 * mission) : -1;
    now->swapping = squad == SQUAD && (int)U32(U32(PAGES) + SQUAD * 0x48 + 0x14) != -1;
    now->career = U8(ONE_PLAYER) == 1 && U32(0x51ABC4) == 0;
    decode((const BYTE *)(team + 0x270), now->team);
    for (int i = 0; i < 8; i++) {
        const BYTE *p = (const BYTE *)(team + 0x70 + i * 0x40);
        now->pigs[i].there = p[0] != 0; now->pigs[i].job = !now->career && sturm && sturm_is(p) ? STURM : p[1];
        decode(p + 0x30, now->pigs[i].name);
    }
    return TRUE;
}
static const WCHAR *pick(const WCHAR *const *de, const WCHAR *const *en, DWORD i, DWORD n) { return i < n ? (english ? en : de)[i] : L""; }
static void read_form(SHOWN *now) {
    WCHAR (*v)[20] = now->value;
    static const WCHAR *const off_de[] = { L"AUS", L"AN" }, *const off_en[] = { L"OFF", L"ON" };
    static const WCHAR *const few_de[] = { L"KEINE", L"WENIGE", L"VIELE" }, *const few_en[] = { L"NONE", L"FEW", L"MANY" };
    if (now->page == AUDIO) {
        static const WCHAR *const mode[] = { L"MONO", L"STEREO", L"SURROUND" };
        DWORD team = U32(TEAM);
        if (team < FIRST_TEAM || team >= FIRST_TEAM + 8 * TEAM_SIZE) return;
        lstrcpyW(v[0], pick(mode, mode, U8(team + 0x0C), 3));
        wsprintfW(v[1], L"%u", U8(team + 9)); wsprintfW(v[2], L"%u", U8(team + 8));
        lstrcpyW(v[3], pick(off_de, off_en, U8(team + 0x0A), 2));
    } else if (now->page == MANY) {
        int people = 0, computers = 0;
        for (int i = 0; i < 4; i++) {
            DWORD kind = U32(0x520784 + 4 * i);
            if (kind == 0) wsprintfW(v[i], TR(L"SPIELER %d", L"PLAYER %d"), ++people);
            else if (kind == 1) wsprintfW(v[i], L"CPU %d", ++computers);
            else lstrcpyW(v[i], TR(L"AUS", L"OFF"));
        }
    } else if (now->page == CUSTOM) {
        static const WCHAR *const land_de[] = { L"WENIG", L"VIEL", L"ALLES" }, *const land_en[] = { L"LITTLE", L"LOTS", L"ALL" };
        static const WCHAR *const theme_de[] = { L"SCHNEE", L"WÜSTE", L"HEIDE", L"MATSCHIG", L"FELSIG", L"VERGIFTET" }, *const theme_en[] = { L"SNOW", L"DESERT", L"HEATH", L"MUDDY", L"ROCKY", L"TOXIC" };
        static const WCHAR *const high_de[] = { L"NIEDRIG", L"MITTEL", L"HOCH" }, *const high_en[] = { L"LOW", L"MEDIUM", L"HIGH" };
        static const WCHAR *const sky_de[] = { L"SONNIG", L"ABEND", L"NACHT", L"DÜSTER" }, *const sky_en[] = { L"SUNNY", L"EVENING", L"NIGHT", L"GLOOMY" };
        lstrcpyW(v[0], pick(land_de, land_en, U32(0x4C1F68), 3)); lstrcpyW(v[1], pick(theme_de, theme_en, U32(0x520748), 6));
        lstrcpyW(v[2], pick(few_de, few_en, U32(0x4C1F6C), 3)); lstrcpyW(v[3], pick(high_de, high_en, U32(0x4C1F70), 3));
        lstrcpyW(v[4], pick(few_de, few_en, U32(0x4C1F74), 3)); lstrcpyW(v[5], pick(off_de, off_en, U32(0x51ABB4), 2));
        lstrcpyW(v[6], pick(sky_de, sky_en, U32(0x51ABB8), 4)); lstrcpyW(v[7], pick(few_de, few_en, U32(0x52076C), 3));
    } else if (now->page == SETUP) {
        static const WCHAR *const pigs[] = { L"-1", L"NORMAL", L"+1" }, *const time[] = { L"10", L"20", L"30", L"45", L"60", L"99" },
            *const limit[] = { L"3", L"4", L"5", L"6", L"7", L"8", L"9", L"10", L"20" },
            *const health_de[] = { L"NORMAL", L"HALB", L"DOPPELT" }, *const health_en[] = { L"NORMAL", L"HALF", L"DOUBLE" };
        static const WCHAR *const death_de[] = { L"AUS", L"10", L"20", L"30" }, *const death_en[] = { L"OFF", L"10", L"20", L"30" };
        lstrcpyW(v[0], pick(pigs, pigs, U8(0x5207B2), 3)); lstrcpyW(v[1], pick(time, time, U8(0x5207B1), 6));
        lstrcpyW(v[2], pick(limit, limit, U8(0x5207B3), 9)); lstrcpyW(v[3], pick(health_de, health_en, U8(0x52077C), 3));
        lstrcpyW(v[4], pick(death_de, death_en, U8(0x52077D), 4)); lstrcpyW(v[5], pick(off_de, off_en, U8(0x52077E), 2));
    } else if (now->page == CONTROLS) {
        // the game keeps scan codes of DirectInput: the upper half are those of the extended keys
        static const BYTE slot[12] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 11, 14 };
        now->waiting = U32(0x51AC50) != 0;
        for (int i = 0; i < 12; i++) {
            DWORD code = *(volatile WORD *)(0x5208D8 + slot[i] * 2);
            if (!code || code > 0xFF || !GetKeyNameTextW((LONG)((code & 0x7F) << 16 | (code & 0x80 ? 1 << 24 : 0)), v[i], 20)) lstrcpyW(v[i], L"-");
            else CharUpperW(v[i]);
        }
    }
}
static void read_levels(SHOWN *now) {
    DWORD kind = U32(0x51AB8C), object = U32(CONFIRM_ARG), teams = U8(0x51C568);
    now->mission = U8(0x5207A9) ? 4 : (int)kind;
    if (kind > 3 || !object) return;
    const BYTE *texts = (const BYTE *)U32(object + 4); const short *offsets = (const short *)U32(object + 8);
    if (!texts || !offsets) return;
    for (int i = 0; i < 10; i++) {
        DWORD entry = LEVEL_TABLE + kind * 320 + i * 32, name = U32(entry);
        if (name == 719 || name >= 786) continue;           // an empty place
        decode(texts + offsets[name], now->team);
        lstrcpynW(now->value[i], now->team, 20);
        if (teams >= 2 && teams <= 4 && !U32(entry + 0x14 + 4 * (teams - 2))) now->swapping |= 1 << i;      // not for so many teams
    }
    ZeroMemory(now->team, sizeof now->team);
}
// What a test battle changes of the level settings: pigs, turn time, battle limit, health, sudden death
static const DWORD changed_settings[5] = { 0x5207B2, 0x5207B1, 0x5207B3, 0x52077C, 0x52077D };
static BYTE settings_before[5];
static void end_battle_settings(void) {
    for (int i = 0; i < 5; i++) U8(changed_settings[i]) = settings_before[i];
    sturm_test = 0; debug_battle = FALSE;
}
static void __attribute__((used)) __cdecl frame_seen(void) {
    static int logged, last = -1;
    DWORD p = U32(PAGE_ACTIVE), base = U32(PAGES); static SHOWN now; ZeroMemory(&now, sizeof now); now.page = NONE;
    int index = -1, rows = 0, row = 0;
    if (p && base && p >= base && p - base < 52 * 0x48 && (p - base) % 0x48 == 0) {
        index = (p - base) / 0x48; rows = U32(p); row = U32(p + 0xC);
        // A row the list does not have would leave the page to the original menu
        if (list_of(index) >= 0 && rows == items(index) && (row < 0 || row >= rows)) U32(p + 0xC) = row = 0;
        // Shown at once, also while the game still fades the page in: else the old menu flashes up between two pages
        if ((list_of(index) >= 0 || has_figure(index)) && rows == items(index) && row >= 0 && row < rows) {
            now.page = index; now.row = row;
            // The hole only once the game has faded the page in (before that its old panels slide through), and on the
            // squad only while a pig is chosen (else the place is empty)
            now.figure = has_figure(index) && U32(p + 0x30) == 1 && (!is_squad(index) || row >= first_pig(index));
            if (is_squad(squad_of(index)) && !read_squad(&now)) now.page = NONE;
        }
        if (form_of(index) && row >= 0 && row < items(index)) { now.page = index; now.row = row; if (index == LEVEL_LIST) read_levels(&now); else read_form(&now); }
        now.count = now.page == index ? lines_of(index, now.line) : 0;
        if (now.count) {
            now.beta = now.line[now.count - 1] == LINE_TEST;
            if (extra.shown && extra.page == index && extra.at < now.count && row == extra.row) now.row = extra.at;
        }
        if (camp.state == 2 && index == LEVEL_LIST) {
            now.camp = 1; now.row = camp.map; now.swapping = 0; ZeroMemory(now.value, sizeof now.value);
            for (int i = 0; i < campaign_count && i < 10; i++) lstrcpynW(now.value[i], campaign_maps[i].name, 20);
        }
        if (is_name(index) && row >= 0 && row <= 48) {
            now.page = index; now.row = row;
            const BYTE *text = U8(0x51AAFC) ? (const BYTE *)0x51A810 : (const BYTE *)U32(0x51AAF8);   // the old name until it is changed
            if (text && (index != NAME_CODE || U8(0x51AAFC))) decode(text, now.team);
        }
    }
    if (!test.running && sturm_test && (index == MAIN || index == MANY || index == LEVELS)) end_battle_settings();     // back in the menu
    if (camp.state == 2 && (index == MAIN || index == MANY || index == LEVELS)) end_campaign();
    if (camp.state == 1 && index == LEVEL_LIST) {
        camp.state = 2; camp.map = 0; camp.row = host_row(); campaign_chosen = 0; remake_watch_renderer();
        note("Kampagnenkarte: Auswahl offen");
    }
    if (index != last && logged < 60) {
        char text[100]; logged++; last = index;
        wsprintfA(text, "Menue: Seite %d, %d Zeilen, Zeile %d", index, rows, row); note(text);
    }
    static DWORD moving, frames; static int timed;
    if (!U8(STILL)) { if (!moving) { moving = GetTickCount(); frames = 0; } frames++; }
    else if (moving) {
        if (timed < 30) { char text[100]; timed++; wsprintfA(text, "Menue: Seite %d nimmt nach %u ms und %u Bildern wieder an", index, GetTickCount() - moving, frames); note(text); }
        moving = 0;
    }
    current = ready ? now.page : NONE;
    EnterCriticalSection(&lock);
    BOOL differs = !same((const BYTE *)&shown, (const BYTE *)&now, sizeof now) || GetTickCount() - last_call > 150;
    shown = now; last_call = GetTickCount();
    LeaveCriticalSection(&lock);
    if (differs) SetEvent(changed);
}

// Fills the place of the pig in the game's own picture before the pig is drawn
typedef HRESULT (WINAPI *BLT)(void *, RECT *, void *, RECT *, DWORD, void *);
typedef HRESULT (WINAPI *FORMAT)(void *, DWORD *);
static DWORD part(DWORD value, DWORD mask) {       // 8 bits of a colour into the bits of a mask
    int shift = 0, bits = 0;
    if (!mask) return 0;
    while (!(mask >> shift & 1)) shift++;
    while (mask >> (shift + bits) & 1) bits++;
    return (bits >= 8 ? value : value >> (8 - bits)) << shift;
}
static void __attribute__((used)) __cdecl figure_next(void) {
    static BOOL told;
    DWORD screen = U32(SCREEN), surface = screen ? U32(screen + 8) : 0;
    skin_menu(sturm && is_squad(squad_of(shown.page)) && shown.pigs[shown.pig].job == STURM);
    if (!has_figure(current) || !surface) return;
    const int *hole = holes[current != TEAMS];
    void **table = *(void ***)surface;
    DWORD format[8] = { 32 }, effects[25] = { 100 };
    if (((FORMAT)table[21])((void *)surface, format)) return;
    effects[20] = part(PANEL >> 16, format[4]) | part(PANEL >> 8 & 0xFF, format[5]) | part(PANEL & 0xFF, format[6]);
    RECT r = { hole[0] - 3, hole[1] - 3, hole[2] + 3, hole[3] + 3 };
    HRESULT result = ((BLT)table[5])((void *)surface, &r, NULL, NULL, 0x01000400, effects);     // colour fill, wait
    if (!told) { char text[100]; told = TRUE; wsprintfA(text, "Menue: Flaeche hinter der Figur, %u Bit, Ergebnis %08X", format[3], result); note(text); }
}

// Items of a page, in the units of the layout (1920 x 1080)
enum { ITEM_BACK = 100, ITEM_NEXT };
// Multiplayer squad: left and right change the rank of the chosen pig, two arrows beside it do the same for the mouse
static RectF rank_box(int right) { RectF b = { right ? 1696.0f : 1230.0f, 370, 90, 70 }; return b; }
static RectF item_box(int page, int i) {
    const FORM *form = form_of(page);
    if (form) {
        float step = form->rows > 9 ? 68.0f : 84.0f;
        RectF line = { 260, 200 - (form->rows > 9 ? 30 : 0) + i * step, 1400, step - 10 }, back = { 1460, 80, 320, 72 };
        return i < 100 ? line : back;
    }
    if (is_name(page) && i < 100) {     // ten in a row, the three keys in a column on the right, as the arrow keys walk them
        RectF letter = { 325 + (i % 10) * 112.0f, 390 + (i / 10) * 108.0f, 100, 94 }, key = { 1465, 390 + (i - 45) * 108.0f, 230, 94 };
        return i < 45 ? letter : key;
    }
    if ((page == PIG || page == CAREER || page == PIG_MANY) && i < 100) { RectF choice = { 1230, 560 + i * 100.0f, 556, 86 }; return choice; }
    if (is_squad(squad_of(page)) && i < 100) {
        int pig = i - first_pig(page);
        RectF one = { 134, 200 + pig * 84.0f, 556, 72 }, action = { 1230, 560 + i * 100.0f, 556, 86 };
        return pig >= 0 ? one : action;
    }
    if (is_squad(squad_of(page))) { RectF back = { 134, 890, 300, 76 }; return back; }
    RectF main = { 134, (list_of(page) >= 0 && list[list_of(page)].question ? 560 : 200) + i * 135.0f, 532, 110 }, team = { 880, 200 + i * 110.0f, 900, 92 }, back = { 880, 880, 300, 76 }, next = { 1460, 880, 320, 76 };
    return i == ITEM_BACK ? back : i == ITEM_NEXT ? next : page != TEAMS ? main : team;
}
static int hit(int page, int count, REAL x, REAL y) {        // count: the lines shown, 0 for the game's rows
    if (!count) count = items(page);
    for (int i = 0; i <= ITEM_NEXT; i++) {
        if (i == count) { if (!has_figure(page) && !form_of(page)) break; i = ITEM_BACK; }
        if (i == ITEM_NEXT && page != TEAMS) break;
        RectF b = item_box(page, i);
        if (x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h) return i;
    }
    return -1;
}

typedef void (__attribute__((thiscall)) *MOVED)(DWORD, int, int);
// The values are changed by the game itself: the mouse presses its left or right key for two pictures
static int key_down;
static void arrow(int key, BOOL down) {
    INPUT in; ZeroMemory(&in, sizeof in);
    in.type = INPUT_KEYBOARD; in.ki.wScan = (WORD)key; in.ki.wVk = key == 0x4B ? VK_LEFT : VK_RIGHT;
    in.ki.dwFlags = KEYEVENTF_EXTENDEDKEY | (down ? 0 : KEYEVENTF_KEYUP);
    SendInput(1, &in, sizeof in);
}
// The game looks only once per picture (25 a second) and not at all while a page moves: a short click would be lost.
// So a thread watches the buttons and keeps each press until the game can take it.
static struct { volatile LONG waiting; POINT at; DWORD since; int page; } press[2];
static DWORD WINAPI mouse_thread(LPVOID unused) {
    BOOL held[2] = { TRUE, TRUE };
    for (;;) {
        Sleep(5);
        DWORD pid = 0; GetWindowThreadProcessId(GetForegroundWindow(), &pid);
        BOOL swapped = GetSystemMetrics(SM_SWAPBUTTON);
        for (int i = 0; i < 2; i++) {
            SHORT key = GetAsyncKeyState((i != 0) != swapped ? VK_RBUTTON : VK_LBUTTON);
            BOOL down = (key & 0x8000) != 0, tap = !down && !held[i] && (key & 1);      // a touchpad's tap is over at once
            if (((down && !held[i]) || tap) && current != NONE && pid == GetCurrentProcessId() && GetCursorPos(&press[i].at)) {
                press[i].since = GetTickCount(); press[i].page = current; InterlockedExchange(&press[i].waiting, 1);
            }
            held[i] = down;
        }
    }
    return 0;
}
// The game throws a key away that comes while a page moves. It is kept and done when the page has arrived.
static int late_key; static DWORD late_since;     // 1 confirm, 2 back
static void choose(DWORD page, int row) {
    int before = U32(page + 0xC);
    if (before == row) return;
    U32(page + 0xC) = row;
    if (U32(page) == 1) return;
    ((MOVED)ROW_CHANGED)(page, before, 0);
}
static void begin_test(int mode) {
    ZeroMemory(&test, sizeof test); test.running = 1; test.page = NONE; test.since = GetTickCount();
    if (sturm_test) end_battle_settings();
    for (int i = 0; i < 5; i++) settings_before[i] = U8(changed_settings[i]);
    sturm_test = mode; debug_battle = mode == TEST_DEBUG;
    // pigs of a team = this + 5 - teams: five
    U8(0x5207B2) = mode == TEST_DEBUG ? 2 : 3;
    if (mode == TEST_DEBUG) {       // 99 seconds as a second net under debug.c, the longest battle, normal health, no sudden death
        U8(0x5207B1) = 5; U8(0x5207B3) = 8; U8(0x52077C) = 0; U8(0x52077D) = 0;
    }
    late_key = 0; note(mode == TEST_DEBUG ? "Testspiel: Debug-Kampf" : "Testspiel: Sturmkeiler Gameplay Beta");
}
static void end_test(const char *why) {
    char text[120]; test.running = 0; wsprintfA(text, "Testspiel: %s (Seite %d)", why, test.page); note(text);
}
// The keys of the game walk its own rows: each step is taken over for the lines as they are shown. On a line of ours the
// game waits on one of its rows.
static void go_to(DWORD page, const int *line, int at) {
    extra.at = at;
    extra.row = line[at] >= 0 ? line[at] : (int)U32(page + 0xC);
    choose(page, extra.row);
}
static void extra_row(DWORD page) {
    int index = page_index(page), line[8], n = lines_of(index, line), rows = U32(page);
    if (!n) { extra.shown = 0; return; }
    int row = U32(page + 0xC);
    if (row < 0 || row >= rows) return;
    if (!extra.shown || extra.page != index || extra.at >= n) {
        extra.shown = 1; extra.page = index; extra.row = row; extra.at = 0;
        for (int i = 0; i < n; i++) if (line[i] == row) extra.at = i;
        return;
    }
    if (row == extra.row) return;
    int step = row == (extra.row + 1) % rows ? 1 : row == (extra.row + rows - 1) % rows ? -1 : 0;
    if (step) go_to(page, line, (extra.at + n + step) % n);
    else { extra.row = row; for (int i = 0; i < n; i++) if (line[i] == row) extra.at = i; }
}
// A chosen line of ours
static void take_line(DWORD page, int what) {
    if (what == LINE_TEST) begin_test(page_index(page) == MAIN ? TEST_DEBUG : TEST_STURM);
    else {                              // the list of the first kind of team battles, under our name
        camp.state = 1; camp.since = GetTickCount(); extra.row = 0; choose(page, 0);
    }
}
// the chosen line, if it is one of ours, else 0
static int our_line(DWORD page) {
    int line[8], index = page_index(page), n = lines_of(index, line);
    return n && extra.shown && extra.page == index && extra.at < n && line[extra.at] < 0 && (int)U32(page + 0xC) == extra.row ? line[extra.at] : 0;
}
// The page for the choice of a team does not come on this way: nation and pigs of every team are set from here, also of
// the computer's. The game's own function gives a team its nation with name and pigs.
typedef void (__attribute__((thiscall)) *NATION)(DWORD, DWORD, DWORD);
#define SET_NATION  0x482660
static void set_teams(void) {
    DWORD base = U32(0x51C55C);
    if (base < FIRST_TEAM || base > FIRST_TEAM + 5 * TEAM_SIZE) return;
    for (int i = 0, k = 0, people = 0; i < 4 && k < 3; i++) {
        DWORD kind = U32(KINDS + 4 * i);
        if (kind > 1) continue;
        DWORD nation = kind == 1 ? 0 : people++ ? 5 : 3;      // computer: Fish'n'Ribs; players: Grunzkovski, Eisbeine
        DWORD team = base + k * TEAM_SIZE;
        if (U8(team + 0x28E) != nation) ((NATION)SET_NATION)(team, U32(CONFIRM_ARG), nation);
        for (int p = 0; p < 5; p++) sturm_test_pig((BYTE *)(team + 0x70 + p * 0x40));      // as if the player had set the ranks
        U32(0x4C1F48 + k * 4) = 100; U8(team + 0x2A1) = 100;
        k++;
    }
}
// One step of the test battle for each page the game shows
static void walk(DWORD page) {
    if (GetTickCount() - test.since > 10000 || test.acts > 24) { end_test("abgebrochen, keine Seite zum Weitergehen"); return; }
    int index = page_index(page), row = -1;
    if (index != test.page) { test.page = index; test.acted = 0; test.wait = 4; }
    if (U8(STILL) != 1) { test.acted = 0; test.wait = 4; return; }
    if (index == NONE || test.acted || --test.wait > 0) return;
    if (index == MAIN && sturm_test == TEST_DEBUG) row = 1;             // several players
    else if (index == MANY && sturm_test == TEST_DEBUG) {
        for (int i = 0; i < 4; i++) U32(KINDS + 4 * i) = i < 2 ? 0 : 2;  // two players
        row = 4;                                                         // done
    } else if (index == LEVELS) row = 3;           // death match
    else if (index == LEVEL_LIST) {
        DWORD kind = U32(0x51AB8C);
        for (int i = 0; kind < 5 && i < 10; i++) if (U32(LEVEL_TABLE + kind * 320 + i * 32) == RIDGE_NAME) row = i;
        if (row < 0) { end_test("Schweineruecken nicht in der Liste"); return; }
    } else if (is_name(index)) row = 47;           // OK: keep the name
    else if (index == SQUAD_MANY) {
        set_teams();
        row = 3;                                   // next player
    } else return;
    // a change of the row moves the page; the game drops a confirm until it stands again
    if ((int)U32(page + 0xC) != row) { choose(page, row); test.wait = 4; return; }
    char text[80]; wsprintfA(text, "Testspiel: Seite %d, Zeile %d", index, row); note(text);
    test.acted = 1; test.acts++; test.since = GetTickCount();
    ((void (__cdecl *)(DWORD))CONFIRM)(U32(CONFIRM_ARG));
}
static void __cdecl enter_key(DWORD text) {
    if (test.running || camp.state == 1) return;
    DWORD page = U32(PAGE_ACTIVE); int what = our_line(page);
    if (what) { if (U8(STILL)) take_line(page, what); return; }
    if (camp.state == 2 && page_index(page) == LEVEL_LIST) camp_follow(page);
    if (U8(STILL)) { late_key = 0; ((void (__cdecl *)(DWORD))CONFIRM)(text); }
    else { late_key = 1; late_since = GetTickCount(); }
}
static void __cdecl back_key(void) {
    if (test.running) end_test("vom Spieler abgebrochen");
    static int noted; if (noted < 40) { char text[80]; noted++; wsprintfA(text, "Menue: Zurueck auf Seite %d, %s", current, U8(STILL) ? "sofort" : "gemerkt"); note(text); }
    if (U8(STILL)) { late_key = 0; ((void (__cdecl *)(void))BACK)(); }
    else { late_key = 2; late_since = GetTickCount(); }
}
static void do_late_key(void) {
    if (!late_key) return;
    if (GetTickCount() - late_since > 2500) { late_key = 0; return; }
    if (!U8(STILL)) return;
    int key = late_key, page = current; late_key = 0;
    // never a "yes" that was pressed before the question could be seen
    if (key == 1 && (page == GIVE_UP || page == GIVE_UP_NET || page == QUIT)) return;
    if (key == 1) ((void (__cdecl *)(DWORD))CONFIRM)(U32(CONFIRM_ARG));
    else ((void (__cdecl *)(void))BACK)();
}
// After the game has read its keys: the mouse
static void __attribute__((used)) __cdecl input_done(void) {
    static POINT last; static int key_frames;
    if (key_down && --key_frames <= 0) { arrow(key_down, FALSE); key_down = 0; }
    if (test.running) {
        if (press[1].waiting) { press[0].waiting = press[1].waiting = 0; end_test("vom Spieler abgebrochen"); return; }
        press[0].waiting = 0; walk(U32(PAGE_ACTIVE)); return;
    }
    do_late_key();
    DWORD active = U32(PAGE_ACTIVE);
    if (camp.state == 1) {                              // the game drops a confirm until the page stands again
        press[0].waiting = press[1].waiting = 0;
        if (page_index(active) != LEVELS || GetTickCount() - camp.since > 5000) end_campaign();
        else if (U8(STILL) == 1 && GetTickCount() - camp.since > 200) {
            camp.since = GetTickCount(); ((void (__cdecl *)(DWORD))CONFIRM)(U32(CONFIRM_ARG));
        }
        return;
    }
    extra_row(active);
    // the game's cursor stays on the level that lends its place
    if (camp.state == 2 && page_index(active) == LEVEL_LIST && U8(STILL) == 1) camp_follow(active);
    DWORD pid = 0; GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    BOOL click[2] = { FALSE, FALSE }, front = pid == GetCurrentProcessId();
    POINT p; DWORD page = U32(PAGE_ACTIVE);
    if (!front || current == NONE || !page || !GetCursorPos(&p)) return;
    BOOL moved = p.x != last.x || p.y != last.y; last = p;
    EnterCriticalSection(&lock); float x = place.x, y = place.y, s = place.s; int on = place.page, count = shown.count; BOOL campaign = shown.camp; LeaveCriticalSection(&lock);
    if (s <= 0 || on != current) return;
    // Right after a change of page (Esc) the game is on the next one while ours is still shown: a row of the old page must
    // not be chosen there
    if (page_index(page) != on) return;
    if (campaign) count = campaign_count;
    int at = hit(on, count, (p.x - x) / s, (p.y - y) / s), under = at;
    BOOL still = U8(STILL) == 1;
    for (int i = 0; i < 2; i++) {       // a press is for the page it was made on, and not for much later
        if (!press[i].waiting) continue;
        if (press[i].page != on || GetTickCount() - press[i].since > 2500) InterlockedExchange(&press[i].waiting, 0);
        else if (still && InterlockedExchange(&press[i].waiting, 0)) {
            click[i] = TRUE;
            if (!i) at = hit(on, count, (press[i].at.x - x) / s, (press[i].at.y - y) / s);
        }
    }
    // On the squad every change of the row lets the pig go down and another come up: there the pointer only marks, a click
    // on a pig chooses it and a second click opens its dialog
    BOOL squad = is_squad(on);
    LONG mark = squad ? under : -1;
    if (mark != hover) { hover = mark; SetEvent(changed); }
    if (!still) return;
    if (click[1]) { ((void (__cdecl *)(void))BACK)(); return; }
    if (on == SQUAD_MANY && click[0] && at < 0 && (int)U32(page + 0xC) >= first_pig(on) && !key_down) {
        float px = (press[0].at.x - x) / s, py = (press[0].at.y - y) / s;
        for (int i = 0; i < 2; i++) {
            RectF b = rank_box(i);
            if (px >= b.x && px < b.x + b.w && py >= b.y && py < b.y + b.h) { key_down = i ? 0x4D : 0x4B; key_frames = 2; arrow(key_down, TRUE); return; }
        }
    }
    if (campaign) {                     // our list: the pointer marks, a click starts the map on the game's level
        if (at >= 0 && at < campaign_count && (click[0] || moved)) { camp.map = at; campaign_chosen = at; SetEvent(changed); }
        if (!click[0] || at < 0) return;
        if (at == ITEM_BACK) { ((void (__cdecl *)(void))BACK)(); return; }
        choose(page, camp.row); ((void (__cdecl *)(DWORD))CONFIRM)(U32(CONFIRM_ARG));
        return;
    }
    int line[8], n = lines_of(on, line);
    if (n && extra.shown && extra.page == on) {
        if (click[0]) at = hit(on, n, (press[0].at.x - x) / s, (press[0].at.y - y) / s);
        if (at >= 0 && at < n && (click[0] || moved) && at != extra.at) { go_to(page, line, at); SetEvent(changed); }
        if (!click[0] || at < 0) return;
        if (at == ITEM_BACK) { ((void (__cdecl *)(void))BACK)(); return; }
        if (line[at] < 0) take_line(page, line[at]);
        else if ((int)U32(page + 0xC) == line[at]) ((void (__cdecl *)(DWORD))CONFIRM)(U32(CONFIRM_ARG));
        return;
    }
    BOOL row = at >= 0 && at < items(on), another = row && (int)U32(page + 0xC) != at;
    if (row && (click[0] || (moved && !squad))) choose(page, at);
    if (click[0] && at < 0 && squad_of(on) != on) { ((void (__cdecl *)(void))BACK)(); return; }     // a click beside the dialog closes it
    if (!click[0] || at < 0) return;
    if (at == ITEM_BACK) { ((void (__cdecl *)(void))BACK)(); return; }
    const FORM *form = form_of(on);
    if (form && on != CONTROLS && row && form->valued >> at & 1) {
        POINT c = press[0].at;
        if (!key_down) { key_down = (c.x - x) / s < 1310 ? 0x4B : 0x4D; key_frames = 2; arrow(key_down, TRUE); }
        return;
    }
    if (on == LEVEL_LIST && row) {      // not a level that is empty or closed to this number of teams
        EnterCriticalSection(&lock); BOOL open = shown.value[at][0] && !(shown.swapping >> at & 1); LeaveCriticalSection(&lock);
        if (!open) return;
    }
    BOOL swapping = on == SQUAD && (int)U32(U32(PAGES) + SQUAD * 0x48 + 0x14) != -1;
    if (squad && another && at >= first_pig(on) && !swapping) return;
    ((void (__cdecl *)(DWORD))CONFIRM)(U32(CONFIRM_ARG));
}
static int __cdecl menu_loop(int argument) {
    int result = ((int (__cdecl *)(int))LOOP)(argument);
    if (test.running) end_test("Menue verlassen, der Kampf beginnt");
    extra.shown = 0;
    if (camp.state == 1) end_campaign();
    skin_menu(FALSE);
    current = NONE;
    EnterCriticalSection(&lock); shown.page = NONE; LeaveCriticalSection(&lock);
    SetEvent(changed);
    return result;
}

// The three calls inside the menu keep every register: the first and third go on to the game's function after ours, the
// second lets the game's function return into ours.
extern void frame_hook(void), figure_hook(void), input_hook(void);
__asm__("_frame_hook: pushfl\n pushal\n call _frame_seen\n popal\n popfl\n pushl $0x418470\n ret\n"
        "_figure_hook: pushfl\n pushal\n call _figure_next\n popal\n popfl\n pushl $0x418C50\n ret\n"
        "_input_hook: pushl $_input_done\n pushl $0x418350\n ret\n");

// Multiplayer with every rank of the campaign. Left and right on a pig walk through all 17 classes instead of the game's six,
// and in battle a pig gets the weapons and health of its class as in the campaign, not one of the few multiplayer sets.
typedef void (__attribute__((thiscall)) *RANK)(DWORD, int);
static void __attribute__((thiscall)) change_rank(DWORD page, int step) {
    int cursor = U32(page + 0xC), first = U32(0x4C0D44);
    if ((page - U32(PAGES)) / 0x48 != SQUAD_MANY || cursor < first || U32(U32(page + 0x18) + cursor * 4) == 0x16) { ((RANK)0x42B6D0)(page, step); return; }
    DWORD team = U32(TEAM), index = (team - U32(0x51C55C)) / 0x2A8;
    volatile BYTE *job = (volatile BYTE *)(team + 0x70 + (cursor - first) * 0x40 + 1);
    if (step) ((void (__cdecl *)(int, int))0x420060)(0, 0x32);      // the sound
    const BYTE *record = (const BYTE *)(team + 0x70 + (cursor - first) * 0x40);
    int to = step < 0 ? -1 : step > 0 ? 1 : 0;
    if (!sturm) *job = (BYTE)((*job % 17 + 17 + to) % 17);
    else {                          // the 18 places of the round: 0 to 13, Sturmkeiler, 14 to 16
        int at = sturm_is(record) ? 14 : *job % 17 + (*job % 17 >= 14);
        at = (at + 18 + to) % 18;
        *job = (BYTE)(at < 14 ? at : at == 14 ? STURM_BASE : at - 1);
        sturm_set(record, at == 14);
    }
    ((void (__cdecl *)(void))0x426760)();                           // the figure for the new class
    U32(0x4C1F48 + index * 4) = 100; U8(team + 0x2A1) = 100;
}
static void allow_all_ranks(void) {
    static const struct { DWORD at; BYTE code[5]; } site[4] = {
        { 0x42AD14, { 0xE8, 0xB7, 0x09, 0x00, 0x00 } }, { 0x42C834, { 0xE8, 0x97, 0xEE, 0xFF, 0xFF } },
        { 0x4669EB, { 0x75, 0x17, 0x84, 0x0D, 0xA6 } }, { 0x467258, { 0x75, 0x17, 0x84, 0x15, 0xA6 } } };
    DWORD old;
    for (int i = 0; i < 4; i++) {
        MEMORY_BASIC_INFORMATION m;
        if (!VirtualQuery((void *)site[i].at, &m, sizeof m) || m.State != MEM_COMMIT || !same((BYTE *)site[i].at, site[i].code, 5)) { note("Menue: Raenge im Mehrspieler bleiben wie im Spiel (unerwarteter Code)"); return; }
    }
    for (int i = 0; i < 4; i++) {
        if (!VirtualProtect((void *)site[i].at, 5, PAGE_EXECUTE_READWRITE, &old)) return;
        if (i < 2) U32(site[i].at + 1) = (DWORD)change_rank - site[i].at - 5;
        else U8(site[i].at + 1) = 0x08;                             // jne past the multiplayer sets
        VirtualProtect((void *)site[i].at, 5, old, &old);
        FlushInstructionCache(GetCurrentProcess(), (void *)site[i].at, 5);
    }
    all_ranks = TRUE; note("Menue: alle Raenge im Mehrspieler");
    sturm = sturm_hooks();
}

// ---- the table after a battle ----
#define TABLE_CALL   0x482B8B       // cdecl(winning team of the battle) -> 0x483CC0, 0 play again, 2 go on
#define KEYS_CALL    0x48456B       // inside it, once per picture after the drawing: -> 0x485230, reads Space and Esc
#define PIG_CALL     0x484477       // inside it, one figure for each team: -> 0x4808C0, 13 arguments, cdecl
static volatile int in_table, table_best = -1;
static RectF table_button(int go_on) { RectF b = { go_on ? 870.0f : 134.0f, 905, 424, 84 }; return b; }
static void fill_hole(const int *hole) {
    // the table draws into this screen object
    DWORD screen = U32(0x52083C), surface = screen ? U32(screen + 8) : 0;
    if (!surface) return;
    void **table = *(void ***)surface;
    DWORD format[8] = { 32 }, effects[25] = { 100 };
    if (((FORMAT)table[21])((void *)surface, format)) return;
    effects[20] = part(PANEL >> 16, format[4]) | part(PANEL >> 8 & 0xFF, format[5]) | part(PANEL & 0xFF, format[6]);
    RECT r = { hole[0] - 3, hole[1] - 3, hole[2] + 3, hole[3] + 3 };
    ((BLT)table[5])((void *)surface, &r, NULL, NULL, 0x01000400, effects);
}
// Only the pig of the best team is kept, moved into the hole; the others are put far outside the picture
typedef int (__cdecl *PIG_DRAW)(int, int, int, int, int, int, int, int, int, int, int, int, int);
static int __cdecl table_pig(int team, int b, int c, int x, int y, int z, int g2, int h, int i, int j, int k, int l, int m) {
    if (team == table_best) { fill_hole(result_hole); x = RESULT_PIG_X; }
    else return 0;                                  // the game's own clean-up passes over a figure that was not drawn
    return ((PIG_DRAW)0x4808C0)(team, b, c, x, y, z, g2, h, i, j, k, l, m);
}
// the mouse: its buttons press the game's Space and Esc; then the numbers go to the window
static void show_table(SHOWN *now) {
    TABLE *t = &now->res;
    // the mouse: its buttons press the game's Space and Esc
    POINT p; EnterCriticalSection(&lock); float x = place.x, y = place.y, s = place.s; int on = place.page; LeaveCriticalSection(&lock);
    int key = 0;
    for (int i = 0; i < 2; i++) {
        if (!press[i].waiting) continue;
        InterlockedExchange(&press[i].waiting, 0);
        if (i || press[i].page != RESULT || on != RESULT || s <= 0 || GetTickCount() - press[i].since > 2500) continue;
        for (int go_on = 0; go_on < 2; go_on++) {
            RectF b = table_button(go_on); float px = (press[i].at.x - x) / s, py = (press[i].at.y - y) / s;
            if (px >= b.x && px < b.x + b.w && py >= b.y && py < b.y + b.h && (go_on || !t->net)) key = go_on ? 0x20 : 0x1B;
        }
    }
    if (key && U32(0x520668)) { U8(U32(0x520668) + 0x479) = 0; U32(0x52098C) = key; }
    if (GetCursorPos(&p) && s > 0)
        for (int go_on = 0; go_on < 2; go_on++) {
            RectF b = table_button(go_on); float px = (p.x - x) / s, py = (p.y - y) / s;
            if (px >= b.x && px < b.x + b.w && py >= b.y && py < b.y + b.h) t->hover = go_on + 1;
        }

    current = ready ? RESULT : NONE;
    EnterCriticalSection(&lock);
    BOOL differs = !same((const BYTE *)&shown, (const BYTE *)now, sizeof *now) || GetTickCount() - last_call > 150;
    shown = *now; last_call = GetTickCount();
    LeaveCriticalSection(&lock);
    if (differs) SetEvent(changed);
}
// esp: the stack of the game's table function, where it keeps its numbers
static void __attribute__((used)) __cdecl table_frame(const BYTE *esp) {
    static SHOWN now; static int timed; ZeroMemory(&now, sizeof now);
    TABLE *t = &now.res;
    int teams = U32(0x5206F0), argument = *(const int *)(esp + 0x11C);
    if (teams < 2 || teams > 4) return;
    now.page = RESULT; t->teams = teams; t->net = U32(0x51ABC8) != 0;
    t->winner = *(const int *)(esp + 0x18); if (t->winner < 0 || t->winner >= teams) t->winner = -1;
    int best = *(const int *)(esp + 0x2C), pig = *(const int *)(esp + 0x14);
    t->best = best >= 0 && best < teams && pig >= 0 && pig < 8 ? best : -1;
    for (int i = 0; i < teams; i++) {
        DWORD team = FIRST_TEAM + i * TEAM_SIZE;
        t->cooked[i] = ((const int *)(esp + 0x40))[i]; t->own[i] = ((const int *)(esp + 0x50))[i];
        t->total[i] = U32(0x520794 + 4 * i); t->won[i] = i == argument ? 3 : 0;
        t->bonus[i] = t->total[i] - (t->cooked[i] - t->own[i]) - t->won[i];
        t->kind[i] = U32(0x520784 + 4 * i); t->nation[i] = U8(team + 0x28E);
        decode((const BYTE *)(team + 0x270), t->name[i]);
    }
    if (t->best >= 0) {
        decode((const BYTE *)(FIRST_TEAM + best * TEAM_SIZE + 0x70 + pig * 0x40 + 0x30), t->pig);
        const BYTE *title = *(const BYTE *const *)(esp + 0x24);
        if (title) decode(title, t->title);
    }
    table_best = t->best >= 0 ? t->best : t->winner;
    now.figure = table_best >= 0;
    if (timed < 4) { char line[120]; timed++; wsprintfA(line, "Menue: Auswertung, %d Teams, Sieger %d, bestes Schwein %d/%d, Punkte %d %d", teams, t->winner, best, pig, t->total[0], t->total[1]); note(line); }

    show_table(&now);
}
// A death match has a table of its own with one number for each team: its points
static void __attribute__((used)) __cdecl death_frame(const BYTE *esp) {
    static SHOWN now; ZeroMemory(&now, sizeof now);
    TABLE *t = &now.res;
    int teams = U32(0x5206F0), argument = *(const int *)(esp + 0xA8), best = *(const int *)(esp + 0x10);
    if (teams < 2 || teams > 4) return;
    now.page = RESULT; t->death = 1; t->teams = teams; t->net = U32(0x51ABC8) != 0; t->best = -1;
    t->winner = argument >= 0 && best >= 0 && best < teams ? best : -1;
    int people = 0;
    for (int i = 0; i < teams; i++) {
        t->total[i] = ((const int *)(esp + 0x14))[i]; t->kind[i] = U32(0x520784 + 4 * i);
        t->nation[i] = U8(FIRST_TEAM + i * TEAM_SIZE + 0x28E);
        decode((const BYTE *)(FIRST_TEAM + i * TEAM_SIZE + 0x270), t->name[i]); people++;
    }
    static int told; if (!told) { char line[100]; told = 1; wsprintfA(line, "Menue: Auswertung der Schlacht, %d Teams, Sieger %d", people, t->winner); note(line); }
    table_best = -1;
    show_table(&now);
}
static int run_table(DWORD screen, int argument) {
    in_table = 1; table_best = -1; press[0].waiting = press[1].waiting = 0;
    int result = ((int (__cdecl *)(int))screen)(argument);
    in_table = 0; current = NONE;
    EnterCriticalSection(&lock); shown.page = NONE; LeaveCriticalSection(&lock);
    SetEvent(changed);
    return result;
}
static int __cdecl table_loop(int argument) { return run_table(0x483CC0, argument); }
static int __cdecl death_loop(int argument) { return run_table(0x484F70, argument); }
extern void table_keys(void), death_keys(void);
__asm__("_table_keys: call *_table_read\n pushfl\n pushal\n leal 40(%esp), %eax\n pushl %eax\n call _table_frame\n addl $4, %esp\n popal\n popfl\n ret\n");
__asm__("_death_keys: call *_table_read\n pushfl\n pushal\n leal 40(%esp), %eax\n pushl %eax\n call _death_frame\n addl $4, %esp\n popal\n popfl\n ret\n");
DWORD table_read = 0x485230;
static void modern_table(void) {
    static const struct { DWORD at; BYTE code[5]; } site[5] = { { 0x482B7C, { 0xE8, 0xEF, 0x23, 0x00, 0x00 } }, { 0x4851BA, { 0xE8, 0x71, 0x00, 0x00, 0x00 } }, { TABLE_CALL, { 0xE8, 0x30, 0x11, 0x00, 0x00 } },
        { KEYS_CALL, { 0xE8, 0xC0, 0x0C, 0x00, 0x00 } }, { PIG_CALL, { 0xE8, 0x44, 0xC4, 0xFF, 0xFF } } };
    DWORD to[5] = { (DWORD)death_loop, (DWORD)death_keys, (DWORD)table_loop, (DWORD)table_keys, (DWORD)table_pig }, old;
    for (int i = 0; i < 5; i++) {
        MEMORY_BASIC_INFORMATION m;
        if (!VirtualQuery((void *)site[i].at, &m, sizeof m) || m.State != MEM_COMMIT || !same((BYTE *)site[i].at, site[i].code, 5)) { note("Menue: Auswertung bleibt wie im Spiel (unerwarteter Code)"); return; }
    }
    for (int i = 0; i < 5; i++) {
        if (!VirtualProtect((void *)site[i].at, 5, PAGE_EXECUTE_READWRITE, &old)) return;
        U32(site[i].at + 1) = to[i] - site[i].at - 5;
        VirtualProtect((void *)site[i].at, 5, old, &old);
        FlushInstructionCache(GetCurrentProcess(), (void *)site[i].at, 5);
    }
}

// Swimming without losing health: the game gives it to the classes 4, 14, 15, 16, and only with one team. Here also with
// more teams, and to the spy (10). And the battle calls the classes 0 and 4 as the campaign does, not "Grenadier" and
// "Fallschirmjaeger" (the text numbers in the table for more than one team).
static void like_the_campaign(void) {
    static const BYTE before[53] = { 0x8B, 0x86, 0x9C, 0x01, 0x00, 0x00, 0x83, 0xF8, 0x04, 0x74, 0x0A, 0x83, 0xF8, 0x0E, 0x7C, 0x42, 0x83, 0xF8, 0x10, 0x7F, 0x3D,
        0x83, 0x3D, 0xF0, 0x06, 0x52, 0x00, 0x01, 0x7F, 0x34, 0x83, 0xF8, 0x04, 0x74, 0x12, 0x83, 0xF8, 0x0E, 0x0F, 0x8C, 0xA2, 0x00, 0x00, 0x00,
        0x83, 0xF8, 0x10, 0x0F, 0x8F, 0x99, 0x00, 0x00, 0x00 };
    static const BYTE after[28] = { 0x8B, 0x86, 0x9C, 0x01, 0x00, 0x00, 0x83, 0xF8, 0x04, 0x74, 0x2A, 0x83, 0xF8, 0x0A, 0x74, 0x25, 0x83, 0xF8, 0x0E, 0x7C, 0x3D,
        0x83, 0xF8, 0x10, 0x7F, 0x38, 0xEB, 0x19 };
    BYTE *swim = (BYTE *)0x470087; DWORD old; MEMORY_BASIC_INFORMATION m;
    if (VirtualQuery(swim, &m, sizeof m) && m.State == MEM_COMMIT && same(swim, before, sizeof before) && VirtualProtect(swim, sizeof before, PAGE_EXECUTE_READWRITE, &old)) {
        for (int i = 0; i < (int)sizeof before; i++) ((volatile BYTE *)swim)[i] = i < (int)sizeof after ? after[i] : 0x90;
        VirtualProtect(swim, sizeof before, old, &old);
        FlushInstructionCache(GetCurrentProcess(), swim, sizeof before);
    } else note("Menue: Schwimmen bleibt wie im Spiel (unerwarteter Code)");
    static const DWORD name[2][3] = { { 0x4CF050, 0x50, 0x3F }, { 0x4CF060, 0x51, 0x43 } };
    for (int i = 0; i < 2; i++) {
        DWORD *at = (DWORD *)name[i][0];
        if (VirtualQuery(at, &m, sizeof m) && m.State == MEM_COMMIT && *at == name[i][1] && VirtualProtect(at, 4, PAGE_READWRITE, &old)) {
            *at = name[i][2]; VirtualProtect(at, 4, old, &old);
        } else note("Menue: Klassenname im Kampf bleibt wie im Spiel");
    }
}

static BOOL replace_calls(void) {
    static const struct { DWORD at; BYTE code[5]; } site[6] = {
        { LOOP_CALL, { 0xE8, 0xD1, 0x00, 0x00, 0x00 } }, { FRAME_CALL, { 0xE8, 0x78, 0x0E, 0xFF, 0xFF } },
        { INPUT_CALL, { 0xE8, 0x03, 0x0D, 0xFF, 0xFF } }, { FIGURE_CALL, { 0xE8, 0xCE, 0x07, 0x00, 0x00 } },
        { ENTER_CALL, { 0xE8, 0x50, 0x37, 0x01, 0x00 } }, { BACK_CALL, { 0xE8, 0xD0, 0x53, 0x01, 0x00 } } };
    DWORD to[6] = { (DWORD)menu_loop, (DWORD)frame_hook, (DWORD)input_hook, (DWORD)figure_hook, (DWORD)enter_key, (DWORD)back_key }, old; char text[80];
    for (int i = 0; i < 6; i++)
        if (!same((BYTE *)site[i].at, site[i].code, 5)) { wsprintfA(text, "Menue: unerwarteter Code bei %08X", site[i].at); note(text); return FALSE; }
    for (int i = 0; i < 6; i++) {
        if (!VirtualProtect((void *)site[i].at, 5, PAGE_EXECUTE_READWRITE, &old)) return FALSE;
        U32(site[i].at + 1) = to[i] - site[i].at - 5;
        VirtualProtect((void *)site[i].at, 5, old, &old);
        FlushInstructionCache(GetCurrentProcess(), (void *)site[i].at, 5);
    }
    return TRUE;
}

// ---- drawing ----
static GP helmet, logo, left;
// The squad, the teams and the keys have many buttons, and GDI+ needs long for them at 2560 x 1440. So they are drawn in two
// parts: what stays while only the choice moves (once, then copied) and the rest
static int layer;
#define STAYS (layer & 1)
#define MOVES (layer & 2)
static void box_shape(REAL x, REAL y, REAL w, REAL h, REAL r, DWORD fill, DWORD line, REAL width) {
    GP path = rounded(x, y, w, h, r), brush, pen;
    if (fill && !GdipCreateSolidFill(fill, &brush)) { GdipFillPath(g, brush, path); GdipDeleteBrush(brush); }
    if (line && !GdipCreatePen1(line, width, 0, &pen)) { GdipDrawPath(g, pen, path); GdipDeletePen(pen); }
    GdipDeletePath(path);
}
static void write(int face, REAL size, DWORD colour, GP format, REAL x, REAL y, REAL w, REAL h, const WCHAR *s) {
    RectF b = { x, y, w, h }; text(face, size, colour, format, b, s);
}
static void button(RectF b, const WCHAR *s, BOOL selected) {
    if (selected) for (int i = 5; i > 0; i--) box_shape(b.x, b.y, b.w, b.h, 12, 0, 0x16FF2E93, i * 6.0f);
    box_shape(b.x, b.y, b.w, b.h, 12, selected ? 0xFFFF1F88 : 0xFF2B152C, selected ? 0xFFFF6FB1 : 0xFF53284D, selected ? 4.0f : 2.0f);
    write(BOLD, 34, selected ? 0xFFFFFFFF : 0xFFC98FB5, centred, b.x, b.y, b.w, b.h, s);
}
static void panel(REAL x, REAL y, REAL w, REAL h) {
    GP pen;
    box_shape(x, y, w, h, 22, 0xFF000000 | PANEL, 0xFF53284D, 3);
    if (!GdipCreatePen1(0xFFFF1F8A, 6, 0, &pen)) { GdipDrawLine(g, pen, x + w * .3f, y, x + w * .7f, y); GdipDeletePen(pen); }
}
static void header(REAL x, REAL y, const WCHAR *s) {
    UINT w, h; GdipGetImageWidth(logo, &w); GdipGetImageHeight(logo, &h);
    put(logo, 0, 0, (REAL)w, (REAL)h, x, y, 72.0f * w / h, 72, 1);
    // two lines beside the helmet: the name (both halves of the word meet at x + 290) and the page
    write(BOLD, 32, 0xFFFFFFFF, right, x - 10, y - 8, 305, 40, L"Frontschwein");
    write(BOLD, 32, 0xFFFF1F8A, left, x + 285, y - 8, 200, 40, L"Core");
    write(BOLD, 40, 0xFFFF7AB8, left, x + 90, y + 30, 900, 48, s);
}
// one word in two colours: the halves overlap by the space GDI+ puts around a string (a sixth of the size on each side)
static void product_name(REAL split, REAL y) {
    write(BOLD, 62, 0xFFFFFFFF, right, split - 600, y, 610, 90, L"Frontschwein");
    write(BOLD, 62, 0xFFFF1F8A, left, split - 10, y, 400, 90, L"Core");
}
// (15 and 16 have no name in the multiplayer table of the game)
// classes: fetext 467 to 481 in the career, else 482 to 496
static const WCHAR *const job_de[2][17] = {
    { L"FRONTSCHWEIN", L"SCHÜTZE", L"KANONIER", L"PYROMANE", L"KAMPFSCHWEIN", L"PIONIER", L"INGENIEUR", L"SABOTEUR", L"SCOUT", L"SCHARFSCHÜTZE", L"SPION", L"SANITÄTER", L"FELDARZT", L"CHIRURG", L"HELD", L"AS", L"LEGENDE" },
    { L"GRENADIER", L"PYROMANE", L"PYROMANE", L"PYROMANE", L"FALLSCHIRMSPRINGER", L"INGENIEUR", L"INGENIEUR", L"INGENIEUR", L"SCHARFSCHÜTZE", L"SCHARFSCHÜTZE", L"SCHARFSCHÜTZE", L"SANITÄTER", L"SANITÄTER", L"SANITÄTER", L"HELD" } };
static const WCHAR *const job_en[2][17] = {
    { L"GRUNT", L"GUNNER", L"BOMBARDIER", L"PYROTECH", L"COMMANDO", L"SAPPER", L"ENGINEER", L"SABOTEUR", L"SCOUT", L"SNIPER", L"SPY", L"ORDERLY", L"MEDIC", L"SURGEON", L"HERO", L"ACE", L"LEGEND" },
    { L"GRENADIER", L"PYROTECH", L"PYROTECH", L"PYROTECH", L"PARATROOPER", L"ENGINEER", L"ENGINEER", L"ENGINEER", L"SNIPER", L"SNIPER", L"SNIPER", L"MEDIC", L"MEDIC", L"MEDIC", L"HERO" } };
static const WCHAR *job_name(const SHOWN *p, int pig) {
    int job = p->pigs[pig].job;
    if (job == STURM) return L"STURMKEILER";
    BOOL own = p->career || all_ranks;
    const WCHAR *name = job < 0 || job >= 17 ? NULL : (english ? job_en : job_de)[own ? 0 : 1][job];
    return name ? name : L"";
}
// fetext 249 and on: the names of the missions, as the German and the English game have them
static const WCHAR *const mission_de[] = { L"DIE PATROUILLE", L"GRABENKRIEG", L"INSELSPRINGEN", L"MORGENROT", L"HALLO? HALLO?", L"BELAGERUNGSZUSTAND", L"SPION GEGEN SPION",
    L"GESCHNETZELTES", L"DIE WÜSTE BEBT!", L"HOCH HINAUS", L"TRAININGSLAGER", L"RETTET DAS SCHWEIN", L"IM WESTEN WAS NEUES", L"HEISSKALTER EINSATZ", L"AUF GEFECHTSSTATION",
    L"SCHLACHTHAUS NUMMER 5", L"EIN AKT DER BARBAREI", L"VERSTECKSPIEL", L"GIFTMISCHER", L"HEILPRAKTIKER", L"CHIRURGISCHER SCHLAG", L"LATRINENDIENST", L"HELDEN GESUCHT",
    L"SCHLACHTPLATTE", L"AN DIE TRÖGE", L"DER BRÜCKENKOPF" };
static const WCHAR *const mission_en[] = { L"ROUTINE PATROL", L"TRENCH WARFARE", L"ISLAND INVASION", L"MORNING GLORY!", L"COMMUNICATION BREAKDOWN", L"UNDER SIEGE", L"THE SPYING GAME",
    L"BANGERS 'N' MASH", L"JUST DESERTS", L"THE VILLAGE PEOPLE", L"BOOT CAMP", L"SAVING PRIVATE RIND", L"OVER THE TOP", L"GLACIER GUNS", L"BATTLE STATIONS",
    L"GENEVA CONVENTION", L"FORTIFIED SWINE", L"I SPY...", L"CHEMICAL COMPOUND", L"ACHILLES HEAL", L"ASSASSINATION", L"HIGH AND DRY", L"HERO WARSHIP",
    L"HAMBURGER HILL", L"WELL, WELL, WELL!", L"THE WAR FOUNDATION" };
_Static_assert(sizeof mission_en == sizeof mission_de, "one English name for each mission");
static void squad_pig(const SHOWN *p, int page, int i, BOOL selected) {
    RectF b = item_box(page, first_pig(page) + i);
    button(b, L"", selected);
    if (!p->pigs[i].there) return;
    write(BOLD, 30, selected ? 0xFFFFFFFF : 0xFFE3C3D8, left, b.x + 20, b.y, 300, b.h, p->pigs[i].name);
    write(SEMI, 19, selected ? 0xFFFFFFFF : 0xFFA9B866, right, b.x + 236, b.y, 300, b.h, job_name(p, i));
}
static void draw_squad(const SHOWN *p, RectF figure, int mark) {
    int page = squad_of(p->page), first = first_pig(page);
    BOOL many = page == SQUAD_MANY, dialog = page != p->page;
    const WCHAR *const action[4] = { many ? TR(L"UMBENENNEN", L"RENAME") : TR(L"MISSION STARTEN", L"START MISSION"), many ? TR(L"TEAM WECHSELN", L"CHANGE TEAM") : TR(L"TEAM SPEICHERN", L"SAVE TEAM"),
                                     TR(L"RANG ÄNDERN", L"CHANGE RANK"), TR(L"NÄCHSTER SPIELER", L"NEXT PLAYER") };
    if (STAYS) {
        panel(90, 50, 1740, 960);
        header(134, 80, TR(L"DEIN TEAM", L"YOUR SQUAD"));
        box_shape(figure.x - 12, figure.y - 12, figure.w + 24, figure.h + 24, 14, 0, 0xFF6F7B3C, 4);
        write(BOLD, 44, 0xFFFFFFFF, centred, figure.x - 100, figure.y - 100, figure.w + 200, 70, p->team);
        if (!many) {
            WCHAR line[64];
            wsprintfW(line, TR(L"BEFÖRDERUNGSPUNKTE: %d", L"PROMOTION POINTS: %d"), p->points);
            write(SEMI, 28, 0xFFC98FB5, centred, figure.x - 150, figure.y + figure.h + 50, figure.w + 300, 44, line);
            if (p->mission >= 0 && p->mission < (int)(sizeof mission_de / sizeof *mission_de)) {
                write(SEMI, 24, 0xFF8A5A80, centred, figure.x - 150, figure.y + figure.h + 110, figure.w + 300, 36, TR(L"NÄCHSTE MISSION", L"NEXT MISSION"));
                write(BOLD, 34, 0xFFFFFFFF, centred, figure.x - 150, figure.y + figure.h + 150, figure.w + 300, 50, (english ? mission_en : mission_de)[p->mission]);
            }
        }
        for (int i = 0; i < 8 && first + i < items(page); i++) squad_pig(p, page, i, FALSE);
        button(item_box(page, ITEM_BACK), TR(L"ZURÜCK", L"BACK"), FALSE);
    }
    if (!MOVES) return;
    if (p->pigs[p->pig].there) {
        write(BOLD, 54, 0xFFFFFFFF, left, 1230, 220, 560, 80, p->pigs[p->pig].name);
        write(SEMI, 30, 0xFFA9B866, left, 1230, 300, 560, 50, job_name(p, p->pig));
    }
    if (many && !dialog && p->row >= first && p->pigs[p->pig].there) {
        button(rank_box(0), L"<", FALSE); button(rank_box(1), L">", FALSE);
        write(BOLD, 34, 0xFFFFFFFF, centred, 1330, 370, 356, 70, TR(L"RANG ÄNDERN", L"CHANGE RANK"));
    }
    if (!dialog && p->row < first) {
        write(SEMI, 28, 0xFF8A5A80, centred, figure.x, figure.y + figure.h / 2 - 44, figure.w, 44, TR(L"KLICKE EIN", L"CLICK"));
        write(SEMI, 28, 0xFF8A5A80, centred, figure.x, figure.y + figure.h / 2, figure.w, 44, TR(L"SCHWEIN AN", L"A PIG"));
    }
    for (int i = 0; i < 8 && first + i < items(page); i++) {     // the pigs: chosen for the dialog or by the row
        RectF b = item_box(page, first + i);
        if (dialog ? i == p->pig : first + i == p->row) squad_pig(p, page, i, TRUE);
        else if (mark == first + i) box_shape(b.x, b.y, b.w, b.h, 12, 0, 0xFFFF6FB1, 3);
    }
    if (dialog) {
        WCHAR promote[64];
        wsprintfW(promote, p->cost ? TR(L"BEFÖRDERN  (%d PP)", L"PROMOTE  (%d PP)") : TR(L"HÖCHSTER RANG", L"HIGHEST RANK"), p->cost);
        const WCHAR *const one[3] = { promote, TR(L"AUSTAUSCHEN", L"SWAP"), TR(L"NAMEN ÄNDERN", L"RENAME") }, *const many_[2] = { TR(L"NAMEN ÄNDERN", L"RENAME"), TR(L"AUSTAUSCHEN", L"SWAP") };
        // A recruit's first promotion: the game shows one career at a time and changes it with left and right only
        const WCHAR *const careers[4] = { TR(L"ARTILLERIE", L"ARTILLERY"), TR(L"PIONIERE", L"ENGINEERING"), TR(L"GEHEIMDIENST", L"ESPIONAGE"), TR(L"SANITÄTER", L"MEDIC") };
        const WCHAR *const becomes[4] = { TR(L"Wird Schütze  (1 PP)", L"Becomes gunner  (1 PP)"), TR(L"Wird Pionier  (1 PP)", L"Becomes sapper  (1 PP)"), TR(L"Wird Scout  (1 PP)", L"Becomes scout  (1 PP)"), TR(L"Wird Sanitäter  (1 PP)", L"Becomes medic  (1 PP)") };
        if (p->page == CAREER) {
            write(SEMI, 30, 0xFFA9B866, left, 1230, 440, 560, 50, TR(L"KARRIERE WÄHLEN", L"CHOOSE A CAREER"));
            write(SEMI, 26, 0xFFC98FB5, left, 1230, 495, 560, 44, becomes[p->row]);
        }
        for (int i = 0; i < items(p->page); i++) button(item_box(p->page, i), p->page == CAREER ? careers[i] : p->page == PIG ? one[i] : many_[i], i == p->row);
    } else {
        if (p->swapping) write(SEMI, 30, 0xFFA9B866, left, 1230, 460, 560, 50, TR(L"WÄHLE DAS ZWEITE SCHWEIN", L"CHOOSE THE SECOND PIG"));
        for (int i = 0; i < first; i++) {
            RectF b = item_box(page, i);
            button(b, action[i], i == p->row);
            if (i != p->row && mark == i) box_shape(b.x, b.y, b.w, b.h, 12, 0, 0xFFFF6FB1, 3);
        }
    }
}
static const WCHAR *const team_de[6] = { L"FISH'N'RIBS", L"PORC AU VIN", L"BEEFY BOYS", L"GRUNZKOVSKI", L"BONSAI QUIEKER", L"EISBEINE" };
static const WCHAR *const team_en[6] = { L"TOMMY'S TROTTERS", L"GARLIC GRUNTS", L"UNCLE HAMS HOGS", L"PIGGYSTROIKA", L"SUSHI-SWINE", L"SOW-A-KRAUTS" };
static void draw_form(const SHOWN *p) {
    const FORM *f = form_of(p->page);
    if (STAYS) {
        panel(90, 50, 1740, 960);
        static const WCHAR *const kind_de[5] = { L"TEAM FRISCHLING", L"TEAM EXPERTE", L"SCHLACHT", L"TEAM METZGER", L"SCHLACHT" },
            *const kind_en[5] = { L"TEAM NOVICE", L"TEAM EXPERT", L"DEATH MATCH", L"TEAM STRATEGY", L"DEATH MATCH" };
        header(134, 80, p->camp ? TR(L"KAMPAGNEN-MAPS", L"CAMPAIGN MAPS") : p->page == LEVEL_LIST && (DWORD)p->mission < 5 ? pick(kind_de, kind_en, p->mission, 5) : TR(f->title, f->title_en));
        button(item_box(p->page, ITEM_BACK), TR(L"ZURÜCK", L"BACK"), FALSE);
    }
    if (!MOVES) return;
    for (int i = 0; i < (p->count ? p->count : f->rows); i++) {
        int of = p->count ? p->line[i] : i;                  // the game's row, or one of our lines
        RectF b = item_box(p->page, i); BOOL chosen = i == p->row, valued = of >= 0 && (f->valued >> of & 1);
        const WCHAR *label = of == LINE_TEST ? L"STURMKEILER GAMEPLAY BETA" : of == LINE_CAMPAIGN ? TR(L"KAMPAGNEN-MAPS", L"CAMPAIGN MAPS")
                           : p->page == LEVEL_LIST ? p->value[i] : TR(f->label[of], f->label_en[of]);
        if (!label[0]) continue;                             // an empty place in the list of levels
        button(b, valued ? L"" : label, chosen);
        if (p->page == LEVEL_LIST && p->swapping >> i & 1) box_shape(b.x, b.y, b.w, b.h, 12, 0xC0211021, 0, 0);     // greyed
        if (!valued) continue;
        DWORD colour = chosen ? 0xFFFFFFFF : 0xFFC98FB5;
        write(BOLD, 34, colour, left, b.x + 40, b.y, 700, b.h, label);
        write(BOLD, 34, colour, centred, 1060, b.y, 500, b.h, chosen && p->waiting ? TR(L"TASTE DRÜCKEN …", L"PRESS A KEY …") : p->value[i]);
        if (p->page == CONTROLS) continue;
        write(BOLD, 34, chosen ? 0xFFFFFFFF : 0xFF8A5A80, centred, 1000, b.y, 100, b.h, L"<");
        write(BOLD, 34, chosen ? 0xFFFFFFFF : 0xFF8A5A80, centred, 1520, b.y, 100, b.h, L">");
    }
    if (p->camp)
        write(SEMI, 26, 0xFFA9B866, centred, 260, 900, 1400, 40, TR(L"Schauplätze der Kampagne für zwei bis vier Teams", L"Places of the campaign for two to four teams"));
    if (p->beta) {
        write(SEMI, 26, 0xFFA9B866, centred, 260, 900, 1400, 40, TR(L"Testkampf auf Schweinerücken: Grunzkovski und Eisbeine (Spieler), Fish'n'Ribs (CPU)",
                                                               L"Test battle on the same map: Piggystroika and Sow-A-Krauts (players), Tommy's Trotters (CPU)"));
    }
}
// fetext 0: the characters of the keys
static const WCHAR keys[] = L"ABCDEFGHIJKLMNOPQRSTUVWXYZÄÖÜ-*&'+,0123456789";
static void key(const SHOWN *p, int i, BOOL selected) {
    WCHAR one[2] = { i < 45 ? keys[i] : 0, 0 };
    button(item_box(p->page, i), i < 45 ? one : i == 45 ? TR(L"LÖSCHEN", L"DELETE") : i == 46 ? TR(L"LEER", L"SPACE") : L"OK", selected);
}
static void draw_name(const SHOWN *p) {
    if (STAYS) {
        panel(90, 50, 1740, 960);
        header(134, 80, p->page == NAME_PIG ? TR(L"NAME DES SCHWEINS", L"NAME OF THE PIG") : p->page == NAME_CODE ? L"LEVEL-CODE" : TR(L"TEAMNAME", L"TEAM NAME"));
        for (int i = 0; i < 48; i++) key(p, i, FALSE);
    }
    if (!MOVES) return;
    box_shape(510, 210, 900, 120, 14, 0xFF170A18, 0xFF6F7B3C, 4);
    write(BOLD, 60, 0xFFFFFFFF, centred, 510, 210, 900, 120, p->team);
    if (p->row >= 0 && p->row < 48) key(p, p->row, TRUE);
    write(SEMI, 22, 0xFF8A5A80, centred, 0, 1030, 1920, 40,
          TR(L"PFEILTASTEN wählen    ENTER tippen    RÜCKTASTE löschen oder zurück    MAUS klicken, rechts löschen",
             L"ARROWS choose    ENTER type    BACKSPACE delete or back    MOUSE click, right button delete"));
}
// figure: the hole for the pig, in the units of the layout
// The table after a battle: the winner, the teams by their points and the pig of the day
static void draw_table(const SHOWN *p, RectF figure) {
    const TABLE *t = &p->res;
    if (!MOVES) return;
    static const DWORD colour[6] = { 0xFF7FA8C9, 0xFF6F8FD8, 0xFF8FB06A, 0xFFC9707A, 0xFFE3D39A, 0xFF8F98A8 };
    panel(90, 50, 1740, 960);
    header(134, 80, TR(L"AUSWERTUNG", L"RESULTS"));
    REAL wide = t->death ? 1652.0f : 1160.0f;
    int from = t->death ? 4 : 0;                // the columns shown
    REAL column = t->death ? 1642.0f - 4 * 124 : 660.0f;
    box_shape(134, 176, wide, 140, 16, 0xFFD6267A, 0, 0);
    write(SEMI, 26, 0xFFFFD3E6, left, 170, 190, 600, 40, t->winner >= 0 ? TR(L"SIEGER", L"WINNER") : TR(L"KEIN SIEGER", L"NO WINNER"));
    write(BOLD, 62, 0xFFFFFFFF, left, 170, 228, 1100, 80, t->winner >= 0 ? t->name[t->winner] : TR(L"UNENTSCHIEDEN", L"DRAW"));
    const WCHAR *const head[5] = { TR(L"GEGRILLT", L"COOKED"), TR(L"EIGENE", L"OWN SIDE"), TR(L"SIEG", L"VICTORY"), L"BONUS", TR(L"PUNKTE", L"POINTS") };
    write(SEMI, 22, 0xFFA9B866, left, 250, 340, 200, 44, L"TEAM");
    for (int c = from; c < 5; c++) write(SEMI, 22, 0xFFA9B866, centred, column + c * 124, 340, 124, 44, head[c]);
    int order[4] = { 0, 1, 2, 3 };
    for (int i = 1; i < t->teams; i++)          // by points, the winner first when equal
        for (int j = i; j > 0; j--) {
            int a = order[j - 1], b = order[j];
            if (t->total[b] < t->total[a] || (t->total[b] == t->total[a] && b != t->winner)) break;
            order[j - 1] = b; order[j] = a;
        }
    int number[4], people = 0, computers = 0;
    for (int i = 0; i < t->teams; i++) number[i] = t->kind[i] == 0 ? ++people : ++computers;
    for (int i = 0; i < t->teams; i++) {
        int n = order[i]; BOOL won = n == t->winner; REAL y = 396.0f + i * 122;
        box_shape(134, y, wide, 108, 14, won ? 0xFF3B1A42 : 0xFF2B152C, won ? 0xFFFF6FB1 : 0xFF53284D, won ? 3.0f : 2.0f);
        WCHAR w[32];
        wsprintfW(w, L"%d", i + 1); write(BOLD, 44, won ? 0xFFFF1F8A : 0xFFC98FB5, centred, 140, y, 70, 108, w);
        box_shape(214, y + 20, 22, 68, 6, colour[(unsigned)t->nation[n] < 6 ? t->nation[n] : 0], 0, 0);
        write(BOLD, 36, 0xFFFFFFFF, left, 250, y + 10, 420, 56, t->name[n]);
        wsprintfW(w, t->kind[n] == 0 ? TR(L"SPIELER %d", L"PLAYER %d") : L"CPU %d", number[n]);
        write(SEMI, 22, 0xFFC98FB5, left, 250, y + 62, 420, 34, w);
        int value[5] = { t->cooked[n], -t->own[n], t->won[n], t->bonus[n], t->total[n] };
        for (int c = from; c < 5; c++) {
            wsprintfW(w, c < 4 && value[c] > 0 ? L"+%d" : L"%d", value[c]);
            write(c == 4 ? BOLD : SEMI, c == 4 ? 52.0f : 34.0f, c == 1 && value[c] < 0 ? 0xFFFF7A7A : c == 4 && won ? 0xFFFF6FB1 : 0xFFFFFFFF, centred, column + c * 124, y, 124, 108, w);
        }
    }
    if (!t->death) box_shape(1330, 176, 456, 813, 16, 0, 0xFF6F7B3C, 3);
    if (t->best >= 0) {
        write(SEMI, 28, 0xFFA9B866, centred, 1330, 200, 456, 44, t->title);
        write(BOLD, 56, 0xFFFFFFFF, centred, 1330, 252, 456, 80, t->pig);
        write(SEMI, 26, 0xFFC98FB5, centred, 1330, 336, 456, 40, t->name[t->best]);
    } else if (t->winner >= 0 && !t->death) write(SEMI, 28, 0xFFA9B866, centred, 1330, 200, 456, 44, TR(L"SIEGERTEAM", L"WINNING TEAM"));
    if (p->figure) box_shape(figure.x - 6, figure.y - 6, figure.w + 12, figure.h + 12, 14, 0, 0xFF53284D, 3);
    if (!t->net) button(table_button(0), TR(L"ESC   WIEDERHOLEN", L"ESC   PLAY AGAIN"), t->hover == 1);
    button(table_button(1), TR(L"WEITER", L"CONTINUE"), t->hover != 1);
    write(SEMI, 22, 0xFF8A5A80, centred, 0, 1030, 1920, 40, TR(L"LEERTASTE weiter    ESC Kampf wiederholen    MAUS klicken", L"SPACE continue    ESC play again    MOUSE click"));
}
static void draw_page(const SHOWN *p, RectF figure, int mark) {
    if (p->page == RESULT) { draw_table(p, figure); return; }
    int l = list_of(p->page);
    if (is_name(p->page)) { draw_name(p); return; }
    if (form_of(p->page)) {
        draw_form(p);
        if (MOVES) write(SEMI, 22, 0xFF8A5A80, centred, 0, 1030, 1920, 40,
              TR(L"PFEILTASTEN wählen und ändern    ENTER bestätigen    RÜCKTASTE zurück    MAUS klicken, rechts zurück",
                 L"ARROWS choose and change    ENTER confirm    BACKSPACE back    MOUSE click, right button back"));
        return;
    }
    if (is_squad(squad_of(p->page))) draw_squad(p, figure, mark);
    else if (l >= 0) {
        const WCHAR *const *name = english ? list[l].name_en : list[l].name;
        panel(90, 70, 620, 920);
        header(134, 100, TR(list[l].title, list[l].title_en));
        if (p->beta) button(item_box(p->page, list[l].rows), L"DEBUG-KAMPF", p->row == list[l].rows);     // the main menu
        if (list[l].question) write(SEMI, 30, 0xFFA9B866, left, 134, 490, 532, 44, TR(list[l].question, list[l].question_en));
        for (int pass = 0; pass < 2; pass++)            // the chosen one last: its glow reaches over the neighbours
            for (int i = 0; i < list[l].rows; i++) if ((i == p->row) == pass) button(item_box(p->page, i), name[i], pass);
        write(SEMI, 24, 0xFFA9B866, left, 134, 860, 532, 36, L"FrontschweinCore");
        write(SEMI, 24, 0xFFC98FB5, left, 134, 898, 532, 36, TR(L"Mod von RatchCore", L"Mod by RatchCore"));
    } else {
        const WCHAR *const *team = english ? team_en : team_de;
        if (STAYS) {
            panel(90, 50, 1740, 960);
            header(134, 80, TR(L"TEAM WÄHLEN", L"CHOOSE YOUR TEAM"));
            box_shape(figure.x - 12, figure.y - 12, figure.w + 24, figure.h + 24, 14, 0, 0xFF6F7B3C, 4);
            for (int i = 0; i < 6; i++) button(item_box(TEAMS, i), team[i], FALSE);
            button(item_box(TEAMS, ITEM_BACK), TR(L"ZURÜCK", L"BACK"), FALSE);
            button(item_box(TEAMS, ITEM_NEXT), TR(L"WEITER", L"NEXT"), FALSE);
        }
        if (MOVES) {
            write(BOLD, 46, 0xFFFFFFFF, centred, figure.x - 150, figure.y - 100, figure.w + 300, 70, team[p->row]);
            button(item_box(TEAMS, p->row), team[p->row], TRUE);
        }
    }
    if (!MOVES) return;
    write(SEMI, 22, 0xFF8A5A80, centred, 0, 1030, 1920, 40,
          p->page == CAREER ? TR(L"PFEILTASTEN LINKS/RECHTS wählen    ENTER bestätigen    RÜCKTASTE zurück    MAUS klicken, rechts zurück",
                                 L"ARROWS LEFT/RIGHT choose    ENTER confirm    BACKSPACE back    MOUSE click, right button back") :
          TR(L"PFEILTASTEN wählen    ENTER bestätigen    RÜCKTASTE zurück    MAUS klicken, rechts zurück",
             L"ARROWS choose    ENTER confirm    BACKSPACE back    MOUSE click, right button back"));
}

// ---- window ----
static HWND owner, box;
static LRESULT CALLBACK box_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
    if (m == WM_DESTROY) { box = NULL; ready = 0; }
    return DefWindowProcA(h, m, w, l);
}
static void hide(HWND pointer) {
    EnterCriticalSection(&lock); place.s = 0; LeaveCriticalSection(&lock);
    if (box && IsWindowVisible(box)) ShowWindow(box, SW_HIDE);
    if (pointer && IsWindowVisible(pointer)) ShowWindow(pointer, SW_HIDE);
}
static DWORD WINAPI menu_thread(LPVOID self) {
    WNDCLASSA wc = { 0 }; MSG msg; static SHEET page, art, base; static SHOWN drawn, now, stays, key_; static int based = -1; POINT placed = { 0, 0 }; HWND pointer = NULL; int opened = 0;
    if (!load_fonts(self) || !load_picture(self, 40, &helmet) || !load_picture(self, 41, &logo) || GdipCreateStringFormat(0x1000, 0, &left)) {
        note("Menue: Bilder oder GDI+ fehlen, das Original bleibt"); return 0;
    }
    GdipSetStringFormatLineAlign(left, 1); GdipSetStringFormatLineAlign(right, 1);
    if (!replace_calls()) return 0;
    allow_all_ranks();
    if (all_ranks) like_the_campaign();
    modern_table();
    wc.lpfnWndProc = box_proc; wc.hInstance = self; wc.lpszClassName = "FCMenu"; RegisterClassA(&wc);
    wc.lpfnWndProc = DefWindowProcA; wc.lpszClassName = "FCMenuPointer"; RegisterClassA(&wc);
    note("Menue: neues Hauptmenue aktiv");
    for (;;) {
        MsgWaitForMultipleObjects(1, &changed, FALSE, box && IsWindowVisible(box) ? 10 : 50, QS_ALLINPUT);
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
        if (!box) {
            owner = NULL; pointer = NULL; EnumWindows(find_game, (LPARAM)&owner);
            if (!owner) continue;
            box = CreateWindowExA(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, "FCMenu", "", WS_POPUP, 0, 0, 10, 10, owner, NULL, self, NULL);
            if (!box) { note("Menue: Fenster konnte nicht erstellt werden"); return 0; }
            drawn.page = NONE;
        }
        RECT r; BOOL fits = !IsIconic(owner) && GetClientRect(owner, &r) && r.right >= 640 && r.bottom >= 480;
        SIZE size = { 0, 0 };
        if (fits) {
            size.cx = r.right; size.cy = r.bottom;
            if (size.cx != page.size.cx || size.cy != page.size.cy) {
                drawn.page = NONE;
                if (!(fits = sheet_make(&page, size, size.cx, size.cy))) page.size.cx = 0;
            }
        }
        ready = fits;
        EnterCriticalSection(&lock); now = shown; BOOL late = GetTickCount() - last_call > 150; LeaveCriticalSection(&lock);
        DWORD pid = 0; GetWindowThreadProcessId(GetForegroundWindow(), &pid);
        if (!fits || now.page == NONE || late) { hide(pointer); continue; }

        // the layout, and the game's picture inside the window (4:3 in the middle unless it is stretched)
        float s = size.cx / 1920.0f < size.cy / 1080.0f ? size.cx / 1920.0f : size.cy / 1080.0f;
        float ox = (size.cx - 1920 * s) / 2, oy = (size.cy - 1080 * s) / 2;
        float gw = stretched || size.cx * 3 < size.cy * 4 ? size.cx : size.cy * 4 / 3.0f, gh = stretched ? size.cy : gw * 3 / 4;
        float gx = (size.cx - gw) / 2, gy = (size.cy - gh) / 2;
        const int *hole = now.page == RESULT ? result_hole : holes[now.page != TEAMS];
        static int drawn_mark = -1; int mark = hover;
        int x0 = (int)(gx + hole[0] * gw / 640), y0 = (int)(gy + hole[1] * gh / 480), x1 = (int)(gx + hole[2] * gw / 640), y1 = (int)(gy + hole[3] * gh / 480);
        POINT p = { 0, 0 }, zero = { 0, 0 }; ClientToScreen(owner, &p);
        BLENDFUNCTION blend = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
        BOOL fresh = !same((const BYTE *)&now, (const BYTE *)&drawn, sizeof now) || mark != drawn_mark;
        if (fresh) {
            static int timed; DWORD start = GetTickCount();
            BOOL beside_helmet = list_of(now.page) >= 0;
            // the helmet is large: drawn once for each size, then copied
            if (beside_helmet && (art.size.cx != size.cx || art.size.cy != size.cy)) {
                if (!sheet_make(&art, size, size.cx, size.cy)) { art.size.cx = 0; continue; }
                g = art.graphics; GdipGraphicsClear(g, 0xFF170A18);
                GdipTranslateWorldTransform(g, ox, oy, 0); GdipScaleWorldTransform(g, s, s, 0);
                put(helmet, 0, 0, 770, 600, 820, 90, 1020, 795, 1);
                product_name(1438, 920);
                GdipFlush(g, 1);
            }
            drawn_mark = mark;
            RectF figure = { (x0 - ox) / s, (y0 - oy) / s, (x1 - x0) / s, (y1 - y0) / s };
            if (beside_helmet) {
                sheet_copy(&page, &art); g = page.graphics;
                GdipResetWorldTransform(g); GdipTranslateWorldTransform(g, ox, oy, 0); GdipScaleWorldTransform(g, s, s, 0);
                layer = 3;
            } else {
                // what the staying part depends on
                CopyMemory(&stays, &now, sizeof now);
                stays.page = squad_of(now.page); stays.row = stays.pig = stays.career = stays.cost = stays.swapping = stays.figure = 0;
                if (is_name(now.page)) ZeroMemory(stays.team, sizeof stays.team);
                stays.waiting = 0; ZeroMemory(stays.value, sizeof stays.value); if (form_of(now.page)) stays.swapping = 0;
                stays.beta = 0;
                if (base.size.cx != size.cx || base.size.cy != size.cy) {
                    based = -1;
                    if (!sheet_make(&base, size, size.cx, size.cy)) { base.size.cx = 0; continue; }
                }
                if (based < 0 || !same((const BYTE *)&stays, (const BYTE *)&key_, sizeof stays)) {
                    g = base.graphics;
                    GdipResetWorldTransform(g); GdipGraphicsClear(g, 0xFF170A18);
                    GdipTranslateWorldTransform(g, ox, oy, 0); GdipScaleWorldTransform(g, s, s, 0);
                    layer = 1; draw_page(&now, figure, -1); GdipFlush(g, 1);
                    CopyMemory(&key_, &stays, sizeof stays); based = 0;
                }
                sheet_copy(&page, &base); g = page.graphics;
                GdipResetWorldTransform(g); GdipTranslateWorldTransform(g, ox, oy, 0); GdipScaleWorldTransform(g, s, s, 0);
                layer = 2;
            }
            draw_page(&now, figure, mark); GdipFlush(g, 1);
            if (now.figure)
                for (int y = y0 < 0 ? 0 : y0; y < y1 && y < size.cy; y++)
                    for (int x = x0 < 0 ? 0 : x0; x < x1 && x < size.cx; x++) page.bits[y * size.cx + x] = 0;
            drawn = now;
            if (timed < 12) { char line[80]; timed++; wsprintfA(line, "Menue: Seite %d gezeichnet in %u ms", now.page, GetTickCount() - start); note(line); }
        }
        // A picture of this size is only handed to Windows when it changed: doing it all the time slows everything down
        if (fresh || !IsWindowVisible(box) || p.x != placed.x || p.y != placed.y) {
            UpdateLayeredWindow(box, NULL, &p, &size, page.dc, &zero, 0, &blend, ULW_ALPHA);
            placed = p;
        }
        EnterCriticalSection(&lock); place.x = p.x + ox; place.y = p.y + oy; place.s = s; place.page = now.page; LeaveCriticalSection(&lock);
        if (!IsWindowVisible(box)) {
            ShowWindow(box, SW_SHOWNOACTIVATE);
            if (opened++ < 3) { char line[120]; wsprintfA(line, "Menue wird angezeigt, Fenster %dx%d", size.cx, size.cy); note(line); }
        }
        // the game has no pointer
        POINT c; CURSORINFO ci; ci.cbSize = sizeof ci; RECT screen = { p.x, p.y, p.x + size.cx, p.y + size.cy };
        if (!pointer) {
            pointer = CreateWindowExA(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, "FCMenuPointer", "", WS_POPUP, 0, 0, POINTER_SIZE, POINTER_SIZE, box, NULL, self, NULL);
            if (pointer) draw_pointer(pointer);
        }
        BOOL own = pid == GetCurrentProcessId() && GetCursorPos(&c) && PtInRect(&screen, c) && !(GetCursorInfo(&ci) && (ci.flags & CURSOR_SHOWING) && ci.hCursor);
        if (pointer) {
            if (own) SetWindowPos(pointer, HWND_TOP, c.x - 3, c.y - 2, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
            else ShowWindow(pointer, SW_HIDE);
        }
    }
    return 0;
}

void start_menu(HMODULE self) {
    char ini[MAX_PATH + 32]; DWORD n = GetModuleFileNameA(self, ini, MAX_PATH);
    static const char *const key[4] = { "FigurLinks", "FigurOben", "FigurRechts", "FigurUnten" };
    while (n && ini[n - 1] != '\\') n--;
    lstrcpyA(ini + n, "FrontschweinCore.ini");
    debug_menu = GetPrivateProfileIntA("Start", "DebugKampf", 0, ini) == 1;
    for (int i = 0; i < 4; i++) {
        holes[0][i] = GetPrivateProfileIntA("Menue", key[i], holes[0][i], ini);
        char squad[32]; wsprintfA(squad, "Kader%s", key[i]);
        holes[1][i] = GetPrivateProfileIntA("Menue", squad, holes[1][i], ini);
    }
    stretched = GetPrivateProfileIntA("Menue", "Gestreckt", 0, ini);
    InitializeCriticalSection(&lock);
    changed = CreateEventA(NULL, FALSE, FALSE, NULL);
    HANDLE t = changed ? CreateThread(NULL, 0, menu_thread, self, 0, NULL) : NULL;
    if (t) CloseHandle(t);
    if ((t = CreateThread(NULL, 0, mouse_thread, NULL, 0, NULL))) CloseHandle(t);
}
