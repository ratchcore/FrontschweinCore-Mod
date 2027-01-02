// Keyboard and mouse as in newer games, started by FC_MOUSE=<speed of the mouse in percent>.
//
// W A S D, space and tab are turned into the keys that are set in the game's options, inside the picture of the keyboard
// the game asks for once per tick. So the settings, HogsFix' gamepad and network games keep working. The game does not know
// a mouse: a thread of its own collects its movement, and the same place in the game's tick turns the pig with it.
//
// HogsFix redirects the call of READ_KEYS and compares the bytes there first, so only the function itself is changed.
#include "hud.h"
#include "gdip.h"

#define U32(a) (*(volatile DWORD *)(a))
#define U8(a)  (*(volatile BYTE *)(a))
#define S16(a) (*(volatile short *)(a))
#define GAME        U32(0x537F24)
#define CAMERA      U32(0x537F98)
#define MAIN_MENU   U32(0x51F120)
#define SCOPE       U32(0x51C4F8)   // +0x1172C zoom, 0 to 0xFFF
#define READ_KEYS   0x44CBB0        // BYTE (cdecl)(BYTE keys[256]), 0x80 = pressed, index = DirectInput code
#define TURN        0x46AF30        // thiscall with the pig: + = right, 4096 = once around
#define AIM         0x46A7F0        // the same for the height of the weapon
#define CAN_AIM     0x467A10
#define SOUND       U32(0x51BBD4)   // +0x18 speech on
#define SET_ALL     0x43DE40        // volume, 0 to 100
#define SET_EFFECTS 0x43DE90
#define SET_ANIM    0x471EF0        // thiscall(pig, animation, time, mode: 1 once / 0xFFFF loop, blend)
#define PLAY_SOUND  0x43A9D0        // thiscall(SOUND, id, volume, pitch, 0, 0, 0, 0, 0, x | height << 16, z)
#define PLACE       0x4A0B50        // cdecl(camera, position, target): 3 numbers each, x, height, z
#define PLACE_CALL1 0x4A24FB
#define PLACE_CALL2 0x4A2263

#define NEEDLE      U32(0x51D394)   // aim - 0x400
// Modes of the camera while it looks along the weapon
#define SIGHTS(mode) ((mode) == 0xE || (mode) == 0x11)

// Numbers of the actions in the table of keys at player + 0x108
enum { FORWARD, BACK, LEFT, RIGHT, CANCEL, FIRE, JUMP, WEAPONS, LOOK, NOTHING = -1 };
// G + 0x510
enum { QUESTION = 0, WAITING = 1, GET_READY = 4, CHOOSE_PIG = 5, TURN_RUNS = 6, PAUSE = 8, WEAPON_MENU = 10, JUMPING = 11 };
enum { DIK_TAB = 0x0F, DIK_W = 0x11, DIK_A = 0x1E, DIK_S = 0x1F, DIK_D = 0x20, DIK_G = 0x22, DIK_H = 0x23, DIK_ALT = 0x38, DIK_SPACE = 0x39, DIK_LSHIFT = 0x2A, DIK_RSHIFT = 0x36, DIK_ALTGR = 0xB8 };

typedef void (__attribute__((thiscall)) *CHANGE)(void *, int);
typedef BYTE (__attribute__((thiscall)) *ASK)(void *);
typedef void (__attribute__((thiscall)) *SET_VOLUME)(void *, int);
typedef void (__cdecl *PLACE_CAMERA)(void *, short *, short *);
typedef void (__attribute__((thiscall)) *ANIMATE)(void *, int, int, int, int);
typedef void (__attribute__((thiscall)) *PLAY)(void *, int, int, int, int, int, int, int, int, DWORD, DWORD);

// ---- shared by the mouse's thread and the game's ----
static volatile LONG moved_x, moved_y;      // since the last tick
static volatile LONG wheel;                 // the same, 120 = one notch away from the player
static volatile LONG button[2], clicks[2];  // left, right: held now / pressed since the last tick
static volatile DWORD last_tick;            // no more ticks: no battle
static volatile LONG menu_open, paused, pause_menu;
static int speed;                           // percent

// ---- the game's thread ----
static BOOL orbiting;                       // the right button looks around the pig
static float orbit;                         // how far around the pig the camera is moved; 4096 = once around, + = the view turns right
static float height; static BOOL own_height;        // angle of the camera above the pig that was chosen with the mouse
static BYTE (__cdecl *read_keys)(BYTE *);

// ---- the free camera (FC_FREECAM=1) ----
// As in newer games: the mouse moves the camera around the pig, W A S D walk where the camera looks, and the pig turns
// that way. With a weapon out the pig turns to where the camera looks and both work as before, for aiming.
static BOOL freecam;                        // switched on
static BOOL free_now;                       // and in use: a person's pig on foot, nothing in its hands
static BOOL view_known;                     // view is set, else the camera is still where the game puts it
static float view;                          // direction the camera looks, like the pig's heading (4096 = once around)
static float pitch; static BOOL pitch_known;        // angle of the camera above the pig
static float zoom = 1;                      // distance, compared to the game's own
static int to_turn;                         // the pig still has to turn this far to the view, after a weapon was taken out

static int limit(int v, int most) { return v > most ? most : v < -most ? -most : v; }

static BOOL menu_choose(DWORD game, int cell) {
    if (cell < 0 || cell > 15 || U32(game + 0x460) != 1 || U32(game + cell * 12 + 8) == 0) return FALSE;
    U32(game + 0x464) = cell / 4; U32(game + 0x468) = cell % 4;
    return TRUE;
}

// The new pause menu: chooses what is under the pointer and returns it
static int dragging = -1;                   // the volume that follows the pointer while the button is held
static void set_volume(int which, int percent) {
    if (which == PAUSE_MUSIC) change_setting(SIZE_MUSIC, percent);
    else if (SOUND) ((SET_VOLUME)(which == PAUSE_VOLUME ? SET_ALL : SET_EFFECTS))((void *)SOUND, percent);
}
static int pause_choose(DWORD game, int *percent) {
    POINT p; int hit;
    if (!GetCursorPos(&p) || (hit = pause_hit(p, percent)) < 0) return -1;
    if ((hit == PAUSE_NO || hit == PAUSE_YES) != (U8(game + 0x474) == 1)) return -1;        // the picture is older than the game
    if (hit == PAUSE_MUSIC) { pause_music_row = 1; U8(game + 0x475) = PAUSE_VOLUME; return hit; }
    pause_music_row = 0;
    if (hit >= PAUSE_NO) U8(game + 0x476) = hit == PAUSE_YES; else U8(game + 0x475) = hit;
    return hit;
}

