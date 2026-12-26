#!/usr/bin/env python3
"""Ashline -- all the art: writes src/hd_data.c, src/hd.h, src/lo_data.c.

  python3 tools/make_art.py [--png DIR]          (--png: also save the sheets, to look at)

Needs numpy, Pillow and cjxl (libjxl-tools).  Everything is drawn by the
other files here: relief.py (the renderer), vehicles.py, ground.py,
dashboard.py, title.py.

HD: one sprite sheet for each size of character cell SyncTERM's screen modes
have, as a JPEG XL (for SyncTERMs that decode it) and a PPM (for the rest),
with a PBM mask for both: SyncTERM ignores a JXL's alpha.  PPM samples are
BT.709-encoded (SyncTERM decodes them so), the JXL is sRGB.

Half blocks (24-bit and 256 colors): the same vehicles averaged down to a
pixel per half cell, and the title picture at 80 x 48."""
import hashlib, pathlib, subprocess, sys, tempfile, zlib
from multiprocessing import Pool
import numpy as np
from PIL import Image
from relief import Relief, ROAD, fractal
import vehicles as V, ground as G, dashboard as D

ROOT = pathlib.Path(__file__).resolve().parent.parent
CELLS = [(8, 16), (9, 16), (8, 14), (8, 8)]; SHEET_W = 1024

def flat(rgb): return np.clip(rgb, 0, 255).astype(np.uint8), None
def size(a, m, sx, sy):
    """a finished picture at another cell size"""
    h, w = a.shape[:2]; W, H = max(1, round(w * sx)), max(1, round(h * sy))
    if (W, H) == (w, h): return a, m
    f = Image.LANCZOS if m is None else Image.BOX; out = np.asarray(Image.fromarray(a).resize((W, H), f)); return out, None if m is None else np.asarray(Image.fromarray(m.astype(np.uint8) * 255).resize((W, H), Image.BOX)) >= 128

def dither(w, h, dens, col):
    b = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16 + .04; y, x = np.mgrid[0:h, 0:w]; return np.full((h, w, 3), col, np.uint8), dens > b[y % 4, x % 4]

