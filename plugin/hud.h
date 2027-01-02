#include <windows.h>
void note(const char *text);                                    // line in FrontschweinCore.log
extern int english;                                             // FC_LANG=en: the plugin's own texts and pictures
#define TR(de, en) (english ? (en) : (de))
BOOL same(const BYTE *a, const BYTE *b, int n);
BOOL CALLBACK find_game(HWND h, LPARAM param);                  // EnumWindows: stores the game's window in *(HWND *)param
BYTE *renderer(void);                                           // _d3d.dll once HogsFix is done with it, else NULL
void start_hud(HMODULE self, const char *launcher_version);     // FPS display
void start_inventory(HMODULE self);                             // weapon menu
BOOL inventory_shown(void);
int inventory_cell(POINT p);                                    // 0 to 15 at this point of the screen, or -1
BOOL inventory_middle(POINT *p);                                // of the chosen cell
void start_pause(HMODULE self);                                 // pause menu
void fix_texts(void);
BOOL pause_shown(void);
enum { PAUSE_GO_ON, PAUSE_VOLUME, PAUSE_EFFECTS, PAUSE_SPEECH, PAUSE_QUIT, PAUSE_NO, PAUSE_YES, PAUSE_MUSIC };
// The music's slider is the mod's own, between the master volume and the effects: the game does not know it. While it is
// chosen, the game's own choice rests on the master volume and controls.c keeps the direction keys from it.
extern volatile int pause_music_row;
int pause_hit(POINT p, int *percent);                           // one of these at this point of the screen, or -1; percent: on a volume
void start_gauges(HMODULE self, int which);                      // sum of 1 weapon and aim, 2 power, 4 time
void start_controls(HMODULE self, int percent);                 // keyboard and mouse
int hud_scale(void);                                            // 50 to 150
// settings.c: sizes in percent, then what is shown (0 or 1)
enum { SIZE_HUD, SIZE_MAP, SIZE_FPS, SIZE_BAR, SHOW_HUD, SHOW_MAP, SHOW_FPS, SHOW_BAR, WARN_TIME, SHOW_LAST, SHOW_SCOPE, SHOW_SPRINT, SIZE_MUSIC, SETTINGS_COUNT };
void load_settings(HMODULE self);
int setting(int which);
void change_setting(int which, int to);                         // and saves it
void start_map(HMODULE self);                                   // the map of the battle
void start_scope(HMODULE self);                                 // the sights of a rifle
void scope_show(BOOL on, int degrees);                          // every tick: looks through them
void start_teambar(HMODULE self);                               // the health of the teams at the top
void start_tags(HMODULE self);                                  // what stands over the pigs
void start_music(void);                                         // the team's tune also in a person's turn
// sprint.c: once per tick of a person's turn
void sprint_tick(DWORD game, DWORD pig, BOOL fresh_turn, BOOL may, BOOL walking, BOOL shift);
void start_sprint(HMODULE self);
BOOL map_place(LONG *top);      // map.c: the upper edge of the map's window on the screen, FALSE while it is not shown
void volume_tick(void);                                         // once per tick, in the game's thread
void music_tick(const BYTE *keys);                                // once per tick, in the game's thread

BOOL controls_on(void);
#define POINTER_SIZE 40
BOOL draw_pointer(HWND h);                                      // the arrow into a layered window
void start_menu(HMODULE self);                                  // main menu and choice of the team
void start_title(HMODULE self);                                 // start screen ("press a key"), with the main menu
void hook_title(void);                                          // once the game asks for its start dialog
