/* Ashline -- the patrol as a picture: SyncTERM 2.0 pixel graphics.
 *
 * The art is one sheet in the terminal's image buffer 1, with a mask that
 * cuts the sprites out (caps.c sends it, tools/make_art.py draws it).  Image
 * buffer 0 holds the road alone.  A frame is, all inside one synchronized
 * update:
 *   1. buffer 0 pasted back, moved down by what was driven since the last one
 *   2. the new strip at the top built from the sheet's tiles
 *   3. burns and tire marks, which stay on the road
 *   4. the screen copied to buffer 0
 *   5. everything that moves, then any text
 * Most sprites are terminal macros (DECDMAC) holding a paste command up to
 * its position, so one costs about 20 bytes.
 *
 * World pixels (q) count up the road from its start; the bottom of the
 * screen shows q = s_at. */
#include "caps.h"
#include "play.h"
#include "hd.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define APC "\x1b_SyncTERM:"
#define ST  "\x1b\\"

static int CW, CH, FW, FH;              /* a cell, and the field, in pixels */
static long s_at;                       /* world pixel at the bottom of the screen */
static int s_valid;                     /* buffer 0 holds the road */
static float s_shown_x, s_clock;

/* A macro holds the first part of a command, and the rest follows it as text.
 * SyncTERM joins the two; RGTerm runs the macro by itself and would print the
 * rest on the screen.  So only SyncTERM gets macros, and for the others the
 * first part is kept here and sent each time. */
static char s_body[64][256];
static void spell_out(char *b, size_t n)
{
    char rest[256];
    int m = 0, at = 0;
    if (caps_macros() || sscanf(b, "\x1b[%d*z%n", &m, &at) != 1 || !at || m < 0 || m > 63) return;
    snprintf(rest, sizeof rest, "%s", b + at);
    snprintf(b, n, "%s%s", s_body[m], rest);
}
static void out(const char *fmt, ...)
{
    char b[520];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    spell_out(b, sizeof b);
    scr_pre(b);
}
static unsigned s_seed = 12345;
static int rnd(int lo, int hi) { s_seed = s_seed * 1103515245u + 12345u; return hi <= lo ? lo : lo + (int)((s_seed >> 12) % (unsigned)(hi - lo + 1)); }

/* ------------------------------------------------------------------ */
/*  Pastes                                                             */
/* ------------------------------------------------------------------ */
static signed char s_macro[HD_COUNT];   /* the terminal macro that pastes it; 0 none yet */
static int s_macros;

static void define_macro(int n, const char *body)
{
    if (!caps_macros()) { if (n >= 0 && n < 64) snprintf(s_body[n], sizeof s_body[n], "%s", body); return; }
    {
    char b[400];
    int o = snprintf(b, sizeof b, "\x1bP%d;0;1!z", n);
    for (; *body && o < (int)sizeof b - 4; body++) o += snprintf(b + o, sizeof b - (size_t)o, "%02x", (unsigned char)*body);
    snprintf(b + o, sizeof b - (size_t)o, ST);
    scr_pre(b);
    }
}

/* a piece of a sheet rectangle, w x h from (sx, sy) in it, to (x, y) */
static void piece(int id, int sx, int sy, int w, int h, int x, int y, int masked)
{
    const HdRect *r = &g_hds->rect[id];
    if (w <= 0 || h <= 0) return;
    if (masked) out("\x1b[1*zSX=%d;SY=%d;SW=%d;SH=%d;MX=%d;MY=%d;DX=%d;DY=%d" ST, r->x + sx, r->y + sy, w, h, r->x + sx, r->y + sy, x, y);
    else out("\x1b[0*zSX=%d;SY=%d;SW=%d;SH=%d;DX=%d;DY=%d" ST, r->x + sx, r->y + sy, w, h, x, y);
}

/* a sprite in the field, cut off at its right and bottom edges */
static void put(int id, int x, int y)
{
    const HdRect *r = &g_hds->rect[id];
    int w = r->w, h = r->h;
    if (x >= FW || y >= FH || x + w <= 0 || y + h <= 0) return;
    if (x + w > FW || y + h > FH) {
        piece(id, 0, 0, x + w > FW ? FW - x : w, y + h > FH ? FH - y : h, x, y, 1);
        return;
    }
    if (!s_macro[id] && s_macros < 64) {
        char b[160];
        snprintf(b, sizeof b, APC "P;Paste;B=1;MBUF;SX=%d;SY=%d;SW=%d;SH=%d;MX=%d;MY=%d;DX=", r->x, r->y, w, h, r->x, r->y);
        define_macro(s_macros, b);
        s_macro[id] = (signed char)s_macros++;
    }
    if (s_macro[id]) out("\x1b[%d*z%d;DY=%d" ST, s_macro[id], x, y);
    else piece(id, 0, 0, w, h, x, y, 1);
}
static void put_at(int id, float cx, float cy) { put(id, (int)floorf(cx + 0.5f) - g_hds->rect[id].w / 2, (int)floorf(cy + 0.5f) - g_hds->rect[id].h / 2); }

