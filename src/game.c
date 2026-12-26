/* Ashline -- gameplay.
 *
 * The playfield is columns 1-58; the HUD is columns 60-79.  The road is
 * a stream of generated rows that scrolls down the screen as you drive.
 * Things painted on the road (mines, caltrops, crates, explosions) are
 * stored in road coordinates so they move in step with it; vehicles
 * keep their own screen position and speed.
 *
 * All CP437 glyphs are written as \xNN escapes, never typed as Unicode. */
#include "term.h"
#include "game.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>

#define PF_W       58
#define HUD_X      60
#define PY         19           /* top row of the player's car */
#define FRAME_MS   50           /* 20 frames per second */
#define RING       64
#define MAX_ENT    24
#define MAX_SHOT   64
#define MAX_HAZ    40
#define MAX_PICK   6
#define MAX_BOOM   32
#define SPD_MIN    8.0f
#define SPD_MAX    28.0f
#define SECTOR_LEN 1700L        /* rows from the start of a sector to its Juggernaut */

enum { TR_DESERT, TR_CITY, TR_BRIDGE, TR_PINES };
static const char *SECTOR_NAMES[4] = { "DUSTBOWL", "RUST CITY", "SPILLWAY", "BLACKPINE" };
static const char *MODE_NAMES[MODE_COUNT] = { "Easy", "Normal", "Hard" };

const char *mode_name(int m)   { return MODE_NAMES[(m >= 0 && m < MODE_COUNT) ? m : 1]; }
const char *sector_name(int s) { return SECTOR_NAMES[((s - 1) % 4 + 4) % 4]; }

/* ------------------------------------------------------------------ */
/*  Random numbers                                                     */
/* ------------------------------------------------------------------ */
static unsigned g_seed = 0x2468ACE1u;
static unsigned rnd32(void) { g_seed ^= g_seed << 13; g_seed ^= g_seed >> 17; g_seed ^= g_seed << 5; return g_seed; }
static int   rnd(int lo, int hi) { return hi <= lo ? lo : lo + (int)(rnd32() % (unsigned)(hi - lo + 1)); }
static float frnd(void) { return (float)(rnd32() & 0xFFFFFF) / 16777216.0f; }
static int   chance(float p) { return frnd() < p; }
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

/* ------------------------------------------------------------------ */
/*  Road                                                               */
/* ------------------------------------------------------------------ */
typedef struct {
    short l, r, ml, mr;             /* road edges; median (-1 = none) */
    unsigned char terr, lanes;
    unsigned char dx[2], dc[2], da[2];  /* scenery: column, glyph, attribute (dc 0 = none) */
} Row;

static Row  g_ring[RING];
static struct {
    float c, w, tc, tw;
    int hold, median, straight;
    unsigned char terr;
    long next;
} gen;
static long g_base;                 /* road row shown on screen line 24 */

static void gen_one(void)
{
    long w = gen.next++;
    Row *rw = &g_ring[w & (RING - 1)];
    float minw, maxw, step;
    int l, r, i;

    switch (gen.terr) {
        case TR_DESERT: minw = 20; maxw = 30; break;
        case TR_CITY:   minw = 22; maxw = 28; break;
        case TR_BRIDGE: minw = 15; maxw = 19; break;
        default:        minw = 15; maxw = 23; break;
    }
    if (gen.straight) {
        gen.tc = PF_W / 2.0f + 0.5f; gen.tw = 28; gen.median = 0; gen.hold = 1;
    } else if (--gen.hold <= 0) {
        gen.tw = minw + frnd() * (maxw - minw);
        gen.tc = 4 + gen.tw / 2 + frnd() * (PF_W - 7 - gen.tw);
        gen.hold = rnd(14, 40);
        if (gen.terr == TR_PINES) gen.hold = rnd(8, 22);
        if (gen.terr == TR_BRIDGE) { gen.tc = PF_W / 2.0f + (float)rnd(-7, 7); gen.hold = rnd(30, 60); }
        gen.median = (gen.terr == TR_CITY && chance(0.45f));
    }
    step = gen.terr == TR_PINES ? 0.7f : 0.5f;
    gen.c += clampf(gen.tc - gen.c, -step, step);
    gen.w += clampf(gen.tw - gen.w, -0.5f, 0.5f);

    l = (int)floorf(gen.c - gen.w / 2 + 0.5f);
    r = l + (int)(gen.w + 0.5f) - 1;
    if (l < 4) { r += 4 - l; l = 4; }
    if (r > PF_W - 3) { l -= r - (PF_W - 3); r = PF_W - 3; }
    rw->l = (short)l; rw->r = (short)r; rw->terr = gen.terr;
    rw->ml = rw->mr = -1;
    if (gen.median && r - l + 1 >= 24) { rw->ml = (short)((l + r) / 2 - 1); rw->mr = (short)(rw->ml + 2); }
    rw->lanes = (unsigned char)((r - l + 1) / 7 < 2 ? 2 : (r - l + 1) / 7);

    for (i = 0; i < 2; i++) {
        int side = rnd(0, 1), x;
        float p = gen.terr == TR_PINES ? 0.45f : gen.terr == TR_DESERT ? 0.30f : 0.30f;
        rw->dc[i] = 0;
        if (!chance(p)) continue;
        x = side ? rnd(r + 3, PF_W) : rnd(1, l - 3);
        if (x < 1 || x > PF_W || (x >= l - 2 && x <= r + 2)) continue;
        rw->dx[i] = (unsigned char)x;
        switch (gen.terr) {
            case TR_DESERT:
                if (chance(0.5f)) { rw->dc[i] = 0xD8; rw->da[i] = ATTR(LGREEN, BROWN); }    /* cactus */
                else { rw->dc[i] = 0xF9; rw->da[i] = ATTR(DGRAY, BROWN); }                  /* rock */
                break;
            case TR_CITY:
                if (x > l - 5 && x < r + 5) { rw->dc[i] = 0; break; }                      /* keep sidewalks clear */
                rw->dc[i] = 0xFE; rw->da[i] = chance(0.7f) ? ATTR(YELLOW, BLACK) : ATTR(LCYAN, BLACK);
                break;
            case TR_BRIDGE:
                rw->dc[i] = '~'; rw->da[i] = ATTR(LCYAN, BLUE);
                break;
            default:
                rw->dc[i] = chance(0.75f) ? '^' : '#';
                rw->da[i] = chance(0.5f) ? ATTR(GREEN, BLACK) : ATTR(LGREEN, BLACK);
                break;
        }
    }
}

static Row *row_w(long w)
{
    while (gen.next <= w) gen_one();
    return &g_ring[w & (RING - 1)];
}
static Row *row_y(int y) { return row_w(g_base + (SCR_H - y)); }

static int on_road(const Row *rw, int x)
{
    if (x < rw->l || x > rw->r) return 0;
    if (rw->ml >= 0 && x >= rw->ml && x <= rw->mr) return 0;
    return 1;
}

static void road_cell(const Row *rw, long w, int x, unsigned char *ch, uint8_t *at)
{
    int stripe = (int)((w >> 2) & 1);
    int i;
    for (i = 0; i < 2; i++)
        if (rw->dc[i] && rw->dx[i] == x) { *ch = rw->dc[i]; *at = rw->da[i]; return; }

    if (x >= rw->l && x <= rw->r) {
        if (rw->ml >= 0 && x >= rw->ml && x <= rw->mr) {
            *ch = 0xB2; *at = ATTR(stripe ? YELLOW : DGRAY, BLACK); return;
        }
        *ch = ' '; *at = ATTR(GRAY, BLACK);
        if (rw->ml < 0 && (w & 7) < 4) {
            int width = rw->r - rw->l + 1, k;
            for (k = 1; k < rw->lanes; k++)
                if (x == rw->l + k * width / rw->lanes) { *ch = 0xB3; *at = ATTR(DGRAY, BLACK); }
        }
        return;
    }
    if (x == rw->l - 1 || x == rw->r + 1) {
        int left = x == rw->l - 1;
        switch (rw->terr) {
            case TR_DESERT: *ch = left ? 0xDE : 0xDD; *at = ATTR(stripe ? RED : GRAY, BROWN); return;
            case TR_CITY:   *ch = left ? 0xDE : 0xDD; *at = ATTR(stripe ? YELLOW : DGRAY, GRAY); return;
            case TR_BRIDGE: *ch = 0xBA; *at = ATTR(WHITE, BLUE); return;
            default:
                if ((w & 7) == 0) { *ch = 0xF9; *at = ATTR(LRED, BLACK); }
                else { *ch = 0xB3; *at = ATTR(GRAY, BLACK); }
                return;
        }
    }
    switch (rw->terr) {
        case TR_DESERT: *ch = ' '; *at = ATTR(YELLOW, BROWN); return;
        case TR_CITY:
            if (x >= rw->l - 3 && x <= rw->r + 3) { *ch = ' '; *at = ATTR(BLACK, GRAY); }
            else { *ch = 0xB2; *at = ATTR(DGRAY, BLACK); }
            return;
        case TR_BRIDGE: *ch = ' '; *at = ATTR(LCYAN, BLUE); return;
        default: *ch = 0xB0; *at = ATTR(GREEN, BLACK); return;
    }
}

