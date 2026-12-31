// The battle of "Debug-Kampf" (main menu, see menu.c): no time limit for a turn. The turn still ends with a shot or with
// passing; the retreat after a shot runs as usual. The game keeps the end of the turn at G + 0x490 and its clock at
// G + 0x4CC (both 1/100 s), the length of a turn at G + 0x494: as long as nothing is shot, the end is moved along.
#include "hud.h"
#include "debug.h"

#define U32(a) (*(volatile DWORD *)(a))
#define U8(a)  (*(volatile BYTE *)(a))
#define GAME   U32(0x537F24)
#define TEAMS_IN_BATTLE 0x5206F0

BOOL debug_battle;

// once per tick, in the game's thread
void debug_tick(void) {
    static BOOL shot; static DWORD logged; static int lines;
    DWORD game = GAME;
    if (!debug_battle || !game || U32(TEAMS_IN_BATTLE) != 2) { shot = FALSE; return; }
    DWORD state = U32(game + 0x510);
    BOOL retreat = state == 12 || (state == 6 && U32(game + 0x4F0) && !U8(game + 0x516));
    if (retreat) shot = TRUE;
    else if (state == 0 || state == 1 || state == 4 || state == 5) shot = FALSE;       // the next turn
    // the first battle writes down the numbers, to see in the log whether they are the ones described above
    if (lines < 40 && GetTickCount() - logged > 3000) {
        char text[120]; lines++; logged = GetTickCount();
        wsprintfA(text, "Debug: Zustand %u, Ende %d, Uhr %d, Zug %d, Rueckzug %d, geschossen %d", state,
                  (int)U32(game + 0x490), (int)U32(game + 0x4CC), (int)U32(game + 0x494), (int)U32(game + 0x4F0), shot);
        note(text);
    }
    int whole = (int)U32(game + 0x494);
    if (!shot && whole > 0 && (state == 4 || state == 5 || state == 6 || state == 10 || state == 11))
        U32(game + 0x490) = U32(game + 0x4CC) + whole;
}