/* the shape of a sprite in white: a hit */
static void put_white(int id, float cx, float cy)
{
    const HdRect *r = &g_hds->rect[id], *q = &g_hds->rect[HD_WHITE];
    int w = r->w < q->w ? r->w : q->w, h = r->h < q->h ? r->h : q->h, x = (int)floorf(cx + 0.5f) - r->w / 2, y = (int)floorf(cy + 0.5f) - r->h / 2;
    if (x + w > FW) w = FW - x;
    if (y + h > FH) h = FH - y;
    if (w <= 0 || h <= 0 || x + w <= 0 || y + h <= 0) return;
    out("\x1b[1*zSX=%d;SY=%d;SW=%d;SH=%d;MX=%d;MY=%d;DX=%d;DY=%d" ST, q->x, q->y, w, h, r->x, r->y, x, y);
}
/* a sprite z times its size (the EMP ring) */
static void put_zoom(int id, float cx, float cy, int z)
{
    const HdRect *r = &g_hds->rect[id];
    int x = (int)cx - r->w * z / 2, y = (int)cy - r->h * z / 2, w = r->w, h = r->h;
    if (x + w * z > FW) w = (FW - x) / z;
    if (y + h * z > FH) h = (FH - y) / z;
    if (w <= 0 || h <= 0) return;
    out("\x1b[1*zSX=%d;SY=%d;SW=%d;SH=%d;MX=%d;MY=%d;ZX=%d;ZY=%d;DX=%d;DY=%d" ST, r->x, r->y, w, h, r->x, r->y, z, z, x, y);
}

/* ------------------------------------------------------------------ */
/*  The road                                                           */
/* ------------------------------------------------------------------ */
#define MAX_ITEM 96
typedef struct { int id, x; long q; } Item;     /* scenery: its left, and its bottom */
static Item s_item[MAX_ITEM];
static int  s_nitem;
static long s_item_row;                 /* the next row to grow something on */
static struct { int on, id; long q; } s_sign;

typedef struct { int l, r, ml, terr, lanes; } Edge;     /* pixels; r one past the road; ml < 0 no median */

static Edge edge_at(long q)
{
    Edge e;
    float f = ((float)(q % (64L * CH)) + 0.5f) / (float)CH - 0.5f;
    long w0 = q / (64L * CH) * 64, w = w0 + (long)floorf(f);
    float t = f - floorf(f);
    Row a = *row_w(w < 0 ? 0 : w), b = *row_w(w + 1), c = *row_w(q / CH);
    e.l = (int)floorf(((float)a.l + (float)(b.l - a.l) * t - 1) * (float)CW + 0.5f);
    e.r = (int)floorf(((float)a.r + (float)(b.r - a.r) * t) * (float)CW + 0.5f);
    e.ml = c.ml < 0 ? -1 : a.ml >= 0 && b.ml >= 0 ? (int)floorf(((float)a.ml + (float)(b.ml - a.ml) * t - 1) * (float)CW + 0.5f) : (c.ml - 1) * CW;
    e.terr = c.terr; e.lanes = c.lanes;
    return e;
}

static int screen_y(long q) { return FH - (int)(q - s_at); }          /* the line just above world pixel q */

static void grow_scenery(long w)
{
    static const int POOL[4][7] = {
        { HD_CACTUS_0, HD_CACTUS_1, HD_CACTUS_0, HD_DEADTREE, HD_ROCK_0, HD_BONES, HD_TIRES },
        { HD_LAMP, HD_LAMP, HD_LAMP, HD_DUMPSTER, HD_BARRELS, HD_LAMP, HD_DUMPSTER },
        { HD_BUOY, HD_FLOTSAM, HD_FLOTSAM, HD_BUOY, HD_FLOTSAM, HD_FLOTSAM, HD_FLOTSAM },
        { HD_PINE_0, HD_PINE_1, HD_PINE_2, HD_PINE_0, HD_PINE_1, HD_BUSH, HD_LOG } };
    static const int TRIES[4] = { 1, 1, 1, 3 }, ODDS[4] = { 34, 26, 12, 75 };
    int terr = row_w(w)->terr & 3, n;
    for (n = 0; n < TRIES[terr]; n++) {
        int id, k, l = 1000, r = 0, x, iw, ih, sh = HD_SHOULDER * CW / 8, bad = 0, left = rnd(0, 1);
        if (rnd(0, 99) >= ODDS[terr] || s_nitem >= MAX_ITEM) continue;
        id = POOL[terr][rnd(0, 6)];
        if (terr == TR_PINES && rnd(0, 9) == 0) id = HD_ROCK_2;
        iw = g_hds->rect[id].w; ih = g_hds->rect[id].h;
        for (k = 0; k <= ih / CH + 1; k++) {
            Row *rw = row_w(w + k);
            if ((rw->l - 1) * CW < l) l = (rw->l - 1) * CW;
            if (rw->r * CW > r) r = rw->r * CW;
            if (rw->terr != terr) bad = 1;          /* not across two sectors */
        }
        if (bad) continue;
        l -= sh; r += sh;
        if (terr == TR_CITY) x = left ? l - iw - rnd(0, 6) : r + rnd(0, 6);       /* along the sidewalk */
        else if (left) { if (l < iw / 2) continue; x = rnd(-iw / 3, l - iw); }
        else { if (FW - r < iw / 2) continue; x = rnd(r, FW - iw * 2 / 3); }
        if (left && x + iw > l) continue;
        if (!left && x < r) continue;
        for (k = 0; k < s_nitem && !bad; k++) {      /* pines may lean into each other a little */
            int m = terr == TR_PINES ? 16 * CW / 8 : 0;
            const Item *o = &s_item[k];
            if (x + m < o->x + g_hds->rect[o->id].w && o->x + m < x + iw && w * CH + m < o->q + g_hds->rect[o->id].h) bad = 1;
        }
        if (bad) continue;
        s_item[s_nitem].id = id; s_item[s_nitem].x = x; s_item[s_nitem].q = w * CH; s_nitem++;
    }
}