/* ------------------------------------------------------------------ */
/*  Sprites                                                            */
/* ------------------------------------------------------------------ */
typedef struct { int w, h; const char *ch[4]; const char *col[4]; } Sprite;

enum { E_NONE, E_SCRAPPER, E_RAM, E_SPITTER, E_HAULER, E_WASP, E_CIVIL, E_JUGG, E_TYPES };

static const Sprite SP_PLAYER = { 3, 3, { "\xDC\xDB\xDC", "\xDB\xB1\xDB", "\xDB\xDF\xDB" }, { "BBB", "BFB", "BBB" } };
static const Sprite SPRITES[E_TYPES] = {
    { 0, 0, { 0 }, { 0 } },
    { 1, 2, { "\xEA", "\xBA" }, { "C", "8" } },
    { 3, 3, { "\xDC\xDC\xDC", "\xDB\xDB\xDB", "\xDB\xB2\xDB" }, { "777", "666", "666" } },
    { 3, 2, { "\xDC\xDB\xDC", "\xDB\xE9\xDB" }, { "DDD", "DED" } },
    { 3, 4, { "\xDB\xDB\xDB", "\xB2\xB2\xB2", "\xB2\xB2\xB2", "\xDF\xDF\xDF" }, { "AAA", "222", "222", "888" } },
    { 3, 1, { "\xC4\xE8\xC4" }, { "EEE" } },
    { 3, 2, { "\xDC\xDB\xDC", "\xDF\xDB\xDF" }, { "999", "999" } },
    { 9, 4, { "\xDC\xDB\xDC\xDB\xDB\xDB\xDC\xDB\xDC",
              "\xDB\xE9\xDB\xB2\xB2\xB2\xDB\xE9\xDB",
              "\xDB\xDB\xDB\xB2\xFE\xB2\xDB\xDB\xDB",
              "\xDF\xDB\xDF\xDB\xDB\xDB\xDF\xDB\xDF" },
            { "444CCC444", "4E4CCC4E4", "444CFC444", "888444888" } },
};
static const int   ENT_HP[E_TYPES]   = { 0, 1, 3, 3, 7, 2, 1, 60 };
static const int   ENT_PTS[E_TYPES]  = { 0, 150, 250, 300, 500, 350, 0, 5000 };

static int hexval(char c) { return c >= 'A' ? c - 'A' + 10 : c - '0'; }

static void draw_sprite(const Sprite *sp, int x, int y, int force_fg)
{
    int i, j;
    for (j = 0; j < sp->h; j++) {
        int yy = y + j;
        if (yy < 1 || yy > SCR_H) continue;
        for (i = 0; i < sp->w; i++) {
            int xx = x + i, fg;
            if (xx < 1 || xx > PF_W || sp->col[j][i] == '.') continue;
            fg = force_fg >= 0 ? force_fg : hexval(sp->col[j][i]);
            scr_putc(xx, yy, (unsigned char)sp->ch[j][i], ATTR(fg, (scr_attr(xx, yy) >> 4) & 7));
        }
    }
}

/* ------------------------------------------------------------------ */
/*  Game state                                                         */
/* ------------------------------------------------------------------ */
typedef struct {
    int type, hp, w, h, color, state, dying;
    float x, y, spd, vx, t, cd, stun, flash, hitcd, ty;
} Ent;

enum { S_CANNON, S_ROCKET, S_ENEMY, S_BOSS };
typedef struct { int on, kind; float x, y, vx, vy; int dmg; } Shot;

enum { H_MINE, H_CALTROP, H_SCORCH };
typedef struct { int on, kind, x, w; long wy; } Haz;

enum { P_FUEL, P_REPAIR, P_ROCKET, P_CALTROP, P_EMP, P_NITRO, P_SHIELD, P_TYPES };
static const char  PICK_CH[P_TYPES]   = { 'F', '+', 'R', 'C', 'E', 'N', 'S' };
static const uint8_t PICK_AT[P_TYPES] = { ATTR(YELLOW, GREEN), ATTR(WHITE, RED), ATTR(WHITE, MAGENTA), ATTR(WHITE, CYAN),
                                          ATTR(YELLOW, BLUE), ATTR(WHITE, BROWN), ATTR(LCYAN, BLUE) };
static const char *PICK_NAME[P_TYPES] = { "FUEL +40", "REPAIR +30", "ROCKETS +4", "CALTROPS +3", "EMP +1", "NITRO +1", "SHIELD" };
typedef struct { int on, kind, x; long wy; float fall; } Pick;

typedef struct { int on, big; float x; float wy; float t; } Boom;

enum { SP_ROCKET, SP_CALTROP, SP_EMP, SP_NITRO, SP_COUNT };
static const char *SPECIAL_NAME[SP_COUNT] = { "ROCKETS", "CALTROPS", "EMP", "NITRO" };

static struct {
    int mode, over, quit, hangup, active;
    float dist, sectorDist;
    int sector, tier;                   /* sector 1..4 within tier */
    long score, hiscore, rowsScored;
    int kills, bosses;

    int px, lives;
    float spd, armor, fuel, heat, invuln, shield, nitro, emp, dead, fireCd, offCd, wallCd;
    int overheat;
    int ammo[SP_COUNT], sel;
    int chain; float chainT;
    float spawnT, dropT, bossT, msgT, clock;
    int bossPhase;                      /* 0 normal, 1 warning, 2 fighting, 3 wreck/cleanup */
    char msg[60]; uint8_t msgAttr;
    float dmgMul, spawnMul;

    Ent  ent[MAX_ENT];
    Shot shot[MAX_SHOT];
    Haz  haz[MAX_HAZ];
    Pick pick[MAX_PICK];
    Boom boom[MAX_BOOM];
} G;

static void message(const char *s, uint8_t attr, float secs)
{
    snprintf(G.msg, sizeof G.msg, "%s", s);
    G.msgAttr = attr; G.msgT = secs;
}

static float sy_of_wy(float wy) { return (float)SCR_H - (wy - (float)g_base); }
static float wy_of_sy(float y)  { return (float)g_base + ((float)SCR_H - y); }

static void boom_at(float x, float y, int big)
{
    int i;
    for (i = 0; i < MAX_BOOM; i++) if (!G.boom[i].on) {
        G.boom[i].on = 1; G.boom[i].big = big; G.boom[i].x = x; G.boom[i].wy = wy_of_sy(y); G.boom[i].t = 0;
        return;
    }
}

static void add_score(long pts)
{
    G.score += pts;
    if (G.score < 0) G.score = 0;
}

/* ------------------------------------------------------------------ */
/*  Spawning                                                           */
/* ------------------------------------------------------------------ */
static Ent *new_ent(int type)
{
    int i;
    for (i = 0; i < MAX_ENT; i++) if (G.ent[i].type == E_NONE) {
        Ent *e = &G.ent[i];
        memset(e, 0, sizeof *e);
        e->type = type; e->w = SPRITES[type].w; e->h = SPRITES[type].h;
        e->hp = ENT_HP[type] + (type != E_CIVIL && type != E_JUGG ? (G.tier - 1) : 0);
        e->color = -1;
        return e;
    }
    return NULL;
}

static int count_ents(void)
{
    int i, n = 0;
    for (i = 0; i < MAX_ENT; i++) if (G.ent[i].type != E_NONE && G.ent[i].type != E_JUGG) n++;
    return n;
}