def sprites(sx, sy):
    """[(name, rgb, mask or None)], in a fixed order"""
    out = []
    def add(n, p): out.append((n, *p))
    def R(f, w, h, *a, rot=0, shadow=4, outline=.45, over=ROAD, seed=3, **k): r = Relief(w, h, sx, sy, rot=rot, seed=seed); f(r, w / 2, h / 2, *a, **k); return r.done(shadow=shadow, outline=outline, over=over)
    def O(f, w, h, *a, shadow=0, outline=.3, over=ROAD, seed=5, relief=1.): r = Relief(w, h, sx, sy, seed=seed); f(r, *a); return r.done(shadow=shadow, outline=outline, over=over, relief=relief)
    for n, a in (('PLAYER', 0), ('PLAYER_L', -9), ('PLAYER_R', 9)): add(n, R(V.player, 34, 58, rot=a))
    add('SCRAPPER', R(V.scrapper, 20, 42)); add('RAM', R(V.ram, 36, 60)); add('SPITTER', R(V.spitter, 36, 48)); add('HAULER', R(V.hauler, 38, 76))
    for k in range(4): add('CIVIL_%d' % k, R(V.civil, 30, 50, k))
    for f in (0, 1): add('WASP_%d' % f, R(V.wasp, 36, 32, f, shadow=0))
    add('JUGG', R(V.jugg, 94, 94, shadow=5)); add('JUGG_HURT', R(V.jugg, 94, 94, True, shadow=5))
    for n, f, w, h, a in [('SCRAPPER', V.scrapper, 44, 44, ()), ('RAM', V.ram, 66, 66, ()), ('SPITTER', V.spitter, 56, 56, ()), ('HAULER', V.hauler, 80, 80, ())] + [('CIVIL_%d' % k, V.civil, 54, 54, (k,)) for k in range(4)]:
        for t in (45, 90, 135, 180): add('SPIN_%s_%d' % (n, t), R(f, w if t != 180 else {'SCRAPPER': 20, 'RAM': 36, 'SPITTER': 36, 'HAULER': 38}.get(n, 30), h if t != 90 else {'SCRAPPER': 20, 'RAM': 36, 'SPITTER': 36, 'HAULER': 38}.get(n, 30), *a, rot=t))
    for k in range(2): add('WRECK_%d' % k, R(V.wreck, 44, 52, rot=(24, -40)[k], shadow=3))
    for f in range(8): add('BOOM_%d' % f, V.boom(64, 64, sx, sy, f, 8, 3))
    for f in range(8): add('BLAST_%d' % f, V.boom(88, 88, sx, sy, f, 8, 14))
    for f in range(5): add('POP_%d' % f, V.boom(28, 28, sx, sy, f, 5, 9))
    for f in range(5): add('SMOKE_%d' % f, V.puff(24, 24, sx, sy, f, 5, 4, (112, 108, 108)))
    for f in range(4): add('DUST_%d' % f, V.puff(20, 16, sx, sy, f, 4, 4, (196, 150, 98)))
    for f in range(4): add('SPLASH_%d' % f, V.puff(56, 52, sx, sy, f, 4, 7, (206, 232, 242)))
    for f in range(3): add('FIRE_%d' % f, V.boom(16, 20, sx, sy, 1 + (f & 1), 6, 30 + f))
    def flame(r, k): L = (17, 21, 15)[k]; r.poly([(2, 1), (8, 1), (5.6 + (k - 1) * .8, L)], 4, (255, 120, 30), bevel=2, glow=.8); r.poly([(3.2, 1), (6.8, 1), (5, L * .62)], 5, (255, 240, 170), bevel=1.4, glow=1.)
    for k in range(3): add('FLAME_%d' % k, O(lambda r: flame(r, k), 10, 22, outline=0))
    def muzzle(r):
        for a in range(6): t = a * 1.047 + .3; r.line(8, 9, 8 + 7 * np.cos(t), 9 + 7 * np.sin(t), 1.3, 4, (255, 190, 70), glow=.9)
        r.oval(8, 9, 3.4, 4, 6, (255, 250, 214), glow=1.)
    add('MUZZLE', O(muzzle, 16, 18, outline=0))
    def spark(r, k):
        for a in range(5): t = a * 1.257 + k; q = 3 + k * 2; r.line(7 + q * np.cos(t), 7 + q * np.sin(t), 7 + (q + 2) * np.cos(t), 7 + (q + 2) * np.sin(t), .7, 4, (255, 226 - k * 40, 130 - k * 40), glow=.9)
    for k in range(3): add('SPARK_%d' % k, O(lambda r: spark(r, k), 16, 16, outline=0))
    for n, w, h in (('tracer', 6, 16), ('orb', 12, 12), ('ball', 14, 14), ('rocket', 10, 20)): add(n.upper(), O(lambda r: G.shell(r, n), w, h, outline=0))
    for k, c in enumerate('F+RCENS'): add('CRATE_%d' % k, O(lambda r: G.crate(r, c), 28, 28, shadow=3, outline=.4, seed=2))
    add('CHUTE', O(G.chute, 40, 40)); add('CHUTE_SHADOW', dither(20, 16, np.clip(1.05 - np.hypot(*(np.mgrid[0:16, 0:20] - np.array([7.5, 9.5])[:, None, None]) / np.array([8, 10])[:, None, None]), 0, .5), (12, 12, 14)))
    add('MINE_0', O(lambda r: G.mine(r, 0), 20, 20, shadow=2)); add('MINE_1', O(lambda r: G.mine(r, 1), 20, 20, shadow=2)); add('CALTROPS', O(G.caltrops, 26, 16, shadow=1, outline=0))
    w = R(V.wasp, 36, 32, 0, shadow=0)[1]; h_, w_ = w.shape; yy, xx = np.mgrid[0:h_, 0:w_]; add('WASP_SHADOW', (np.full((h_, w_, 3), (12, 12, 14), np.uint8), w & ((xx + yy) % 2 == 0)))
    def ring(w, h, c, lo, hi, spikes=0, seed=2): y, x = np.mgrid[0:h, 0:w]; u, v = (x + .5) / w * 2 - 1, (y + .5) / h * 2 - 1; r = np.hypot(u, v) + (fractal(h, w, w / 5, seed) - .5) * spikes; k = np.clip(1 - np.abs(r - (lo + hi) / 2) / ((hi - lo) / 2), 0, 1); a, m = dither(w, h, k ** .7, c); a = a.copy(); a[k > .62] = (240, 252, 255); return a, m
    add('SHIELD', size(*ring(46, 70, (110, 206, 255), .82, .99), sx, sy)); add('EMP', size(*ring(96, 96, (120, 170, 255), .72, 1., .22), sx, sy))
    r = np.random.RandomState(6); q = fractal(40, 48, 14, 9); yy, xx = np.mgrid[0:40, 0:48]; add('SCORCH', size(*dither(48, 40, np.clip(1.15 - np.hypot((xx - 24) / 23, (yy - 20) / 19) + (q - .5) * .9, 0, .8), (18, 16, 17)), sx, sy))
    yy, xx = np.mgrid[0:16, 0:22]; add('SKID', size(*dither(22, 16, ((xx < 5) | (xx > 16)) * .55, (20, 19, 21)), sx, sy))
    add('CONE', size(*G.cone(), sx, sy))
    for n, w, h, f in G.SCENERY: add(n, O(f, w, h, shadow=6 if 'PINE' in n else 4, over=(34, 48, 36) if 'PINE' in n or n in ('LOG', 'BUSH', 'ROCK_2') else (120, 92, 62) if n in ('CACTUS_0', 'CACTUS_1', 'DEADTREE', 'ROCK_0', 'BONES') else ROAD))
    for k, n in enumerate(('DUSTBOWL', 'RUST CITY', 'SPILLWAY', 'BLACKPINE')): add('SIGN_%d' % k, size(*G.gantry(n), sx, sy))
    from PIL import ImageDraw, ImageFont
    for k, c in enumerate('0123456789+-'):                # floating points
        im = Image.new('L', (40, 52)); d = ImageDraw.Draw(im); d.text((20, 26), c, font=ImageFont.truetype(G.FONT, 48), fill=255, anchor='mm', stroke_width=5); full = np.asarray(im.resize((10, 13), Image.LANCZOS)); im = Image.new('L', (40, 52)); ImageDraw.Draw(im).text((20, 26), c, font=ImageFont.truetype(G.FONT, 48), fill=255, anchor='mm'); face = np.asarray(im.resize((10, 13), Image.LANCZOS)) / 255.
        add('NUM_%d' % k, size((np.array((14, 10, 8)) * (1 - face[..., None]) + np.array((255, 232, 120)) * face[..., None]).astype(np.uint8), full >= 110, sx, sy))
    add('BOSSBAR', size(*flat(D.bar([(0, (236, 40, 30)), (1, (255, 120, 50))], 80, 5)), sx, sy)); add('BOSSBAR_BG', size(*flat(np.full((5, 80, 3), (30, 20, 22))), sx, sy))
    add('WHITE', size(*flat(np.full((94, 94, 3), 255)), sx, sy))
    # the roads: their heights must be whole rows, their widths whole columns
    for t in range(4): add('GROUND_%d' % t, size(*flat(G.ground(t)), sx, sy))
    for t in range(4):
        a, m = G.road(t); a, m = size(np.clip(a, 0, 255).astype(np.uint8), m, sx, sy); add('ROAD_%d' % t, (a, m))
    for t in range(4): a, m = G.dash(t); add('DASH_%d' % t, size(np.clip(a, 0, 255).astype(np.uint8), m, sx, sy))
    a, m = G.barrier(); add('BARRIER', size(a, m, sx, sy))
    for n, a in D.sprites().items(): add('D_' + n, size(*flat(a), sx, sy))
    return out

