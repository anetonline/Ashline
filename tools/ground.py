"""Ashline -- the four roads: ground, road surface, what stands beside them,
and what lies on them.  Used by tools/make_art.py."""
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from relief import Relief, fractal, value_noise, blur, ROAD

DESERT, CITY, BRIDGE, PINES = range(4)
GROUND_W, GROUND_H = 232, 192                         # half the field, and mirrored; 12 rows
SHOULDER, ROAD_W, ROAD_H = 16, 288, 128               # 16 of shoulder each side; 8 rows
ASPHALT = [(88, 78, 70), (64, 64, 70), (92, 96, 102), (44, 48, 58)]
NIGHT = [1., .92, 1., .62]

def lit(h, k=1.):
    """shade a height map from the upper left; wraps at the edges"""
    return 1 + np.clip(((h - np.roll(h, 1, 1)) + (h - np.roll(h, 1, 0))) * k, -.55, .6)
def mix(a, b, t): return a * (1 - t[..., None]) + np.asarray(b, float) * t[..., None]
def scaled(im, w, h): return np.asarray(Image.fromarray(np.clip(im, 0, 255).astype(np.uint8)).resize((w, h), Image.LANCZOS))

def ground(terr):
    """GROUND_W x GROUND_H, repeating up and down"""
    H, W = GROUND_H, GROUND_W; big = fractal(H, W, 64, 11 + terr, 4); mid = fractal(H, W, 18, 41 + terr, 4); fine = np.random.RandomState(terr).rand(H, W)
    y, x = np.mgrid[0:H, 0:W]
    if terr == DESERT:                                 # wind-rippled sand and scorched flats
        rip = np.sin((y * 6 * 2 * np.pi / H * 4 + np.sin(x * 2 * np.pi / 58) * 2.2 + (big - .5) * 16)) * .5 + .5
        h = rip * 1.1 * np.clip(big * 2.4 - .7, 0, 1) + mid * 3 + fine * .28; c = mix(mix(np.full((H, W, 3), (166., 112, 62)), (196, 146, 88), np.clip(big * 2.4 - .8, 0, 1)), (112, 72, 46), np.clip(mid * 3 - 1.9, 0, 1))
        c *= lit(h, .22)[..., None]; r = np.random.RandomState(5)
        for _ in range(70): px, py = r.randint(W), r.randint(H); c[py, px] = (92, 64, 44); c[(py + 1) % H, (px + 1) % W] *= .72
        return c
    if terr == BRIDGE:                                 # dark flood water
        a = fractal(H, W, 26, 7, 4); b = np.abs(fractal(H, W, 30, 21, 3) - .5) * 2; crest = np.clip(1 - b * 9, 0, 1) * np.clip(a * 3 - 1.1, 0, 1)
        c = mix(mix(np.full((H, W, 3), (18., 46, 78)), (30, 84, 116), np.clip(a * 2.6 - .8, 0, 1)), (150, 196, 210), crest * .75); return c * lit(a * 8 + b * 2, .16)[..., None]
    if terr == PINES:                                  # needles, moss, old snow of ash
        h = mid * 3 + fine * .8; c = mix(mix(np.full((H, W, 3), (24., 36, 28)), (34, 54, 34), np.clip(big * 2.6 - .8, 0, 1)), (58, 58, 62), np.clip(mid * 4 - 2.7, 0, 1) * .8); return c * lit(h, .24)[..., None]
    c = np.full((H, W, 3), (52., 52, 58)) * (.8 + mid[..., None] * .4); r = np.random.RandomState(12)   # roofs of a dead city
    z = np.zeros((H, W)); y0 = 0
    for bh in (52, 38, 58, 44):
        x0 = 0; widths = [r.randint(38, 64) for _ in range(4)] + [80]
        for bw in widths:
            if x0 >= W: break
            xx, yy = slice(x0 + 2, min(W, x0 + bw - 2)), slice(y0 + 2, y0 + bh - 2); base = np.array([(92, 82, 76), (74, 78, 88), (104, 76, 62), (84, 86, 80), (70, 66, 72)][r.randint(5)], float); hh = 5 + r.randint(5)
            if xx.stop - xx.start < 12: break
            z[yy, xx] = hh; c[yy, xx] = base * (.8 + mid[yy, xx][..., None] * .45)
            z[y0 + 5:y0 + bh - 5, x0 + 5:min(W, x0 + bw - 5)] = hh - 1.6
            for _ in range(r.randint(1, 4)):           # vents, skylights, holes
                qx, qy, q = r.randint(x0 + 7, max(x0 + 8, min(W, x0 + bw) - 15)), r.randint(y0 + 7, y0 + bh - 16), r.randint(5, 10); k = r.randint(4); s = (slice(qy, qy + q), slice(qx, min(W, qx + q + 2)))
                if k == 0: z[s] = hh + 2.4; c[s] = (128, 130, 134)
                elif k == 1: z[s] = hh; c[s] = (226, 176, 82) if r.rand() < .45 else (40, 58, 74)
                elif k == 2: z[s] = hh - 5; c[s] = (22, 20, 24)
                else: z[s] = hh + 1.2; c[s] = (116, 60, 44)
            x0 += bw
        y0 += bh
    sh = np.zeros((H, W))
    for k in range(1, 7): sh = np.maximum(sh, np.clip((np.roll(np.roll(z, k, 0), k, 1) - z - k * .9) / 2, 0, 1))
    return c * (lit(z, .16) * (1 - .55 * sh))[..., None]