/* a column where a w-wide vehicle fits on the road at screen row y */
static int lane_x(int y, int w)
{
    Row *rw = row_y(y < 1 ? 1 : y > SCR_H ? SCR_H : y);
    int tries;
    for (tries = 0; tries < 12; tries++) {
        int x = rnd(rw->l, rw->r - w + 1), k, ok = 1;
        for (k = 0; k < w; k++) if (!on_road(rw, x + k)) ok = 0;
        if (ok) return x;
    }
    return rw->l;
}

static void spawn_enemy(int type)
{
    Ent *e = new_ent(type);
    if (!e) return;
    switch (type) {
        case E_SCRAPPER: case E_RAM:      /* come up from behind */
            e->y = SCR_H + 1;
            e->spd = G.spd + (type == E_SCRAPPER ? 9 : 6);
            e->x = (float)lane_x(SCR_H, e->w);
            break;
        case E_WASP:
            e->y = -1; e->spd = G.spd - 6; e->ty = (float)rnd(3, 7);
            e->x = (float)rnd(3, PF_W - 4); e->cd = 1.5f;
            break;
        default:                           /* appear ahead */
            e->y = (float)(-e->h);
            e->spd = type == E_CIVIL ? (float)rnd(9, 13) : type == E_HAULER ? 8.0f : G.spd - 7;
            if (e->spd < 4) e->spd = 4;
            e->x = (float)lane_x(1, e->w);
            e->ty = (float)rnd(3, 8);
            e->cd = 1.5f;
            if (type == E_CIVIL) { static const int civc[4] = { LBLUE, LGREEN, WHITE, GRAY }; e->color = civc[rnd(0, 3)]; }
            break;
    }
}

static void spawn_wave(void)
{
    int s = G.sector - 1, w[E_TYPES], total = 0, r, t;
    memset(w, 0, sizeof w);
    w[E_CIVIL] = 30; w[E_SCRAPPER] = 24; w[E_RAM] = 12 + 3 * s;
    w[E_SPITTER] = (G.sector > 1 || G.tier > 1) ? 12 + 3 * s : 6;
    w[E_HAULER] = 5 + 2 * s; w[E_WASP] = (G.sector > 1 || G.tier > 1) ? 8 + 2 * s : 0;
    for (t = 0; t < E_TYPES; t++) total += w[t];
    r = rnd(0, total - 1);
    for (t = 0; t < E_TYPES; t++) { if (r < w[t]) break; r -= w[t]; }
    if (t == E_SCRAPPER && chance(0.35f + 0.1f * s)) spawn_enemy(E_SCRAPPER);   /* bikes run in pairs */
    spawn_enemy(t);
}

static void spawn_pick(int kind)
{
    int i;
    for (i = 0; i < MAX_PICK; i++) if (!G.pick[i].on) {
        Pick *p = &G.pick[i];
        int y = rnd(1, 3);
        p->on = 1; p->kind = kind; p->wy = g_base + (SCR_H - y) + 2; p->fall = 1.2f;
        p->x = lane_x(y, 1);
        return;
    }
}

static void random_drop(void)
{
    int k;
    if (G.fuel < 40 && chance(0.6f)) k = P_FUEL;
    else if (G.armor < 45 && chance(0.5f)) k = P_REPAIR;
    else {
        static const int bag[] = { P_FUEL, P_FUEL, P_REPAIR, P_ROCKET, P_ROCKET, P_CALTROP, P_CALTROP, P_EMP, P_NITRO, P_SHIELD };
        k = bag[rnd(0, (int)(sizeof bag / sizeof bag[0]) - 1)];
    }
    spawn_pick(k);
}

/* ------------------------------------------------------------------ */
/*  Shots and damage                                                   */
/* ------------------------------------------------------------------ */
static void fire(int kind, float x, float y, float vx, float vy, int dmg)
{
    int i;
    for (i = 0; i < MAX_SHOT; i++) if (!G.shot[i].on) {
        Shot *s = &G.shot[i];
        s->on = 1; s->kind = kind; s->x = x; s->y = y; s->vx = vx; s->vy = vy; s->dmg = dmg;
        return;
    }
}

static void kill_ent(Ent *e, int how)
{
    int bonus = 0;
    boom_at(e->x + e->w / 2.0f, e->y + e->h / 2.0f, e->w > 2);
    if (e->type == E_CIVIL) {
        add_score(-500);
        G.chain = 1; G.chainT = 0;
        message("CIVILIAN DOWN  -500", ATTR(WHITE, RED), 2.0f);
    } else if (e->type != E_JUGG) {
        G.kills++;
        if (G.chainT > 0 && G.chain < 8) G.chain++;
        G.chainT = 4.0f;
        if (how == 1) bonus = 100;      /* spun out by caltrops / EMP */
        add_score((long)(ENT_PTS[e->type] + bonus) * G.chain * G.tier);
        if (e->type == E_HAULER) {      /* haulers carry supplies */
            int i;
            for (i = 0; i < MAX_PICK; i++) if (!G.pick[i].on) {
                Pick *p = &G.pick[i];
                int yy = (int)(e->y + e->h / 2.0f);
                static const int loot[] = { P_FUEL, P_REPAIR, P_ROCKET, P_EMP, P_SHIELD };
                if (yy < 1 || yy > SCR_H) break;
                p->on = 1; p->kind = loot[rnd(0, 4)]; p->x = (int)e->x + 1; p->wy = g_base + (SCR_H - yy); p->fall = 0;
                break;
            }
        }
    }
    e->type = E_NONE;
}

static void hurt_ent(Ent *e, int dmg)
{
    if (e->type == E_NONE) return;
    e->hp -= dmg; e->flash = 0.12f;
    if (e->hp <= 0) {
        if (e->type == E_JUGG) { if (!e->dying) { e->dying = 1; e->t = 0; } e->hp = 0; return; }   /* boss dies in stages */
        kill_ent(e, 0);
    }
}

static void wreck_player(const char *why);

static void hurt_player(float dmg, const char *why)
{
    if (G.dead > 0 || G.invuln > 0) return;
    dmg *= G.dmgMul;
    if (G.shield > 0) {
        float soak = dmg < G.shield ? dmg : G.shield;
        G.shield -= soak; dmg -= soak;
    }
    G.armor -= dmg;
    if (G.armor <= 0) wreck_player(why);
}

static void wreck_player(const char *why)
{
    int i;
    char m[60];
    G.armor = 0;
    G.dead = 2.2f;
    G.lives--;
    boom_at(G.px + 1.0f, PY + 1.0f, 1);
    boom_at(G.px + 0.0f, PY + 0.0f, 0);
    boom_at(G.px + 2.0f, PY + 2.0f, 0);
    snprintf(m, sizeof m, "WRECKED - %s", why);
    message(m, ATTR(YELLOW, RED), 2.2f);
    G.chain = 1; G.chainT = 0;
    for (i = 0; i < MAX_SHOT; i++) if (G.shot[i].kind != S_CANNON && G.shot[i].kind != S_ROCKET) G.shot[i].on = 0;
}

static void respawn_player(void)
{
    int i;
    Row *rw = row_y(PY + 1);
    if (G.lives <= 0) { G.over = 1; return; }
    G.px = (rw->l + rw->r) / 2 - 1;
    if (rw->ml >= 0) G.px = rw->l + 2;
    G.armor = 100; G.invuln = 3.0f; G.spd = 14; G.heat = 0; G.overheat = 0;
    if (G.fuel < 30) G.fuel = 30;
    for (i = 0; i < MAX_ENT; i++) {
        Ent *e = &G.ent[i];
        if (e->type != E_NONE && e->type != E_JUGG && e->type != E_WASP && e->y + e->h >= PY - 4) e->type = E_NONE;
    }
    for (i = 0; i < MAX_HAZ; i++) {
        float y = sy_of_wy((float)G.haz[i].wy);
        if (G.haz[i].on && G.haz[i].kind == H_MINE && y >= PY - 6 && y <= PY + 3) G.haz[i].on = 0;
    }
}

