/* Ashline -- the patrol in 24-bit or 256 colors: the field as 58 x 48 square
 * pixels, two to a character cell (half blocks).  The ground is plain with a
 * few marks on it, so that a scrolled frame still changes little. */
#include "play.h"
#include "hd.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define PH (SCR_H * 2)
static Color s_px[PH][PF_W];

static void dot(int x, int y, Color c) { if (x >= 0 && x < PF_W && y >= 0 && y < PH) s_px[y][x] = c; }
static Color mix(Color a, Color b, int k)        /* k of 256 of b */
{
    return TC((TC_R(a) * (256 - k) + TC_R(b) * k) >> 8, (TC_G(a) * (256 - k) + TC_G(b) * k) >> 8, (TC_B(a) * (256 - k) + TC_B(b) * k) >> 8);
}
static unsigned hash(unsigned a, unsigned b) { unsigned h = a * 374761393u + b * 668265263u; h = (h ^ (h >> 13)) * 1274126177u; return h ^ (h >> 16); }

static Color ground(int terr, int x, long q)
{
    unsigned h = hash((unsigned)x, (unsigned)q) & 255, big = hash((unsigned)(x / 5), (unsigned)(q / 4)) & 255;
    if (!term_24bit()) switch (terr) {              /* picked from the 256: the nearest to the others are mostly grays */
        case TR_DESERT: return h < 4 ? 94 : h < 9 ? 180 : 137;
        case TR_CITY: {
            static const Color ROOF[4] = { 238, 239, 60, 95 };
            if ((x + 3) % 7 == 0 || q % 8 == 0) return 234;
            return h < 7 ? (h & 1 ? 221 : 74) : ROOF[hash((unsigned)((x + 3) / 7), (unsigned)(q / 8)) & 3];
        }
        case TR_BRIDGE: return h < 5 ? 110 : big < 40 ? 24 : 25;
        default: return h < 6 ? 28 : 22;
    }
    switch (terr) {
        case TR_DESERT: return h < 2 ? TC(120, 82, 44) : h < 5 ? TC(214, 164, 98) : TC(186, 134, 74);
        case TR_CITY: {                             /* roofs, 7 x 8, with a gap between */
            int gx = (x + 3) % 7 == 0, gy = q % 8 == 0;
            static const Color ROOF[4] = { TC(62, 62, 72), TC(76, 66, 66), TC(56, 66, 80), TC(92, 62, 48) };
            unsigned r = hash((unsigned)((x + 3) / 7), (unsigned)(q / 8));
            if (gx || gy) return TC(22, 22, 28);
            return h < 7 ? (h & 1 ? TC(255, 204, 92) : TC(120, 200, 230)) : ROOF[r & 3];
        }
        case TR_BRIDGE: return h < 5 ? TC(110, 176, 206) : big < 40 ? TC(20, 66, 104) : TC(24, 78, 118);
        default: return h < 6 ? TC(52, 104, 60) : big < 40 ? TC(16, 44, 28) : TC(20, 54, 32);
    }
}

static void tree(int x, int y) { static const int W[5] = { 0, 1, 1, 2, 1 }; int i, j; for (j = 0; j < 5; j++) for (i = -W[j]; i <= W[j]; i++) dot(x + i, y + j, term_24bit() ? (i < 0 ? TC(46, 120, 66) : i == 0 ? TC(38, 100, 56) : TC(22, 68, 40)) : i < 0 ? 71 : i == 0 ? 34 : 28); }
static void cactus(int x, int y) { int j; if (!term_24bit()) { for (j = 0; j < 4; j++) dot(x, y + j, 64); dot(x - 1, y + 1, 70); dot(x + 1, y + 1, 64); return; } for (j = 0; j < 4; j++) dot(x, y + j, TC(74, 140, 66)); dot(x - 1, y + 1, TC(92, 160, 80)); dot(x + 1, y + 2, TC(56, 110, 52)); dot(x + 1, y + 1, TC(56, 110, 52)); }