/* the next place the road's edge may move: every quarter of a cell, and always at a
 * cell's end (14 doesn't divide by 4; stepping over a tile's end reads past it) */
static long next_step(long q, int step)
{
    long e = q - q % CH % step + step, cell = (q / CH + 1) * CH;
    return e < cell ? e : cell;
}

/* everything that belongs to the road from world pixel q0 up to q1 */
static void strip(long q0, long q1)
{
    long q, e;
    int gh = HD_GROUND_ROWS * CH, rh = HD_ROAD_ROWS * CH, step = CH / 4 < 2 ? 2 : CH / 4, i, sh = HD_SHOULDER * CW / 8;

    for (q = q0; q < q1; q = e) {                    /* the ground, and its mirror image on the right */
        int terr = row_w(q / CH)->terr & 3, id = HD_GROUND_0 + terr, sy, w = g_hds->rect[id].w;
        const HdRect *r = &g_hds->rect[id];
        for (e = (q / CH + 1) * CH; e < q1 && e % gh && (row_w(e / CH)->terr & 3) == terr; e += CH) ;
        if (e > q1) e = q1;
        sy = gh - 1 - (int)((e - 1) % gh);
        piece(id, 0, sy, w, (int)(e - q), 0, screen_y(e), 0);
        out("\x1b[0*zFX;SX=%d;SY=%d;SW=%d;SH=%d;DX=%d;DY=%d" ST, r->x, r->y + sy, FW - w < w ? FW - w : w, (int)(e - q), FW - w, screen_y(e));
    }
    for (q = q0; q < q1; q = e) {                    /* the road, in steps fine enough for its curves */
        Edge a = edge_at(q), b;
        int id = HD_ROAD_0 + a.terr, mid = (a.l + a.r) / 2, w, h, y, sy;
        for (e = next_step(q, step); e < q1 && e % rh; e = next_step(e, step)) {
            b = edge_at(e);
            if (b.l != a.l || b.r != a.r || b.ml != a.ml || b.terr != a.terr || b.lanes != a.lanes) break;
        }
        if (e > q1) e = q1;
        h = (int)(e - q); y = screen_y(e); sy = rh - 1 - (int)((e - 1) % rh);
        w = mid - a.l + sh;
        if (w > g_hds->rect[id].w) w = g_hds->rect[id].w;
        piece(id, 0, sy, w, h, a.l - sh, y, 1);
        w = a.r + sh - mid;
        if (w > g_hds->rect[id].w) w = g_hds->rect[id].w;
        piece(id, g_hds->rect[id].w - w, sy, w, h, a.r + sh - w, y, 1);
        if (a.ml >= 0) piece(HD_BARRIER, 0, sy, g_hds->rect[HD_BARRIER].w, h, a.ml, y, 1);
        else for (i = 1; i < a.lanes; i++) {
            int half = rh / 2;                       /* the dash is the tile's lower half */
            if (sy + h > half) {
                int cut = sy < half ? half - sy : 0;
                piece(HD_DASH_0 + a.terr, 0, sy + cut, g_hds->rect[HD_DASH_0].w, h - cut, a.l + i * (a.r - a.l) / a.lanes - 2, y + cut, 1);
            }
        }
    }
    while (s_item_row * CH < q1) grow_scenery(s_item_row++);
    for (i = s_nitem - 1; i >= 0; i--) {             /* the nearer ones over the farther ones */
        const HdRect *r = &g_hds->rect[s_item[i].id];
        long top = s_item[i].q + r->h, bot = s_item[i].q;
        int w = r->w;
        if (top > q1) top = q1;
        if (bot < q0) bot = q0;
        if (top <= bot) continue;
        if (s_item[i].x + w > FW) w = FW - s_item[i].x;
        piece(s_item[i].id, 0, (int)(s_item[i].q + r->h - top), w, (int)(top - bot), s_item[i].x, screen_y(top), 1);
    }
    for (i = 0; i < s_nitem; ) if (s_item[i].q + g_hds->rect[s_item[i].id].h <= q1) memmove(&s_item[i], &s_item[i + 1], (size_t)(--s_nitem - i) * sizeof s_item[0]); else i++;
}