// What a key or button does is decided when it goes down and stays until it is released. Otherwise a tab that opened the
// weapon menu would close it in the next tick, and the space that chose a weapon would make the pig jump.
enum { SPACE, TAB, MOUSE_LEFT, MOUSE_RIGHT, INPUTS };
static int decide(int input, DWORD game, DWORD pig, DWORD state) {
    switch (state) {
    case TURN_RUNS: case JUMPING:
        if (input == MOUSE_RIGHT && !freecam && !(pig && U32(pig + 0x2F4))) { orbiting = TRUE; return NOTHING; }
        return input == SPACE ? JUMP : input == TAB ? WEAPONS : input == MOUSE_LEFT ? FIRE : LOOK;
    case WEAPON_MENU:
        if (input == MOUSE_LEFT) {
            POINT p;
            if (!inventory_shown()) return FIRE;        // the original menu: takes what the keys have chosen
            return GetCursorPos(&p) && menu_choose(game, inventory_cell(p)) ? FIRE : NOTHING;
        }
        return input == SPACE ? FIRE : CANCEL;
    case WAITING: case GET_READY:
        return input == SPACE || input == MOUSE_LEFT ? FIRE : NOTHING;
    case PAUSE:
        if (input == MOUSE_LEFT) {
            int percent, hit = pause_choose(game, &percent);
            if (hit == PAUSE_VOLUME || hit == PAUSE_EFFECTS || hit == PAUSE_MUSIC) { dragging = hit; set_volume(hit, percent); return NOTHING; }
            if (hit == PAUSE_SPEECH) return SOUND && U8(SOUND + 0x18) ? LEFT : RIGHT;
            return hit < 0 ? NOTHING : FIRE;
        }
        return input == SPACE ? FIRE : NOTHING;
    default:                                // a click must not answer a question or leave the battle
        return input == SPACE ? FIRE : NOTHING;
    }
}

static float angle_of(float y, float x);
// + = to the right of the pig
static int towards(DWORD pig, float heading) { return (((int)U32(pig + 0x174) - (int)heading + 2048) & 0xFFF) - 2048; }
static void turn_pig(DWORD pig, int by) {
    if (!by) return;
    ((CHANGE)TURN)((void *)pig, by);
    U32(pig + 0x344) = limit((int)U32(pig + 0x344), 32);
}
// Returns TRUE while the camera is free; walk: W, S, A, D. They are then not passed on, only "forward" once the pig
// looks about the right way.
static BOOL free_look(DWORD game, DWORD pig, DWORD state, const BOOL *walk, BOOL *forward, int dx, int dy) {
    static DWORD last_pig; static BOOL armed_before, touched, told;
    DWORD camera = CAMERA, kind = pig ? U32(pig + 0x2EC) : 0;
    int notches = InterlockedExchange(&wheel, 0);
    *forward = FALSE;
    // the camera stays where it is while a menu is open
    if (pig == last_pig && (state == WEAPON_MENU || state == PAUSE)) return FALSE;
    // a new turn starts behind the pig
    if (pig != last_pig || state == WAITING || state == GET_READY) { last_pig = pig; view_known = FALSE; pitch_known = FALSE; to_turn = 0; armed_before = FALSE; touched = FALSE; }
    BOOL may = freecam && pig && camera && (state == TURN_RUNS || state == JUMPING) && U8(game + 0x320) != 1
        && U8(game + 0x51A) != 1 && U8(game + 0x51B) != 1 && kind != 3 && kind != 4 && !U32(pig + 0x170) && U32(camera + 0x84) == 4;
    BOOL armed = pig && U8(pig + 0x2FD) == 1;                  // from the moment a weapon is taken out until it is put away
    BOOL locked = pig && (kind == 5 || U8(pig + 0x2FC) == 1);  // in the air or busy with the weapon: no turning, no walking
    if (!may) { free_now = FALSE; if (kind == 3 || kind == 4) view_known = FALSE; return FALSE; }
    for (; notches >= 120; notches -= 120) zoom *= .85f;
    for (; notches <= -120; notches += 120) zoom /= .85f;
    zoom = zoom < .45f ? .45f : zoom > 1.6f ? 1.6f : zoom;
    if (!view_known) { view = (float)U32(pig + 0x174); view_known = TRUE; armed_before = armed; }
    // until the mouse or a key is used, the game's camera stays as it is, so it still glides to the next pig
    if (dx || dy || notches || walk[0] || walk[1] || walk[2] || walk[3]) touched = TRUE;
    if (!touched) { view = (float)U32(pig + 0x174); pitch_known = FALSE; }
    if (armed) {
        if (!armed_before) to_turn = touched ? towards(pig, view) : 0;
        armed_before = TRUE;
        free_now = to_turn != 0;                    // the camera waits until the pig has turned into its view
        if (to_turn) { if (!locked) { int step = limit(to_turn, 512); turn_pig(pig, step); to_turn -= step; } }
        else view = (float)U32(pig + 0x174);        // then it is behind the pig as usual
        return FALSE;
    }
    armed_before = FALSE; free_now = touched; to_turn = 0;
    if (touched && !told) { told = TRUE; note("Steuerung: freie Kamera"); }
    float step = speed * .005f;
    view -= dx * step;
    while (view < 0) view += 4096;
    while (view >= 4096) view -= 4096;
    pitch += dy * step;
    int ahead = (walk[0] ? 1 : 0) - (walk[1] ? 1 : 0), right = (walk[3] ? 1 : 0) - (walk[2] ? 1 : 0);
    if ((ahead || right) && state == TURN_RUNS && !locked) {
        float wanted = view - angle_of((float)right, (float)ahead) * (4096 / 6.2831853f);
        int off = towards(pig, wanted), turn = limit(off, 384);
        turn_pig(pig, turn);
        off -= turn;
        *forward = off < 512 && off > -512;
    }
    return TRUE;
}

#define SLACK 24            // counts of the mouse; a modern one reports hundreds for a centimetre
static int pull(int *away, int by) {
    int to = *away + by, move = to > SLACK ? to - SLACK : to < -SLACK ? to + SLACK : 0;
    *away = to - move;
    return move;
}

