#include "hud.h"
#include "newclass.h"
#include "skin.h"

#define U32(a) (*(volatile DWORD *)(a))
#define U8(a)  (*(volatile BYTE *)(a))
#define FIRST_TEAM  0x51F128
#define TEAM_SIZE   0x2A8
#define TEAMS_IN_BATTLE 0x5206F0    // 1: campaign
#define HEALTH_SET  0x4D1008        // byte: the level's health, halves of normal
#define ADD_PIG     0x498DE0        // thiscall(team of the battle, pig record, 10 more) -> pig
#define REINIT      0x467220        // thiscall(pig): health and weapons again
#define NAME_TEXT   0x431350        // thiscall(texts, number) -> string in the game's letters
#define SORT        0x468F80        // thiscall(pig): sorts its weapons for the weapon menu
#define HEALTH      140             // as shown in battle: Kampfkeiler 130, Hero 150

// Weapon number and shots, -1 without end
static const int kit[][2] = { { 3, -1 }, { 13, -1 }, { 29, -1 }, { 27, 3 }, { 37, 2 }, { 10, 2 }, { 50, 3 }, { 17, 2 }, { 53, 1 } };
#define KIT (int)(sizeof kit / sizeof *kit)

// which pig of which team is one: a team that was loaded again has other names or classes and loses it
static struct { BOOL on; BYTE name[16]; } chosen[8][8];
static BOOL place(const BYTE *record, int *team, int *pig) {
    DWORD at = (DWORD)record - FIRST_TEAM;
    if (at >= 8 * TEAM_SIZE || at % TEAM_SIZE < 0x70 || (at % TEAM_SIZE - 0x70) % 0x40 || (at % TEAM_SIZE - 0x70) / 0x40 >= 8) return FALSE;
    *team = at / TEAM_SIZE; *pig = (at % TEAM_SIZE - 0x70) / 0x40;
    return TRUE;
}
BOOL sturm_is(const BYTE *record) {
    int t, p;
    return place(record, &t, &p) && chosen[t][p].on && record[1] == STURM_BASE && same(chosen[t][p].name, record + 0x30, 16);
}
void sturm_set(const BYTE *record, BOOL on) {
    int t, p;
    if (!place(record, &t, &p)) return;
    chosen[t][p].on = on;
    for (int i = 0; i < 16; i++) chosen[t][p].name[i] = record[0x30 + i];
}