/* ------------------------------------------------------------------ */
/*  Burns on the road, sparks, smoke, points                           */
/* ------------------------------------------------------------------ */
static struct { int id; float x, y; } s_decal[24];
static int s_ndecal;
static void decal(int id, float x, float y)
{
    if (s_ndecal < 24) { s_decal[s_ndecal].id = id; s_decal[s_ndecal].x = x; s_decal[s_ndecal++].y = y; }
}

typedef struct { int id, frames; float x, y, vx, vy, t, life; int road; } Part;    /* pixels; road: it stays where it is on it */
#define MAX_PART 72
static Part s_part[MAX_PART];
static int s_npart;
static void part(int id, int frames, float x, float y, float vx, float vy, float life, int road)
{
    Part *p;
    if (s_npart >= MAX_PART) return;
    p = &s_part[s_npart++];
    p->id = id; p->frames = frames; p->x = x; p->y = y; p->vx = vx; p->vy = vy; p->t = 0; p->life = life; p->road = road;
}
static struct { float x, y, t; long v; } s_num[8];
static float s_muzzle, s_emp_t, s_emp_x, s_emp_y, s_smoke_t, s_dust_t, s_skid;
static int s_sunk;                      /* the rig went over the rail */

void view_hd_event(int fx, float cx, float cy, long v)
{
    float x = (cx - 1) * (float)CW, y = (cy - 1) * (float)CH;
    int i;
    switch (fx) {
        case FX_CANNON: s_muzzle = 0.05f; break;
        case FX_HIT: part(HD_SPARK_0, 3, x, y, 0, 0, 0.18f, 0); break;
        case FX_CLANG: part(HD_SPARK_0, 3, x + (float)rnd(-8, 8), y + (float)rnd(-8, 8), 0, 0, 0.2f, 0); break;
        case FX_CRASH: case FX_WALL:
            for (i = 0; i < 4; i++) part(HD_SPARK_0, 3, x + (float)rnd(-12, 12), y + (float)rnd(-20, 20), (float)rnd(-60, 60), (float)rnd(20, 120), 0.3f, 0);
            break;
        case FX_BIGBOOM: case FX_BOOM:
            if (cy > 1 && cy < SCR_H) decal(HD_SCORCH, x, y);
            for (i = 0; i < (fx == FX_BIGBOOM ? 3 : 1); i++) part(HD_SMOKE_0, 5, x + (float)rnd(-14, 14), y + (float)rnd(-14, 14), (float)rnd(-14, 14), -20, 0.9f, 1);
            break;
        case FX_KILL: case FX_CIVILIAN: {
            int k = 0;
            for (i = 1; i < 8; i++) if (s_num[i].t > s_num[k].t) k = i;      /* the oldest gives way */
            for (i = 0; i < 8; i++) if (s_num[i].t >= 1) { k = i; break; }
            s_num[k].x = x; s_num[k].y = y; s_num[k].t = 0; s_num[k].v = v;
            i = (int)cy; if (i < 1) i = 1; if (i > SCR_H) i = SCR_H;
            if (!on_road(row_y(i), (int)cx)) decal(HD_WRECK_0 + rnd(0, 1), x, y);
            break;
        }
        case FX_EMP: s_emp_t = 0.45f; s_emp_x = x; s_emp_y = y; break;
        case FX_SPLASH: s_sunk = 1; part(HD_SPLASH_0, 4, x, y, 0, 0, 0.9f, 1); part(HD_SPLASH_0, 4, x + 12, y + 14, 0, 0, 1.3f, 1); break;
        case FX_RESPAWN: s_sunk = 0; s_shown_x = G.fx; break;
        case FX_SECTOR: s_sign.on = 1; s_sign.id = HD_SIGN_0 + G.sector % 4; s_sign.q = (g_base + 34) * (long)CH; break;
        case FX_SPIN: if (!v) part(HD_SPARK_0, 3, x, y, 0, 0, 0.2f, 0); break;
    }
}

