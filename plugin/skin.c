// The Sturmkeiler's uniform in battle. The game uploads one texture page per team and tells each figure which page to
// draw with. So his team gets a page more, which sheet.c fills with his own texture, and only his figure is pointed there.
#include "hud.h"
#include "skin.h"
#include "sheet.h"
#include "model.h"
#include "water.h"
#include "live.h"
#include "crates.h"

#define U32(a) (*(volatile DWORD *)(a))
#define LOAD_POINTER   0x537FE4     // -> afLoadTims(file, 0, how) -> the textures
#define UPLOAD_POINTER 0x538040     // -> afD3dUploadAllTextures(textures, 1, 0, page or -1: the next one)
#define PAGE_COUNT     0x1C948E0    // in _d3d.dll: pages uploaded so far
typedef DWORD (__cdecl *LOAD)(const char *, DWORD, DWORD);
typedef DWORD (__cdecl *UPLOAD)(DWORD, DWORD, DWORD, DWORD);

static const char *loaded;                  // the file of the last textures
static DWORD how;
static const char *team_file[16];           // which team file is on a page
static int copy_page[16];                   // and on which page its Sturmkeiler's texture is, 0: none yet
static int modern_page[16];                 // and on which the classes' new look (modern.c), 0: none

static DWORD __cdecl load_team(const char *file, DWORD data, DWORD mode) {
    loaded = file; how = mode;
    return (*(LOAD *)LOAD_POINTER)(file, data, mode);
}
static DWORD __cdecl upload_team(DWORD textures, DWORD a, DWORD b, DWORD page) {
    if (page == 0) for (int i = 0; i < 16; i++) { team_file[i] = NULL; copy_page[i] = 0; modern_page[i] = 0; }    // a new battle
    if (page < 16) team_file[page] = loaded;
    return (*(UPLOAD *)UPLOAD_POINTER)(textures, a, b, page);
}

#define TEAM_FILES  0x4D51F0        // the game's table of the seven files
#define ENTRIES     0x1EC0F60       // in _d3d.dll: textures loaded so far, 1536 at most
// A figure on such a page is a Sturmkeiler: he is drawn with his own parts (model.c)
#define DRAW_CALL   0x11E29         // in _d3d.dll: the draw of a figure's polygons, call draw(mesh, page << 8 | 1)
#define DRAW        0xD440
#define TILES       0x1EC1180       // its table of tiles, 40 bytes each
static BYTE *renderer_base;
// for the log: which figures of a team get the new look and which do not, each once
static void tell_figure(DWORD mesh, BOOL modern) {
    static DWORD seen[48]; static int count; char text[96];
    DWORD points = U32(mesh + 0x40), key = points << 1 | (modern ? 1 : 0);
    for (int i = 0; i < count; i++) if (seen[i] == key) return;
    if (count == 48) return;
    seen[count++] = key;
    wsprintfA(text, "Neuer Look: Figur mit %u Punkten %s", points, modern ? "ersetzt" : "bleibt die des Spiels");
    note(text);
}
static void draw_figure(DWORD mesh, DWORD flags) {
    DWORD page = flags >> 8 & 15, ours = mesh, face, body;
    if (!live_module) crates_look(renderer_base);       // else the loaded file does it
    if (live_check())                                   // new pigs while the game runs: their pictures too
        for (int i = 0; i < 16; i++)
            if (modern_page[i] && team_file[i] && sheet_there(renderer_base, modern_page[i])) sheet_put(renderer_base, modern_page[i], team_file[i], TRUE);
    if (modern_page[page] && sheet_there(renderer_base, modern_page[page]) && live_figure(mesh, renderer_base + TILES, &face, &body)) {
        void (__cdecl *draw)(DWORD, DWORD) = (void (__cdecl *)(DWORD, DWORD))(renderer_base + DRAW);
        if (face) draw(face, flags);                    // eyes, mouth and tail: the game's, which blink and pull faces
        sheet_smooth(renderer_base, TRUE);
        draw(body, (flags & ~0xF00u) | (DWORD)modern_page[page] << 8);
        sheet_smooth(renderer_base, FALSE);
        model_drawn(mesh, body);
        tell_figure(mesh, TRUE);
        return;
    }
    if (modern_page[page]) tell_figure(mesh, FALSE);
    for (int i = 0; i < 16; i++) if (page && (DWORD)copy_page[i] == page && sheet_there(renderer_base, page)) { ours = model_with_parts(mesh, renderer_base + TILES); break; }
    if (ours != mesh) sheet_smooth(renderer_base, TRUE);
    ((void (__cdecl *)(DWORD, DWORD))(renderer_base + DRAW))(ours, flags);
    if (ours != mesh) { sheet_smooth(renderer_base, FALSE); model_drawn(mesh, ours); }
    static BOOL told; if (page && !told && ours != mesh) { told = TRUE; note("Sturmkeiler: mit eigener Figur gezeichnet"); }
}
// the game's call comes here with all registers kept, so that water.c can see whom the callers are drawing
static void __attribute__((used)) __cdecl figure_called(const DWORD *stack) {      // 8 registers, the return, mesh, flags
    water_draw(renderer_base, stack, draw_figure, stack[9], stack[10]);
}
extern void draw_thunk(void);
__asm__("_draw_thunk: pushal\n pushl %esp\n call _figure_called\n addl $4, %esp\n popal\n ret\n");
static void hook_draw(BYTE *d) {
    BYTE *call = d + DRAW_CALL; DWORD old, target = (DWORD)(call + 5) + *(DWORD *)(call + 1);
    if (call[0] == 0xE8 && target == (DWORD)draw_thunk) return;
    BOOL known = call[0] == 0xE8 && target == (DWORD)(d + DRAW);
    if (!known || !VirtualProtect(call, 5, PAGE_EXECUTE_READWRITE, &old)) {
        static BOOL told; if (!told) { told = TRUE; note("Sturmkeiler: unerwarteter Code, keine eigenen Teile"); }
        return;
    }
    renderer_base = d;
    *(DWORD *)(call + 1) = (DWORD)draw_thunk - (DWORD)(call + 5);
    VirtualProtect(call, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), call, 5);
}

