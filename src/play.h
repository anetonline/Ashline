/* Ashline -- the patrol's state, shared by the rules (game.c) and the three
 * ways of drawing it: view_text.c (16 colors, characters), view_lo.c (256
 * colors and 24-bit, half-block pixels) and view_hd.c (SyncTERM pixels).
 *
 * The playfield is columns 1-58; the HUD is columns 60-79.  Vehicles keep
 * their own screen position (x, y: 1-based character cells, y down) and
 * speed.  Things on the road (mines, crates, explosions) are stored by road
 * row, so they move in step with it.
 *
 * All CP437 glyphs are written as \xNN escapes, never typed as Unicode. */
#ifndef ASH_PLAY_H
#define ASH_PLAY_H

#include "term.h"
#include "game.h"

#define PF_W       58
#define HUD_X      60
#define PY         19           /* top row of the player's car */
#define RING       64
#define MAX_ENT    24
#define MAX_SHOT   64
#define MAX_HAZ    40
#define MAX_PICK   6
#define MAX_BOOM   32
#define SPD_MIN    8.0f
#define SPD_MAX    28.0f

enum { TR_DESERT, TR_CITY, TR_BRIDGE, TR_PINES };

typedef struct {
    short l, r, ml, mr;             /* road edges; median (-1 = none) */
    unsigned char terr, lanes;
    unsigned char dx[2], dc[2], da[2];  /* scenery: column, glyph, attribute (dc 0 = none) */
} Row;

enum { E_NONE, E_SCRAPPER, E_RAM, E_SPITTER, E_HAULER, E_WASP, E_CIVIL, E_JUGG, E_TYPES };
typedef struct {
    int type, hp, w, h, color, state, dying;    /* color: a civilian's, 0-3 */
    float x, y, spd, vx, t, cd, stun, flash, hitcd, ty, launch, lay;
    unsigned id;                    /* never the same twice in a patrol */
} Ent;

enum { S_CANNON, S_ROCKET, S_ENEMY, S_BOSS };
typedef struct { int on, kind; float x, y, vx, vy; int dmg; } Shot;

enum { H_MINE, H_CALTROP };
typedef struct { int on, kind, x, w; long wy; } Haz;

enum { P_FUEL, P_REPAIR, P_ROCKET, P_CALTROP, P_EMP, P_NITRO, P_SHIELD, P_TYPES };
typedef struct { int on, kind, x; long wy; float fall; } Pick;

typedef struct { int on, big; float x, wy, t; } Boom;      /* big: 0 a shot landing, 1 a big one, 2 a bike */

enum { SP_ROCKET, SP_CALTROP, SP_EMP, SP_NITRO, SP_COUNT };

typedef struct {
    int mode, over, quit, hangup, active;
    double dist;
    float sectorDist;
    int sector, tier;                   /* sector 1..4 within tier */
    long score, hiscore, rowsScored;
    int kills, bosses, bestChain;

    float fx;                           /* the player's left column; px is the nearest whole one */
    int px, lives, steer;               /* steer: -1, 0, 1 right now */
    float spd, armor, fuel, heat, invuln, shield, nitro, emp, dead, fireCd, wallCd;
    int overheat, autofire, offroad;
    int ammo[SP_COUNT], sel;
    int chain; float chainT;
    float spawnT, dropT, bossT, msgT, clock;
    int bossPhase;                      /* 0 normal, 1 warning, 2 fighting, 3 wreck/cleanup */
    char msg[60]; uint8_t msgAttr;
    float dmgMul, spawnMul;
    unsigned nextId;

    Ent  ent[MAX_ENT];
    Shot shot[MAX_SHOT];
    Haz  haz[MAX_HAZ];
    Pick pick[MAX_PICK];
    Boom boom[MAX_BOOM];
} Game;
extern Game G;
extern long g_base;                 /* road row shown on screen line 24 */

/* what just happened, for the sounds and the HD view */
enum { FX_CANNON, FX_ROCKET, FX_SPIT, FX_BOSSGUN, FX_HIT, FX_CLANG, FX_BOOM, FX_BIGBOOM, FX_KILL, FX_CIVILIAN, FX_CRASH,
       FX_WALL, FX_SPIN, FX_EMP, FX_NITRO, FX_CALTROP, FX_MINELAID, FX_PICK, FX_SHIELD, FX_NONE, FX_SELECT, FX_OVERHEAT,
       FX_WRECK, FX_SPLASH, FX_RESPAWN, FX_LOWFUEL, FX_WARN, FX_BOSS, FX_BOSSDOWN, FX_SECTOR, FX_HURT, FX_WASP, FX_CHAIN };

Row  *row_w(long w);                /* any row from a few behind the screen to 30 ahead of it */
Row  *row_y(int y);
int   on_road(const Row *rw, int x);
float sy_of_wy(float wy);
int   boss_hp(void);
float sector_progress(void);        /* 0 .. 1 */
int   cell(float v);                /* the character cell a position is drawn in */
int   show_kmh(void);
const char *special_name(int s);

void view_text_draw(void);
void view_text_hud(void);
void view_lo_draw(void);
void view_hd_begin(void);           /* a new patrol, or the screen was cleared */
void view_hd_draw(float dt);
void view_hd_event(int fx, float x, float y, long v);
void view_message(void);            /* the banner at the top, in characters */

#endif
