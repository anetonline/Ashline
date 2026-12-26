/* Ashline -- the patrol in 16 colors and CP437 characters: any ANSI terminal. */
#include "play.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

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

typedef struct { int w, h; const char *ch[4]; const char *col[4]; } Sprite;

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

static const char  PICK_CH[P_TYPES]   = { 'F', '+', 'R', 'C', 'E', 'N', 'S' };
static const uint8_t PICK_AT[P_TYPES] = { ATTR(YELLOW, GREEN), ATTR(WHITE, RED), ATTR(WHITE, MAGENTA), ATTR(WHITE, CYAN),
                                          ATTR(YELLOW, BLUE), ATTR(WHITE, BROWN), ATTR(LCYAN, BLUE) };
static const int CIVIL_FG[4] = { LBLUE, LGREEN, WHITE, GRAY };

void view_message(void)
{
    if (G.msgT > 0) {
        int len = (int)strlen(G.msg) + 2;
        int mx = (PF_W - len) / 2 + 1;
        scr_putc(mx, 3, ' ', G.msgAttr);
        scr_put(mx + 1, 3, G.msg, G.msgAttr);
        scr_putc(mx + len - 1, 3, ' ', G.msgAttr);
    }
}

/* ------------------------------------------------------------------ */
/*  Drawing                                                            */
/* ------------------------------------------------------------------ */
static void bar(int x, int y, int width, float frac, uint8_t on, uint8_t off)
{
    int i, n = (int)(frac * width + 0.5f);
    for (i = 0; i < width; i++) scr_putc(x + i, y, i < n ? 0xDB : 0xB0, i < n ? on : off);
}

void view_text_hud(void)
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
    scr_printf(HUD_X + 7, 12, G.nitro > 0 ? ATTR(YELLOW, BLACK) : val, "%3d km/h", show_kmh());
    scr_put(HUD_X, 13, "RIGS", lab);
    for (i = 0; i < 6; i++) scr_putc(HUD_X + 7 + i * 2, 13, i < G.lives ? 0xFE : ' ', ATTR(LCYAN, BLACK));

    scr_put(HUD_X, 15, "SPECIAL  [X]", lab);
    for (i = 0; i < SP_COUNT; i++) {
        int sel = i == G.sel;
        uint8_t a = sel ? ATTR(BLACK, CYAN) : G.ammo[i] ? ATTR(GRAY, BLACK) : ATTR(DGRAY, BLACK);
        snprintf(buf, sizeof buf, "%c%-9s %d ", sel ? 0x10 : ' ', special_name(i), G.ammo[i]);
        scr_put(HUD_X, 16 + i, buf, a);
    }

    snprintf(buf, sizeof buf, "SECTOR %d-%d", G.tier, G.sector);
    scr_put(HUD_X, 21, buf, ATTR(LCYAN, BLACK));
    scr_put(HUD_X, 22, sector_name(G.sector), ATTR(CYAN, BLACK));
    prog = sector_progress();
    bar(HUD_X, 23, 15, prog, G.bossPhase ? ATTR(LRED, BLACK) : ATTR(CYAN, BLACK), ATTR(DGRAY, BLACK));
    scr_putc(HUD_X + 16, 23, 0xEA, G.bossPhase ? ATTR(LRED, BLACK) : ATTR(DGRAY, BLACK));
    scr_put(HUD_X, 24, "P pause  Q quit", ATTR(DGRAY, BLACK));
}

void view_text_draw(void)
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
            else scr_putc(h->x + k, y, 0xFA, ATTR(WHITE, bg));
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
        fg = e->flash > 0 ? WHITE : e->stun > 0 && ((int)(G.clock * 10) & 1) ? DGRAY : e->type == E_CIVIL ? CIVIL_FG[e->color & 3] : -1;
        draw_sprite(&SPRITES[e->type], cell(e->x), cell(e->y), fg);
        if (e->type == E_JUGG && e->y >= 0) {           /* health bar under the boss */
            int maxhp = boss_hp(), k, n;
            n = e->hp * 9 / (maxhp > 0 ? maxhp : 1);
            for (k = 0; k < 9; k++)
                scr_putc(cell(e->x) + k, cell(e->y) + 4, 0xDF, ATTR(k < n ? LRED : DGRAY, (scr_attr(cell(e->x) + k, cell(e->y) + 4) >> 4) & 7));
        }
    }

    for (i = 0; i < MAX_SHOT; i++) {
        Shot *s = &G.shot[i];
        int sx, sy;
        uint8_t bg;
        if (!s->on) continue;
        sx = cell(s->x); sy = cell(s->y);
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
        life = b->big == 1 ? 0.8f : 0.45f;
        ph = (int)(b->t / life * 4); if (ph > 3) ph = 3;
        bx = (int)floorf(b->x); by = (int)floorf(sy_of_wy(b->wy));
        if (b->big == 1) {
            int dx, dy;
            for (dy = -1; dy <= 1; dy++) for (dx = -2; dx <= 2; dx++) {
                int p2 = ph + (abs(dx) + abs(dy) > 1 ? 1 : 0);
                if (p2 > 3 || bx + dx > PF_W) continue;
                scr_putc(bx + dx, by + dy, gl[p2], ATTR(col[p2], (scr_attr(bx + dx, by + dy) >> 4) & 7));
            }
        } else if (bx <= PF_W) scr_putc(bx, by, gl[ph], ATTR(col[ph], (scr_attr(bx, by) >> 4) & 7));
    }

    view_message();
    view_text_hud();
}