/* ------------------------------------------------------------------ */
/*  Player actions                                                     */
/* ------------------------------------------------------------------ */
static void use_special(void)
{
    int i;
    if (G.dead > 0) return;
    if (G.ammo[G.sel] <= 0) {
        for (i = 1; i <= SP_COUNT; i++) if (G.ammo[(G.sel + i) % SP_COUNT] > 0) { G.sel = (G.sel + i) % SP_COUNT; break; }
        if (G.ammo[G.sel] <= 0) { message("NO SPECIALS - GRAB AIRDROPS", ATTR(WHITE, BLUE), 1.5f); return; }
    }
    G.ammo[G.sel]--;
    switch (G.sel) {
        case SP_ROCKET:
            fire(S_ROCKET, G.px + 1.0f, PY - 1.0f, 0, -30, 4);
            break;
        case SP_CALTROP:
            for (i = 0; i < MAX_HAZ; i++) if (!G.haz[i].on) {
                G.haz[i].on = 1; G.haz[i].kind = H_CALTROP; G.haz[i].x = G.px; G.haz[i].w = 3;
                G.haz[i].wy = g_base + (SCR_H - (PY + 4));
                break;
            }
            break;
        case SP_EMP:
            G.emp = 0.6f;
            for (i = 0; i < MAX_ENT; i++) {
                Ent *e = &G.ent[i];
                if (e->type == E_NONE || e->y > SCR_H || e->y + e->h < 1) continue;
                if (e->type == E_JUGG) { hurt_ent(e, 6); e->cd += 2.5f; continue; }
                e->stun = 3.0f; e->vx = frnd() < 0.5f ? -7.0f : 7.0f;
                if (e->type == E_WASP) e->vx = 0;
            }
            for (i = 0; i < MAX_SHOT; i++) if (G.shot[i].on && (G.shot[i].kind == S_ENEMY || G.shot[i].kind == S_BOSS)) G.shot[i].on = 0;
            message("EMP BURST", ATTR(YELLOW, BLUE), 1.0f);
            break;
        case SP_NITRO:
            G.nitro = 3.0f;
            message("NITRO!", ATTR(WHITE, BROWN), 1.0f);
            break;
    }
}

static void fire_cannon(void)
{
    if (G.dead > 0 || G.fireCd > 0 || G.overheat) return;
    fire(S_CANNON, G.px + 1.0f, PY - 1.0f, 0, -42, 1);
    G.fireCd = 0.11f;
    G.heat += 7;
    if (G.heat >= 100) { G.heat = 100; G.overheat = 1; message("CANNON OVERHEATED", ATTR(YELLOW, RED), 1.2f); }
}

/* ------------------------------------------------------------------ */
/*  Update                                                             */
/* ------------------------------------------------------------------ */
static int boxes_touch(float ax, float ay, int aw, int ah, float bx, float by, int bw, int bh)
{
    int ax0 = (int)floorf(ax), ay0 = (int)floorf(ay), bx0 = (int)floorf(bx), by0 = (int)floorf(by);
    return ax0 < bx0 + bw && bx0 < ax0 + aw && ay0 < by0 + bh && by0 < ay0 + ah;
}

static void keep_on_road(Ent *e)
{
    int y = (int)floorf(e->y + e->h / 2.0f), x = (int)floorf(e->x);
    Row *rw;
    if (y < 1 || y > SCR_H) return;
    rw = row_y(y);
    if (x < rw->l) e->x = (float)rw->l;
    if (x + e->w - 1 > rw->r) e->x = (float)(rw->r - e->w + 1);
    if (rw->ml >= 0) {
        x = (int)floorf(e->x);
        if (x <= rw->mr && x + e->w - 1 >= rw->ml) {
            if (x + e->w / 2 < (rw->ml + rw->mr) / 2) e->x = (float)(rw->ml - e->w);
            else e->x = (float)(rw->mr + 1);
        }
    }
}

static int ent_off_road(const Ent *e)
{
    int y = (int)floorf(e->y + e->h / 2.0f), x = (int)floorf(e->x), k;
    Row *rw;
    if (y < 1 || y > SCR_H) return 0;
    rw = row_y(y);
    for (k = 0; k < e->w; k++) if (on_road(rw, x + k)) return 0;
    return 1;
}

static void update_boss(Ent *e, float dt)
{
    float target = G.px + 1.0f - 4.0f + sinf(G.clock * 0.9f) * 9.0f;
    e->t += dt;
    if (e->dying) {                                    /* breaking apart */
        e->spd = G.spd - 1;
        if ((int)(e->t * 8) != (int)((e->t - dt) * 8)) boom_at(e->x + frnd() * 9, e->y + frnd() * 4, chance(0.4f));
        if (e->t > 1.8f) {
            char m[60];
            long bonus = 5000L * G.tier + 1000L * (G.sector - 1);
            int i;
            for (i = 0; i < 4; i++) boom_at(e->x + 1 + i * 2, e->y + 1 + (i & 1), 1);
            add_score(bonus);
            G.bosses++;
            snprintf(m, sizeof m, "JUGGERNAUT DOWN  +%ld", bonus);
            message(m, ATTR(BLACK, YELLOW), 3.0f);
            e->type = E_NONE;
            G.bossPhase = 3; G.bossT = 3.0f;
        }
        return;
    }
    if (e->y < 2) e->spd = G.spd - 6;
    else e->spd = G.spd + clampf((e->y - 2.5f) * 2, -6, 6);
    e->vx = clampf(target - e->x, -1, 1) * (5.0f + G.tier + (G.mode == MODE_HARD ? 2 : 0));
    e->x += e->vx * dt;
    keep_on_road(e);
    e->cd -= dt;
    if (e->cd <= 0 && e->y >= 1) {
        float rate = 1.3f - 0.12f * (G.sector - 1) - 0.15f * (G.tier - 1);
        if (rate < 0.55f) rate = 0.55f;
        e->cd = rate;
        fire(S_BOSS, e->x + 1, e->y + 3.5f, -5, 16, 12);
        fire(S_BOSS, e->x + 7, e->y + 3.5f, 5, 16, 12);
        fire(S_BOSS, e->x + 4, e->y + 4, 0, 18, 12);
    }
    e->state++;                                        /* used as a frame counter for launches */
    if (e->state % 110 == 0 && count_ents() < 6) {     /* launch bikes every ~5.5 s */
        int side;
        for (side = 0; side < 2; side++) {
            Ent *b = new_ent(E_SCRAPPER);
            if (!b) break;
            b->x = e->x + (side ? 8 : 0); b->y = e->y + 4; b->spd = G.spd - 5; b->t = 0;
            keep_on_road(b);
        }
    }
    if (e->state % 160 == 80) {                        /* mine drop */
        int i;
        for (i = 0; i < MAX_HAZ; i++) if (!G.haz[i].on) {
            G.haz[i].on = 1; G.haz[i].kind = H_MINE; G.haz[i].w = 1;
            G.haz[i].x = (int)e->x + rnd(0, 8);
            G.haz[i].wy = g_base + (SCR_H - (int)(e->y + 4));
            break;
        }
    }
}