/* ------------------------------------------------------------------ */
/*  The dashboard: only what changed is drawn                          */
/* ------------------------------------------------------------------ */
static int s_dash[40];                  /* what each instrument shows; -1 unknown */
enum { D_SCORE = 0, D_BEST = 9, D_SPEED = 18, D_CHAIN = 21, D_BARS = 22, D_CHAINBAR = 26, D_LIVES, D_SLOT, D_NAME = D_SLOT + 4, D_TIER, D_PROG, D_SKULL };

static int dx(int x) { return FW + x * CW / 8; }
static int dy(int y) { return y * CH / 16; }
static int changed(int i, int v) { if (s_dash[i] == v) return 0; s_dash[i] = v; return 1; }
static void dash(int id, int x, int y) { piece(id, 0, 0, g_hds->rect[id].w, g_hds->rect[id].h, dx(x), dy(y), 0); }

static void number(int slot, int digits, long v, int zero_id, int step, int x, int y)
{
    int i;
    for (i = digits - 1; i >= 0; i--, v /= 10) {
        int d = v || i == digits - 1 ? (int)(v % 10) : 10;
        if (changed(slot + i, d)) dash(zero_id + 3 * d, x + i * step, y);
    }
}
static void gauge(int slot, int id, int x, int y, int width, int cells, float frac)
{
    int n = frac <= 0 ? 0 : (int)(frac * (float)cells + 0.99f), old = s_dash[slot], h = g_hds->rect[id].h, a, b;
    if (n > cells) n = cells;
    if (!changed(slot, n)) return;
    if (old < 0) old = n < cells ? cells : 0;
    a = dx(x + n * width / cells) - dx(x); b = dx(x + old * width / cells) - dx(x);
    if (n > old) piece(id, b, 0, a - b, h, dx(x) + b, dy(y), 0);
    else {
        if (s_dash[slot] >= 0 && a > 0) piece(id, 0, 0, a, h, dx(x), dy(y), 0);
        piece(HD_D_PANEL, dx(x) - FW + a, dy(y), b - a, h, dx(x) + a, dy(y), 0);
    }
}

static void dashboard(void)
{
    static const int BARS[4] = DASH_BARS_Y;
    float bar[4];
    int i, on;
    number(D_SCORE, 9, G.score > 999999999L ? 999999999L : G.score, HD_D_DIG_0, 10, DASH_SCORE_X, DASH_SCORE_Y);
    number(D_BEST, 9, G.score > G.hiscore ? G.score : G.hiscore, HD_D_SML_0, 7, DASH_BEST_X, DASH_BEST_Y);
    number(D_SPEED, 3, show_kmh(), HD_D_BIG_0, 20, DASH_SPEED_X, DASH_SPEED_Y);
    if (changed(D_CHAIN, G.chain)) dash(HD_D_CHAIN_1 + G.chain - 1, DASH_CHAIN_X, DASH_CHAIN_Y);
    gauge(D_CHAINBAR, HD_D_BAR_CHAIN, DASH_CHAINBAR_X, DASH_CHAINBAR_Y, 78, 16, G.chain > 1 ? G.chainT / 4.0f : 0);
    bar[0] = G.armor / 100; bar[1] = G.shield / 40; bar[2] = G.fuel / 100; bar[3] = G.heat / 100;
    if (G.fuel < 25 && ((int)(G.clock * 4) & 1)) bar[2] = 0;               /* it blinks */
    if (G.overheat && ((int)(G.clock * 6) & 1)) bar[3] = 0;
    for (i = 0; i < 4; i++) gauge(D_BARS + i, HD_D_BAR_ARMOR + i, DASH_BAR_X, BARS[i], DASH_BAR_W, 21, bar[i]);
    if (changed(D_LIVES, G.lives)) for (i = 0; i < 4; i++) dash(i < G.lives ? HD_D_LIFE : HD_D_NOLIFE, DASH_LIFE_X + i * 18, DASH_LIFE_Y);
    for (i = 0; i < SP_COUNT; i++) {
        int x = DASH_SLOT_X + i * DASH_SLOT_STEP;
        on = i == G.sel;
        if (!changed(D_SLOT + i, G.ammo[i] * 2 + on)) continue;
        dash(HD_D_ICON_0 + i * 2 + (G.ammo[i] ? 0 : 1), x + 6, DASH_SLOT_Y);
        dash(HD_D_DIG_0 + 3 * (G.ammo[i] % 10), x + 13, DASH_SLOT_Y + 27);
        dash(on ? HD_D_SEL_ON : HD_D_SEL_OFF, x + 1, 306);
    }
    if (changed(D_NAME, G.sector)) dash(HD_D_NAME_0 + G.sector - 1, DASH_NAME_X, DASH_NAME_Y);
    if (changed(D_TIER, G.tier * 8 + G.sector)) {
        dash(HD_D_SML_0 + 3 * (G.tier % 10), DASH_TIER_X, DASH_TIER_Y);
        dash(HD_D_SML_0 + 3 * G.sector, DASH_TIER_X + 13, DASH_TIER_Y);
    }
    gauge(D_PROG, HD_D_PROG, DASH_PROG_X, DASH_PROG_Y, DASH_PROG_W, 26, sector_progress());
    on = G.bossPhase == 2 || (G.bossPhase == 1 && ((int)(G.clock * 5) & 1));
    if (changed(D_SKULL, on)) dash(on ? HD_D_SKULL_ON : HD_D_SKULL_OFF, DASH_SKULL_X, DASH_SKULL_Y);
}