// the pigs of the running battle that are one
static DWORD battle[32];
static int find(DWORD pig) { for (int i = 0; i < 32; i++) if (battle[i] == pig) return i; return -1; }
static void equip(DWORD pig) {
    if (U32(pig + 0x19C) != STURM_BASE) return;
    int health = HEALTH * 128 * U8(HEALTH_SET) / 2;         // 128 = one point of health
    if (U32(pig + 0x4C) == U32(pig + 0x3B8)) U32(pig + 0x4C) = health;     // else the level gave it less to start with
    U32(pig + 0x3B8) = health;
    if (!U8(pig + 0x2E8)) return;                                          // a level without weapons stays one
    for (int i = 0; i < 15; i++) {
        DWORD at = pig + 0x234 + i * 12;
        U32(at) = i < KIT ? kit[i][0] : 0; U32(at + 4) = i < KIT ? kit[i][1] : 0; U8(at + 8) = 0;
    }
    U8(pig + 0x2E8) = KIT;
    ((void (__attribute__((thiscall)) *)(DWORD))SORT)(pig);
}
typedef DWORD (__attribute__((thiscall)) *ADD)(DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD);
// A test battle: the same five pigs in every team
int sturm_test;
void sturm_test_pig(BYTE *record) {
    static const BYTE jobs[2][5] = {
        { STURM_BASE, 4, 14, 16, 13 },      // Sturmkeiler, Kampfkeiler, hero, legend, surgeon
        { 14, 4, 1, 10, 13 } };             // Debug-Kampf: hero, Kampfkeiler, gunner, spy, surgeon
    const BYTE *job = jobs[sturm_test == TEST_DEBUG];
    int t, p;
    if (!place(record, &t, &p) || p >= 5) return;
    record[1] = job[p];
    sturm_set(record, sturm_test != TEST_DEBUG && p == 0);
}
static DWORD __attribute__((thiscall)) add_pig(DWORD team, DWORD record, DWORD b, DWORD c, DWORD d, DWORD e, DWORD f, DWORD h, DWORD i, DWORD j, DWORD k, DWORD l) {
    if (sturm_test && U32(TEAMS_IN_BATTLE) == (sturm_test == TEST_DEBUG ? 2 : 3)) sturm_test_pig((BYTE *)record);
    BOOL one = U32(TEAMS_IN_BATTLE) > 1 && sturm_is((const BYTE *)record);
    DWORD pig = ((ADD)ADD_PIG)(team, record, b, c, d, e, f, h, i, j, k, l);
    if (!pig) return pig;
    int old = find(pig);                        // the memory of a pig of an earlier battle
    if (old >= 0) battle[old] = 0;
    if (one) {
        int free_ = find(0);
        if (free_ >= 0) { battle[free_] = pig; equip(pig); skin_give(pig); note("Sturmkeiler zieht in den Kampf"); }
    }
    modern_give(pig);                           // after him: his figure has left the team's page by then
    return pig;
}
static void __attribute__((thiscall)) reinit(DWORD pig) {
    ((void (__attribute__((thiscall)) *)(DWORD))REINIT)(pig);
    if (find(pig) >= 0) equip(pig);
}
// "STURMKEILER" in the game's letters: 'A' is 34, 0 ends
const BYTE sturm_title[] __attribute__((used)) = { 'S' - 31, 'T' - 31, 'U' - 31, 'R' - 31, 'M' - 31, 'K' - 31, 'E' - 31, 'I' - 31, 'L' - 31, 'E' - 31, 'R' - 31, 0 };
static int __attribute__((used)) __cdecl named(DWORD pig) { return pig && find(pig) >= 0; }
extern void name_hook(void);
// where the battle asks for the name of a class: esi is the pig
__asm__("_name_hook: pushal\n pushl %esi\n call _named\n addl $4, %esp\n testl %eax, %eax\n popal\n jz 1f\n movl $_sturm_title, 4(%esp)\n"
        "1: pushl $0x431350\n ret\n");

BOOL sturm_hooks(void) {
    static const struct { DWORD at, to; } site[6] = { { 0x4A5E7E, ADD_PIG }, { 0x4A6110, ADD_PIG }, { 0x4A649A, ADD_PIG }, { 0x4A696D, ADD_PIG },
        { 0x468B29, REINIT }, { 0x45A7F9, NAME_TEXT } };
    DWORD mine[6] = { (DWORD)add_pig, (DWORD)add_pig, (DWORD)add_pig, (DWORD)add_pig, (DWORD)reinit, (DWORD)name_hook }, old;
    for (int i = 0; i < 6; i++) {
        MEMORY_BASIC_INFORMATION m;
        if (!VirtualQuery((void *)site[i].at, &m, sizeof m) || m.State != MEM_COMMIT || U8(site[i].at) != 0xE8 || U32(site[i].at + 1) != site[i].to - site[i].at - 5) {
            note("Sturmkeiler: unerwarteter Code, nicht eingebaut"); return FALSE; }
    }
    for (int i = 0; i < 6; i++) {
        if (!VirtualProtect((void *)site[i].at, 5, PAGE_EXECUTE_READWRITE, &old)) return FALSE;
        U32(site[i].at + 1) = mine[i] - site[i].at - 5;
        VirtualProtect((void *)site[i].at, 5, old, &old);
        FlushInstructionCache(GetCurrentProcess(), (void *)site[i].at, 5);
    }
    skin_hooks();
    return TRUE;
}