static void update_ent(Ent *e, float dt)
{
    float pcx = G.px + 1.0f, ecx = e->x + e->w / 2.0f;
    e->t += dt;
    if (e->flash > 0) e->flash -= dt;
    if (e->hitcd > 0) e->hitcd -= dt;

    if (e->type == E_JUGG) { update_boss(e, dt); e->y += (G.spd - e->spd) * dt; return; }

    if (e->stun > 0) {                                  /* spinning out */
        e->stun -= dt;
        if (e->type == E_WASP) {
            e->y += 6 * dt;
            if (e->stun <= 0 || e->y > SCR_H) { kill_ent(e, 1); return; }
        } else {
            e->spd += (G.spd * 0.4f - e->spd) * dt;
            e->x += e->vx * dt;
            if (ent_off_road(e)) { kill_ent(e, 1); return; }
        }
        e->y += (G.spd - e->spd) * dt;
        return;
    }

    switch (e->type) {
        case E_CIVIL:
            if (e->t > 1 && (int)(e->t * 3) % 7 == 0 && chance(dt * 0.5f)) e->vx = (float)rnd(-1, 1) * 3;
            e->x += e->vx * dt;
            break;
        case E_SCRAPPER:
            /* overtake, then ride alongside and swipe; leave after a while */
            if (e->t < 6) {
                float dy = (e->y + 1) - (PY + 1);
                e->spd = G.spd + clampf(dy * 1.5f, -4, 9);
                if (fabsf(dy) < 3) e->vx = clampf(pcx - ecx, -1, 1) * 9;
                else e->vx = clampf(pcx - ecx, -1, 1) * 4 + (frnd() - 0.5f) * 10;
            } else { e->spd = G.spd + 10; e->vx = sinf(e->t * 3) * 6; }
            e->x += e->vx * dt;
            break;
        case E_RAM:
            if (e->state == 0) {                        /* line up beside the player */
                float dy = (e->y + 1) - (PY + 1);
                float side = ecx < pcx ? -4.5f : 4.5f;
                e->spd = G.spd + clampf(dy * 1.2f, -5, 7);
                e->vx = clampf((pcx + side) - ecx, -1, 1) * 8;
                if (fabsf(dy) < 1.2f && fabsf(pcx - ecx) < 6) { e->state = 1; e->cd = 0.5f; }
                if (e->t > 9) e->state = 2;
            } else if (e->state == 1) {                 /* slam */
                e->spd = G.spd;
                e->vx = (pcx > ecx ? 1 : -1) * 22.0f;
                e->cd -= dt;
                if (e->cd <= 0) { e->state = 0; e->t = e->t > 6 ? e->t : 6; }
            } else e->spd = G.spd - 6;                  /* give up, fall behind */
            e->x += e->vx * dt;
            break;
        case E_SPITTER:
            if (e->t < 12) e->spd = G.spd + clampf((e->y - e->ty) * 1.5f, -8, 8);
            else e->spd = G.spd + 8;                    /* speed off */
            e->vx = clampf(pcx - ecx, -1, 1) * 5;
            e->x += e->vx * dt;
            e->cd -= dt;
            if (e->cd <= 0 && e->y > 0 && e->y < PY - 3) {
                e->cd = 1.6f - 0.1f * (G.sector - 1) - (G.mode == MODE_HARD ? 0.3f : 0);
                fire(S_ENEMY, e->x + 1, e->y + 2, clampf((pcx - ecx) * 0.6f, -4, 4), 15, 8);
            }
            break;
        case E_HAULER:
            e->vx = sinf(e->t * 0.7f) * 2;
            e->x += e->vx * dt;
            break;
        case E_WASP:
            if (e->t < 9) e->spd = G.spd + clampf((e->y - e->ty) * 1.5f, -8, 8);
            else e->spd = G.spd + 10;
            e->vx = clampf(pcx - ecx, -1, 1) * 6 + sinf(e->t * 2) * 4;
            e->x = clampf(e->x + e->vx * dt, 1, PF_W - 2);
            e->cd -= dt;
            if (e->cd <= 0 && e->y > 1 && e->y < 12) {
                int i;
                e->cd = 1.7f - 0.15f * (G.sector - 1);
                for (i = 0; i < MAX_HAZ; i++) if (!G.haz[i].on) {
                    int yy = (int)e->y + 1;
                    Row *rw = row_y(yy);
                    int x = (int)ecx;
                    if (!on_road(rw, x)) break;
                    G.haz[i].on = 1; G.haz[i].kind = H_MINE; G.haz[i].w = 1; G.haz[i].x = x;
                    G.haz[i].wy = g_base + (SCR_H - yy);
                    break;
                }
            }
            break;
    }
    if (e->type != E_WASP) keep_on_road(e);
    e->y += (G.spd - e->spd) * dt;
}

static void player_offroad(float dt)
{
    int j, k, off = 0, centerOff = 0;
    Row *mid = row_y(PY + 1);
    for (j = 0; j < 3; j++) {
        Row *rw = row_y(PY + j);
        for (k = 0; k < 3; k++) if (!on_road(rw, G.px + k)) off++;
    }
    if (!on_road(mid, G.px + 1)) centerOff = 1;
    if (!off) return;
    switch (mid->terr) {
        case TR_BRIDGE:
            if (centerOff && !(mid->ml >= 0 && G.px + 1 >= mid->ml && G.px + 1 <= mid->mr)) {
                G.invuln = 0; G.shield = 0; wreck_player("OVER THE RAIL"); return;
            }
            /* fall through */
        case TR_CITY:
            if (G.wallCd <= 0) {
                hurt_player(10, "HIT THE WALL");
                G.spd *= 0.65f; G.wallCd = 0.35f;
            }
            {   /* push back onto the road */
                int target = (mid->l + mid->r) / 2 - 1;
                if (mid->ml >= 0) target = (G.px + 1 < (mid->ml + mid->mr) / 2) ? mid->ml - 4 : mid->mr + 2;
                G.px += G.px < target ? 1 : -1;
            }
            break;
        default:
            if (G.spd > 11) G.spd -= 30 * dt;
            hurt_player((mid->terr == TR_PINES ? 9.0f : 5.0f) * dt * off / 3.0f,
                        mid->terr == TR_PINES ? "WRAPPED AROUND A PINE" : "ROLLED IN THE DUST");
            break;
    }
}

static int boss_hp(void)
{
    int hp = 75 + 20 * (G.sector - 1) + 45 * (G.tier - 1);
    return G.mode == MODE_EASY ? hp * 3 / 4 : G.mode == MODE_HARD ? hp * 5 / 4 : hp;
}

static void next_sector(void)
{
    G.sector++;
    if (G.sector > 4) {
        char m[60];
        G.sector = 1; G.tier++;
        snprintf(m, sizeof m, "THE ASHLINE BURNS HOTTER - TIER %d", G.tier);
        message(m, ATTR(YELLOW, RED), 3.0f);
    } else {
        char m[60];
        snprintf(m, sizeof m, "SECTOR %d: %s", G.sector, SECTOR_NAMES[G.sector - 1]);
        message(m, ATTR(BLACK, CYAN), 3.0f);
    }
    gen.terr = (unsigned char)(G.sector - 1);
    gen.straight = 0; gen.hold = 0;
    G.sectorDist = 0;
    G.fuel = 100;
    G.armor = G.armor + 50 > 100 ? 100 : G.armor + 50;
    G.bossPhase = 0;
    G.spawnT = 2.5f;
}