/* ------------------------------------------------------------------ */
/*  A frame                                                            */
/* ------------------------------------------------------------------ */
void view_hd_begin(void)
{
    int i;
    CW = g_hds->cw; CH = g_hds->ch; FW = PF_W * CW; FH = SCR_H * CH;
    s_seed = (unsigned)term_now() | 1u;
    s_valid = 0; s_nitem = s_npart = s_ndecal = 0;
    s_muzzle = s_emp_t = s_smoke_t = s_dust_t = s_skid = 0;
    s_sunk = 0; s_clock = 0;
    s_shown_x = G.fx;
    for (i = 0; i < 8; i++) s_num[i].t = 2;
    for (i = 0; i < (int)(sizeof s_dash / sizeof s_dash[0]); i++) s_dash[i] = -1;
    s_sign.on = 1; s_sign.id = HD_SIGN_0 + G.sector - 1; s_sign.q = (g_base + 27) * (long)CH;
    scr_hole(1, 1, SCR_W, SCR_H);
    memset(s_macro, 0, sizeof s_macro);
    s_macros = 2;
    define_macro(0, APC "P;Paste;B=1;");
    define_macro(1, APC "P;Paste;B=1;MBUF;");
    piece(HD_D_PANEL, 0, 0, g_hds->rect[HD_D_PANEL].w, g_hds->rect[HD_D_PANEL].h, FW, 0, 0);
}

static int spin_sprite(const Ent *e)
{
    static const int STEP[8] = { 0, 1, 2, 3, 4, 1, 2, 3 };     /* half way round, a car looks much the same */
    int k = STEP[(int)(G.clock * 11 + (float)e->id) & 7], base, still;
    switch (e->type) {
        case E_SCRAPPER: base = HD_SPIN_SCRAPPER_45; still = HD_SCRAPPER; break;
        case E_RAM:      base = HD_SPIN_RAM_45; still = HD_RAM; break;
        case E_SPITTER:  base = HD_SPIN_SPITTER_45; still = HD_SPITTER; break;
        case E_HAULER:   base = HD_SPIN_HAULER_45; still = HD_HAULER; break;
        default:         base = HD_SPIN_CIVIL_0_45 + 4 * (e->color & 3); still = HD_CIVIL_0 + (e->color & 3); break;
    }
    return k ? base + k - 1 : still;
}

static void draw_ents(int wasps)
{
    int i;
    for (i = 0; i < MAX_ENT; i++) {
        const Ent *e = &G.ent[i];
        float x = (e->x - 1 + (float)e->w / 2) * (float)CW, y = (e->y - 1 + (float)e->h / 2) * (float)CH;
        int id;
        if (e->type == E_NONE || (e->type == E_WASP) != wasps) continue;
        switch (e->type) {
            case E_SCRAPPER: id = HD_SCRAPPER; break;
            case E_RAM:      id = HD_RAM; break;
            case E_SPITTER:  id = HD_SPITTER; break;
            case E_HAULER:   id = HD_HAULER; break;
            case E_WASP:     id = HD_WASP_0 + ((int)(G.clock * 20) & 1); break;
            case E_CIVIL:    id = HD_CIVIL_0 + (e->color & 3); break;
            default:         id = e->hp * 2 < boss_hp() ? HD_JUGG_HURT : HD_JUGG; break;
        }
        if (e->type == E_WASP) put_at(HD_WASP_SHADOW, x + (float)CW, y + (float)CH);
        if (e->stun > 0 && e->type != E_WASP && e->type != E_JUGG) id = spin_sprite(e);
        if (e->flash > 0.04f && e->type != E_JUGG) put_white(id, x, y);     /* the boss would flicker all fight long */
        else put_at(id, x, y);
        if (e->type == E_JUGG && !e->dying) {
            const HdRect *b = &g_hds->rect[HD_BOSSBAR];
            int n = b->w * e->hp / (boss_hp() > 0 ? boss_hp() : 1), bx = (int)x - b->w / 2, by = (int)y - g_hds->rect[HD_JUGG].h / 2 - b->h;
            if (by < 0) by = 0;
            put(HD_BOSSBAR_BG, bx, by);
            piece(HD_BOSSBAR, 0, 0, n < b->w ? n : b->w, b->h, bx, by, 0);
        }
    }
}