def road(terr):
    """ROAD_W x ROAD_H: the surface and both its edges -> rgb, mask"""
    H, W = ROAD_H, ROAD_W; base = np.array(ASPHALT[terr], float); n = fractal(H, W, 40, 3 + terr, 5); fine = np.random.RandomState(9 + terr).rand(H, W); y, x = np.mgrid[0:H, 0:W]
    c = base * (.86 + n[..., None] * .24 + (fine[..., None] - .5) * .14); r = np.random.RandomState(20 + terr); im = Image.fromarray(np.clip(c, 0, 255).astype(np.uint8)); d = ImageDraw.Draw(im)
    for q in range(5 if terr != BRIDGE else 0):        # patched asphalt, and cracks
        px, py = r.choice([r.randint(24, 100), r.randint(188, 250)]), r.randint(4, H - 34); w, h = r.randint(14, 30), r.randint(12, 26); d.rectangle([px, py, px + w, py + h], fill=tuple(int(v * .84) for v in base)); d.line([px, py, px + w, py], fill=tuple(int(v * 1.12) for v in base))
    for q in range(6):
        px, py = r.choice([r.randint(22, 120), r.randint(168, 262)]), r.randint(0, H - 40); pts = [(px, py)]
        for _ in range(7): px += r.randint(-7, 8); py += r.randint(2, 7); pts.append((px, py))
        d.line(pts, fill=tuple(int(v * .52) for v in base), width=1); d.line([(a + 1, b) for a, b in pts], fill=tuple(int(v * 1.14) for v in base), width=1)
    c = np.asarray(im).astype(float)
    if terr == BRIDGE:                                 # concrete slabs: a joint every two rows
        for q in (0, 32, 64, 96): c[q:q + 2] *= .58; c[q + 2] *= 1.12
        c *= (1 - .16 * np.clip(fractal(H, W, 30, 77, 3) * 4 - 2.2, 0, 1))[..., None]
    for px in (50, 82, 206, 238): c *= (1 - .10 * np.exp(-((x - px) / 7.) ** 2))[..., None]        # where the wheels go
    mask = np.ones((H, W), bool); e = np.minimum(x, W - 1 - x) - SHOULDER                         # 0 at the road's edge, + inside
    side = np.where(x < W / 2, 1, -1)
    if terr == DESERT:                                 # sand blown over a broken edge, a worn white line
        rag = (fractal(H, W, 16, 60, 3) - .5) * 15; mask = e > -5 + rag * .6; dust = np.clip((9 + rag - e) / 11, 0, 1); c = mix(c, (170, 118, 68), dust * .92); line = (np.abs(e - 5) < 1.4) & (n + fine * .3 > .52); c[line] = c[line] * .35 + np.array((214, 200, 172)) * .65
    elif terr == CITY:                                 # gutter, curb, and slabs of sidewalk under it
        c = mix(c, (30, 30, 34), ((e >= 0) & (e < 4)) * .55); s = e < 0; slab = np.array((128, 126, 122.)) * (.84 + n[..., None] * .3) * np.where((y % 32 < 1) | (e == -15), .66, 1.)[..., None]; c[s] = slab[s]; cb = (e < 0) & (e >= -4); stripe = (y // 32) % 2 == 0
        c[cb] = np.where(stripe[..., None], (206, 170, 58), (66, 64, 66))[cb]; c[(e == -4)] *= .7; c[(e == -1)] *= np.where(x < W / 2, .7, 1.15)[(e == -1)][:, None]
    elif terr == BRIDGE:                               # curb, posts and the rail
        mask = e >= -10; c = mix(c, (226, 226, 220), (np.abs(e - 5) < 1.3) * .7); s = e < 0; c[s] = np.array((108, 112, 116.)) * (.86 + n[s][:, None] * .26); rl = (e <= -4) & (e >= -7); c[rl] = (176, 182, 188); c[e == -4] = (222, 228, 232) ; c[e == -7] = (84, 88, 94); post = (y % 16 < 4) & (e <= -2) & (e >= -10); c[post] = (150, 156, 162); c[(y % 16 == 0) & (e <= -2)] = (206, 212, 216); c[(y % 16 == 4) & (e <= -2)] *= .55
    else:                                              # moss creeping in, reflectors, a pale line
        rag = (fractal(H, W, 14, 90, 3) - .5) * 14; mask = e > -4 + rag * .7; c = mix(c, (34, 50, 36), np.clip((5 + rag - e) / 8, 0, 1) * .9); c = mix(c, (150, 152, 150), ((np.abs(e - 6) < 1.2) & (n + fine * .3 > .5)) * .6)
        for q in (0,):
            ref = (y >= 60) & (y < 65) & (np.abs(e - 1) < 2); c[ref] = (255, 86, 60); c[(y >= 61) & (y < 63) & (np.abs(e - 1) < 1)] = (255, 220, 190)
    return c, mask

def dash(terr):
    """one painted lane dash, 4 x 128: half on, half off"""
    y, x = np.mgrid[0:128, 0:4]; n = fractal(128, 4, 5, 8 + terr, 2); on = (y >= 64) & (n > .24); c = np.array([(214, 190, 120), (206, 200, 186), (228, 226, 214), (146, 150, 146)][terr], float) * (.82 + n[..., None] * .3); return c, on

def barrier():
    """the concrete median, 24 x 128"""
    r = Relief(24, 128, seed=4); r.box(3, -4, 21, 132, 5, (150, 148, 144), r=1, bevel=2.4, spec=.15, wear=.15); r.box(8.6, -4, 15.4, 132, 11, (176, 174, 168), r=1, bevel=2.4, spec=.2)
    for y in range(0, 128, 32): r.paint(r.d_box(8.6, y, 15.4, y + 16, .1), (222, 172, 40), .9); r.paint(r.d_box(3, y, 21, y + 1, .1), (60, 58, 58), .8)
    return r.done()

# ------------------------------------------------------------------ beside the road
def cactus(r, k):
    g = (76, 134, 66); r.oval(18, 20, 6.4, 6.4, 13, g, bevel=6, spec=.2); arms = [(5, 13), (31, 17), (22, 6)] if k else [(6, 24), (30, 13)]
    for x, y in arms: r.line(18, 20, x, y, 3.2, 9, g, spec=.2); r.oval(x, y, 4, 4, 13, (92, 152, 76), bevel=3.4, spec=.2)
    for a in np.arange(0, 6.28, .52): r.paint(r.d_line(18 + 2 * np.cos(a), 20 + 2 * np.sin(a), 18 + 6 * np.cos(a), 20 + 6 * np.sin(a), .3), (48, 92, 46), .8)
    r.oval(18, 20, 1.6, 1.6, 15, (232, 110, 120), bevel=1)
def rock(r, k):
    c = [(142, 104, 76), (96, 98, 104), (70, 74, 78)][k]; pts = [(6, 18), (11, 8), (20, 6), (28, 11), (30, 21), (24, 29), (13, 29)]; r.poly(pts, 9, c, bevel=6, spec=.12); r.poly([(12, 15), (18, 9), (25, 13), (24, 21), (15, 22)], 12, tuple(min(255, v + 16) for v in c), bevel=4, spec=.12); r.oval(31, 29, 3.4, 3, 4, c, bevel=2)
    r.z += r.grain * 5 * r.a
def deadtree(r, k):
    b = (92, 68, 52)
    for a, l in ((.4, 15), (1.6, 13), (2.7, 16), (3.9, 14), (5.1, 15)):
        a += k * .5; x, y = 18 + l * np.cos(a), 18 + l * np.sin(a); r.line(18, 18, x, y, 1.1, 8, b, spec=.1); mx, my = 18 + l * .6 * np.cos(a), 18 + l * .6 * np.sin(a); r.line(mx, my, mx + 6 * np.cos(a + .8), my + 6 * np.sin(a + .8), .7, 7, b, spec=.1)
    r.oval(18, 18, 2.8, 2.8, 10, (110, 84, 64), bevel=2)
def bones(r):
    w = (226, 212, 184); r.oval(13, 12, 5, 6.4, 5, w, bevel=3, spec=.25); r.paint(r.d_oval(11, 11, 1.3, 1.6), (50, 36, 28)); r.paint(r.d_oval(15.4, 11, 1.3, 1.6), (50, 36, 28)); r.line(8, 9, 3, 4, 1, 4, w); r.line(18, 9, 23, 4, 1, 4, w)
    r.line(14, 19, 20, 33, 1.1, 3, w)
    for k in range(4): r.line(12 + k * 1.5 - 3, 22 + k * 3, 21 + k * 1.5, 21 + k * 3, .8, 3, w)
def tires(r):
    for x, y in ((11, 22), (24, 24), (17, 13)): r.oval(x, y, 6.6, 6.6, 7, (40, 40, 44), bevel=3, spec=.12); r.oval(x, y, 2.6, 2.6, 2, (16, 15, 16), bevel=.6, force=True)
def lamp(r):
    r.line(20, 30, 20, 12, 1.4, 12, (118, 122, 126), spec=.7); r.oval(20, 30, 3, 3, 4, (92, 94, 98), bevel=1.4); r.box(14.6, 7, 25.4, 13, 13, (94, 98, 104), r=1.6, bevel=1.4, spec=.6); r.box(16.4, 8.6, 23.6, 11.4, 14, (255, 226, 150), r=1, bevel=.6, glow=.8)
def dumpster(r):
    r.box(5, 9, 31, 26, 8, (52, 104, 84), r=1.4, bevel=1.6, spec=.3, wear=.6); r.box(6.6, 10.4, 17.4, 24.4, 10, (66, 124, 100), r=1, bevel=1, spec=.35, wear=.3); r.box(18.6, 10.4, 29.4, 24.4, 5, (28, 30, 32), r=1, bevel=.6, force=True)
    for x, y in ((21, 15), (26, 19), (23, 21)): r.oval(x, y, 3, 2.4, 7.4, (54, 52, 60), bevel=1.6, spec=.6)
def barrel(r):
    for x, y, c in ((12, 14, (176, 62, 36)), (23, 19, (190, 74, 40)), (13, 26, (86, 92, 98))): r.oval(x, y, 5.6, 5.6, 9, c, bevel=1.2, spec=.5, wear=.4); r.oval(x, y, 4, 4, 8.4, tuple(int(v * .7) for v in c), bevel=.6, force=True)
    r.oval(12, 14, 2.6, 2.6, 9.4, (255, 176, 50), bevel=1.4, glow=.7, force=True)
def buoy(r):
    r.oval(18, 18, 9, 9, 2, (120, 170, 190), bevel=2, spec=.1); r.oval(18, 18, 7, 7, 6, (206, 62, 40), bevel=3, spec=.6); r.oval(18, 18, 3.4, 3.4, 10, (238, 236, 226), bevel=1.6, spec=.6); r.oval(18, 18, 1.5, 1.5, 12, (255, 220, 90), bevel=.8, glow=.7)
def flotsam(r):
    for x0, y0, x1, y1 in ((5, 12, 30, 19), (8, 24, 27, 26), (14, 5, 22, 32)): r.line(x0, y0, x1, y1, 1.7, 3, (116, 90, 64), spec=.15)
    r.box(19, 20, 29, 30, 5, (150, 112, 66), r=1, bevel=1.2)
def pine(r, k):
    import math
    rr = np.random.RandomState(40 + k); size = [21, 18, 22][k]; g0 = np.array([(26, 66, 42), (34, 76, 40), (22, 58, 48)][k])
    for ring in range(5):
        rad = size * (1 - ring * .19); n = 13 - ring
        for i in range(n):
            a = i * 2 * math.pi / n + rr.rand() * .4 + ring; q = rad * (.82 + rr.rand() * .3); x, y = 24 + q * math.cos(a), 24 + q * math.sin(a); w = rad * .26
            r.poly([(24 + w * math.sin(a), 24 - w * math.cos(a)), (x, y), (24 - w * math.sin(a), 24 + w * math.cos(a))], 6 + ring * 4.4, tuple(np.clip(g0 * (.72 + ring * .16 + rr.rand() * .14), 0, 255)), bevel=3.4, rise=3.6, spec=.06)
    r.oval(24, 24, 1.6, 1.6, 28, tuple(np.clip(g0 * 1.7, 0, 255)), bevel=1.4)
def log(r):
    r.line(6, 25, 30, 11, 3.6, 6, (88, 62, 44), spec=.1); r.oval(30.5, 10.8, 3.4, 3.4, 6.4, (166, 130, 90), bevel=.6); r.oval(30.5, 10.8, 1.6, 1.6, 6.6, (120, 88, 58), bevel=.3); r.line(16, 19, 13, 11, 1.1, 6, (88, 62, 44)); r.oval(12, 22, 3, 2.4, 8, (64, 100, 54), bevel=2)
def bush(r):
    for x, y, q in ((12, 16, 7), (22, 13, 7.4), (18, 23, 8), (27, 22, 5.6)): r.oval(x, y, q, q, 7, (34, 70, 40), bevel=5, spec=.08)
    r.z += r.fine * 1.6 * r.a
    for x, y in ((10, 14), (24, 12), (19, 25), (27, 20)): r.oval(x, y, 1, 1, 9, (190, 54, 50), bevel=.6)

SCENERY = [('CACTUS_0', 36, 36, lambda r: cactus(r, 0)), ('CACTUS_1', 36, 36, lambda r: cactus(r, 1)), ('DEADTREE', 36, 36, lambda r: deadtree(r, 0)), ('ROCK_0', 36, 36, lambda r: rock(r, 0)), ('BONES', 28, 38, bones), ('TIRES', 34, 34, tires),
           ('LAMP', 40, 36, lamp), ('DUMPSTER', 36, 34, dumpster), ('BARRELS', 34, 36, barrel), ('ROCK_1', 36, 36, lambda r: rock(r, 1)),
           ('BUOY', 36, 36, buoy), ('FLOTSAM', 36, 36, flotsam),
           ('PINE_0', 48, 48, lambda r: pine(r, 0)), ('PINE_1', 48, 48, lambda r: pine(r, 1)), ('PINE_2', 48, 48, lambda r: pine(r, 2)), ('LOG', 38, 34, log), ('BUSH', 36, 34, bush), ('ROCK_2', 36, 36, lambda r: rock(r, 2))]

# ------------------------------------------------------------------ on the road
GLYPH = {'F': (70, 180, 74), '+': (222, 58, 52), 'R': (196, 70, 190), 'C': (54, 172, 180), 'E': (70, 100, 230), 'N': (226, 140, 44), 'S': (60, 120, 220)}
def crate(r, kind):
    """an airdrop, 24 x 24, its contents painted on the lid"""
    c = GLYPH[kind]; w = (250, 246, 232); r.box(1.5, 1.5, 22.5, 22.5, 7, (120, 90, 58), r=1.6, bevel=1.6, spec=.25); r.box(3.6, 3.6, 20.4, 20.4, 8, c, r=1.2, bevel=1, spec=.5)
    for x in (3, 21):
        for y in (3, 21): r.oval(x, y, 1.3, 1.3, 9, (220, 214, 200), bevel=.8, spec=.9)
    P = lambda pts: r.poly(pts, 9.4, w, bevel=.6, spec=.3)
    if kind == 'F': r.box(7, 6, 14.6, 18, 9.4, w, r=.8, bevel=.6); r.paint(r.d_box(8.6, 7.6, 13, 11, .3), c); r.line(15.6, 9, 17.4, 11, .8, 9.4, w); r.line(17.4, 11, 17.4, 16, .8, 9.4, w); r.line(17.4, 16, 15, 16.4, .7, 9.4, w)
    elif kind == '+': r.box(10, 5.6, 14, 18.4, 9.4, w, r=.5, bevel=.5); r.box(5.6, 10, 18.4, 14, 9.4, w, r=.5, bevel=.5)
    elif kind == 'R': P([(12, 4.8), (14.4, 9), (14.4, 15), (17, 18.6), (12, 17), (7, 18.6), (9.6, 15), (9.6, 9)])
    elif kind == 'C':
        for a in range(3): t = a * 2.094 - 1.57; r.line(12, 12.6, 12 + 7 * np.cos(t), 12.6 + 7 * np.sin(t), 1.2, 9.6, w)
        r.oval(12, 12.6, 2, 2, 10, w, bevel=1)
    elif kind in 'EN':
        if kind == 'E': P([(13.6, 4.6), (7, 13), (11.4, 13), (10, 19.4), (17, 10.6), (12.6, 10.6)])
        else: P([(12, 4.4), (15.4, 10), (17, 13.6), (15.4, 17.6), (12, 19), (8.6, 17.6), (7, 13.6), (9.6, 10.6), (10.6, 12)]); r.oval(12, 15.4, 1.8, 2.4, 10, c, bevel=.4)
    elif kind == 'S': P([(12, 4.8), (18, 7), (17.4, 13), (12, 19.4), (6.6, 13), (6, 7)]); r.paint(r.d_poly([(12, 7.4), (15.6, 8.6), (15, 12.6), (12, 16)]), c, .8)
def chute(r):
    for i in range(8):
        a0, a1 = i * np.pi / 4, (i + 1) * np.pi / 4; r.poly([(20, 20), (20 + 19 * np.cos(a0), 20 + 19 * np.sin(a0)), (20 + 17.6 * np.cos((a0 + a1) / 2), 20 + 17.6 * np.sin((a0 + a1) / 2)), (20 + 19 * np.cos(a1), 20 + 19 * np.sin(a1))], 9, (232, 230, 222) if i % 2 else (226, 96, 44), bevel=5, spec=.2, dome=3)
    r.oval(20, 20, 2.4, 2.4, 13, (90, 84, 80), bevel=1)
def mine(r, on):
    for a in range(8): t = a * np.pi / 4; r.line(9, 9, 9 + 7.4 * np.cos(t), 9 + 7.4 * np.sin(t), .9, 4, (120, 122, 128), spec=.8)
    r.oval(9, 9, 5.6, 5.6, 7, (58, 58, 66), bevel=3, spec=.7); r.oval(9, 9, 2.2, 2.2, 9, (255, 60, 40) if on else (110, 26, 22), bevel=1, glow=.9 if on else 0)
def caltrops(r):
    rr = np.random.RandomState(2)
    for i in range(9):
        x, y, a = 4 + (i % 5) * 4.6 + rr.rand() * 2, 4 + (i // 5) * 7 + rr.rand() * 2, rr.rand() * 3
        for k in range(3): t = a + k * 2.094; r.line(x, y, x + 3 * np.cos(t), y + 3 * np.sin(t), .6, 4, (206, 212, 218), spec=1.)
def shell(r, kind):
    if kind == 'tracer': r.line(3, 3, 3, 13, 1.3, 4, (255, 226, 120), glow=.9); r.line(3, 2.6, 3, 7, .8, 5, (255, 255, 236), glow=1.)
    if kind == 'orb': r.oval(6, 6, 5, 5, 6, (214, 60, 236), bevel=4, glow=.6); r.oval(5.4, 5.4, 2.2, 2.2, 8, (255, 226, 255), bevel=1, glow=.9)
    if kind == 'ball': r.oval(7, 7, 6, 6, 7, (236, 66, 34), bevel=5, glow=.6); r.oval(6.4, 6.4, 2.8, 2.8, 9, (255, 236, 150), bevel=1.4, glow=.9)
    if kind == 'rocket': r.poly([(5, 1), (7.4, 6), (7.4, 14), (9.4, 18), (5, 16.4), (.6, 18), (2.6, 14), (2.6, 6)], 5, (206, 208, 204), bevel=2, spec=.8); r.poly([(5, 1), (7.2, 5.6), (2.8, 5.6)], 6, (210, 56, 40), bevel=1.4)

FONT = '/usr/share/fonts/truetype/dejavu/DejaVuSansCondensed-Bold.ttf'
def gantry(name):
    """an overhead road sign, 288 x 44"""
    r = Relief(288, 44, seed=6); r.box(0, 14, 288, 20, 9, (112, 116, 120), r=.6, bevel=1.6, spec=.6, wear=.5); r.box(0, 26, 288, 32, 9, (112, 116, 120), r=.6, bevel=1.6, spec=.6, wear=.5)
    for x in range(4, 286, 12): r.line(x, 17, x + 9, 29, .9, 8, (92, 96, 100), spec=.5)
    r.box(66, 3, 222, 41, 13, (28, 86, 60), r=3, bevel=1.4, spec=.35, wear=.18); rgb, m = r.done(shadow=5)
    im = Image.fromarray(rgb); d = ImageDraw.Draw(im); d.rounded_rectangle([69, 6, 218, 37], 2, outline=(226, 232, 224)); small, big = ImageFont.truetype(FONT, 9), ImageFont.truetype(FONT, 17)
    d.text((144, 13), 'ASHLINE  -  ENTERING', font=small, fill=(214, 224, 214), anchor='mm'); d.text((144, 26), name, font=big, fill=(250, 250, 240), anchor='mm'); return np.asarray(im), m

def cone():
    """headlights in the dark: a dither, denser near the rig, 120 x 150"""
    H, W = 150, 120; y, x = np.mgrid[0:H, 0:W]; d = (H - y) / H; m = np.zeros((H, W))
    for cx in (51, 69): m = np.maximum(m, np.clip(1 - np.abs(x - cx) / (5 + (1 - y / H) * 40), 0, 1) * (1 - d) ** .8)
    b = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16 + .04; return np.full((H, W, 3), (128, 122, 100), np.uint8), m * .5 > b[y % 4, x % 4]