static void update(float dt)
{
    int i, j;
    float rows;

    G.clock += dt;
    if (G.msgT > 0) G.msgT -= dt;
    if (G.chainT > 0) { G.chainT -= dt; if (G.chainT <= 0) G.chain = 1; }
    if (G.invuln > 0) G.invuln -= dt;
    if (G.nitro > 0) G.nitro -= dt;
    if (G.emp > 0) G.emp -= dt;
    if (G.fireCd > 0) G.fireCd -= dt;
    if (G.wallCd > 0) G.wallCd -= dt;
    G.heat -= (G.overheat ? 22 : 32) * dt;
    if (G.heat < 0) G.heat = 0;
    if (G.overheat && G.heat <= 35) G.overheat = 0;

    if (G.dead > 0) {
        G.dead -= dt;
        G.spd += (6 - G.spd) * dt * 2;
        if (G.dead <= 0) respawn_player();
        if (G.over) return;
    }

    /* scroll the road */
    {
        float spd = G.spd + (G.nitro > 0 ? 12 : 0);
        rows = spd * dt;
        G.dist += rows;
        g_base = (long)G.dist;
        if (G.dead <= 0) {
            G.sectorDist += rows;
            G.fuel -= rows * (0.030f + 0.004f * G.tier) * (G.nitro > 0 ? 1.6f : 1.0f);
            while ((long)G.dist > G.rowsScored) {
                G.rowsScored++;
                add_score((long)G.tier * (G.spd >= 20 ? 2 : 1));
            }
            if (G.fuel <= 0) {
                G.fuel = 0; G.invuln = 0; G.shield = 0;
                wreck_player("OUT OF FUEL");
                G.fuel = 55;
            }
        }
        if (G.nitro > 0) G.spd = G.spd < SPD_MAX ? G.spd : SPD_MAX;
    }

    /* sector / boss flow */
    if (G.bossPhase == 0 && G.sectorDist >= SECTOR_LEN + 150L * (G.tier - 1)) {
        G.bossPhase = 1; G.bossT = 3.5f;
        gen.straight = 1;
        message("!! JUGGERNAUT INBOUND !!", ATTR(YELLOW, RED), 3.5f);
    } else if (G.bossPhase == 1) {
        G.bossT -= dt;
        if (G.bossT <= 0) {
            Ent *b = new_ent(E_JUGG);
            if (b) {
                b->hp = boss_hp();
                b->x = PF_W / 2.0f - 4; b->y = -5; b->spd = G.spd - 6; b->cd = 2.0f; b->ty = 2;
                G.bossPhase = 2;
            }
        }
    } else if (G.bossPhase == 3) {
        G.bossT -= dt;
        if (G.bossT <= 0) next_sector();
    }

    /* spawning */
    if (G.bossPhase == 0 && G.dead <= 0) {
        G.spawnT -= dt;
        if (G.spawnT <= 0) {
            float base = 2.3f - 0.22f * (G.sector - 1) - 0.25f * (G.tier - 1);
            if (base < 0.7f) base = 0.7f;
            G.spawnT = (base + frnd() * 1.2f) / G.spawnMul;
            if (count_ents() < 7 + G.tier) spawn_wave();
        }
    }
    G.dropT -= dt;
    if (G.dropT <= 0) {
        G.dropT = 8.0f + frnd() * 6 - (G.fuel < 35 ? 3 : 0);
        if (G.bossPhase != 3) random_drop();
    }

    /* vehicles */
    for (i = 0; i < MAX_ENT; i++) {
        Ent *e = &G.ent[i];
        if (e->type == E_NONE) continue;
        update_ent(e, dt);
        if (e->type == E_NONE) continue;
        if (e->type != E_JUGG && (e->y > SCR_H + 3 || e->y < -10)) { e->type = E_NONE; continue; }
        if (e->type == E_JUGG && e->y > SCR_H + 3) { e->y = SCR_H; }

        /* contact with the player */
        if (G.dead <= 0 && e->type != E_WASP && e->hitcd <= 0 &&
            boxes_touch(e->x, e->y, e->w, e->h, (float)G.px, (float)PY, 3, 3)) {
            static const float CONTACT[E_TYPES] = { 0, 10, 22, 14, 30, 0, 8, 40 };
            e->hitcd = 0.5f;
            if (G.nitro > 0) hurt_ent(e, 5);
            else {
                hurt_player(CONTACT[e->type], e->type == E_CIVIL ? "CAUSED A PILEUP" : "RUN DOWN BY THE GANGS");
                hurt_ent(e, e->type == E_JUGG ? 2 : 1);
            }
            if (e->type != E_NONE && e->type != E_JUGG) {   /* bounce apart */
                float push = (e->x + e->w / 2.0f) < (G.px + 1.0f) ? -2.0f : 2.0f;
                e->x += push;
                e->stun = e->type == E_CIVIL ? 0.8f : e->stun;
                if (e->type == E_RAM) e->state = 2;
                keep_on_road(e);
            }
        }
    }

    /* shots */
    for (i = 0; i < MAX_SHOT; i++) {
        Shot *s = &G.shot[i];
        float steps, k;
        if (!s->on) continue;
        if (s->kind == S_ROCKET) {                       /* home on the nearest hostile ahead */
            float best = 1e9f, tx = s->x;
            for (j = 0; j < MAX_ENT; j++) {
                Ent *e = &G.ent[j];
                float d;
                if (e->type == E_NONE || e->type == E_CIVIL || e->y > s->y) continue;
                d = fabsf(e->x + e->w / 2.0f - s->x) + (s->y - e->y) * 0.5f;
                if (d < best) { best = d; tx = e->x + e->w / 2.0f; }
            }
            s->vx = clampf((tx - s->x) * 6, -24, 24);
        }
        steps = ceilf(fabsf(s->vy * dt) * 2 + fabsf(s->vx * dt));
        if (steps < 1) steps = 1;
        for (k = 0; k < steps && s->on; k++) {
            s->x += s->vx * dt / steps;
            s->y += s->vy * dt / steps;
            if (s->y < 0 || s->y > SCR_H + 1 || s->x < 1 || s->x > PF_W) { s->on = 0; break; }
            if (s->kind == S_CANNON || s->kind == S_ROCKET) {
                for (j = 0; j < MAX_ENT; j++) {
                    Ent *e = &G.ent[j];
                    if (e->type == E_NONE || e->dying) continue;
                    if (boxes_touch(s->x, s->y, 1, 1, e->x, e->y, e->w, e->h)) {
                        if (s->kind == S_ROCKET) {
                            int n;
                            boom_at(s->x, s->y, 1);
                            for (n = 0; n < MAX_ENT; n++) {     /* splash */
                                Ent *o = &G.ent[n];
                                if (o != e && o->type != E_NONE && o->type != E_CIVIL &&
                                    fabsf(o->x + o->w / 2.0f - s->x) < 4 && fabsf(o->y + o->h / 2.0f - s->y) < 3) hurt_ent(o, 1);
                            }
                        }
                        hurt_ent(e, s->dmg);
                        s->on = 0;
                        break;
                    }
                }
            } else if (G.dead <= 0 && boxes_touch(s->x, s->y, 1, 1, (float)G.px, (float)PY, 3, 3)) {
                hurt_player((float)s->dmg, "SHOT TO PIECES");
                boom_at(s->x, s->y, 0);
                s->on = 0;
            }
        }
    }

    /* things on the road */
    for (i = 0; i < MAX_HAZ; i++) {
        Haz *h = &G.haz[i];
        int y;
        if (!h->on) continue;
        y = (int)sy_of_wy((float)h->wy);
        if (y > SCR_H + 1) { h->on = 0; continue; }
        if (h->kind == H_SCORCH) continue;
        if (h->kind == H_MINE && G.dead <= 0 && y >= PY && y <= PY + 2 && h->x >= G.px && h->x <= G.px + 2) {
            h->on = 0; boom_at((float)h->x, (float)y, 1);
            hurt_player(18, "HIT A MINE");
            continue;
        }
        for (j = 0; j < MAX_ENT; j++) {
            Ent *e = &G.ent[j];
            if (e->type == E_NONE || e->type == E_WASP || e->type == E_JUGG) continue;
            if (boxes_touch((float)h->x, (float)y, h->w, 1, e->x, e->y, e->w, e->h)) {
                if (h->kind == H_CALTROP) {
                    e->stun = 2.5f; e->vx = (e->x < h->x) ? -8.0f : 8.0f;
                    hurt_ent(e, 1);
                } else { boom_at((float)h->x, (float)y, 1); hurt_ent(e, 3); }
                h->on = 0;
                break;
            }
        }
    }

    /* airdrops */
    for (i = 0; i < MAX_PICK; i++) {
        Pick *p = &G.pick[i];
        int y;
        if (!p->on) continue;
        if (p->fall > 0) { p->fall -= dt; continue; }
        y = (int)sy_of_wy((float)p->wy);
        if (y > SCR_H) { p->on = 0; continue; }
        if (G.dead <= 0 && y >= PY && y <= PY + 2 && p->x >= G.px && p->x <= G.px + 2) {
            switch (p->kind) {
                case P_FUEL:    G.fuel = G.fuel + 40 > 100 ? 100 : G.fuel + 40; break;
                case P_REPAIR:  G.armor = G.armor + 30 > 100 ? 100 : G.armor + 30; break;
                case P_ROCKET:  G.ammo[SP_ROCKET] += 4; G.sel = SP_ROCKET; break;
                case P_CALTROP: G.ammo[SP_CALTROP] += 3; G.sel = SP_CALTROP; break;
                case P_EMP:     G.ammo[SP_EMP] += 1; G.sel = SP_EMP; break;
                case P_NITRO:   G.ammo[SP_NITRO] += 1; G.sel = SP_NITRO; break;
                case P_SHIELD:  G.shield = 40; break;
            }
            for (j = 0; j < SP_COUNT; j++) if (G.ammo[j] > 9) G.ammo[j] = 9;
            add_score(50L * G.tier);
            message(PICK_NAME[p->kind], PICK_AT[p->kind], 1.2f);
            p->on = 0;
        }
    }

    for (i = 0; i < MAX_BOOM; i++) if (G.boom[i].on) {
        G.boom[i].t += dt;
        if (G.boom[i].t > (G.boom[i].big ? 0.8f : 0.45f)) G.boom[i].on = 0;
    }

    if (G.dead <= 0) player_offroad(dt);
}

/* ------------------------------------------------------------------ */
/*  Drawing                                                            */
/* ------------------------------------------------------------------ */
static void bar(int x, int y, int width, float frac, uint8_t on, uint8_t off)
{
    int i, n = (int)(frac * width + 0.5f);
    for (i = 0; i < width; i++) scr_putc(x + i, y, i < n ? 0xDB : 0xB0, i < n ? on : off);
}

