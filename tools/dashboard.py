"""Ashline -- the dashboard beside the road, 176 x 384.  Used by tools/make_art.py."""
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from relief import Relief, fractal, blur
from ground import FONT, crate

W, H = 176, 384
SCORE_AT, BEST_AT, CHAIN_AT, CHAINBAR_AT = (72, 51), (99, 72), (62, 91), (84, 98)
BAR_X, BAR_W, BAR_H, BARS_Y = 61, 105, 8, (124, 142, 160, 178)          # armor, shield, fuel, heat
SPEED_AT, LIFE_AT = (16, 204), (92, 210)
SLOT_AT, SLOT_STEP, COUNT_AT = (11, 262), 40, (26, 294)
NAME_AT, TIER_AT, PROG_AT, PROG_W, SKULL_AT = (14, 333), (134, 332), (14, 353), 128, (148, 345)
SEG = {'0': 'abcdef', '1': 'bc', '2': 'abged', '3': 'abgcd', '4': 'fgbc', '5': 'afgcd', '6': 'afgedc', '7': 'abc', '8': 'abcdefg', '9': 'abcdfg', ' ': ''}

def seg(w, h, ch, on, off, t):
    """a seven-segment digit"""
    k = 6; im = Image.new('RGB', (w * k, h * k), (14, 12, 12)); d = ImageDraw.Draw(im); m = h / 2; x0, x1 = 1 + (t * .2), w - 1.6
    g = t * .55; lines = {'a': (x0 + g, 1.2, x1 - g, 1.2), 'g': (x0 + g, m, x1 - g, m), 'd': (x0 + g, h - 1.4, x1 - g, h - 1.4), 'f': (x0, 1.2 + g, x0, m - g), 'b': (x1, 1.2 + g, x1, m - g), 'e': (x0, m + g, x0, h - 1.4 - g), 'c': (x1, m + g, x1, h - 1.4 - g)}
    for lit in (0, 1):
        for s, (a, b, c, e) in lines.items():
            if (s in SEG[ch]) == bool(lit): d.line([a * k, b * k, c * k, e * k], fill=on if lit else off, width=int(t * k))
    return np.asarray(im.resize((w, h), Image.LANCZOS))

def small(ch):
    im = Image.new('RGB', (7, 10), (14, 12, 12)); ImageDraw.Draw(im).text((3.5, 5), ch, font=ImageFont.truetype(FONT, 11), fill=(224, 170, 100), anchor='mm'); return np.asarray(im)