static void turn_with_mouse(DWORD game, DWORD player, DWORD pig, DWORD state, int dx, int dy) {
    static float rest_x, rest_y;            // parts of a step that are left
    static float glide_x, glide_y;          // through the sights: movement that is still to come
    static int slack_x, slack_y;            // and how far the mouse is from where the aim stands
    DWORD camera = CAMERA, kind, mode;
    if (state != TURN_RUNS || !pig || !camera || U8(game + 0x320) == 1 || U8(game + 0x51A) == 1 || U8(game + 0x51B) == 1) { rest_x = rest_y = glide_x = glide_y = 0; slack_x = slack_y = 0; return; }
    // Nothing here is sent to the other computers of a network game, so the mouse only turns in a battle on this one
    mode = U32(camera + 0x84); kind = U32(pig + 0x2EC);
    float step = speed * .005f;             // 100 %: 8192 steps of the mouse are once around
    if (mode == 0xE || mode == 0x11) {
        step *= .5f;
        if (U32(pig + 0x2F4) == 0x0B && SCOPE) {
            int zoom = (int)U32(SCOPE + 0x1172C);
            if (zoom > 0 && zoom < 0x1000) { step *= (0x1000 - zoom) / 4096.f; if (step < .02f) step = .02f; }
        }
    }
    if (SIGHTS(mode)) {
        // The view is magnified: a shaking hand would show as a shaking picture. So the aim hangs on the mouse with some
        // slack: it only follows once the mouse is that far away, and going back and forth within it moves nothing at all.
        // It is also slower here, and what was moved arrives softly over the next ticks.
        dx = pull(&slack_x, dx); dy = pull(&slack_y, dy);
        glide_x += dx * step * .5f; glide_y += dy * step * .5f;
        float x_now = glide_x * .6f, y_now = glide_y * .6f;
        if (glide_x < 1 && glide_x > -1) x_now = glide_x;   // no creeping afterwards
        if (glide_y < 1 && glide_y > -1) y_now = glide_y;
        glide_x -= x_now; glide_y -= y_now;
        rest_x += x_now; rest_y += y_now;
    } else {
        glide_x = glide_y = 0; slack_x = slack_y = 0;
        rest_x += dx * step; rest_y += dy * step;
    }
    int x = (int)rest_x, y = (int)rest_y;
    rest_x -= x; rest_y -= y;
    if (orbiting) { orbit += x; height += y; return; }
    BOOL can_aim = ((ASK)CAN_AIM)((void *)pig);
    if (mode == 0x12) {                     // looking around: the camera's own angles
        if (y) S16(camera + 0x76) = limit(S16(camera + 0x76) + y, 0x2BC);
        if (!U32(pig + 0x2F4)) { if (x) S16(camera + 0x78) = limit(S16(camera + 0x78) - x, 0x400); return; }
    } else if (can_aim) { if (y) ((CHANGE)AIM)((void *)pig, limit(-y, 0x200)); }
    else height += y;
    // Vehicles and guns stay as slow as with the keys. HogsFix' pictures between two ticks need less than 600.
    if ((kind == 3 || kind == 4) && !U32(pig + 0x170)) return;
    x = limit(x, kind == 3 || kind == 4 ? 32 : 590);
    if (!x) return;
    ((CHANGE)TURN)((void *)pig, x);
    // This only sets how fast the legs move while turning; a key gives at most 32. Through the sights the legs stay still:
    // the view is fixed to the pig and would shake with every start and stop of that animation.
    if (kind != 3 && kind != 4) U32(pig + 0x344) = SIGHTS(mode) ? 0 : limit((int)U32(pig + 0x344), 32);
}

// ---- G: the pig thinks as long as the key is held. H: it scrapes the ground once. ----
// Both are animations the game plays by itself for a pig that is left standing; their own sounds come with them.
// A pig's animation ends after the given number of rounds. Thinking gets two, topped up in every tick while the key is
// held, so it also ends by itself if this is not called any more.
enum { STAND = 0x1B, KICK = 0x1C, THINK = 0x38, HMMM = 69, ONCE = 1, ROUNDS = 2 };
static BOOL can_emote;                  // the game's code is as expected
static DWORD thinker;                   // the pig that was made to think
static BOOL thought, kicked;            // for this press of the key it is done
static void forget_emote(void) { thinker = 0; thought = kicked = FALSE; }

// the animations of a pig that is just standing; walking, jumping, being hit and so on have others
static BOOL standing(DWORD animation) { return (animation >= 0x1B && animation <= 0x25) || animation == THINK || animation == 0x4B || animation == 0x4C; }
static void animate(DWORD pig, int animation, int mode) { ((ANIMATE)SET_ANIM)((void *)pig, animation, 0, mode, 1); }
static void hmmm(DWORD pig) {
    DWORD body = U32(pig + 0x18);
    if (!SOUND || !body) return;
    const float *at = (const float *)(body + 4);       // x, height, z
    ((PLAY)PLAY_SOUND)((void *)SOUND, HMMM, 50, 100, 0, 0, 0, 0, 0,
        (WORD)(short)(int)at[0] | (DWORD)(WORD)(short)(int)at[1] << 16, (WORD)(short)(int)at[2]);
}
// pig: the one of the person at this computer, or 0; busy: something else is being done with it
static void emote(DWORD pig, DWORD state, BOOL think, BOOL kick, BOOL busy) {
    if (!can_emote || state == PAUSE) return;
    DWORD kind = pig ? U32(pig + 0x2EC) : 0;
    BOOL may = pig && !busy && state == TURN_RUNS && U8(GAME + 0x320) != 1              // not in a network battle
        && kind <= 1 && !U32(pig + 0x170)                                               // not in a vehicle or gun
        && !U8(pig + 0x2FD) && standing(U32(pig + 0x36C));                              // no weapon out
    // only take back what is still ours: walking or being hit has set its own animation meanwhile
    if (thinker && (!may || !think || pig != thinker)) {
        if (U32(thinker + 0x36C) == THINK) animate(thinker, STAND, ONCE);
        thinker = 0;
    }
    if (may && think) {
        if (U32(pig + 0x36C) != THINK) {
            animate(pig, THINK, ROUNDS); thinker = pig;
            if (!thought) { hmmm(pig); thought = TRUE; }
        } else if (thinker) U32(pig + 0x364) = ROUNDS;
    } else if (may && !think && kick && !kicked && U32(pig + 0x36C) != KICK) animate(pig, KICK, ONCE);
    if (!think) thought = FALSE;
    kicked = kick;
}