static void draw_hud(void)
{
    int i, y;
    char buf[40];
    float prog;
    uint8_t lab = ATTR(DGRAY, BLACK), val = ATTR(WHITE, BLACK);

    scr_fill(PF_W + 1, 1, SCR_W - PF_W, SCR_H, ' ', ATTR(GRAY, BLACK));
    for (y = 1; y <= SCR_H; y++) scr_putc(PF_W + 1, y, 0xB3, ATTR(DGRAY, BLACK));

    scr_put(HUD_X + 1, 1, "\xDC\xDC ASHLINE \xDC\xDC", ATTR(YELLOW, BLACK));
    scr_put(HUD_X + 1, 2, "HIGHWAY WARDEN", ATTR(BROWN, BLACK));

    scr_put(HUD_X, 4, "SCORE", lab);   scr_printf(HUD_X + 7, 4, val, "%9ld", G.score);
    scr_put(HUD_X, 5, "BEST", lab);    scr_printf(HUD_X + 7, 5, ATTR(GRAY, BLACK), "%9ld", G.score > G.hiscore ? G.score : G.hiscore);
    scr_put(HUD_X, 6, "CHAIN", lab);
    if (G.chain > 1) {
        scr_printf(HUD_X + 7, 6, ATTR(LMAGENTA, BLACK), "x%d", G.chain);
        bar(HUD_X + 10, 6, 6, G.chainT / 4.0f, ATTR(MAGENTA, BLACK), ATTR(DGRAY, BLACK));
    } else scr_put(HUD_X + 7, 6, "x1", ATTR(DGRAY, BLACK));

    scr_put(HUD_X, 8, "ARMOR", lab);
    bar(HUD_X + 7, 8, 12, G.armor / 100.0f, G.armor > 50 ? ATTR(LGREEN, BLACK) : G.armor > 25 ? ATTR(YELLOW, BLACK) : ATTR(LRED, BLACK), ATTR(DGRAY, BLACK));
    if (G.shield > 0) { scr_put(HUD_X, 9, "SHIELD", lab); bar(HUD_X + 7, 9, 12, G.shield / 40.0f, ATTR(LCYAN, BLACK), ATTR(DGRAY, BLACK)); }
    scr_put(HUD_X, 10, "FUEL", lab);
    bar(HUD_X + 7, 10, 12, G.fuel / 100.0f, G.fuel > 25 ? ATTR(YELLOW, BLACK) : ((int)(G.clock * 4) & 1) ? ATTR(LRED, BLACK) : ATTR(RED, BLACK), ATTR(DGRAY, BLACK));
    scr_put(HUD_X, 11, "HEAT", lab);
    bar(HUD_X + 7, 11, 12, G.heat / 100.0f, G.overheat ? ATTR(LRED, BLACK) : ATTR(BROWN, BLACK), ATTR(DGRAY, BLACK));
    scr_put(HUD_X, 12, "SPEED", lab);
    scr_printf(HUD_X + 7, 12, G.nitro > 0 ? ATTR(YELLOW, BLACK) : val, "%3d km/h", (int)((G.spd + (G.nitro > 0 ? 12 : 0)) * 7));
    scr_put(HUD_X, 13, "RIGS", lab);
    for (i = 0; i < 6; i++) scr_putc(HUD_X + 7 + i * 2, 13, i < G.lives ? 0xFE : ' ', ATTR(LCYAN, BLACK));

    scr_put(HUD_X, 15, "SPECIAL  [X]", lab);
    for (i = 0; i < SP_COUNT; i++) {
        int sel = i == G.sel;
        uint8_t a = sel ? ATTR(BLACK, CYAN) : G.ammo[i] ? ATTR(GRAY, BLACK) : ATTR(DGRAY, BLACK);
        snprintf(buf, sizeof buf, "%c%-9s %d ", sel ? 0x10 : ' ', SPECIAL_NAME[i], G.ammo[i]);
        scr_put(HUD_X, 16 + i, buf, a);
    }

    snprintf(buf, sizeof buf, "SECTOR %d-%d", G.tier, G.sector);
    scr_put(HUD_X, 21, buf, ATTR(LCYAN, BLACK));
    scr_put(HUD_X, 22, SECTOR_NAMES[G.sector - 1], ATTR(CYAN, BLACK));
    prog = G.bossPhase ? 1.0f : G.sectorDist / (float)(SECTOR_LEN + 150L * (G.tier - 1));
    bar(HUD_X, 23, 15, prog, G.bossPhase ? ATTR(LRED, BLACK) : ATTR(CYAN, BLACK), ATTR(DGRAY, BLACK));
    scr_putc(HUD_X + 16, 23, 0xEA, G.bossPhase ? ATTR(LRED, BLACK) : ATTR(DGRAY, BLACK));
    scr_put(HUD_X, 24, "P pause  Q quit", ATTR(DGRAY, BLACK));
}

static void draw(void)
{
    int x, y, i;

    for (y = 1; y <= SCR_H; y++) {
        long w = g_base + (SCR_H - y);
        Row *rw = row_w(w);
        for (x = 1; x <= PF_W; x++) {
            unsigned char ch; uint8_t at;
            road_cell(rw, w, x, &ch, &at);
            scr_putc(x, y, ch, at);
        }
    }

    for (i = 0; i < MAX_HAZ; i++) {
        Haz *h = &G.haz[i];
        int k;
        if (!h->on) continue;
        y = (int)sy_of_wy((float)h->wy);
        for (k = 0; k < h->w; k++) {
            uint8_t bg = (scr_attr(h->x + k, y) >> 4) & 7;
            if (h->kind == H_MINE) scr_putc(h->x + k, y, '*', ATTR(((int)(G.clock * 4) & 1) ? LRED : RED, bg));
            else if (h->kind == H_CALTROP) scr_putc(h->x + k, y, 0xFA, ATTR(WHITE, bg));
            else scr_putc(h->x + k, y, 0xB0, ATTR(DGRAY, bg));
        }
    }

    for (i = 0; i < MAX_PICK; i++) {
        Pick *p = &G.pick[i];
        if (!p->on) continue;
        y = (int)sy_of_wy((float)p->wy);
        if (p->fall > 0) {                               /* parachute coming down */
            int yy = y - (int)(p->fall * 3) - 1;
            scr_putc(p->x, yy - 1, 0xEF, ATTR(WHITE, (scr_attr(p->x, yy - 1) >> 4) & 7));   /* parachute */
            scr_putc(p->x, yy, (unsigned char)PICK_CH[p->kind], PICK_AT[p->kind]);
        } else scr_putc(p->x, y, (unsigned char)PICK_CH[p->kind], PICK_AT[p->kind]);
    }

    for (i = 0; i < MAX_ENT; i++) {
        Ent *e = &G.ent[i];
        int fg;
        if (e->type == E_NONE) continue;
        fg = e->flash > 0 ? WHITE : e->stun > 0 && ((int)(G.clock * 10) & 1) ? DGRAY : e->color;
        draw_sprite(&SPRITES[e->type], (int)floorf(e->x), (int)floorf(e->y), fg);
        if (e->type == E_JUGG && e->y >= 0) {           /* health bar under the boss */
            int maxhp = boss_hp(), k, n;
            n = e->hp * 9 / (maxhp > 0 ? maxhp : 1);
            for (k = 0; k < 9; k++)
                scr_putc((int)e->x + k, (int)e->y + 4, 0xDF, ATTR(k < n ? LRED : DGRAY, (scr_attr((int)e->x + k, (int)e->y + 4) >> 4) & 7));
        }
    }

    for (i = 0; i < MAX_SHOT; i++) {
        Shot *s = &G.shot[i];
        int sx, sy;
        uint8_t bg;
        if (!s->on) continue;
        sx = (int)floorf(s->x); sy = (int)floorf(s->y);
        bg = (scr_attr(sx, sy) >> 4) & 7;
        switch (s->kind) {
            case S_CANNON: scr_putc(sx, sy, 0xB3, ATTR(YELLOW, bg)); break;
            case S_ROCKET: scr_putc(sx, sy, 0xAD, ATTR(LRED, bg)); if (sy + 1 <= SCR_H) scr_putc(sx, sy + 1, 0xF9, ATTR(BROWN, (scr_attr(sx, sy + 1) >> 4) & 7)); break;
            case S_ENEMY:  scr_putc(sx, sy, 0xF9, ATTR(LMAGENTA, bg)); break;
            default:       scr_putc(sx, sy, 'o', ATTR(LRED, bg)); break;
        }
    }

    if (G.dead <= 0) {
        int blink = G.invuln > 0 && ((int)(G.clock * 8) & 1);
        int fg = blink ? DGRAY : G.nitro > 0 ? YELLOW : G.shield > 0 ? LCYAN : -1;
        draw_sprite(&SP_PLAYER, G.px, PY, fg);
        if (G.nitro > 0 && ((int)(G.clock * 12) & 1)) {
            scr_putc(G.px, PY + 3, 0xB1, ATTR(YELLOW, (scr_attr(G.px, PY + 3) >> 4) & 7));
            scr_putc(G.px + 2, PY + 3, 0xB1, ATTR(LRED, (scr_attr(G.px + 2, PY + 3) >> 4) & 7));
        }
    }

    for (i = 0; i < MAX_BOOM; i++) {
        static const unsigned char gl[4] = { 0xDB, 0xB2, 0xB1, 0xB0 };
        static const int col[4] = { YELLOW, LRED, RED, DGRAY };
        Boom *b = &G.boom[i];
        float life;
        int ph, bx, by;
        if (!b->on) continue;
        life = b->big ? 0.8f : 0.45f;
        ph = (int)(b->t / life * 4); if (ph > 3) ph = 3;
        bx = (int)floorf(b->x); by = (int)floorf(sy_of_wy(b->wy));
        if (b->big) {
            int dx, dy;
            for (dy = -1; dy <= 1; dy++) for (dx = -2; dx <= 2; dx++) {
                int p2 = ph + (abs(dx) + abs(dy) > 1 ? 1 : 0);
                if (p2 > 3 || bx + dx > PF_W) continue;
                scr_putc(bx + dx, by + dy, gl[p2], ATTR(col[p2], (scr_attr(bx + dx, by + dy) >> 4) & 7));
            }
        } else if (bx <= PF_W) scr_putc(bx, by, gl[ph], ATTR(col[ph], (scr_attr(bx, by) >> 4) & 7));
    }

    if (G.msgT > 0) {
        int len = (int)strlen(G.msg) + 2;
        int mx = (PF_W - len) / 2 + 1;
        scr_putc(mx, 3, ' ', G.msgAttr);
        scr_put(mx + 1, 3, G.msg, G.msgAttr);
        scr_putc(mx + len - 1, 3, ' ', G.msgAttr);
    }
    draw_hud();
}