static void road(void)
{
    static const Color ASPHALT[4] = { TC(78, 68, 62), TC(58, 58, 66), TC(92, 98, 104), TC(38, 44, 52) };
    static const Color DASH[4] = { TC(214, 190, 120), TC(206, 200, 186), TC(228, 226, 214), TC(146, 150, 146) };
    long at = (long)floor(G.dist * 2);
    int x, y, k;
    for (y = 0; y < PH; y++) {
        long q = at + PH - 1 - y, w = q >> 1;
        const Row *r = row_w(w);
        int t = r->terr & 3;
        for (x = 0; x < PF_W; x++) {
            int c = x + 1;
            Color col;
            if (c >= r->l && c <= r->r) {
                col = (hash((unsigned)x, (unsigned)q) & 255) < 3 ? mix(ASPHALT[t], TC(0, 0, 0), 60) : ASPHALT[t];
                if (r->ml >= 0 && c >= r->ml && c <= r->mr) col = c == r->ml + 1 ? ((w >> 2) & 1 ? TC(226, 178, 48) : TC(176, 174, 168)) : TC(120, 118, 116);
                else if (r->ml < 0 && (w & 7) < 4) for (k = 1; k < r->lanes; k++) if (c == r->l + k * (r->r - r->l + 1) / r->lanes) col = DASH[t];
            } else if (c == r->l - 1 || c == r->r + 1)
                col = t == TR_DESERT ? TC(228, 214, 180) : t == TR_CITY ? ((w >> 2) & 1 ? TC(236, 188, 50) : TC(150, 150, 152)) : t == TR_BRIDGE ? TC(232, 234, 238) : (w & 7) ? TC(110, 116, 112) : TC(255, 70, 50);
            else if (t == TR_CITY && c >= r->l - 3 && c <= r->r + 3) col = TC(128, 128, 130);
            else if (t == TR_BRIDGE && (c == r->l - 2 || c == r->r + 2)) col = TC(90, 98, 106);
            else if (t == TR_DESERT && (c == r->l - 2 || c == r->r + 2)) col = TC(150, 106, 58);
            else col = ground(t, x, q);
            s_px[y][x] = col;
        }
    }
    for (y = SCR_H + 3; y >= -1; y--) {              /* the nearest last */
        long w = g_base + y;
        const Row *r;
        if (w < 0) continue;
        r = row_w(w);
        for (k = 0; k < 2; k++) if (r->dc[k]) {
            int yy = PH - 1 - (int)(w * 2 - at) - 4;
            if (r->terr == TR_PINES) tree(r->dx[k] - 1, yy);
            else if (r->terr == TR_DESERT && r->dc[k] == 0xD8) cactus(r->dx[k] - 1, yy);
        }
    }
}

static void lo_put(int id, int x, int y, int look)      /* look: 0 as it is, 1 white, 2 darker */
{
    const LoSprite *s = &g_lo[id];
    int i, j;
    for (j = 0; j < s->h; j++) for (i = 0; i < s->w; i++) {
        unsigned c = s->px[j * s->w + i];
        if (c) dot(x + i, y + j, look == 1 ? TC(255, 255, 255) : look == 2 ? mix(c, TC(20, 20, 24), 110) : c);
    }
}
static int ypx(float y) { return (int)floorf((y - 1) * 2 + 0.5f); }

static void blast(float cx, float cy, float r, float t)
{
    int x, y;
    for (y = (int)(cy - r) - 1; y <= (int)(cy + r) + 1; y++) for (x = (int)(cx - r) - 1; x <= (int)(cx + r) + 1; x++) {
        float d = hypotf((float)x + 0.5f - cx, (float)y + 0.5f - cy) / r, h = d + t * 0.9f + (float)(hash((unsigned)(x + 99), (unsigned)(y + 99) + (unsigned)(t * 8)) & 63) / 220.0f;
        if (d > 1 || (t > 0.55f && d < (t - 0.55f) * 1.6f)) continue;
        dot(x, y, h < 0.45f ? TC(255, 250, 214) : h < 0.75f ? TC(255, 206, 84) : h < 1.05f ? TC(248, 132, 32) : h < 1.4f ? TC(178, 48, 20) : TC(70, 60, 60));
    }
}