// Whether the game's figures can be drawn our way
static BYTE *renderer_ready(void) {
    BYTE *renderer_ = (BYTE *)GetModuleHandleA("_d3d.dll");
    if (renderer_) hook_draw(renderer_);
    return renderer_base;
}
// The page with our texture for the team on `page` (the Sturmkeiler's, or the classes'), made at the first use, or 0
static DWORD own_page(DWORD page, const char *file, DWORD mode, BOOL modern) {
    static BOOL failed[2]; int *made = modern ? modern_page : copy_page; char text[120];
    BYTE *renderer_ = renderer_ready();                 // the textures fit only the faces as model.c and modern.c lay them
    if (!renderer_ || page >= 16 || !file || failed[modern]) return 0;
    DWORD next = U32(renderer_ + PAGE_COUNT);
    if (made[page] && (DWORD)made[page] < next) {                        // else: all textures were dropped
        if (sheet_there(renderer_, made[page]) || sheet_put(renderer_, made[page], file, modern)) return made[page];
        failed[modern] = TRUE; return 0;
    }
    if (next > 15 || U32(renderer_ + ENTRIES) > 1536 - 150) {
        static BOOL told; if (!told) { told = TRUE; wsprintfA(text, "Eigene Uniform: kein Platz mehr (Seite %u)", next); note(text); }
        return 0;
    }
    // the team's file once more, so that the game counts the page; then our texture in its place
    DWORD textures = (*(LOAD *)LOAD_POINTER)(file, 0, mode);
    (*(UPLOAD *)UPLOAD_POINTER)(textures, 1, 0, next);       // only its first page, as the game does for its teams
    if (!sheet_put(renderer_, next, file, modern)) { failed[modern] = TRUE; note("Eigene Textur nicht angenommen, Uniform des Spiels"); return 0; }
    made[page] = next;
    wsprintfA(text, "%s zu %.40s auf Seite %u", modern ? "Neuer Look" : "Sturmkeiler: eigene Uniform", file, next); note(text);
    return next;
}
void skin_give(DWORD pig) {
    DWORD figure = U32(pig + 0x64), page, copy;
    if (!figure || (page = U32(figure + 0x350)) >= 16) return;
    if ((copy = own_page(page, team_file[page], how, FALSE))) U32(figure + 0x350) = copy;
}
// FrontschweinCore.ini, [Grafik] NeueSchweine=0 keeps the game's own figures
static BOOL modern_wanted(void) {
    static int wanted = -1;
    if (wanted < 0) {
        char path[MAX_PATH]; DWORD n = GetModuleFileNameA(NULL, path, MAX_PATH);
        while (n && path[n - 1] != '\\') n--;
        lstrcpyA(path + n, "FrontschweinCore.ini");
        wanted = GetPrivateProfileIntA("Grafik", "NeueSchweine", 1, path) != 0;
    }
    return wanted;
}
void modern_give(DWORD pig) {
    if (water_wanted()) { water_pig(pig); renderer_ready(); }
    DWORD figure = U32(pig + 0x64), page;               // the figure keeps the team's page: draw_figure turns it
    if (modern_wanted() && figure && (page = U32(figure + 0x350)) < 16) own_page(page, team_file[page], how, TRUE);
}