static short seen_at[3], seen_to[3]; static int placings;   // what the game last gave its camera, for the log

static void follow_sights(BOOL person, DWORD pig, DWORD state, int dx, int dy) {
    static DWORD told_mode, told_weapon; char line[200];
    DWORD camera = CAMERA, mode = camera ? U32(camera + 0x84) : 0, weapon = pig ? U32(pig + 0x2F4) : 0;
    if (person && weapon && (mode != told_mode || weapon != told_weapon)) {
        told_mode = mode; told_weapon = weapon;
        wsprintfA(line, "Visier: Kamera %u, Waffe %u", mode, weapon); note(line);
    }
    BOOL on = person && state == TURN_RUNS && SIGHTS(mode);   // whatever the weapon: machine guns too
    int turn = 0;
    if (on) { turn = (int)((NEEDLE + 0x400) & 0xFFF); if (turn >= 0x800) turn -= 0x1000; turn = turn * 360 / 4096; }
    scope_show(on, limit(turn, 90));
    // for the search for what still shakes: the mouse and where the aim stands, a limited number of ticks
    static int lines;
    if (on && lines < 900) {
        lines++;
        wsprintfA(line, "Zielen: t=%u maus=%d,%d blick=%u hoehe=%u kamera=%d,%d n=%d ort=%d,%d,%d ziel=%d,%d,%d", GetTickCount(), dx, dy,
                  U32(pig + 0x174), NEEDLE, S16(camera + 0x76), S16(camera + 0x78), placings,
                  seen_at[0], seen_at[1], seen_at[2], seen_to[0], seen_to[1], seen_to[2]);
        note(line);
    }
}

// The music's row of the pause menu, worked with the direction keys as the others are. key: the player's keys. Up and
// down pass between it and its neighbours, left and right change it; the game sees none of that.
static void music_row(DWORD game, BYTE *keys, const volatile WORD *key) {
    static const int way[4] = { FORWARD, BACK, LEFT, RIGHT };
    static BOOL before[4], kept[4];         // kept: taken from the game until it is released
    BOOL down[4], went[4];
    for (int i = 0; i < 4; i++) {
        down[i] = key[way[i]] < 256 && (keys[key[way[i]]] & 0x80);
        went[i] = down[i] && !before[i]; before[i] = down[i];
        if (!down[i]) kept[i] = FALSE;
    }
    int row = U8(game + 0x475);
    if (pause_music_row && row != PAUSE_VOLUME) pause_music_row = 0;
    if (!pause_music_row) {
        if (went[1] && row == PAUSE_VOLUME) { pause_music_row = 1; kept[1] = TRUE; }
        else if (went[0] && row == PAUSE_EFFECTS) { pause_music_row = 1; U8(game + 0x475) = PAUSE_VOLUME; kept[0] = TRUE; }
    } else {
        if (went[0]) { pause_music_row = 0; kept[0] = TRUE; }
        else if (went[1]) { pause_music_row = 0; U8(game + 0x475) = PAUSE_EFFECTS; kept[1] = TRUE; }
        else if (went[2] || went[3]) change_setting(SIZE_MUSIC, setting(SIZE_MUSIC) / 5 * 5 + (went[3] ? 5 : -5));
        for (int i = 0; i < 4; i++) if (down[i]) kept[i] = TRUE;
    }
    for (int i = 0; i < 4; i++) if (kept[i] && down[i]) keys[key[way[i]]] = 0;
}