static void bar2(int x, int y, int w, float frac, Color a, Color b)
{
    int i, n = (int)(frac * (float)w * 2 + 0.99f);       /* half a cell at a time */
    if (frac <= 0) n = 0;
    for (i = 0; i < w; i++) {
        Color c = mix(a, b, i * 256 / w), off = TC(44, 42, 46);
        if (n >= i * 2 + 2) scr_putc2(x + i, y, ' ', c, c);
        else if (n == i * 2 + 1) scr_putc2(x + i, y, 0xDD, c, off);
        else scr_putc2(x + i, y, ' ', off, off);
    }
}

void view_lo_draw(void)
{
    static const Color CRATE[P_TYPES] = { TC(60, 170, 70), TC(214, 52, 46), TC(190, 70, 190), TC(46, 160, 170), TC(66, 96, 226), TC(226, 140, 44), TC(56, 120, 220) };
    static const char CH_OF[P_TYPES] = { 'F', '+', 'R', 'C', 'E', 'N', 'S' };
    static const char LOGO[] = "\xDC\xDC ASHLINE \xDC\xDC";
    int i, x, y, k;
    float frac = (float)(G.dist - (double)g_base);

    road();
    for (i = 0; i < MAX_HAZ; i++) {
        const Haz *h = &G.haz[i];
        if (!h->on) continue;
        y = ypx(sy_of_wy((float)h->wy) + frac);
        if (h->kind == H_MINE) {
            Color c = (int)(G.clock * 4) & 1 ? TC(255, 60, 40) : TC(140, 30, 24);
            dot(h->x - 1, y, c); dot(h->x - 1, y + 1, TC(24, 24, 28)); dot(h->x - 2, y, TC(24, 24, 28)); dot(h->x, y, TC(24, 24, 28)); dot(h->x - 1, y - 1, TC(60, 60, 66));
        } else for (k = 0; k < h->w * 2; k++) if (k & 1) dot(h->x - 1 + k / 2, y + (k >> 1 & 1), TC(220, 224, 230));
    }
    for (k = 0; k < 2; k++) for (i = 0; i < MAX_ENT; i++) {
        const Ent *e = &G.ent[i];
        int id, look;
        if (e->type == E_NONE || (e->type == E_WASP) != k) continue;
        id = e->type == E_CIVIL ? LO_CIVIL_0 + (e->color & 3) : e->type == E_JUGG ? LO_JUGG : LO_SCRAPPER + e->type - E_SCRAPPER;
        look = e->flash > 0 ? 1 : e->stun > 0 && ((int)(G.clock * 10) & 1) ? 2 : 0;
        x = cell(e->x) - 1; y = ypx(e->y);
        if (k) lo_put(id, x + 1, y + 2, 2);
        lo_put(id, x, y, look);
        if (e->type == E_JUGG && !e->dying) {
            int n = e->hp * 9 / (boss_hp() > 0 ? boss_hp() : 1), j;
            for (j = 0; j < 9; j++) dot(x + j, y - 1 < 0 ? 0 : y - 1, j <= n ? TC(255, 60, 44) : TC(50, 30, 32));
        }
    }
    if (G.dead <= 0) {
        x = G.px - 1; y = ypx((float)PY);
        if (G.nitro > 0) for (i = 0; i < 3; i += 2) { dot(x + i, y + 6, TC(255, 236, 150)); dot(x + i, y + 7, TC(255, 150, 40)); if ((int)(G.clock * 20 + (float)i) & 1) dot(x + i, y + 8, TC(230, 70, 20)); }
        if (G.invuln <= 0 || ((int)(G.clock * 8) & 1)) lo_put(LO_PLAYER, x, y, 0);
        if (G.shield > 0) for (i = -1; i <= 6; i++) { dot(x - 1, y + i, TC(110, 206, 255)); dot(x + 3, y + i, TC(110, 206, 255)); if (i < 4 && i >= 0) { dot(x - 1 + i, y - 1, TC(110, 206, 255)); dot(x + i, y + 6, TC(110, 206, 255)); } }
    }
    for (i = 0; i < MAX_SHOT; i++) {
        const Shot *s = &G.shot[i];
        if (!s->on) continue;
        x = cell(s->x) - 1; y = ypx(s->y);
        if (s->kind == S_CANNON) { dot(x, y, TC(255, 246, 170)); dot(x, y + 1, TC(255, 190, 60)); }
        else if (s->kind == S_ROCKET) { dot(x, y, TC(240, 240, 240)); dot(x, y + 1, TC(230, 60, 40)); dot(x, y + 2, TC(255, 190, 60)); dot(x, y + 3, TC(130, 120, 116)); }
        else if (s->kind == S_ENEMY) { dot(x, y, TC(255, 130, 255)); dot(x, y + 1, TC(190, 50, 200)); }
        else { dot(x, y, TC(255, 220, 160)); dot(x, y + 1, TC(255, 80, 40)); dot(x + 1, y, TC(255, 80, 40)); dot(x + 1, y + 1, TC(180, 40, 20)); }
    }
    for (i = 0; i < MAX_BOOM; i++) {
        const Boom *b = &G.boom[i];
        float life = b->big == 1 ? 0.8f : 0.45f, t = b->t / life;
        if (b->on) blast(b->x - 1, (float)(24.0 - ((double)b->wy - G.dist) - 1.0) * 2, (b->big == 1 ? 5.0f : b->big ? 3.4f : 1.6f) * (0.55f + 0.45f * t), t);
    }
    if (G.emp > 0) {
        float r = (0.6f - G.emp) * 70;
        for (i = 0; i < 160; i++) dot((int)((float)G.px + cosf((float)i * 0.0393f) * r), (int)((float)PY * 2 + sinf((float)i * 0.0393f) * r), i & 1 ? TC(150, 190, 255) : TC(230, 244, 255));
    }

    for (y = 0; y < SCR_H; y++) for (x = 0; x < PF_W; x++) {
        Color a = s_px[y * 2][x], b = s_px[y * 2 + 1][x];
        if (a == b) scr_putc2(x + 1, y + 1, ' ', a, a); else scr_putc2(x + 1, y + 1, 0xDF, a, b);
    }
    for (i = 0; i < MAX_PICK; i++) {
        const Pick *p = &G.pick[i];
        int dy;
        if (!p->on) continue;
        y = (int)sy_of_wy((float)p->wy); dy = p->fall > 0 ? (int)(p->fall * 3) + 1 : 0;
        if (y - dy > SCR_H) continue;
        for (k = -1; k <= 1; k++) if (p->x + k <= PF_W) {
            scr_putc2(p->x + k, y - dy, k ? ' ' : (unsigned char)CH_OF[p->kind], TC(255, 255, 255), CRATE[p->kind]);
            if (dy) scr_putc2(p->x + k, y - dy - 1, k ? (k < 0 ? '/' : '\\') : 0xDF, TC(250, 246, 232), TC(214, 96, 60));
        }
    }
    view_message();

    view_text_hud();
    for (i = 0; LOGO[i]; i++) scr_putc2(HUD_X + 1 + i, 1, (unsigned char)LOGO[i], mix(TC(255, 232, 130), TC(236, 84, 24), i * 20), TC(0, 0, 0));
    if (G.chain > 1) bar2(HUD_X + 10, 6, 6, G.chainT / 4.0f, TC(150, 40, 150), TC(255, 130, 240));
    bar2(HUD_X + 7, 8, 12, G.armor / 100, TC(232, 48, 40), TC(76, 226, 110));
    if (G.shield > 0) bar2(HUD_X + 7, 9, 12, G.shield / 40, TC(50, 110, 220), TC(150, 236, 255));
    bar2(HUD_X + 7, 10, 12, G.fuel < 25 && ((int)(G.clock * 4) & 1) ? 0 : G.fuel / 100, TC(224, 70, 30), TC(255, 222, 96));
    bar2(HUD_X + 7, 11, 12, G.heat / 100, TC(120, 90, 50), TC(255, 60, 40));
    bar2(HUD_X, 23, 15, sector_progress(), G.bossPhase ? TC(200, 30, 24) : TC(30, 90, 130), G.bossPhase ? TC(255, 90, 50) : TC(120, 226, 255));
}