static void trails(float dt)            /* smoke from the hurt, dust from the shoulder, rubber from the spinning */
{
    float px = (s_shown_x + 0.5f) * (float)CW, py = ((float)PY + 0.5f) * (float)CH;
    int i;
    s_smoke_t += dt; s_dust_t += dt;
    if (s_smoke_t > 0.13f) {
        s_smoke_t = 0;
        if (G.dead <= 0 && G.armor < 45) part(G.armor < 22 && rnd(0, 1) ? HD_FIRE_0 : HD_SMOKE_0, G.armor < 22 ? 3 : 5, px + (float)rnd(-6, 6), py - (float)CH, (float)rnd(-10, 10), 60, 0.55f, 0);
        if (G.dead > 0 && !s_sunk) part(rnd(0, 2) ? HD_FIRE_0 : HD_SMOKE_0, 3, px + (float)rnd(-10, 10), py + (float)rnd(-14, 14), (float)rnd(-12, 12), -30, 0.5f, 0);
        for (i = 0; i < MAX_ENT; i++) {
            const Ent *e = &G.ent[i];
            if ((e->type == E_JUGG && (e->dying || e->hp * 2 < boss_hp())) || ((e->type == E_HAULER || e->type == E_RAM || e->type == E_SPITTER) && e->hp <= 1))
                part(HD_SMOKE_0, 5, (e->x - 1 + (float)e->w / 2) * (float)CW + (float)rnd(-8, 8), (e->y - 1 + (float)e->h / 2) * (float)CH, (float)rnd(-12, 12), 40, 0.7f, 0);
        }
    }
    if (s_dust_t > 0.06f && G.dead <= 0 && G.offroad) {
        int terr = row_y(PY + 1)->terr;
        s_dust_t = 0;
        if (terr == TR_DESERT || terr == TR_PINES)
            part(terr == TR_DESERT ? HD_DUST_0 : HD_SMOKE_0, 4, px + (float)(rnd(0, 1) ? 10 : -10), py + (float)CH * 1.6f, (float)rnd(-20, 20), 20, 0.45f, 1);
    }
}

