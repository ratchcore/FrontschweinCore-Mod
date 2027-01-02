// Maps of the campaign in battles of several players (campaign.c)
#include <windows.h>

typedef HANDLE (WINAPI *CAMPAIGN_OPEN)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
typedef struct { const char *file; const WCHAR *name; } CAMPAIGN_MAP;

extern const CAMPAIGN_MAP campaign_maps[];
extern const int campaign_count;
extern int campaign_chosen;             // -1: the game loads its own maps
// The path to open instead of the given one, or NULL: the files of the chosen map in place of those of the level the game
// loads. The things of the map get starting places for four teams.
const char *campaign_path(const char *path, char *other, CAMPAIGN_OPEN open_file);
