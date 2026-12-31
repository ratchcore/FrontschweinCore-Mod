// The Sturmkeiler: a class of its own for multiplayer. The game has no free class number, so such a pig stays a
// Kampfkeiler (class 4) for the game, and the plugin remembers which pig is one.
enum { STURM_BASE = 4, STURM = 17 };            // STURM: its number in the menu, above the game's 0 to 16
BOOL sturm_is(const BYTE *record);              // record of a pig in a team: +1 class, +0x30 name
void sturm_set(const BYTE *record, BOOL on);
BOOL sturm_hooks(void);                         // health, weapons and name in battle
void sturm_test_pig(BYTE *record);              // gives a record of a team the fixed class of its place
enum { TEST_STURM = 1, TEST_DEBUG = 2 };
extern int sturm_test;                           // a test battle with fixed pigs: "Sturmkeiler Gameplay Beta" or "Debug-Kampf"