def panel():
    r = Relief(W, H, seed=8); iron = (74, 74, 80); r.box(-4, -4, W + 4, H + 4, 4, iron, r=1, bevel=.1, spec=.25, wear=.35)
    r.box(0, -3, 5, H + 3, 8, (100, 100, 106), r=1, bevel=2.4, spec=.6, wear=.5)                       # the frame along the road
    def well(x0, y0, x1, y1):
        r.box(x0 - 2, y0 - 2, x1 + 2, y1 + 2, 6, (96, 96, 102), r=2.4, bevel=1.6, spec=.6, wear=.3); r.box(x0, y0, x1, y1, 2, (14, 12, 12), r=1.4, bevel=.5, spec=.1, force=True)
    well(12, 47, 168, 85); well(12, 91, 168, 111); well(12, 118, 168, 191); well(12, 198, 82, 240); well(89, 198, 168, 240); well(12, 327, 168, 366)
    for i in range(4): x = SLOT_AT[0] + i * SLOT_STEP; well(x + 1, 259, x + 35, 309)
    for x in (9, 171):
        for y in (6, 41, 114, 194, 252, 320, 377): r.oval(x, y, 2, 2, 7, (150, 150, 156), bevel=1.4, spec=.9)
    rgb = r.light().reshape(H, 5, W, 5, 3).mean((1, 3)); im = Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8)); d = ImageDraw.Draw(im)
    f = lambda n: ImageFont.truetype(FONT, n); lab = (176, 152, 116)
    title = Image.new('L', (W * 4, 40 * 4), 0); ImageDraw.Draw(title).text((90 * 4, 22 * 4), 'ASHLINE', font=f(30 * 4), fill=255, anchor='mm'); a = np.asarray(title.resize((W, 40), Image.LANCZOS)).astype(float) / 255
    base = np.asarray(im).astype(float); yy = np.arange(40)[:, None]; fire = np.stack([np.interp(yy, [10, 20, 34], v) for v in ((255, 255, 190), (236, 150, 40), (150, 40, 20))], -1).repeat(W, 1).reshape(40, W, 3); sh = np.roll(np.roll(a, 2, 0), 2, 1)
    glow = blur(a[..., None], 4)[..., 0]; top = base[2:42]; top = top * (1 - .8 * sh[..., None]) + np.array((255, 90, 20.)) * glow[..., None] * .35; base[2:42] = top * (1 - a[..., None]) + fire * a[..., None]; im = Image.fromarray(np.clip(base, 0, 255).astype(np.uint8)); d = ImageDraw.Draw(im)
    for t, x, y in (('SCORE', 17, 60), ('BEST', 17, 77), ('CHAIN', 17, 101), ('ARMOR', 17, 128), ('SHIELD', 17, 146), ('FUEL', 17, 164), ('HEAT', 17, 182)): d.text((x, y), t, font=f(10 if 120 < y < 190 else 11), fill=lab, anchor='lm')
    d.text((47, 234), 'KM/H', font=f(9), fill=lab, anchor='mm'); d.text((128, 204), 'RIGS LEFT', font=f(9), fill=lab, anchor='mm'); d.text((90, 251), 'SPECIALS', font=f(10), fill=(206, 184, 146), anchor='mm')
    d.text((90, 316), 'Z choose    X use', font=f(10), fill=(206, 200, 188), anchor='mm'); d.text((90, 376), 'P pause    Q quit', font=f(10), fill=(206, 200, 188), anchor='mm'); d.text((144, 337), '-', font=f(11), fill=(224, 170, 100), anchor='mm')
    for x0, x1, y in [(BAR_X, BAR_X + BAR_W, y) for y in BARS_Y] + [(CHAINBAR_AT[0], CHAINBAR_AT[0] + 78, CHAINBAR_AT[1])]:
        for x in range(x0, x1, 5): d.rectangle([x, y, x + 3, y + (BAR_H - 1 if y != CHAINBAR_AT[1] else 5)], fill=(38, 34, 34))
    d.rectangle([PROG_AT[0], PROG_AT[1], PROG_AT[0] + PROG_W - 1, PROG_AT[1] + 5], fill=(40, 40, 46))
    for x in range(PROG_AT[0] + 4, PROG_AT[0] + PROG_W - 6, 12): d.rectangle([x, PROG_AT[1] + 2, x + 5, PROG_AT[1] + 3], fill=(120, 112, 90))
    return np.asarray(im)