static BYTE __cdecl keys_read(BYTE *keys) {
    static const BYTE moves[][2] = { { DIK_W, FORWARD }, { DIK_S, BACK }, { DIK_A, LEFT }, { DIK_D, RIGHT } };
    static int doing[INPUTS] = { NOTHING, NOTHING, NOTHING, NOTHING }; static BOOL down[INPUTS]; static DWORD last_state; static POINT last;
    BYTE ok = read_keys(keys);
    DWORD game = GAME, player = game ? U32(game + 0x4FC) : 0, state = game ? U32(game + 0x510) : 0;
    int dx = InterlockedExchange(&moved_x, 0), dy = InterlockedExchange(&moved_y, 0);
    if (GetTickCount() - last_tick > 500) dx = dy = 0;           // collected while a battle was loading
    BOOL now[INPUTS]; now[MOUSE_LEFT] = InterlockedExchange(&clicks[0], 0) || button[0]; now[MOUSE_RIGHT] = InterlockedExchange(&clicks[1], 0) || button[1];
    // 0 = a person at this computer; + 0x43C and + 0x43D: menu and typing in a network game
    BOOL here = !MAIN_MENU && player && !((int (__attribute__((thiscall)) *)(void *))U32(U32(player) + 0x18))((void *)player);
    static BOOL told_menu, told_here;
    if (MAIN_MENU && player && !told_menu) { told_menu = TRUE; note("Steuerung: Tastatur wird gelesen, aber im Hauptmenue"); }
    if (here && !told_here) { told_here = TRUE; note("Steuerung: Mensch am Zug, Tasten werden umgesetzt"); }
    if (!MAIN_MENU && game) { last_tick = GetTickCount(); paused = state == PAUSE || state == QUESTION; menu_open = here && state == WEAPON_MENU; pause_menu = here && state == PAUSE; }
    if (!ok || !here || (U8(game + 0x320) == 1 && (U8(game + 0x43C) || U8(game + 0x43D)))) {
        for (int i = 0; i < INPUTS; i++) { doing[i] = NOTHING; down[i] = TRUE; }        // what is held now does nothing later
        orbiting = FALSE; dragging = -1; free_now = FALSE; view_known = FALSE; InterlockedExchange(&wheel, 0);
        // the turn went to somebody else: the pig must not go on thinking. Outside a battle there is no pig any more.
        if (!MAIN_MENU && game) emote(0, state, FALSE, FALSE, TRUE); else forget_emote();
        scope_show(FALSE, 0);
        sprint_tick(game, 0, FALSE, FALSE, FALSE, FALSE);
        return ok;
    }
    DWORD pig = U32(player + 0x10);
    follow_sights(TRUE, pig, state, dx, dy);
    // Shift as pressed, read before the keys of the game are put in below: one of them may be Shift (Space jumped and sprinted)
    BOOL shift = (keys[DIK_LSHIFT] | keys[DIK_RSHIFT]) & 0x80;
    BOOL alt = (keys[DIK_ALT] | keys[DIK_ALTGR]) & 0x80;
    BOOL walk[4];
    now[SPACE] = keys[DIK_SPACE] & 0x80; now[TAB] = !alt && (keys[DIK_TAB] & 0x80);
    for (int i = 0; i < 4; i++) { walk[i] = keys[moves[i][0]] & 0x80; keys[moves[i][0]] = 0; }
    keys[DIK_SPACE] = keys[DIK_TAB] = 0;

    if (state == WEAPON_MENU) {             // the mouse chooses, but only while it moves: the keys work as well
        POINT p;
        if (GetCursorPos(&p) && (p.x != last.x || p.y != last.y)) { if (last_state == WEAPON_MENU) menu_choose(game, inventory_cell(p)); last = p; }
    }
    if (state == PAUSE && pause_shown()) {
        POINT p; int percent;
        if (!now[MOUSE_LEFT] || !down[MOUSE_LEFT]) dragging = -1;
        if (dragging >= 0 && GetCursorPos(&p)) {
            pause_hit(p, &percent);         // also next to the bar
            set_volume(dragging, percent);
        } else if (GetCursorPos(&p) && (p.x != last.x || p.y != last.y)) { if (last_state == PAUSE) pause_choose(game, &percent); last = p; }
    } else dragging = -1;
    BOOL left_menu = (last_state == WEAPON_MENU || last_state == PAUSE) && state != last_state;
    last_state = state;
    for (int i = 0; i < INPUTS; i++) {
        if (!now[i]) { doing[i] = NOTHING; if (i == MOUSE_RIGHT) orbiting = FALSE; }
        else if (!down[i]) doing[i] = decide(i, game, pig, state);
        else if (left_menu) doing[i] = NOTHING;
        down[i] = now[i];
    }
    if (state != TURN_RUNS && state != JUMPING) orbiting = FALSE;
    const volatile WORD *key = (const volatile WORD *)(player + 0x108);
    BOOL forward, loose = free_look(game, pig, state, walk, &forward, dx, dy);
    if (loose) { if (forward && key[FORWARD] < 256) keys[key[FORWARD]] = 0x80; }
    else for (int i = 0; i < 4; i++) if (walk[i] && key[moves[i][1]] < 256) keys[key[moves[i][1]]] = 0x80;
    for (int i = 0; i < INPUTS; i++) if (doing[i] != NOTHING && key[doing[i]] < 256) keys[key[doing[i]]] = 0x80;
    // sprinting: on foot, nothing in the hands, not in a network battle (the other computers would not know)
    DWORD on = pig ? U32(pig + 0x2EC) : 0;
    BOOL on_foot = setting(SHOW_SPRINT) && pig && state == TURN_RUNS && U8(game + 0x320) != 1 && on <= 1 && !U32(pig + 0x170) && !U8(pig + 0x2FD);
    BOOL walks = (key[FORWARD] < 256 && (keys[key[FORWARD]] & 0x80)) || (key[BACK] < 256 && (keys[key[BACK]] & 0x80));
    sprint_tick(game, pig, state == WAITING || state == GET_READY, on_foot, walks, shift);
    BOOL think = keys[DIK_G] & 0x80, kick = keys[DIK_H] & 0x80, busy = FALSE;
    keys[DIK_G] = keys[DIK_H] = 0;
    for (int i = FORWARD; i <= LOOK; i++) if (key[i] < 256 && (keys[key[i]] & 0x80)) busy = TRUE;
    emote(pig, state, think, kick, busy);
    if (!loose) turn_with_mouse(game, player, pig, state, dx, dy);
    if (state == PAUSE && pause_shown() && U8(game + 0x474) != 1) music_row(game, keys, key);
    else if (state != PAUSE) pause_music_row = 0;
    return ok;
}

// ---- camera ----
static float root(float v) { __asm__("fsqrt" : "+t"(v)); return v; }
static float angle_of(float y, float x) { float r; __asm__("fpatan" : "=t"(r) : "0"(x), "u"(y) : "st(1)"); return r; }
static void sine(float a, float *s, float *c) { __asm__("fsincos" : "=t"(*c), "=u"(*s) : "0"(a)); }
static short whole(float v) { return v > 32000 ? 32000 : v < -32000 ? -32000 : (short)v; }