def bt709(a):
    """an sRGB sample -> light -> a BT.709 sample"""
    v = np.arange(256) / 255.; l = np.where(v <= .04045, v / 12.92, ((v + .055) / 1.055) ** 2.4); t = np.where(l < .018, 4.5 * l, 1.099 * l ** .45 - .099); return np.clip(np.round(t * 255), 0, 255).astype(np.uint8)[a]
def cjxl(rgb, d):
    with tempfile.TemporaryDirectory() as td:
        p = pathlib.Path(td); Image.fromarray(rgb).save(p / 'a.png'); subprocess.run(['cjxl', str(p / 'a.png'), str(p / 'a.jxl'), '-d', str(d), '-e', '8', '--quiet'], check=True, capture_output=True); return (p / 'a.jxl').read_bytes()
def deflate(b): c = zlib.compressobj(9, zlib.DEFLATED, -15, 9); return c.compress(b) + c.flush()

def sheet(cell):
    cw, ch = cell; L = sprites(cw / 8, ch / 16); L = [(n, a, np.ones(a.shape[:2], bool) if m is None else m) for n, a, m in L]
    order = sorted(range(len(L)), key=lambda i: (-L[i][1].shape[0], -L[i][1].shape[1])); pos = {}; sky = np.zeros(SHEET_W, int)
    for i in order:                                    # each as low as it will go, over the skyline so far
        h, w = L[i][1].shape[:2]; top = np.lib.stride_tricks.sliding_window_view(sky, min(w + 1, SHEET_W)).max(1); x = int(np.argmin(top)); y = int(top[x]); pos[i] = (x, y); sky[x:x + w + 1] = y + h + 1
    bottom = int(sky.max())
    rgb = np.full((bottom, SHEET_W, 3), ROAD, np.uint8); mask = np.zeros((bottom, SHEET_W), bool)
    for i, (n, a, m) in enumerate(L): x, y = pos[i]; h, w = m.shape; rgb[y:y + h, x:x + w] = a; mask[y:y + h, x:x + w] = m
    ppm = b'P6\n%d %d\n255\n' % (SHEET_W, bottom) + bt709(rgb).tobytes(); pbm = b'P4\n%d %d\n' % (SHEET_W, bottom) + np.packbits(mask, 1).tobytes(); jxl = cjxl(rgb, .7)
    return dict(cell=cell, names=[n for n, _, _ in L], rect=[(pos[i][0], pos[i][1], L[i][1].shape[1], L[i][1].shape[0]) for i in range(len(L))], ppm=ppm, pbm=pbm, jxl=jxl, rgb=rgb, mask=mask)