def bar(stops, w=BAR_W, h=BAR_H):
    im = np.full((h, w, 3), (14, 12, 12), float); x = np.arange(w) / w
    c = np.stack([np.interp(x, [s[0] for s in stops], [s[1][k] for s in stops]) for k in range(3)], -1)
    for y in range(h): im[y] = c * [1.25, 1.12, 1, .96, .9, .82, .74, .62][y * 8 // h]
    im[:, np.arange(w) % 5 == 4] = (14, 12, 12); return np.clip(im, 0, 255)

def sprites():
    """name -> rgb, all opaque"""
    out = {'PANEL': panel()}; amber, dim = (255, 176, 56), (44, 30, 20)
    for c in '0123456789 ':
        n = 'B' if c == ' ' else c; out['DIG_' + n] = seg(10, 15, c, amber, dim, 2.1); out['SML_' + n] = small(c); out['BIG_' + n] = seg(18, 26, c, (120, 226, 255), (18, 34, 42), 3.4)
    for c in '12345678': out['CHAIN_' + c] = seg(12, 16, c, (255, 96, 226), (46, 20, 42), 2.3)
    out['BAR_ARMOR'] = bar([(0, (236, 50, 40)), (.35, (240, 190, 50)), (.6, (96, 214, 88)), (1, (70, 232, 120))]); out['BAR_SHIELD'] = bar([(0, (60, 130, 230)), (1, (150, 240, 255))])
    out['BAR_FUEL'] = bar([(0, (224, 60, 30)), (.3, (240, 170, 40)), (1, (255, 220, 90))]); out['BAR_HEAT'] = bar([(0, (150, 110, 60)), (.6, (240, 140, 40)), (1, (255, 60, 40))]); out['BAR_CHAIN'] = bar([(0, (170, 50, 160)), (1, (255, 130, 240))], 78, 6)
    for i, k in enumerate('RCEN'):
        r = Relief(24, 24, seed=2); crate(r, k); rgb, m = r.done(over=(14, 12, 12)); rgb = np.where(m[..., None], rgb, (14, 12, 12)); out['ICON_%d' % i] = rgb; g = rgb.mean(-1, keepdims=True); out['ICOFF_%d' % i] = np.repeat(g * .36 + 8, 3, -1)
    e = np.full((26, 26, 3), (255, 190, 60), float); e[2:-2, 2:-2] = (14, 12, 12); out['SEL_ON'] = np.full((3, 34, 3), (255, 190, 60), float); out['SEL_OFF'] = np.full((3, 34, 3), (14, 12, 12), float)
    from vehicles import player
    r = Relief(26, 50, seed=3); player(r, 13, 25); rgb, m = r.done(over=(14, 12, 12)); im = Image.fromarray(np.where(m[..., None], rgb, np.array((14, 12, 12), np.uint8))).resize((13, 25), Image.LANCZOS); out['LIFE'] = np.asarray(im); out['NOLIFE'] = np.full((25, 13, 3), (14, 12, 12), float)
    for i, n in enumerate(('DUSTBOWL', 'RUST CITY', 'SPILLWAY', 'BLACKPINE')):
        im = Image.new('RGB', (112, 14), (14, 12, 12)); ImageDraw.Draw(im).text((0, 7), n, font=ImageFont.truetype(FONT, 14), fill=(120, 226, 255), anchor='lm'); out['NAME_%d' % i] = np.asarray(im)
    out['PROG'] = bar([(0, (40, 110, 150)), (1, (120, 226, 255))], PROG_W, 6)
    for n, c in (('SKULL_OFF', (92, 84, 76)), ('SKULL_ON', (255, 84, 56))):
        r = Relief(18, 18); r.box(-2, -2, 20, 20, .1, (14, 12, 12), bevel=.1, spec=0); r.oval(9, 8, 7, 6.4, 4, c, bevel=3, spec=.3); r.box(5.4, 11, 12.6, 16.4, 4, c, r=1.4, bevel=1.2, spec=.3)
        for x in (6.2, 11.8): r.paint(r.d_oval(x, 8, 2, 2.2), (14, 10, 10))
        out[n] = r.done()[0]
    return out

def demo():
    s = sprites(); c = np.array(s['PANEL']).astype(float)
    def P(n, x, y, w=None): a = s[n]; a = a[:, :w] if w else a; c[y:y + a.shape[0], x:x + a.shape[1]] = a
    for i, ch in enumerate('   128450'): P('DIG_' + (ch if ch != ' ' else 'B'), SCORE_AT[0] + i * 10, SCORE_AT[1])
    for i, ch in enumerate('   998450'): P('SML_' + (ch if ch != ' ' else 'B'), BEST_AT[0] + i * 7, BEST_AT[1])
    P('CHAIN_4', *CHAIN_AT[:2]); P('BAR_CHAIN', *CHAINBAR_AT, 50)
    for n, y, w in zip(('ARMOR', 'SHIELD', 'FUEL', 'HEAT'), BARS_Y, (80, 40, 90, 30)): P('BAR_' + n, BAR_X, y, w)
    for i, ch in enumerate('196'): P('BIG_' + ch, SPEED_AT[0] + i * 20, SPEED_AT[1])
    for i in range(4): P('LIFE' if i < 3 else 'NOLIFE', LIFE_AT[0] + i * 18, LIFE_AT[1])
    for i in range(4): P(('ICON_%d' if i in (0, 2) else 'ICOFF_%d') % i, SLOT_AT[0] + i * SLOT_STEP + 6, SLOT_AT[1]); P('DIG_' + '3010'[i], SLOT_AT[0] + i * SLOT_STEP + 13, SLOT_AT[1] + 27); P('SEL_ON' if i == 0 else 'SEL_OFF', SLOT_AT[0] + i * SLOT_STEP + 1, 306)
    P('NAME_1', *NAME_AT); P('SML_1', *TIER_AT); P('SML_2', TIER_AT[0] + 13, TIER_AT[1]); P('PROG', *PROG_AT, 60); P('SKULL_OFF', *SKULL_AT); return Image.fromarray(np.clip(c, 0, 255).astype(np.uint8))
if __name__ == '__main__':
    import sys; demo().resize((W * 3, H * 3), Image.LANCZOS).save(sys.argv[1])