// The game puts its camera behind the pig in every tick and then moves it there softly. This moves the place around the pig.
static void __cdecl camera_placed(void *camera, short *at, short *target) {
    DWORD game = GAME, player = game ? U32(game + 0x4FC) : 0, pig = player ? U32(player + 0x10) : 0, state = game ? U32(game + 0x510) : 0;
    BOOL ours = pig && U32((DWORD)camera + 0x54) == pig && !((int (__attribute__((thiscall)) *)(void *))U32(U32(player) + 0x18))((void *)player);
    if (!ours || state == WAITING) { orbit = 0; own_height = FALSE; }
    if (!orbiting) orbit = 0;
    if (ours && freecam && view_known && free_now) {
        const float unit = 6.2831853f / 4096;
        float x = at[0] - target[0], h = at[1] - target[1], z = at[2] - target[2], flat = root(x * x + z * z), reach = root(flat * flat + h * h), s, c;
        if (!pitch_known && flat > 1) { pitch += angle_of(h, flat) / unit; pitch_known = TRUE; }
        if (pitch > 850) pitch = 850;
        if (pitch < -60) pitch = -60;
        sine(pitch * unit, &s, &c);
        // The game works out its place from where the camera is, so nothing but the first angle may be taken from it:
        // otherwise what is set here comes back changed in the next tick and the camera shakes. This is its own distance.
        reach = (U32((DWORD)camera + 0x94) == 1 ? 3500 : 1500) * zoom;
        at[1] = whole(target[1] + reach * s);
        float out = reach * c;
        sine(view * unit, &s, &c);
        at[0] = whole(target[0] - out * c);
        at[2] = whole(target[2] - out * s);
        // Without this the game moves the camera there softly and in a straight line, which lags behind the mouse and cuts
        // close past the pig. With +0x60 set and +0x5C clear it takes the place at once.
        DWORD *now = (DWORD *)((BYTE *)camera + 0x60); BYTE *soft = (BYTE *)camera + 0x5C, old_soft = *soft; DWORD old_now = *now;
        *now = 1; *soft = 0;
        ((PLACE_CAMERA)PLACE)(camera, at, target);
        *now = old_now; *soft = old_soft;
        return;
    }
    // The game keeps the angle the camera has at the moment, within its limits. So a chosen angle is set, not added each time,
    // and with a weapon to aim it is simply left to the game again.
    if (ours) {
        const float unit = 6.2831853f / 4096;
        float x = at[0] - target[0], h = at[1] - target[1], z = at[2] - target[2], flat = root(x * x + z * z), reach = root(flat * flat + h * h), s, c;
        if (!orbiting && ((ASK)CAN_AIM)((void *)pig)) { own_height = FALSE; height = 0; }
        else if (!own_height && height && flat > 1) { height += angle_of(h, flat) / unit; own_height = TRUE; }
        if (flat > 1 && (orbit || own_height)) {
            float wider = 1;
            if (own_height) {
                if (height > 850) height = 850;     // 75 degrees
                if (height < -60) height = -60;     // the game keeps the camera above the ground itself
                sine(height * unit, &s, &c);
                at[1] = whole(target[1] + reach * s); wider = reach * c / flat;
            }
            sine(orbit * unit, &s, &c);
            at[0] = whole(target[0] + (x * c + z * s) * wider);
            at[2] = whole(target[2] + (z * c - x * s) * wider);
        }
    } else height = 0;
    if (ours && SIGHTS(U32((DWORD)camera + 0x84))) {
        placings++; memcpy(seen_at, at, sizeof seen_at); memcpy(seen_to, target, sizeof seen_to);
        // The game moves its camera to the new place softly. Turned by the mouse in uneven steps, the view then swims and
        // trembles, so through the sights it takes the place at once, as the free camera does.
        DWORD *now = (DWORD *)((BYTE *)camera + 0x60); BYTE *soft = (BYTE *)camera + 0x5C, old_soft = *soft; DWORD old_now = *now;
        *now = 1; *soft = 0;
        ((PLACE_CAMERA)PLACE)(camera, at, target);
        *now = old_now; *soft = old_soft;
        return;
    }
    ((PLACE_CAMERA)PLACE)(camera, at, target);
}

static void write_code(DWORD at, BYTE op, DWORD to) {
    DWORD old;
    if (!VirtualProtect((void *)at, 5, PAGE_EXECUTE_READWRITE, &old)) return;
    *(BYTE *)at = op; *(DWORD *)(at + 1) = to - at - 5;
    VirtualProtect((void *)at, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)at, 5);
}
// the music wants the keyboard as the game gets it, mouse buttons included
static BYTE __cdecl keys_done(BYTE *keys) {
    BYTE ok = keys_read(keys);
    music_tick(ok ? keys : NULL);
    return ok;
}

static BOOL change_code(void) {
    static const BYTE keys[] = { 0xA1, 0xD0, 0xC1, 0x51, 0x00, 0x56, 0x85, 0xC0 }, turn[] = { 0x83, 0xEC, 0x08, 0x53, 0x56, 0x8B, 0xF1, 0x57 },
        aim[] = { 0x53, 0x56, 0x57, 0x8B, 0x7C, 0x24, 0x10, 0x32 }, can[] = { 0x53, 0x56, 0x8B, 0xF1, 0x8B, 0x0D, 0x24, 0x7F, 0x53, 0x00 },
        place[] = { 0x83, 0xEC, 0x28, 0x55, 0x56, 0x8B, 0x74, 0x24, 0x34 }, call1[] = { 0xE8, 0x50, 0xE6, 0xFF, 0xFF }, call2[] = { 0xE8, 0xE8, 0xE8, 0xFF, 0xFF };
    if (!same((BYTE *)READ_KEYS, keys, sizeof keys) || !same((BYTE *)TURN, turn, sizeof turn) || !same((BYTE *)AIM, aim, sizeof aim)
        || !same((BYTE *)CAN_AIM, can, sizeof can) || !same((BYTE *)PLACE, place, sizeof place)
        || !same((BYTE *)PLACE_CALL1, call1, sizeof call1) || !same((BYTE *)PLACE_CALL2, call2, sizeof call2)) return FALSE;
    // the replaced first instruction, then on with the rest of the function
    BYTE *start = VirtualAlloc(NULL, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!start) return FALSE;
    CopyMemory(start, keys, 5); start[5] = 0xE9; *(DWORD *)(start + 6) = READ_KEYS + 5 - (DWORD)start - 10;
    read_keys = (BYTE (__cdecl *)(BYTE *))start;
    static const BYTE animation[] = { 0x8B, 0x44, 0x24, 0x04, 0x56, 0x8B, 0x54, 0x24 }, sound[] = { 0x83, 0xEC, 0x38, 0x53, 0x55, 0x56, 0x8B, 0xF1 };
    can_emote = same((BYTE *)SET_ANIM, animation, sizeof animation) && same((BYTE *)PLAY_SOUND, sound, sizeof sound);
    write_code(PLACE_CALL1, 0xE8, (DWORD)camera_placed); write_code(PLACE_CALL2, 0xE8, (DWORD)camera_placed);
    write_code(READ_KEYS, 0xE9, (DWORD)keys_done);
    return TRUE;
}

// ---- the mouse's thread ----
static DWORD focus_since;       // 0: another program is in front
static volatile LONG reports;   // from the mouse

