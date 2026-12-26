/* Ashline -- each player's settings (data/players/). */
#ifndef ASH_PREFS_H
#define ASH_PREFS_H
typedef struct { int colors, sound, engine, music, autofire, mode; } Prefs;
extern Prefs g_prefs;
void prefs_load(const char *name);
void prefs_save(const char *name);
#endif