def lo_sprite(f, w, h, *a):
    """w x h half-cell pixels, averaged from the full-size art; colors pushed a little"""
    r = Relief(w * 8, h * 8, seed=3); f(r, w * 4, h * 4, *a); rgb, m = r.done(outline=.2); k = m.reshape(h, 8, w, 8).mean((1, 3)); c = (rgb * m[..., None]).reshape(h, 8, w, 8, 3).sum((1, 3)) / np.maximum(1, m.reshape(h, 8, w, 8).sum((1, 3)))[..., None]
    g = c.mean(-1, keepdims=True); c = np.clip((g + (c - g) * 1.35) * 1.16 + 6, 0, 255).astype(int); return [[(c[y, x] if k[y, x] >= .34 else None) for x in range(w)] for y in range(h)]
LO = [('PLAYER', V.player, 3, 6, ()), ('SCRAPPER', V.scrapper, 1, 4, ()), ('RAM', V.ram, 3, 6, ()), ('SPITTER', V.spitter, 3, 5, ()), ('HAULER', V.hauler, 3, 8, ()), ('WASP', V.wasp, 3, 3, (0,)), ('CIVIL_0', V.civil, 3, 5, (0,)), ('CIVIL_1', V.civil, 3, 5, (1,)), ('CIVIL_2', V.civil, 3, 5, (2,)), ('CIVIL_3', V.civil, 3, 5, (3,)), ('JUGG', V.jugg, 9, 10, ())]