static BOOL in_front(void) {
    DWORD pid = 0; HWND h = GetForegroundWindow();
    if (h) GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId()) { focus_since = 0; button[0] = button[1] = clicks[0] = clicks[1] = 0; return FALSE; }
    if (!focus_since) focus_since = GetTickCount() | 1;
    return TRUE;
}
// The click that brings the game back to the front must not fire
static void press(int i, BOOL down) {
    if (!down) button[i] = 0;
    else if (GetTickCount() - focus_since > 300) { button[i] = 1; clicks[i] = 1; }
}
static LRESULT CALLBACK mouse_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_INPUT) {
        RAWINPUT in; UINT size = sizeof in;
        if (GetRawInputData((HRAWINPUT)l, RID_INPUT, &in, &size, sizeof(RAWINPUTHEADER)) != (UINT)-1 && in.header.dwType == RIM_TYPEMOUSE && in_front()) {
            USHORT f = in.data.mouse.usButtonFlags;
            reports++;
            if (!(in.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE)) { InterlockedExchangeAdd(&moved_x, in.data.mouse.lLastX); InterlockedExchangeAdd(&moved_y, in.data.mouse.lLastY); }
            if (f & RI_MOUSE_WHEEL) InterlockedExchangeAdd(&wheel, (SHORT)in.data.mouse.usButtonData);
            if (f & RI_MOUSE_LEFT_BUTTON_DOWN) press(0, TRUE);
            if (f & RI_MOUSE_RIGHT_BUTTON_DOWN) press(1, TRUE);
            if (f & RI_MOUSE_LEFT_BUTTON_UP) press(0, FALSE);
            if (f & RI_MOUSE_RIGHT_BUTTON_UP) press(1, FALSE);
        }
    }
    return DefWindowProcA(h, m, w, l);
}

static LRESULT CALLBACK pointer_proc(HWND h, UINT m, WPARAM w, LPARAM l) { return m == WM_NCHITTEST ? HTTRANSPARENT : DefWindowProcA(h, m, w, l); }

// The game hides the pointer of Windows, so the weapon menu gets its own
#define POINTER POINTER_SIZE
BOOL draw_pointer(HWND h) {
    static const PointF shape[7] = { { 3, 2 }, { 3, 28 }, { 9.5f, 22.5f }, { 14, 32.5f }, { 19, 30.3f }, { 14.6f, 20.6f }, { 23, 20 } };
    BITMAPINFO bi = { { sizeof(BITMAPINFOHEADER), POINTER, -POINTER, 1, 32, BI_RGB, 0, 0, 0, 0, 0 }, { { 0, 0, 0, 0 } } };
    ULONG_PTR token; struct { UINT32 version; void *callback; BOOL a, b; } in = { 1, NULL, FALSE, FALSE };
    void *bits; GP image, g, brush, pen; BOOL ok = FALSE;
    if (GdiplusStartup(&token, &in, NULL)) return FALSE;
    HDC dc = CreateCompatibleDC(NULL); HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (bmp) {
        HGDIOBJ before = SelectObject(dc, bmp);
        if (!GdipCreateBitmapFromScan0(POINTER, POINTER, POINTER * 4, 0xE200B, bits, &image)) {
            if (!GdipGetImageGraphicsContext(image, &g)) {
                GdipSetSmoothingMode(g, 4);
                if (!GdipCreateSolidFill(0xFFFFFFFF, &brush)) { GdipFillPolygon2(g, brush, shape, 7); GdipDeleteBrush(brush); }
                if (!GdipCreatePen1(0xFFFF2E93, 2.4f, 0, &pen)) {
                    GdipSetPenLineJoin(pen, 2);
                    for (int i = 0; i < 7; i++) GdipDrawLine(g, pen, shape[i].x, shape[i].y, shape[(i + 1) % 7].x, shape[(i + 1) % 7].y);
                    GdipDeletePen(pen);
                }
                GdipFlush(g, 1); GdipDeleteGraphics(g);
                POINT zero = { 0, 0 }; SIZE size = { POINTER, POINTER }; BLENDFUNCTION blend = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
                ok = UpdateLayeredWindow(h, NULL, &zero, &size, dc, &zero, 0, &blend, ULW_ALPHA);
            }
            GdipDisposeImage(image);
        }
        SelectObject(dc, before); DeleteObject(bmp);
    }
    DeleteDC(dc);
    return ok;
}

// Windows applies the fix "IgnoreAltTab" to the game, and that replaces RegisterRawInputDevices with a function that always
// fails. The real one is found in the list of functions of user32.dll itself; GetProcAddress may be redirected as well.
typedef BOOL (WINAPI *REGISTER)(const RAWINPUTDEVICE *, UINT, UINT);
static REGISTER real_register(void) {
    BYTE *b = (BYTE *)GetModuleHandleA("user32.dll");
    if (!b) return RegisterRawInputDevices;
    IMAGE_DATA_DIRECTORY *d = &((IMAGE_NT_HEADERS *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew))->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    IMAGE_EXPORT_DIRECTORY *e = (IMAGE_EXPORT_DIRECTORY *)(b + d->VirtualAddress);
    const DWORD *names = (const DWORD *)(b + e->AddressOfNames), *places = (const DWORD *)(b + e->AddressOfFunctions); const WORD *numbers = (const WORD *)(b + e->AddressOfNameOrdinals);
    for (DWORD i = 0; i < e->NumberOfNames; i++) {
        if (lstrcmpA((const char *)b + names[i], "RegisterRawInputDevices")) continue;
        DWORD at = places[numbers[i]];
        if (at >= d->VirtualAddress && at < d->VirtualAddress + d->Size) break;     // only the name of a function elsewhere
        return (REGISTER)(b + at);
    }
    return RegisterRawInputDevices;
}
// The mouse itself reports its movement ("raw input"). FC_MOUSE_SIMPLE=1 leaves that out, for tests.
static BOOL hear_mouse(HMODULE self) {
    char v[4], line[120]; DWORD error = 0;
    static HWND h;
    if (GetEnvironmentVariableA("FC_MOUSE_SIMPLE", v, sizeof v) == 1) return FALSE;
    for (int i = 0; i < 2; i++) {               // some systems may not allow the first kind of window
        if (!h) h = CreateWindowExA(i ? WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE : 0, "FCMouse", "", i ? WS_POPUP : 0, 0, 0, 0, 0, i ? NULL : HWND_MESSAGE, NULL, self, NULL);
        if (!h) { wsprintfA(line, "Steuerung: Mausfenster %d nicht moeglich, Fehler %u", i, GetLastError()); note(line); continue; }
        RAWINPUTDEVICE mouse = { 1, 2, RIDEV_INPUTSINK, h };
        if (real_register()(&mouse, 1, sizeof mouse)) return TRUE;
        error = GetLastError(); wsprintfA(line, "Steuerung: Maus %d nicht angemeldet, Fehler %u", i, error); note(line);
        DestroyWindow(h); h = NULL;
    }
    return FALSE;
}
// Without that: the way of the pointer, which is put back to the middle of the window whenever it gets far from there
static int distance(POINT a, POINT b) { int x = a.x > b.x ? a.x - b.x : b.x - a.x, y = a.y > b.y ? a.y - b.y : b.y - a.y; return x > y ? x : y; }
static void read_pointer(const RECT *r, BOOL turning) {
    static BOOL held[2], known, moved; static POINT last, left; static DWORD looked, moved_at;
    POINT p, from, middle = { (r->left + r->right) / 2, (r->top + r->bottom) / 2 };
    BOOL fresh = GetTickCount() - looked > 150;     // after a pause or another program: what happened meanwhile does not count
    looked = GetTickCount();
    for (int i = 0; i < 2; i++) {
        SHORT key = GetAsyncKeyState(i ? VK_RBUTTON : VK_LBUTTON); BOOL down = (key & 0x8000) != 0;
        if (fresh) { held[i] = down; button[i] = 0; continue; }
        if (!down && !held[i] && (key & 1)) { press(i, TRUE); press(i, FALSE); }        // shorter than the time between two looks
        if (down != held[i]) { held[i] = down; press(i, down); }
    }
    if (!turning || !GetCursorPos(&p)) { known = FALSE; return; }
    if (!known || fresh) { last = p; moved = FALSE; known = TRUE; }
    from = last;
    if (moved) {                                    // it can take a moment until it is in the middle, and it may be seen at the old place again
        if (GetTickCount() - moved_at > 100) moved = FALSE;
        else if (distance(p, left) < distance(p, middle)) return;
    }
    InterlockedExchangeAdd(&moved_x, p.x - from.x); InterlockedExchangeAdd(&moved_y, p.y - from.y);
    last = p;
    if (!moved && distance(p, middle) > (r->bottom - r->top) / 4 && SetCursorPos(middle.x, middle.y)) { left = p; last = middle; moved = TRUE; moved_at = GetTickCount(); }
}