// The menu draws one figure for each team: the game sets its page just before it draws it
static volatile BOOL in_menu;
void skin_menu(BOOL sturm) { in_menu = sturm; }
static DWORD __attribute__((used)) __cdecl menu_page(DWORD figure, DWORD page) {
    WORD model = *(volatile WORD *)(figure + 2), nation = *(volatile WORD *)(figure + 4);
    if (!in_menu || model != 6 || nation >= 7) return page;       // 6: the figure of a Kampfkeiler
    // the menu's textures may be older than our hooks: the file and the mode are then the game's own for the menu
    DWORD copy = own_page(page, ((const char **)TEAM_FILES)[nation], 0x520708, FALSE);
    return copy ? copy : page;
}
extern void page_hook(void);
__asm__("_page_hook: pushal\n pushl %ecx\n pushl %eax\n call _menu_page\n addl $8, %esp\n movl %eax, 24(%esp)\n popal\n"
        " movl %ecx, 0x350(%eax)\n ret\n");
static void hook_figure(void) {
    static const BYTE code[6] = { 0x89, 0x88, 0x50, 0x03, 0x00, 0x00 };       // mov [eax+0x350], ecx
    BYTE *p = (BYTE *)0x480AAB; DWORD old; MEMORY_BASIC_INFORMATION m;
    if (!VirtualQuery(p, &m, sizeof m) || m.State != MEM_COMMIT || !same(p, code, 6) || !VirtualProtect(p, 6, PAGE_EXECUTE_READWRITE, &old)) {
        note("Sturmkeiler: unerwarteter Code, keine Uniform im Menue"); return; }
    p[0] = 0xE8; U32(0x480AAC) = (DWORD)page_hook - 0x480AAB - 5; p[5] = 0x90;
    VirtualProtect(p, 6, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 6);
}

BOOL skin_hooks(void) {
    static const struct { DWORD at, pointer; } site[3] = { { 0x4861E0, LOAD_POINTER }, { 0x486217, UPLOAD_POINTER }, { 0x48622D, UPLOAD_POINTER } };
    DWORD old;
    for (int i = 0; i < 3; i++) {
        const BYTE *p = (const BYTE *)site[i].at; MEMORY_BASIC_INFORMATION m;
        if (!VirtualQuery(p, &m, sizeof m) || m.State != MEM_COMMIT || p[0] != 0xFF || p[1] != 0x15 || U32(site[i].at + 2) != site[i].pointer) {
            note("Sturmkeiler: unerwarteter Code, keine eigene Uniform"); return FALSE; }
    }
    for (int i = 0; i < 3; i++) {                        // call [pointer] (6 bytes) becomes call ours, nop
        BYTE *p = (BYTE *)site[i].at;
        if (!VirtualProtect(p, 6, PAGE_EXECUTE_READWRITE, &old)) return FALSE;
        p[0] = 0xE8; U32(site[i].at + 1) = (i ? (DWORD)upload_team : (DWORD)load_team) - site[i].at - 5; p[5] = 0x90;
        VirtualProtect(p, 6, old, &old);
        FlushInstructionCache(GetCurrentProcess(), p, 6);
    }
    hook_figure();
    return TRUE;
}
