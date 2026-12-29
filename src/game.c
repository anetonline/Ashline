/* Ashline -- the rules of a patrol.
 *
 * The road is a stream of generated rows that scrolls down the screen as you
 * drive.  play.h has the state; the view_*.c files draw it. */
#include "play.h"
#include "snd.h"
#include "caps.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>

#define SECTOR_LEN 1700L        /* rows from the start of a sector to its Juggernaut */

Game G;
long g_base;
int  g_autofire = 0;

static void fx(int kind, float x, float y, long v);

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
static Row  g_ring[RING];
static struct {
    float c, w, tc, tw;
    int hold, median, straight;
    unsigned char terr;
    long next;
} gen;

/* The road has dice of its own: Today's Patrol is the same road for everyone,
 * whatever else happens on it. */
static unsigned g_road_seed = 1, g_wave_seed = 1;
static void swap_dice(unsigned *other) { unsigned t = g_seed; g_seed = *other; *other = t; }

static void gen_row(void);
static void gen_one(void) { swap_dice(&g_road_seed); gen_row(); swap_dice(&g_road_seed); }

static void gen_row(void)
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

Row *row_w(long w)
{
    while (gen.next <= w) gen_one();
    return &g_ring[w & (RING - 1)];
}
Row *row_y(int y) { return row_w(g_base + (SCR_H - y)); }

int on_road(const Row *rw, int x)
{
    if (x < rw->l || x > rw->r) return 0;
    if (rw->ml >= 0 && x >= rw->ml && x <= rw->mr) return 0;
    return 1;
}

/* ------------------------------------------------------------------ */
/*  Vehicles and small things                                          */
/* ------------------------------------------------------------------ */
static const unsigned char ENT_W[E_TYPES] = { 0, 1, 3, 3, 3, 3, 3, 9 };
static const unsigned char ENT_H[E_TYPES] = { 0, 2, 3, 2, 4, 1, 2, 4 };
static const int   ENT_HP[E_TYPES]   = { 0, 1, 3, 3, 7, 2, 1, 60 };
static const int   ENT_PTS[E_TYPES]  = { 0, 150, 250, 300, 500, 350, 0, 5000 };
static const uint8_t PICK_AT[P_TYPES] = { ATTR(YELLOW, GREEN), ATTR(WHITE, RED), ATTR(WHITE, MAGENTA), ATTR(WHITE, CYAN),
                                          ATTR(YELLOW, BLUE), ATTR(WHITE, BROWN), ATTR(LCYAN, BLUE) };
static const char *PICK_NAME[P_TYPES] = { "FUEL +40", "ARMOR +30", "ROCKETS +4", "CALTROPS +3", "EMP +1", "NITRO +1", "SHIELD" };
static const char *SPECIAL_NAME[SP_COUNT] = { "ROCKETS", "CALTROPS", "EMP", "NITRO" };
const char *special_name(int s) { return SPECIAL_NAME[s]; }

int cell(float v) { return (int)floorf(v + 0.5f); }

static void message(const char *s, uint8_t attr, float secs)
{
    snprintf(G.msg, sizeof G.msg, "%s", s);
    G.msgAttr = attr; G.msgT = secs;
}

float sy_of_wy(float wy) { return (float)SCR_H - (wy - (float)g_base); }
static float wy_of_sy(float y)  { return (float)g_base + ((float)SCR_H - y); }

