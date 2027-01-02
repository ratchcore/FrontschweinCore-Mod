// The team's music of a turn (music.c), on its own so that a running test build can take it from a new file (live.h)
int music_turn(void *sound, int number, int volume, int a, int b, int c);    // in place of the game's start of a turn's tune
int music_after(void *sound, int number, int volume, int a, int b, int c);   // and of the one after a battle
void music_step(const BYTE *keys);                                           // once per tick
void music_quiet(void);                                                      // stops what this copy plays itself