static DWORD WINAPI mouse_thread(LPVOID self) {
    WNDCLASSA wc = { 0 }; MSG msg; HWND owner = NULL, pointer = NULL; BOOL held = FALSE, was_open = FALSE; DWORD seen = 0;
    wc.lpfnWndProc = mouse_proc; wc.hInstance = self; wc.lpszClassName = "FCMouse"; RegisterClassA(&wc);
    wc.lpfnWndProc = pointer_proc; wc.lpszClassName = "FCPointer"; RegisterClassA(&wc);
    if (!change_code()) { note("Steuerung: unerwarteter Code, die Steuerung bleibt wie im Original"); return 0; }
    BOOL raw = hear_mouse(self), told = FALSE; int silent = 0; POINT before = { 0, 0 }; char line[160];
    note(raw ? "Neue Steuerung mit Tastatur und Maus aktiv" : "Neue Steuerung mit Tastatur und Maus aktiv, Maus ueber den Zeiger");
    for (;;) {
        MsgWaitForMultipleObjects(0, NULL, FALSE, was_open || (!raw && held) ? 8 : 50, QS_ALLINPUT);
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
        BOOL battle = last_tick && GetTickCount() - last_tick < 400 && in_front();
        if (battle && (!owner || !IsWindow(owner))) { owner = NULL; pointer = NULL; EnumWindows(find_game, (LPARAM)&owner); }
        // The pointer stays in the game's window (there may be more monitors), but never in a pause or when it is not in front
        RECT r = { 0, 0, 0, 0 }; POINT p = { 0, 0 }; BOOL keep = battle && !paused && owner && GetClientRect(owner, &r) && r.right > 0;
        if (keep) { ClientToScreen(owner, &p); OffsetRect(&r, p.x, p.y); }
        if (keep && GetTickCount() - seen > 100) {      // Windows lets go of it when another window comes to the front
            BOOL done = ClipCursor(&r); seen = GetTickCount(); held = TRUE;
            if (!told) {
                told = TRUE; GetCursorPos(&p);
                wsprintfA(line, "Steuerung: Kampf, Fenster %d,%d bis %d,%d, Zeiger %d,%d, begrenzt %d", r.left, r.top, r.right, r.bottom, p.x, p.y, done); note(line);
            }
        } else if (!keep && held) { ClipCursor(NULL); held = FALSE; }
        if (keep && raw && !reports && GetCursorPos(&p)) {
            if ((p.x != before.x || p.y != before.y) && ++silent > 20) { raw = FALSE; note("Steuerung: Die Maus meldet nichts, weiter ueber den Zeiger"); }
            before = p;
        }
        // In the pause the pointer may leave the window; it is only drawn above it
        BOOL pausing = battle && pause_menu && pause_shown() && owner && GetClientRect(owner, &r) && r.right > 0;
        if (pausing) { p.x = p.y = 0; ClientToScreen(owner, &p); OffsetRect(&r, p.x, p.y); }
        if ((keep || pausing) && !raw) read_pointer(&r, !menu_open && !pausing);
        BOOL open = pausing || (keep && menu_open && inventory_shown());
        if (open) {
            if (!was_open && !pausing && inventory_middle(&p)) SetCursorPos(p.x, p.y);
            if (!pointer) {
                pointer = CreateWindowExA(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, "FCPointer", "", WS_POPUP, 0, 0, POINTER, POINTER, owner, NULL, self, NULL);
                if (pointer) draw_pointer(pointer);
            }
            CURSORINFO c; c.cbSize = sizeof c;
            BOOL own = !(GetCursorInfo(&c) && (c.flags & CURSOR_SHOWING) && c.hCursor);
            if (GetCursorPos(&p) && !PtInRect(&r, p)) own = FALSE;
            if (pointer) SetWindowPos(pointer, HWND_TOP, p.x - 3, p.y - 2, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE | (own ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
        } else if (was_open && pointer) ShowWindow(pointer, SW_HIDE);
        was_open = open;
    }
    return 0;
}

static BOOL started;
BOOL controls_on(void) { return started; }
void start_controls(HMODULE self, int percent) {
    char v[4]; freecam = GetEnvironmentVariableA("FC_FREECAM", v, sizeof v) == 1 && v[0] == '1';
    started = TRUE;
    speed = percent < 20 ? 20 : percent > 300 ? 300 : percent;
    start_sprint(self);
    HANDLE t = CreateThread(NULL, 0, mouse_thread, self, 0, NULL);
    if (t) CloseHandle(t);
}