def cstr(b):
    """bytes as a C string, short: octal only where it must be"""
    out = []
    for i in range(0, len(b), 96):
        r = b[i:i + 96]; t = []
        for k, c in enumerate(r):
            digit = k + 1 < len(r) and 48 <= r[k + 1] <= 57
            t.append(chr(c) if 32 <= c < 127 and c not in (34, 92, 63) else '\\%03o' % c if digit else '\\%o' % c)
        out.append('"' + ''.join(t) + '"')
    return '\n'.join(out)
def main():
    from title import painting
    with Pool() as p: t = p.apply_async(painting); t2 = p.apply_async(painting, (False,)); S = p.map(sheet, CELLS); im = np.asarray(t.get()); bare = np.asarray(t2.get())      # half blocks: the door letters the name itself
    names = S[0]['names']; out = ['/* Ashline -- the HD art.  Generated by tools/make_art.py: do not edit. */', '#include "hd.h"', '']; table = []; ptable = []
    for s in S:
        assert s['names'] == names; k = '%dX%d' % s['cell']; tag = lambda b: hashlib.sha256(b).hexdigest()[:10]; z = deflate(s['ppm'])
        out.append('static const HdRect RECT%s[HD_COUNT] = {\n%s\n};' % (k, ',\n'.join('    { %d, %d, %d, %d }' % r for r in s['rect'])))
        for n, v in (('PPMZ', z), ('PBM', s['pbm']), ('JXL', s['jxl'])): out.append('static const unsigned char %s%s[] =\n%s;' % (n, k, cstr(v)))
        table.append('    { %d, %d, RECT%s, "ashline-%s.ppm", "ashline-%s.pbm", "ashline-%s.jxl", PPMZ%s, PBM%s, JXL%s, %d, %d, %d, %d }' % (*s['cell'], k, tag(s['ppm']), tag(s['pbm']), tag(s['jxl']), k, k, k, len(z), len(s['ppm']), len(s['pbm']), len(s['jxl'])))
        w, h = 80 * s['cell'][0], 24 * s['cell'][1]; pic = np.asarray(Image.fromarray(im).resize((w, h), Image.LANCZOS)); j = cjxl(pic, 1.2); ppm = b'P6\n%d %d\n255\n' % (w, h) + bt709(pic).tobytes(); z = deflate(ppm)
        out.append('static const unsigned char TPPMZ%s[] =\n%s;\nstatic const unsigned char TJXL%s[] =\n%s;' % (k, cstr(z), k, cstr(j))); ptable.append('    { "ashline-title-%s.ppm", "ashline-title-%s.jxl", TPPMZ%s, TJXL%s, %d, %d, %d }' % (tag(ppm), tag(j), k, k, len(z), len(ppm), len(j)))
        print('%s: %d sprites, sheet %dx%d, PPM %d (packed %d), PBM %d, JXL %d; title JXL %d' % (k, len(names), SHEET_W, s['rgb'].shape[0], len(s['ppm']), table and len(deflate(s['ppm'])), len(s['pbm']), len(s['jxl']), len(j)))
        if '--png' in sys.argv: d = pathlib.Path(sys.argv[sys.argv.index('--png') + 1]); v = s['rgb'].copy(); v[~s['mask']] = (90, 0, 90); Image.fromarray(v).save(d / ('sheet%s.png' % k))
    out += ['const HdSheet g_hd_sheets[HD_SHEETS] = {', ',\n'.join(table), '};', 'const HdPicture g_hd_title[HD_SHEETS] = {', ',\n'.join(ptable), '};', 'const HdSheet *g_hds = &g_hd_sheets[0];', '']
    (ROOT / 'src/hd_data.c').write_text('\n'.join(out))
    dash = {n: getattr(D, n) for n in ('SCORE_AT', 'BEST_AT', 'CHAIN_AT', 'CHAINBAR_AT', 'SPEED_AT', 'LIFE_AT', 'SLOT_AT', 'COUNT_AT', 'NAME_AT', 'TIER_AT', 'PROG_AT', 'SKULL_AT')}
    h = ['/* Ashline -- the HD art (src/hd_data.c).  Generated by tools/make_art.py: do not edit. */', '#ifndef ASH_HD_H', '#define ASH_HD_H', '', 'typedef struct { short x, y, w, h; } HdRect;', '', 'enum {'] + ['    HD_%s,' % n for n in names] + ['    HD_COUNT', '};', '',
         '/* tiles: rows until they repeat; the shoulder beside the road, in 1/8 columns */', '#define HD_GROUND_ROWS %d' % (G.GROUND_H // 16), '#define HD_ROAD_ROWS %d' % (G.ROAD_H // 16), '#define HD_SHOULDER %d' % G.SHOULDER, '',
         '/* the dashboard: where things go, in pixels of an 8x16 screen */'] + ['#define DASH_%s_X %d\n#define DASH_%s_Y %d' % (n[:-3], x, n[:-3], y) for n, (x, y) in dash.items()] + ['#define DASH_BAR_X %d' % D.BAR_X, '#define DASH_BAR_W %d' % D.BAR_W, '#define DASH_BARS_Y { %s }' % ', '.join(map(str, D.BARS_Y)), '#define DASH_SLOT_STEP %d' % D.SLOT_STEP, '#define DASH_PROG_W %d' % D.PROG_W, '',
         '/* one sheet for each size of SyncTERM character cell */', 'typedef struct {', '    int cw, ch;                                    /* the cell in pixels */', '    const HdRect *rect;                            /* [HD_COUNT] */', '    const char *ppm_file, *pbm_file, *jxl_file;    /* the names in the cache */', '    const unsigned char *ppmz, *pbm, *jxl;         /* ppmz: deflated */', '    unsigned ppmz_size, ppm_size, pbm_size, jxl_size;', '} HdSheet;',
         'typedef struct { const char *ppm_file, *jxl_file; const unsigned char *ppmz, *jxl; unsigned ppmz_size, ppm_size, jxl_size; } HdPicture;', '#define HD_SHEETS %d' % len(CELLS), 'extern const HdSheet g_hd_sheets[HD_SHEETS];', 'extern const HdPicture g_hd_title[HD_SHEETS];          /* 80 x 24 cells, for each */', 'extern const HdSheet *g_hds;                           /* the one in use (caps.c) */', '',
         '/* half blocks (src/lo_data.c): w x h pixels, 0 = transparent, else 0x1RRGGBB */', 'typedef struct { int w, h; const unsigned *px; } LoSprite;', 'enum {'] + ['    LO_%s,' % n for n, *_ in LO] + ['    LO_COUNT', '};', 'extern const LoSprite g_lo[LO_COUNT];', 'extern const unsigned char g_lo_title[48][80][3];', '', '#endif', '']
    (ROOT / 'src/hd.h').write_text('\n'.join(h)); l = ['/* Ashline -- half-block art.  Generated by tools/make_art.py: do not edit. */', '#include "hd.h"', '']
    for n, f, w, hh, a in LO: g = lo_sprite(f, w, hh, *a); l.append('static const unsigned %s[] = { %s };' % (n, ', '.join('0' if c is None else '0x1%02x%02x%02x' % tuple(c) for row in g for c in row)))
    l.append('const LoSprite g_lo[LO_COUNT] = { %s };' % ', '.join('{ %d, %d, %s }' % (w, hh, n) for n, f, w, hh, a in LO)); small = np.asarray(Image.fromarray(bare).resize((80, 48), Image.LANCZOS)); l.append('const unsigned char g_lo_title[48][80][3] = {\n%s\n};\n' % ',\n'.join('{' + ','.join('{%d,%d,%d}' % tuple(c) for c in row) + '}' for row in small)); (ROOT / 'src/lo_data.c').write_text('\n'.join(l))
if __name__ == '__main__': main()