/* ------------------------------------------------------------------ */
/*  Dialogs during play                                                */
/* ------------------------------------------------------------------ */
static int popup(const char *title, const char *line, int yesno)
{
    int w = (int)strlen(line) + 6, x = (PF_W - w) / 2 + 1, k;
    if (w < (int)strlen(title) + 8) w = (int)strlen(title) + 8;
    scr_fill(x, 9, w, 5, ' ', ATTR(WHITE, BLUE));
    scr_box(x, 9, w, 5, ATTR(YELLOW, BLUE), title);
    scr_put(x + 3, 11, line, ATTR(WHITE, BLUE));
    scr_flush();
    for (;;) {
        if (!term_online()) { G.hangup = 1; return 1; }
        k = term_key(500);
        if (k == KEY_NONE) continue;
        if (!yesno) return 1;
        if (k == 'Y') return 1;
        if (k == 'N' || k == KEY_ESC || k == 'Q' || k == KEY_ENTER) return 0;
    }
}

static void handle_key(int k)
{
    int d = term_dir(k);
    if (d && G.dead <= 0) {
        if (d == KEY_LEFT && G.px > 1) G.px--;
        else if (d == KEY_RIGHT && G.px < PF_W - 2) G.px++;
        else if (d == KEY_UP) G.spd = clampf(G.spd + 2, SPD_MIN, SPD_MAX);
        else if (d == KEY_DOWN) G.spd = clampf(G.spd - 3, SPD_MIN, SPD_MAX);
        return;
    }
    switch (k) {
        case ' ': case 'F': case '5': fire_cannon(); break;
        case 'X': case KEY_ENTER: case '0': use_special(); break;
        case 'Z': case 'C': case 'E':
            G.sel = (G.sel + 1) % SP_COUNT; break;
        case 'P':
            popup("PAUSED", "Press any key to roll on", 0);
            draw();                        /* take the box off the screen */
            break;
        case 'Q': case KEY_ESC:
            if (popup("ABANDON PATROL?", "Your score still counts.  Y / N", 1)) { G.quit = 1; G.over = 1; }
            draw();
            break;
    }
}

/* ------------------------------------------------------------------ */
/*  Entry                                                              */
/* ------------------------------------------------------------------ */
void game_run(int mode, long hiscore, GameResult *res)
{
    uint64_t last, frame;
    int i;

    memset(&G, 0, sizeof G);
    memset(&gen, 0, sizeof gen);
    memset(g_ring, 0, sizeof g_ring);
    g_seed ^= (unsigned)time(NULL) ^ (unsigned)term_now();
    if (!g_seed) g_seed = 1;

    G.mode = mode; G.hiscore = hiscore;
    G.sector = 1; G.tier = 1;
    G.lives = mode == MODE_EASY ? 4 : 3;
    G.dmgMul = mode == MODE_EASY ? 0.65f : mode == MODE_HARD ? 1.3f : 1.0f;
    G.spawnMul = mode == MODE_EASY ? 0.8f : mode == MODE_HARD ? 1.3f : 1.0f;
    G.armor = 100; G.fuel = 100; G.spd = 14; G.chain = 1;
    G.ammo[SP_ROCKET] = 2; G.ammo[SP_EMP] = 1;
    G.spawnT = 2.5f; G.dropT = 6.0f; G.invuln = 2.0f;

    gen.terr = TR_DESERT; gen.c = PF_W / 2.0f + 0.5f; gen.w = 24; gen.tc = gen.c; gen.tw = gen.w; gen.hold = 40;
    G.dist = 10; g_base = 10; G.rowsScored = 10;
    gen.next = 0;
    for (i = 0; i < 50; i++) gen_one();
    G.px = (row_y(PY + 1)->l + row_y(PY + 1)->r) / 2 - 1;
    message("SECTOR 1: DUSTBOWL - KEEP THE ASHLINE OPEN", ATTR(BLACK, CYAN), 3.0f);
#ifdef ASH_TESTING
    /* test builds only: ASHLINE_SECTOR=1-4, ASHLINE_TIER=n, ASHLINE_BOSS=1 (boss right away),
     * ASHLINE_GOD=1 (can't be hurt), ASHLINE_SEED=n */
    if (getenv("ASHLINE_SEED")) g_seed = (unsigned)atoi(getenv("ASHLINE_SEED")) | 1u;
    if (getenv("ASHLINE_TIER")) G.tier = atoi(getenv("ASHLINE_TIER"));
    if (getenv("ASHLINE_SECTOR")) {
        G.sector = atoi(getenv("ASHLINE_SECTOR"));
        gen.terr = (unsigned char)(G.sector - 1);
        gen.next = 0; gen.hold = 0;
        for (i = 0; i < 50; i++) gen_one();
        G.px = (row_y(PY + 1)->l + row_y(PY + 1)->r) / 2 - 1;
    }
    if (getenv("ASHLINE_BOSS")) G.sectorDist = (float)(SECTOR_LEN + 150L * (G.tier - 1) - 5);
    if (getenv("ASHLINE_GOD")) G.dmgMul = 0;
#endif

    G.active = 1;
    scr_clear(ATTR(GRAY, BLACK));
    scr_invalidate();
    last = term_now();
    while (!G.over) {
        uint64_t now = term_now();
        float dt = (float)(now - last) / 1000.0f;
        if (dt > 0.1f) dt = 0.1f;
        last = now;
        update(dt);
        if (G.over) break;
        draw();
        scr_flush();

        frame = now + FRAME_MS;
        for (;;) {
            int64_t remain = (int64_t)(frame - term_now());
            int k;
            if (remain <= 0) break;
            k = term_key((int)remain);
            if (k != KEY_NONE) handle_key(k);
            if (G.over) break;
        }
        if (!term_online()) { G.hangup = 1; G.over = 1; }
        if (G.hangup) break;
    }

    G.active = 0;
    game_in_progress(res);
    res->quit = G.quit; res->hangup = G.hangup;
}

int game_in_progress(GameResult *res)
{
    memset(res, 0, sizeof *res);
    res->score = G.score; res->sector = G.sector; res->tier = G.tier;
    res->kills = G.kills; res->bosses = G.bosses; res->distance = (long)G.dist - 10;
    res->hangup = 1;
    return G.active;
}