static void boom_at(float x, float y, int big)
{
    int i;
    for (i = 0; i < MAX_BOOM; i++) if (!G.boom[i].on) {
        if (big) fx(big == 1 ? FX_BIGBOOM : FX_BOOM, x, y, 0);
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
        e->type = type; e->w = ENT_W[type]; e->h = ENT_H[type]; e->id = ++G.nextId;
        e->hp = ENT_HP[type] + (type != E_CIVIL && type != E_JUGG ? (G.tier - 1) : 0);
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
            fx(FX_WASP, e->x, 1, 0);
            break;
        default:                           /* appear ahead */
            e->y = (float)(-e->h);
            e->spd = type == E_CIVIL ? (float)rnd(9, 13) : type == E_HAULER ? 8.0f : G.spd - 7;
            if (e->spd < 4) e->spd = 4;
            e->x = (float)lane_x(1, e->w);
            e->ty = (float)rnd(3, 8);
            e->cd = 1.5f;
            if (type == E_CIVIL) e->color = rnd(0, 3);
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
    swap_dice(&g_wave_seed);
    r = rnd(0, total - 1);
    swap_dice(&g_wave_seed);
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

/* who did it: you, one of your traps (caltrops, EMP: a bonus), or not you */
enum { BY_PLAYER, BY_TRAP, BY_GANG };

static void kill_ent(Ent *e, int by)
{
    int bonus = 0;
    float cx = e->x + e->w / 2.0f, cy = e->y + e->h / 2.0f;
    int type = e->type;
    boom_at(cx, cy, e->w > 2 ? 1 : 2);
    if (type == E_CIVIL) {
        if (by != BY_GANG) {                 /* a Wasp's mine isn't your fault */
            add_score(-500);
            G.chain = 1; G.chainT = 0;
            message("CIVILIAN DOWN  -500", ATTR(WHITE, RED), 2.0f);
            fx(FX_CIVILIAN, cx, cy, -500);
        }
    } else if (type != E_JUGG) {
        long pts;
        G.kills++;
        if (G.chainT > 0 && G.chain < 8) { G.chain++; fx(FX_CHAIN, cx, cy, G.chain); }
        if (G.chain > G.bestChain) G.bestChain = G.chain;
        G.chainT = 4.0f;
        if (by == BY_TRAP) bonus = 100;
        pts = (long)(ENT_PTS[type] + bonus) * G.chain * G.tier;
        add_score(pts);
        fx(FX_KILL, cx, cy, pts);
        if (type == E_HAULER) {              /* haulers carry supplies */
            int i;
            for (i = 0; i < MAX_PICK; i++) if (!G.pick[i].on) {
                Pick *p = &G.pick[i];
                int yy = (int)cy;
                static const int loot[] = { P_FUEL, P_REPAIR, P_ROCKET, P_EMP, P_SHIELD };
                if (yy < 1) yy = 1;
                if (yy > SCR_H) break;
                p->on = 1; p->kind = loot[rnd(0, 4)]; p->x = cell(e->x) + 1; p->wy = g_base + (SCR_H - yy); p->fall = 0;
                break;
            }
        }
    }
    e->type = E_NONE;
}

static void hurt_ent(Ent *e, int dmg, int by)
{
    if (e->type == E_NONE || e->dying) return;
    e->hp -= dmg; e->flash = 0.12f;
    if (e->hp <= 0) {
        if (e->type == E_JUGG) { e->dying = 1; e->t = 0; e->hp = 0; return; }   /* the boss dies in stages */
        kill_ent(e, by);
    } else fx(FX_CLANG, e->x + e->w / 2.0f, e->y + e->h / 2.0f, 0);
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
    if (dmg > 2) fx(FX_HURT, G.fx + 1.5f, PY + 1.5f, (long)dmg);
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
    fx(FX_WRECK, G.fx + 1.5f, PY + 1.5f, 0);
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
    G.fx = (float)G.px;
    fx(FX_RESPAWN, G.fx, PY, 0);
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
        if (G.ammo[G.sel] <= 0) { fx(FX_NONE, 0, 0, 0); message("NO SPECIALS - GRAB AIRDROPS", ATTR(WHITE, BLUE), 1.5f); return; }
    }
    G.ammo[G.sel]--;
    switch (G.sel) {
        case SP_ROCKET:
            fire(S_ROCKET, G.px + 1.0f, PY - 1.0f, 0, -30, 4);
            fx(FX_ROCKET, G.fx + 1.5f, PY - 1.0f, 0);
            break;
        case SP_CALTROP:
            for (i = 0; i < MAX_HAZ; i++) if (!G.haz[i].on) {
                G.haz[i].on = 1; G.haz[i].kind = H_CALTROP; G.haz[i].x = G.px; G.haz[i].w = 3;
                G.haz[i].wy = g_base + (SCR_H - (PY + 4));
                fx(FX_CALTROP, G.fx, PY + 4, 0);
                break;
            }
            break;
        case SP_EMP:
            G.emp = 0.6f;
            fx(FX_EMP, G.fx + 1.5f, PY + 1.5f, 0);
            for (i = 0; i < MAX_ENT; i++) {
                Ent *e = &G.ent[i];
                if (e->type == E_NONE || e->type == E_CIVIL || e->y > SCR_H || e->y + e->h < 1) continue;   /* gang vehicles only */
                if (e->type == E_JUGG) { hurt_ent(e, 6, BY_PLAYER); e->cd += 2.5f; continue; }
                e->stun = 3.0f; e->vx = frnd() < 0.5f ? -7.0f : 7.0f;
                if (e->type == E_WASP) e->vx = 0;
            }
            for (i = 0; i < MAX_SHOT; i++) if (G.shot[i].on && (G.shot[i].kind == S_ENEMY || G.shot[i].kind == S_BOSS)) G.shot[i].on = 0;
            message("EMP BURST", ATTR(YELLOW, BLUE), 1.0f);
            break;
        case SP_NITRO:
            G.nitro = 3.0f;
            fx(FX_NITRO, G.fx, PY, 0);
            message("NITRO!", ATTR(WHITE, BROWN), 1.0f);
            break;
    }
}

static void fire_cannon(void)
{
    if (G.dead > 0 || G.fireCd > 0 || G.overheat) return;
    fire(S_CANNON, G.px + 1.0f, PY - 1.0f, 0, -42, 1);
    G.fireCd = 0.14f + (G.fireCd > -0.05f ? G.fireCd : 0);      /* the same rate at any frame rate */
    fx(FX_CANNON, G.fx + 1.5f, PY - 0.5f, 0);
    G.heat += 7;
    if (G.heat >= 100) { G.heat = 100; G.overheat = 1; fx(FX_OVERHEAT, 0, 0, 0); message("CANNON OVERHEATED", ATTR(YELLOW, RED), 1.2f); }
}

/* ------------------------------------------------------------------ */
/*  Update                                                             */
/* ------------------------------------------------------------------ */
static int boxes_touch(float ax, float ay, int aw, int ah, float bx, float by, int bw, int bh)
{
    int ax0 = cell(ax), ay0 = cell(ay), bx0 = cell(bx), by0 = cell(by);
    return ax0 < bx0 + bw && bx0 < ax0 + aw && ay0 < by0 + bh && by0 < ay0 + ah;
}

static void keep_on_road(Ent *e)
{
    int y = (int)floorf(e->y + e->h / 2.0f), x = cell(e->x);
    Row *rw;
    if (y < 1 || y > SCR_H) return;
    rw = row_y(y);
    if (x < rw->l) e->x = (float)rw->l;
    if (x + e->w - 1 > rw->r) e->x = (float)(rw->r - e->w + 1);
    if (rw->ml >= 0) {
        x = cell(e->x);
        if (x <= rw->mr && x + e->w - 1 >= rw->ml) {
            if (x + e->w / 2 < (rw->ml + rw->mr) / 2) e->x = (float)(rw->ml - e->w);
            else e->x = (float)(rw->mr + 1);
        }
    }
}

static int ent_off_road(const Ent *e)
{
    int y = (int)floorf(e->y + e->h / 2.0f), x = cell(e->x), k;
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
            fx(FX_BOSSDOWN, e->x + 4.5f, e->y + 2, bonus);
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
        fx(FX_BOSSGUN, e->x + 4, e->y + 4, 0);
        fire(S_BOSS, e->x + 1, e->y + 3.5f, -5, 16, 12);
        fire(S_BOSS, e->x + 7, e->y + 3.5f, 5, 16, 12);
        fire(S_BOSS, e->x + 4, e->y + 4, 0, 18, 12);
    }
    e->launch += dt; e->lay += dt;
    if (e->launch >= 5.5f) {                           /* bikes, every 5.5 s */
        int side;
        e->launch = 0;
        if (count_ents() < 6)
        for (side = 0; side < 2; side++) {
            Ent *b = new_ent(E_SCRAPPER);
            if (!b) break;
            b->x = e->x + (side ? 8 : 0); b->y = e->y + 4; b->spd = G.spd - 5; b->t = 0;
            keep_on_road(b);
        }
    }
    if (e->lay >= 8.0f) {                              /* a mine every 8 s */
        int i;
        e->lay = 0;
        for (i = 0; i < MAX_HAZ; i++) if (!G.haz[i].on) {
            G.haz[i].on = 1; G.haz[i].kind = H_MINE; G.haz[i].w = 1;
            G.haz[i].x = (int)e->x + rnd(0, 8);
            G.haz[i].wy = g_base + (SCR_H - (int)(e->y + 4));
            fx(FX_MINELAID, (float)G.haz[i].x, e->y + 4, 0);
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
            if (e->stun <= 0 || e->y > SCR_H) { kill_ent(e, e->type == E_CIVIL ? BY_PLAYER : BY_TRAP); return; }
        } else {
            e->spd += (G.spd * 0.4f - e->spd) * dt;
            e->x += e->vx * dt;
            if (ent_off_road(e)) { kill_ent(e, e->type == E_CIVIL ? BY_PLAYER : BY_TRAP); return; }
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
                else e->vx = clampf(pcx - ecx, -1, 1) * 4 + sinf(e->t * 6 + (float)(e->id % 7)) * 4;
            } else { e->spd = G.spd + 10; e->vx = sinf(e->t * 3) * 6; }
            e->x += e->vx * dt;
            break;
        case E_RAM:
            if (e->state == 0) {                        /* line up beside the player */
                float dy = (e->y + 1) - (PY + 1);
                float side = ecx < pcx ? -4.5f : 4.5f;
                e->spd = G.spd + clampf(dy * 1.2f, -5, 7);
                e->vx = clampf((pcx + side) - ecx, -1, 1) * 8;
                if (fabsf(dy) < 1.2f && fabsf(pcx - ecx) < 6) { e->state = 1; e->cd = 0.5f; fx(FX_SPIN, ecx, e->y, 1); }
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
                fx(FX_SPIT, e->x + 1, e->y + 2, 0);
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
                    fx(FX_MINELAID, (float)x, (float)yy, 0);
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
    G.offroad = off;
    if (!off) return;
    switch (mid->terr) {
        case TR_BRIDGE:
            if (centerOff && !(mid->ml >= 0 && G.px + 1 >= mid->ml && G.px + 1 <= mid->mr)) {
                G.invuln = 0; G.shield = 0; fx(FX_SPLASH, G.fx + 1.5f, PY + 1.5f, 0); wreck_player("OVER THE RAIL"); return;
            }
            /* fall through */
        case TR_CITY:
            if (G.wallCd <= 0) {
                fx(FX_WALL, G.fx + 1.5f, PY + 1.5f, 0);
                hurt_player(10, "HIT THE WALL");
                G.spd *= 0.65f; G.wallCd = 0.35f;
            }
            {   /* push back onto the road */
                int target = (mid->l + mid->r) / 2 - 1;
                if (mid->ml >= 0) target = (G.px + 1 < (mid->ml + mid->mr) / 2) ? mid->ml - 4 : mid->mr + 2;
                float step = 20.0f * dt;
                if (fabsf((float)target - G.fx) < step) G.fx = (float)target;
                else G.fx += G.fx < (float)target ? step : -step;
                G.px = cell(G.fx);
            }
            break;
        default:
            if (G.spd > 11) G.spd -= 30 * dt;
            hurt_player((mid->terr == TR_PINES ? 9.0f : 5.0f) * dt * off / 3.0f,
                        mid->terr == TR_PINES ? "WRAPPED AROUND A PINE" : "ROLLED IN THE DUST");
            break;
    }
}

int boss_hp(void)
{
    int hp = 75 + 20 * (G.sector - 1) + 45 * (G.tier - 1);
    return G.mode == MODE_EASY ? hp * 3 / 4 : G.mode == MODE_HARD ? hp * 5 / 4 : hp;
}

static void next_sector(void)
{
    fx(FX_SECTOR, 0, 0, 0);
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
        float fuel0 = G.fuel;
        rows = spd * dt;
        G.dist += rows;
        g_base = (long)G.dist;
        if (G.dead <= 0) {
            G.sectorDist += rows;
            G.fuel -= rows * (0.030f + 0.004f * G.tier) * (G.nitro > 0 ? 1.6f : 1.0f);
            if (fuel0 >= 25 && G.fuel < 25) fx(FX_LOWFUEL, 0, 0, 0);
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
    }

    /* sector / boss flow */
    if (G.bossPhase == 0 && G.sectorDist >= SECTOR_LEN + 150L * (G.tier - 1)) {
        G.bossPhase = 1; G.bossT = 3.5f;
        gen.straight = 1;
        fx(FX_WARN, 0, 0, 0);
        message("!! JUGGERNAUT INBOUND !!", ATTR(YELLOW, RED), 3.5f);
    } else if (G.bossPhase == 1) {
        G.bossT -= dt;
        if (G.bossT <= 0) {
            Ent *b = new_ent(E_JUGG);
            if (b) {
                b->hp = boss_hp();
                b->x = PF_W / 2.0f - 4; b->y = -5; b->spd = G.spd - 6; b->cd = 2.0f; b->ty = 2;
                b->lay = 4.0f;
                G.bossPhase = 2;
                fx(FX_BOSS, 0, 0, 0);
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
            fx(FX_CRASH, (e->x + e->w / 2.0f + G.fx + 1.5f) / 2, (e->y + e->h / 2.0f + PY + 1.5f) / 2, e->type);
            if (G.nitro > 0) hurt_ent(e, 5, BY_PLAYER);
            else {
                hurt_player(CONTACT[e->type], e->type == E_CIVIL ? "CAUSED A PILEUP" : "RUN DOWN BY THE GANGS");
                hurt_ent(e, e->type == E_JUGG ? 2 : 1, BY_PLAYER);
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

    /* vehicles don't drive through each other: the lighter one gives way */
    for (i = 0; i < MAX_ENT; i++) for (j = 0; j < MAX_ENT; j++) {
        Ent *a = &G.ent[i], *b = &G.ent[j];
        if (i == j || a->type == E_NONE || b->type == E_NONE || a->type == E_WASP || b->type == E_WASP || a->type == E_JUGG) continue;
        if (a->w * a->h > b->w * b->h || (a->w * a->h == b->w * b->h && i > j)) continue;
        if (!boxes_touch(a->x, a->y, a->w, a->h, b->x, b->y, b->w, b->h)) continue;
        a->x += (a->x + a->w / 2.0f < b->x + b->w / 2.0f ? -9.0f : 9.0f) * dt;
        a->y += (a->y + a->h / 2.0f < b->y + b->h / 2.0f ? -3.0f : 3.0f) * dt;
        keep_on_road(a);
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
                                    fabsf(o->x + o->w / 2.0f - s->x) < 4 && fabsf(o->y + o->h / 2.0f - s->y) < 3) hurt_ent(o, 1, BY_PLAYER);
                            }
                        }
                        fx(FX_HIT, s->x + 0.5f, s->y, e->type);
                        hurt_ent(e, s->dmg, BY_PLAYER);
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
        if (h->kind == H_MINE && G.dead <= 0 && y >= PY && y <= PY + 2 && h->x >= G.px && h->x <= G.px + 2) {
            h->on = 0; boom_at((float)h->x, (float)y, 1);
            hurt_player(18, "HIT A MINE");
            continue;
        }
        for (j = 0; j < MAX_ENT; j++) {
            Ent *e = &G.ent[j];
            if (e->type == E_NONE || e->type == E_WASP || e->type == E_JUGG || e->stun > 2) continue;
            if (boxes_touch((float)h->x, (float)y, h->w, 1, e->x, e->y, e->w, e->h)) {
                if (h->kind == H_CALTROP) {
                    e->stun = 2.5f; e->vx = (e->x < h->x) ? -8.0f : 8.0f;
                    fx(FX_SPIN, e->x + e->w / 2.0f, e->y, 0);
                    hurt_ent(e, 1, BY_TRAP);
                } else { boom_at((float)h->x, (float)y, 1); hurt_ent(e, 3, BY_GANG); }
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
        if (G.dead <= 0 && y >= PY - 1 && y <= PY + 3 && p->x >= G.px - 1 && p->x <= G.px + 3) {      /* a crate is about as wide as the rig */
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
            fx(p->kind == P_SHIELD ? FX_SHIELD : FX_PICK, (float)p->x, (float)y, p->kind);
            message(PICK_NAME[p->kind], PICK_AT[p->kind], 1.2f);
            p->on = 0;
        }
    }

    for (i = 0; i < MAX_BOOM; i++) if (G.boom[i].on) {
        G.boom[i].t += dt;
        if (G.boom[i].t > (G.boom[i].big == 1 ? 0.8f : 0.45f)) G.boom[i].on = 0;
    }

    if (G.dead <= 0) player_offroad(dt);
}

/* ------------------------------------------------------------------ */
/*  Events: to the ears and the HD view                                */
/* ------------------------------------------------------------------ */
static int s_hd;
static float s_quiet[SFX_COUNT];         /* no sound twice in one moment */

static void say(int sfx, float gap)
{
    if (G.clock < s_quiet[sfx]) return;
    s_quiet[sfx] = G.clock + gap;
    snd_sfx(sfx);
}

static void music_for_now(void)
{
    static const int T[4] = { MUS_DUSTBOWL, MUS_RUSTCITY, MUS_SPILLWAY, MUS_BLACKPINE };
    snd_music(G.bossPhase == 1 || G.bossPhase == 2 ? MUS_BOSS : T[G.sector - 1]);
}

static void fx(int kind, float x, float y, long v)
{
    switch (kind) {
        case FX_CANNON:   say(SFX_CANNON, 0.1f); break;
        case FX_ROCKET:   say(SFX_ROCKET, 0.05f); break;
        case FX_SPIT:     say(SFX_SPIT, 0.12f); break;
        case FX_BOSSGUN:  say(SFX_BOSSGUN, 0.2f); break;
        case FX_CLANG:    say(SFX_CLANG, 0.09f); break;
        case FX_BOOM:     say(SFX_BOOM, 0.12f); break;
        case FX_BIGBOOM:  say(SFX_BIGBOOM, 0.16f); break;
        case FX_CIVILIAN: say(SFX_CIVILIAN, 0.3f); break;
        case FX_CRASH:    say(SFX_CRASH, 0.15f); break;
        case FX_WALL:     say(SFX_WALL, 0.25f); break;
        case FX_SPIN:     say(SFX_SKID, 0.3f); break;
        case FX_EMP:      say(SFX_EMP, 0.2f); break;
        case FX_NITRO:    say(SFX_NITRO, 0.2f); break;
        case FX_CALTROP:  say(SFX_CALTROP, 0.1f); break;
        case FX_MINELAID: say(SFX_MINE, 0.2f); break;
        case FX_PICK:     say(v == P_REPAIR ? SFX_REPAIR : v == P_FUEL ? SFX_FUEL : SFX_PICKUP, 0.1f); break;
        case FX_SHIELD:   say(SFX_SHIELD, 0.1f); break;
        case FX_NONE:     say(SFX_EMPTY, 0.2f); break;
        case FX_SELECT:   say(SFX_SELECT, 0.04f); break;
        case FX_OVERHEAT: say(SFX_OVERHEAT, 0.5f); break;
        case FX_WRECK:    say(SFX_WRECK, 0.5f); break;
        case FX_SPLASH:   say(SFX_SPLASH, 0.5f); break;
        case FX_RESPAWN:  say(SFX_RESPAWN, 0.5f); break;
        case FX_LOWFUEL:  say(SFX_LOWFUEL, 2.0f); break;
        case FX_WARN:     say(SFX_WARN, 1.0f); snd_music(MUS_BOSS); break;
        case FX_BOSS:     say(SFX_HORN, 1.0f); break;
        case FX_BOSSDOWN: say(SFX_BOSSDOWN, 1.0f); break;
        case FX_SECTOR:   say(SFX_SECTOR, 1.0f); break;
        case FX_HURT:     say(SFX_HURT, 0.15f); break;
        case FX_WASP:     say(SFX_WASP, 0.6f); break;
        case FX_CHAIN:    say(SFX_CHAIN, 0.1f); break;
    }
    if (s_hd) view_hd_event(kind, x, y, v);
}

float sector_progress(void)
{
    float p = G.sectorDist / (float)(SECTOR_LEN + 150L * (G.tier - 1));
    return G.bossPhase || p > 1 ? 1.0f : p;
}
int show_kmh(void) { return (int)((G.spd + (G.nitro > 0 ? 12 : 0)) * 7); }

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
        term_pad_ask(yesno);
        k = term_key(500);
        term_pad_ask(0);
        snd_poll();
        if (k == KEY_NONE) continue;
        if (!yesno) return 1;
        if (k == 'Y') return 1;
        if (k == 'N' || k == KEY_ESC || k == 'Q' || k == KEY_ENTER) return 0;
    }
}

/* arrows, WASD, the keypad */
static int game_dir(int k)
{
    switch (k) {
        case 'W': case '8': return KEY_UP;
        case 'S': case '2': return KEY_DOWN;
        case 'A': case '4': return KEY_LEFT;
        case 'D': case '6': return KEY_RIGHT;
    }
    return term_dir(k);
}

static void steer(float d)
{
    G.fx = clampf(G.fx + d, 1, PF_W - 2);
    G.px = cell(G.fx);
}

/* held keys and the gamepad: the terminal tells when they are let go */
static float s_held_for;
static void held_controls(float dt)
{
    int dir = term_held(HOLD_RIGHT) - term_held(HOLD_LEFT);
    float stick = term_stick();
    if (G.dead > 0) { s_held_for = 0; return; }
    if (dir) {
        s_held_for += dt;
        steer((float)dir * (s_held_for < 0.12f ? 15.0f : 25.0f) * dt);
    } else { s_held_for = 0; if (stick != 0) steer(stick * 27.0f * dt); }
    G.steer = dir ? dir : stick < -0.3f ? -1 : stick > 0.3f ? 1 : 0;
    if (term_held(HOLD_UP)) G.spd = clampf(G.spd + 15 * dt, SPD_MIN, SPD_MAX);
    if (term_held(HOLD_DOWN)) G.spd = clampf(G.spd - 26 * dt, SPD_MIN, SPD_MAX);
    if (term_held(HOLD_FIRE)) fire_cannon();
}

static int s_hold;                       /* this terminal reports held keys */
static float s_steer_t;                  /* and one that doesn't: how long the last tap leans the rig */
static void redraw(void);

static void handle_key(int k)
{
    int d = game_dir(k);
    if (d) {
        if (G.dead > 0) return;
        if (s_hold) {                    /* the tap itself; holding is held_controls() */
            if (d == KEY_LEFT) steer(-0.4f);
            else if (d == KEY_RIGHT) steer(0.4f);
            return;
        }
        if (d == KEY_LEFT) { steer(-1); G.steer = -1; s_steer_t = 0.18f; }
        else if (d == KEY_RIGHT) { steer(1); G.steer = 1; s_steer_t = 0.18f; }
        else if (d == KEY_UP) G.spd = clampf(G.spd + 2, SPD_MIN, SPD_MAX);
        else if (d == KEY_DOWN) G.spd = clampf(G.spd - 3, SPD_MIN, SPD_MAX);
        return;
    }
    switch (k) {
        case ' ': case 'F': case '5': fire_cannon(); break;
        case 'X': case KEY_ENTER: case '0': use_special(); break;
        case 'Z': case 'C': case 'E':
            G.sel = (G.sel + 1) % SP_COUNT; fx(FX_SELECT, 0, 0, 0); break;
        case 'T':
            G.autofire = g_autofire = !g_autofire;
            message(G.autofire ? "AUTO-FIRE ON" : "AUTO-FIRE OFF", ATTR(WHITE, BLUE), 1.2f);
            fx(FX_SELECT, 0, 0, 0);
            break;
        case 'M':
            g_snd.sound = !g_snd.sound; g_snd.music = g_snd.sound; snd_apply();
            if (g_snd.music) music_for_now();
            message(g_snd.sound ? "SOUND ON" : "SOUND OFF", ATTR(WHITE, BLUE), 1.2f);
            break;
        case 'P':
            snd_engine(-1);
            popup("PAUSED", "Press any key to roll on", 0);
            redraw();
            break;
        case 'Q': case KEY_ESC:
            snd_engine(-1);
            if (popup("ABANDON PATROL?", term_pad_here() ? "Your score still counts.  A yes / B no" : "Your score still counts.  Y / N", 1)) { G.quit = 1; G.over = 1; }
            redraw();
            break;
    }
}

/* the built-in trigger finger: long bursts, and it lets the gun cool */
static void auto_fire(void)
{
    static int resting = 0;
    if (!G.autofire) return;
    if (G.heat > 82) resting = 1;
    if (G.heat < 30) resting = 0;
    if (!resting) fire_cannon();
}

#ifdef ASH_TESTING
/* test builds, ASHLINE_BOT=1: drives itself, badly enough to see everything */
static void bot(float dt)
{
    static float special;
    Row *rw = row_y(PY - 3);
    float want = (float)(rw->ml >= 0 ? (G.px < rw->ml ? rw->l + rw->ml - 3 : rw->mr + rw->r - 1) : rw->l + rw->r - 2) / 2, best = 99;
    int i;
    for (i = 0; i < MAX_ENT; i++) {
        const Ent *e = &G.ent[i];
        if (e->type == E_NONE || e->type == E_CIVIL || e->y > PY - 2) continue;
        if (fabsf(e->x - G.fx) < best) { best = fabsf(e->x - G.fx); want = e->x + (float)e->w / 2 - 1.5f; }
    }
    for (i = 0; i < MAX_PICK; i++) if (G.pick[i].on && G.pick[i].fall <= 0 && sy_of_wy((float)G.pick[i].wy) < PY) want = (float)G.pick[i].x - 1;
    want = clampf(want, (float)rw->l, (float)rw->r - 2);
    if (fabsf(want - G.fx) > 0.5f) { steer(want > G.fx ? 18 * dt : -18 * dt); G.steer = want > G.fx ? 1 : -1; } else G.steer = 0;
    G.spd = clampf(G.spd + 4 * dt, SPD_MIN, 22);
    G.autofire = 1;
    if ((special += dt) > 5) { special = 0; G.sel = rnd(0, 3); use_special(); }
}
#endif

static void draw(float dt)
{
    if (s_hd) view_hd_draw(dt);
    else if (term_256()) view_lo_draw();
    else view_text_draw();
}
static void redraw(void)                 /* take a box off the screen */
{
    if (G.hangup || G.over) return;
    draw(0);
    scr_flush();
}

/* ------------------------------------------------------------------ */
/*  Entry                                                              */
/* ------------------------------------------------------------------ */
void game_run(int mode, long day, long hiscore, GameResult *res)
{
    uint64_t last, frame;
    float drawn = 0;
    int i, tick;

    memset(&G, 0, sizeof G);
    memset(&gen, 0, sizeof gen);
    memset(g_ring, 0, sizeof g_ring);
    g_seed ^= (unsigned)time(NULL) ^ (unsigned)term_now();
    if (!g_seed) g_seed = 1;
    g_road_seed = day ? (unsigned)day * 2654435761u | 1u : rnd32() | 1u;
    g_wave_seed = day ? (unsigned)day * 40503u | 1u : rnd32() | 1u;

    G.mode = mode; G.hiscore = hiscore;
    G.sector = 1; G.tier = 1;
    G.lives = mode == MODE_EASY ? 4 : 3;
    G.dmgMul = mode == MODE_EASY ? 0.65f : mode == MODE_HARD ? 1.3f : 1.0f;
    G.spawnMul = mode == MODE_EASY ? 0.8f : mode == MODE_HARD ? 1.3f : 1.0f;
    G.armor = 100; G.fuel = 100; G.spd = 14; G.chain = 1;
    G.ammo[SP_ROCKET] = 2; G.ammo[SP_EMP] = 1;
    G.spawnT = 2.5f; G.dropT = 6.0f; G.invuln = 2.0f;

    gen.terr = TR_DESERT; gen.c = PF_W / 2.0f + 0.5f; gen.w = 24; gen.tc = gen.c; gen.tw = gen.w; gen.hold = 40;
    G.dist = 10; g_base = 10; G.bestChain = 1; G.rowsScored = 10;
    gen.next = 0;
    for (i = 0; i < 50; i++) gen_one();
    G.fx = (float)(G.px = (row_y(PY + 1)->l + row_y(PY + 1)->r) / 2 - 1);
    message(day ? "TODAY'S PATROL - THE SAME ROAD FOR EVERYONE" : "SECTOR 1: DUSTBOWL - KEEP THE ASHLINE OPEN", ATTR(BLACK, CYAN), 3.0f);
#ifdef ASH_TESTING
    /* test builds only: ASHLINE_SECTOR=1-4, ASHLINE_TIER=n, ASHLINE_BOSS=1 (boss right away),
     * ASHLINE_GOD=1 (can't be hurt), ASHLINE_SEED=n */
    if (getenv("ASHLINE_SEED")) g_seed = g_road_seed = g_wave_seed = (unsigned)atoi(getenv("ASHLINE_SEED")) | 1u;
    if (getenv("ASHLINE_TIER")) G.tier = atoi(getenv("ASHLINE_TIER"));
    if (getenv("ASHLINE_SECTOR")) {
        G.sector = atoi(getenv("ASHLINE_SECTOR"));
        gen.terr = (unsigned char)(G.sector - 1);
        gen.next = 0; gen.hold = 0;
        for (i = 0; i < 50; i++) gen_one();
        G.fx = (float)(G.px = (row_y(PY + 1)->l + row_y(PY + 1)->r) / 2 - 1);
    }
    if (getenv("ASHLINE_BOSS")) G.sectorDist = (float)(SECTOR_LEN + 150L * (G.tier - 1) - 5);
    if (getenv("ASHLINE_GOD")) G.dmgMul = 0;
#endif

    G.active = 1;
    G.autofire = g_autofire;
    memset(s_quiet, 0, sizeof s_quiet);
    s_steer_t = s_held_for = 0;
    s_hd = caps_hd_on();
    tick = s_hd ? 33 : term_256() ? 40 : 50;
    scr_clear(ATTR(GRAY, BLACK));
    scr_invalidate();
    term_pace_reset();
    if (s_hd) view_hd_begin();
    s_hold = term_hold_start();
    music_for_now();
    last = term_now();
    while (!G.over) {
        uint64_t now = term_now();
        float dt = (float)(now - last) / 1000.0f;
        int phase = G.bossPhase, sector = G.sector;
        if (dt > 0.1f) dt = 0.1f;
        last = now;
        if (s_hold) held_controls(dt);
        else if (s_steer_t > 0 && (s_steer_t -= dt) <= 0) G.steer = 0;
#ifdef ASH_TESTING
        if (getenv("ASHLINE_BOT") && G.dead <= 0) bot(dt);
#endif
        auto_fire();
        update(dt);
        if (G.over) break;
        if (sector != G.sector || (phase == 2 && G.bossPhase == 3)) music_for_now();
        snd_engine(G.dead > 0 ? -1 : (G.spd - SPD_MIN) / (SPD_MAX - SPD_MIN) + (G.nitro > 0 ? 0.35f : 0));
        snd_poll();
        drawn += dt;
        if (term_pace_ready(tick)) { draw(drawn); scr_flush(); term_pace_sent(); drawn = 0; }

        frame = now + (uint64_t)tick;
        for (;;) {
            int64_t remain = (int64_t)(frame - term_now());
            int k = term_key(remain > 0 ? (int)remain : 0);
            if (k != KEY_NONE) handle_key(k);
            if (G.over || (k == KEY_NONE && term_now() >= frame)) break;
        }
        if (term_now() - now > 400) last = term_now();   /* a pause isn't driving time */
        if (!term_online()) { G.hangup = 1; G.over = 1; }
        if (G.hangup) break;
    }

    G.active = 0;
    snd_engine(-1);
    term_hold_stop();
    game_in_progress(res);
    res->quit = G.quit; res->hangup = G.hangup;
}

int game_in_progress(GameResult *res)
{
    memset(res, 0, sizeof *res);
    res->score = G.score; res->sector = G.sector; res->tier = G.tier;
    res->kills = G.kills; res->bosses = G.bosses; res->distance = (long)G.dist - 10;
    res->hangup = 1; res->chain = G.bestChain;
    return G.active;
}