void view_hd_draw(float dt)
{
    long at = (long)floor(G.dist * CH), d = at - s_at;
    float f = (float)(G.dist - floor(G.dist)), px, py = ((float)PY + 0.5f) * (float)CH, k;
    int i;

    /* taps move the rig a column at a time: glide there */
    k = G.fx - s_shown_x;
    if (fabsf(k) > 5) s_shown_x = G.fx;
    else s_shown_x += k > 0 ? (k < 45 * dt ? k : 45 * dt) : (-k < 45 * dt ? k : -45 * dt);
    px = (s_shown_x + 0.5f) * (float)CW;
    s_clock += dt;

    if (!s_valid || d < 0 || d >= FH) {
        s_at = at; s_nitem = 0; s_item_row = at / CH;
        strip(at, at + FH);
        d = 1;
    } else {
        out(APC "P;Paste;B=0;SW=%d;SH=%d;DY=%ld" ST, FW, FH - (int)d, d);
        s_at = at;
        if (d) strip(at + FH - d, at + FH);
    }
    for (i = 0; i < MAX_ENT; i++) {                  /* tire marks behind whatever is spinning */
        const Ent *e = &G.ent[i];
        if (e->type != E_NONE && e->type != E_WASP && e->type != E_JUGG && e->stun > 0 && e->y > 1 && e->y < 23 && s_skid > 9)
            decal(HD_SKID, (e->x - 1 + (float)e->w / 2) * (float)CW, (e->y - 1 + (float)e->h) * (float)CH);
    }
    if (s_skid > 9) s_skid = 0;
    s_skid += (float)(d > 0 ? d : 0);
    for (i = 0; i < s_ndecal; i++) put_at(s_decal[i].id, s_decal[i].x, s_decal[i].y);
    if (d || s_ndecal || !s_valid) out(APC "P;Copy;B=0;W=%d;H=%d" ST, FW, FH);
    s_ndecal = 0;
    s_valid = 1;

    if (dt > 0) trails(dt);
    for (i = 0; i < MAX_HAZ; i++) {
        const Haz *h = &G.haz[i];
        if (!h->on) continue;
        k = (sy_of_wy((float)h->wy) + f - 1) * (float)CH;
        if (h->kind == H_MINE) put_at(HD_MINE_0 + ((int)(G.clock * 4) & 1), ((float)h->x - 0.5f) * (float)CW, k);
        else put_at(HD_CALTROPS, ((float)h->x + 0.5f) * (float)CW, k);
    }
    for (i = 0; i < MAX_PICK; i++) {
        const Pick *p = &G.pick[i];
        float x = ((float)p->x - 0.5f) * (float)CW;
        if (!p->on) continue;
        k = (sy_of_wy((float)p->wy) + f - 1) * (float)CH;
        if (p->fall > 0) {
            put_at(HD_CHUTE_SHADOW, x, k);
            put_at(HD_CRATE_0 + p->kind, x, k - p->fall * 3 * (float)CH);
            put_at(HD_CHUTE, x, k - p->fall * 3 * (float)CH - (float)CH);
        } else put_at(HD_CRATE_0 + p->kind, x, k);
    }
    if (G.dead <= 0 && row_y(PY)->terr == TR_PINES) put(HD_CONE, (int)px - g_hds->rect[HD_CONE].w / 2, (PY - 1) * CH - g_hds->rect[HD_CONE].h);
    draw_ents(0);

    if (G.dead > 0) { if (!s_sunk) put_at(HD_WRECK_0, px, py); }
    else {
        int lean = G.steer < 0 ? HD_PLAYER_L : G.steer > 0 ? HD_PLAYER_R : HD_PLAYER;
        if (G.nitro > 0) for (i = -1; i <= 1; i += 2) put_at(HD_FLAME_0 + (int)(G.clock * 24 + (float)i) % 3, px + (float)(i * 5 * CW / 8), py + (float)CH * 2.1f);
        if (G.invuln <= 0 || ((int)(G.clock * 10) & 1)) put_at(lean, px, py);
        if (G.shield > 0) put_at(HD_SHIELD, px, py);
        if (s_muzzle > 0) put_at(HD_MUZZLE, px, (float)(PY - 1) * (float)CH - 4);
    }
    s_muzzle -= dt;

    for (i = 0; i < MAX_SHOT; i++) {
        const Shot *s = &G.shot[i];
        float x = (s->x - 0.5f) * (float)CW, y = (s->y - 0.5f) * (float)CH;
        if (!s->on) continue;
        if (s->kind == S_ROCKET && rnd(0, 2) && dt > 0) part(HD_SMOKE_0, 5, x, y + (float)CH, 0, 10, 0.5f, 1);
        put_at(s->kind == S_CANNON ? HD_TRACER : s->kind == S_ROCKET ? HD_ROCKET : s->kind == S_ENEMY ? HD_ORB : HD_BALL, x, y);
    }
    for (i = 0; i < s_npart; ) {
        Part *p = &s_part[i];
        p->t += dt;
        if (p->t >= p->life) { *p = s_part[--s_npart]; continue; }
        p->x += p->vx * dt; p->y += p->vy * dt + (p->road ? (float)d : 0);
        put_at(p->id + (int)(p->t / p->life * (float)p->frames), p->x, p->y);
        i++;
    }
    for (i = 0; i < MAX_BOOM; i++) {
        const Boom *b = &G.boom[i];
        int n;
        if (!b->on) continue;
        k = (float)(24.0 - ((double)b->wy - G.dist) - 1.0) * (float)CH;
        n = (int)(b->t / (b->big == 1 ? 0.8f : 0.45f) * (b->big ? 8 : 5));
        if (n > (b->big ? 7 : 4)) n = b->big ? 7 : 4;
        put_at((b->big == 1 ? HD_BLAST_0 : b->big ? HD_BOOM_0 : HD_POP_0) + n, (b->x - 1) * (float)CW, k);
    }
    draw_ents(1);
    if (s_emp_t > 0) {
        int z = 1 + (int)((0.45f - s_emp_t) / 0.45f * 4);
        put_zoom(HD_EMP, s_emp_x, s_emp_y, z > 4 ? 4 : z);
        s_emp_t -= dt;
    }
    if (s_sign.on) {
        int h = g_hds->rect[HD_SIGN_0].h, w = g_hds->rect[HD_SIGN_0].w, y = screen_y(s_sign.q) - h;
        if (y >= FH) s_sign.on = 0;
        else if (y > -h) {
            Edge e = edge_at(s_sign.q);
            int x = (e.l + e.r) / 2 - w / 2;
            put(s_sign.id, x < 0 ? 0 : x > FW - w ? FW - w : x, y);
        }
    }
    for (i = 0; i < 8; i++) if (s_num[i].t < 1) {      /* what it was worth */
        char b[16];
        int n = snprintf(b, sizeof b, "%s%ld", s_num[i].v >= 0 ? "+" : "", s_num[i].v), j, w = g_hds->rect[HD_NUM_0].w - 1, x = (int)s_num[i].x - n * w / 2;
        if (x + n * w > FW) x = FW - n * w;
        if (x < 0) x = 0;
        k = s_num[i].y < 14 ? 14 : s_num[i].y;
        for (j = 0; j < n; j++) put(b[j] == '+' ? HD_NUM_10 : b[j] == '-' ? HD_NUM_11 : HD_NUM_0 + b[j] - '0', x + j * w, (int)(k - s_num[i].t * 34 * (float)CH / 16));
        s_num[i].t += dt * 1.1f;
    }
    dashboard();
    scr_hole(1, 1, PF_W, SCR_H);
    view_message();
}
