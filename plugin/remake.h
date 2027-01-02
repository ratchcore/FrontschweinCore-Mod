// The remake of the map "Schweineruecken" for battles of several players; see remake.c
void start_remake(HMODULE self);
int remake_on(void);            // the option is on
void remake_watch_renderer(void);
int remake_ground(void);        // the ground that is being uploaded is that of the remade map
const unsigned *remake_atlas(void);
