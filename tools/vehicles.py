"""Ashline -- everything that drives, flies or explodes, seen from above and
facing up the road.  Built with tools/relief.py; used by tools/make_art.py."""
import numpy as np
from relief import Relief, fractal, SS

TIRE = (30, 30, 33); STEEL = (128, 134, 142); DARK = (46, 48, 54); GLASS = (34, 54, 76); RUST = (122, 74, 46)

def wheel(r, x, y, w=4, h=10, z=2.5):
    r.box(x - w / 2, y - h / 2, x + w / 2, y + h / 2, z, TIRE, r=1.2, bevel=1.3, spec=.05)
    for k in np.arange(-h / 2 + 1.5, h / 2 - .5, 2.2): r.paint(r.d_box(x - w / 2, y + k, x + w / 2, y + k + .8, .1), (62, 62, 66), .8)

def glass(r, pts, z, col=GLASS):
    r.poly(pts, z, col, bevel=.8, spec=1.)
    xs = [p[0] for p in pts]; ys = [p[1] for p in pts]; x0, x1, y0, y1 = min(xs), max(xs), min(ys), max(ys)
    r.paint(np.maximum(r.d_poly(pts), r.d_line(x0 + (x1 - x0) * .2, y1, x0 + (x1 - x0) * .55, y0, .8)), (150, 180, 205), .55)

def lamps(r, x0, x1, y, col, z=6, glow=.75, w=3., h=1.6):
    for x in (x0, x1): r.box(x - w / 2, y - h / 2, x + w / 2, y + h / 2, z, col, r=.5, bevel=.4, glow=glow, force=True)

def player(r, cx, cy):
    """the Warden rig: an armored interceptor, 24 x 48"""
    X = lambda v: cx + v; Y = lambda v: cy + v
    for x in (-10.5, 10.5): wheel(r, X(x), Y(-13), 4.4, 11); wheel(r, X(x), Y(15), 5, 12.5)
    blue, dk, gold = (52, 104, 150), (28, 52, 82), (236, 186, 66)
    r.poly([(X(-7), Y(-22)), (X(7), Y(-22)), (X(10), Y(-17)), (X(10), Y(-5)), (X(9), Y(2)), (X(10), Y(9)), (X(10), Y(21)), (X(8), Y(23)), (X(-8), Y(23)), (X(-10), Y(21)), (X(-10), Y(9)), (X(-9), Y(2)), (X(-10), Y(-5)), (X(-10), Y(-17))], 5, blue, bevel=2.4, spec=.6, wear=.25)
    r.box(X(-8.6), Y(-24), X(8.6), Y(-20.6), 5.2, STEEL, r=1, bevel=1, spec=.7)                       # push bar
    for x in (-5, 5): r.box(X(x - .8), Y(-24.6), X(x + .8), Y(-19), 6, DARK, r=.4, bevel=.6)
    r.poly([(X(-4.8), Y(-18)), (X(4.8), Y(-18)), (X(5.8), Y(-7)), (X(-5.8), Y(-7))], 6.6, (64, 122, 170), bevel=1.6, spec=.7)
    r.box(X(-2), Y(-17.5), X(2), Y(-8), 7.6, dk, r=1, bevel=1)                                        # the cannon
    r.box(X(-1.1), Y(-24.8), X(1.1), Y(-9), 9, (70, 74, 82), r=.6, bevel=1, spec=.9); r.box(X(-1.7), Y(-24.8), X(1.7), Y(-22.6), 9.6, (40, 42, 48), r=.5, bevel=.7)
    glass(r, [(X(-6.6), Y(-6.4)), (X(6.6), Y(-6.4)), (X(5.4), Y(-1.6)), (X(-5.4), Y(-1.6))], 7.6)
    r.box(X(-6), Y(-2), X(6), Y(9), 9, blue, r=1.6, bevel=1.8, spec=.55, wear=.15)                      # roof
    r.box(X(-1.3), Y(1.6), X(1.3), Y(8.6), 9.2, gold, r=.3, bevel=.2, spec=.4); r.box(X(-4.6), Y(3.8), X(4.6), Y(6.2), 9.2, gold, r=.3, bevel=.2, spec=.4)
    r.box(X(-5.6), Y(-1.4), X(5.6), Y(.8), 10.6, (24, 24, 30), r=.8, bevel=.6)                          # light bar
    r.box(X(-5.2), Y(-1.1), X(-.6), Y(.5), 11, (255, 60, 46), r=.6, bevel=.5, glow=.45); r.box(X(.6), Y(-1.1), X(5.2), Y(.5), 11, (70, 130, 255), r=.6, bevel=.5, glow=.45)
    r.box(X(-7), Y(10.4), X(7), Y(20.6), 4.2, (26, 28, 34), r=.8, bevel=.8, force=True)                 # the bed: rocket tubes
    for x in (-4.4, 0, 4.4): r.line(X(x), Y(12.6), X(x), Y(19), 1.7, 6.6, (112, 118, 106), spec=.5); r.oval(X(x), Y(12.2), 1.2, 1.1, 7, (196, 70, 44), bevel=.5)
    lamps(r, X(-7.6), X(7.6), Y(-20.8), (255, 246, 200), 6.4, .8, 2.6, 1.6); lamps(r, X(-7.4), X(7.4), Y(22.2), (220, 34, 30), 6, .5, 3.6, 1.4)
    for x in (-10, 10): r.box(X(x - .7), Y(-3), X(x + .7), Y(8), 5.6, gold, r=.3, bevel=.4)

def scrapper(r, cx, cy):
    """a bike and its rider, 12 x 34"""
    X = lambda v: cx + v; Y = lambda v: cy + v
    wheel(r, X(0), Y(-12), 4, 9.5, 2.6); wheel(r, X(0), Y(12), 5.4, 10.5, 2.8)
    r.line(X(0), Y(-9), X(0), Y(10), 2.9, 4, (190, 44, 36), spec=.7); r.oval(X(0), Y(-3.8), 3.4, 4.2, 6, (214, 52, 40), bevel=2, spec=.9)
    r.line(X(-5.2), Y(-7), X(5.2), Y(-7), .9, 5.6, STEEL, spec=.9)
    for x in (-1, 1): r.line(X(x * 2.6), Y(3), X(x * 3.2), Y(14.6), .9, 3.8, (150, 146, 140), spec=1.)
    r.oval(X(0), Y(3.6), 4.8, 4.8, 8, (52, 40, 36), bevel=2.6, spec=.25)                                 # jacket
    for x in (-1, 1): r.line(X(x * 3), Y(1.6), X(x * 4.7), Y(-6), 1.25, 7, (66, 50, 44), spec=.2)
    r.oval(X(0), Y(.2), 2.5, 2.7, 10.5, (206, 44, 34), bevel=2, spec=1.); r.box(X(-.5), Y(-2.2), X(.5), Y(2.6), 11, (240, 226, 200), r=.2, bevel=.2)
    r.oval(X(0), Y(-13.6), 1.5, 1.2, 5, (255, 240, 190), bevel=.5, glow=.7); r.box(X(-1.4), Y(15.6), X(1.4), Y(16.8), 4.4, (230, 34, 30), r=.3, bevel=.3, glow=.5)

def ram(r, cx, cy):
    """a rusted pickup behind a spiked plow, 26 x 50"""
    X = lambda v: cx + v; Y = lambda v: cy + v
    for x in (-10.5, 10.5): wheel(r, X(x), Y(-11), 5, 11.5); wheel(r, X(x), Y(15), 5.4, 12.5)
    b = (150, 96, 50)
    r.box(X(-9.6), Y(-18), X(9.6), Y(23), 5, b, r=2, bevel=2, spec=.3, wear=.9)
    r.poly([(X(-12.6), Y(-19)), (X(-6), Y(-24)), (X(6), Y(-24)), (X(12.6), Y(-19)), (X(12), Y(-16)), (X(-12), Y(-16))], 7, (136, 132, 128), bevel=1.6, spec=.7, wear=.6)
    for x in (-10, -5, 0, 5, 10): y = -24 + abs(x) * .42; r.poly([(X(x - 1.4), Y(y + 2.4)), (X(x), Y(y - 2.4)), (X(x + 1.4), Y(y + 2.4))], 7.8, (200, 196, 190), bevel=.9, spec=.9)
    r.box(X(-6.6), Y(-15), X(6.6), Y(-6), 7, (166, 108, 56), r=1.4, bevel=1.6, spec=.3, wear=.7); r.box(X(-3), Y(-14.4), X(3), Y(-8), 9, (74, 74, 78), r=1, bevel=1.2, spec=.6)
    for x in (-1.6, 1.6): r.oval(X(x), Y(-11.2), 1.1, 2, 10, (30, 30, 32), bevel=.8)
    glass(r, [(X(-7), Y(-5.4)), (X(7), Y(-5.4)), (X(6), Y(-1)), (X(-6), Y(-1))], 8)
    r.box(X(-6.6), Y(-1.4), X(6.6), Y(7), 9.4, (138, 88, 48), r=1.4, bevel=1.6, spec=.3, wear=.9)
    r.line(X(-5), Y(0), X(5), Y(5.8), .9, 10, (214, 206, 186)); r.line(X(5), Y(0), X(-5), Y(5.8), .9, 10, (214, 206, 186))   # a painted X
    r.box(X(-7), Y(8.6), X(7), Y(21), 3.6, (44, 36, 30), r=.6, bevel=.6, force=True)
    r.oval(X(-2.6), Y(12.6), 3.4, 3.2, 6.4, (120, 44, 34), bevel=1); r.oval(X(-2.6), Y(12.6), 1, 1, 6.8, DARK, bevel=.3); r.oval(X(3), Y(17), 3.2, 3, 6, (92, 94, 98), bevel=1)
    lamps(r, X(-7.6), X(7.6), Y(22.4), (214, 34, 30), 6, .5, 3, 1.4)

def spitter(r, cx, cy):
    """a dune buggy with its gun pointing back down the road, 26 x 38"""
    X = lambda v: cx + v; Y = lambda v: cy + v; p = (150, 60, 170); tube = (196, 110, 214)
    for x in (-9.6, 9.6): wheel(r, X(x), Y(-11), 4.2, 9.5); wheel(r, X(x * 1.04), Y(9.5), 5.8, 12.5, 3.2)
    for y in (-11, 9.5): r.line(X(-9), Y(y), X(9), Y(y), 1, 3, STEEL)
    r.poly([(X(-3.4), Y(-18)), (X(3.4), Y(-18)), (X(6.6), Y(-7)), (X(7), Y(8)), (X(5), Y(16)), (X(-5), Y(16)), (X(-7), Y(8)), (X(-6.6), Y(-7))], 5, p, bevel=2.2, spec=.5, wear=.35)
    r.poly([(X(-2.2), Y(-16)), (X(2.2), Y(-16)), (X(4), Y(-8)), (X(-4), Y(-8))], 6.4, (178, 78, 200), bevel=1.2, spec=.6)
    r.oval(X(0), Y(-3), 4.6, 3.8, 5.4, (26, 22, 30), bevel=.6, force=True); r.oval(X(0), Y(-2.4), 2.3, 2.4, 8, (226, 190, 70), bevel=1.6, spec=.8)
    for a in (-1, 1): r.line(X(a * 6), Y(-8), X(a * 5.4), Y(5), 1, 8.4, tube, spec=.8)
    r.line(X(-6), Y(-7.4), X(6), Y(-7.4), 1, 8.4, tube, spec=.8); r.line(X(-5.4), Y(4), X(5.4), Y(4), 1, 9, tube, spec=.8)
    r.oval(X(0), Y(9), 4.8, 4.6, 9, (76, 74, 86), bevel=1.6, spec=.6); r.oval(X(0), Y(9), 2.4, 2.4, 10.6, (112, 50, 126), bevel=1.2, spec=.6)
    for x in (-1.5, 1.5): r.line(X(x), Y(10), X(x), Y(18), 1, 10.4, (58, 58, 66), spec=.9)
    lamps(r, X(-3), X(3), Y(-16.8), (255, 236, 170), 6.8, .7, 1.8, 1.4)

def hauler(r, cx, cy):
    """an armored supply truck, 28 x 66"""
    X = lambda v: cx + v; Y = lambda v: cy + v; g = (74, 122, 58)
    for x in (-11.4, 11.4):
        for y in (-22, 10, 23): wheel(r, X(x), Y(y), 5, 11.5)
    r.box(X(-10), Y(-31), X(10), Y(-14), 6, g, r=2, bevel=2, spec=.35, wear=.35); r.box(X(-10.8), Y(-33), X(10.8), Y(-29.6), 5.4, (140, 142, 138), r=.8, bevel=1, spec=.6)
    glass(r, [(X(-8), Y(-25.6)), (X(8), Y(-25.6)), (X(7), Y(-21)), (X(-7), Y(-21))], 8.4); r.box(X(-7.4), Y(-21.4), X(7.4), Y(-14.6), 9.4, (88, 140, 68), r=1.4, bevel=1.4, spec=.35)
    for x in (-8.6, 8.6): r.oval(X(x), Y(-13.6), 1.5, 1.5, 11, STEEL, bevel=.8, spec=.9)
    r.box(X(-12), Y(-12), X(12), Y(31), 9, (66, 104, 54), r=1.2, bevel=1.6, spec=.3, wear=.4)
    for y in (-7, 2, 11, 20): r.box(X(-12), Y(y), X(12), Y(y + 1.4), 10, (48, 78, 40), r=.2, bevel=.5)
    for x, y, c in ((-4.6, -1.6, (178, 130, 74)), (4.8, -1, (196, 150, 60)), (-4.2, 8.6, (92, 120, 150)), (4.6, 9.2, (176, 124, 70)), (0, 18.6, (190, 142, 80))):   # crates under a net
        r.box(X(x - 4), Y(y - 4), X(x + 4), Y(y + 4), 13, c, r=.8, bevel=1.2, spec=.25); r.paint(r.d_box(X(x - .5), Y(y - 4), X(x + .5), Y(y + 4), .1), (70, 50, 34), .7)
    for x in (-9.4, 9.4):
        for y in (-9.6, 0, 9, 18, 28): r.oval(X(x), Y(y), .8, .8, 11, (170, 176, 160), bevel=.5, spec=.8)
    lamps(r, X(-7.6), X(7.6), Y(-31.6), (255, 244, 190), 7, .7); lamps(r, X(-9), X(9), Y(30.4), (214, 34, 30), 10, .5)

def wasp(r, cx, cy, frame):
    """a mine drone with four rotors, 32 x 28"""
    X = lambda v: cx + v; Y = lambda v: cy + v; y1 = (240, 196, 44)
    for a in (-1, 1):
        for b in (-1, 1): r.line(X(0), Y(0), X(a * 9.6), Y(b * 7.6), 1.2, 5, (54, 52, 46), spec=.5)
    r.oval(X(0), Y(0), 6.8, 9, 7, y1, bevel=3, spec=.6)
    for k in (-3.6, .6, 4.8): r.paint(np.maximum(r.d_oval(X(0), Y(0), 6.8, 9), r.d_box(X(-7), Y(k), X(7), Y(k + 1.9), .1)), (34, 30, 26), .95)
    r.oval(X(0), Y(-6.8), 2.8, 2, 9, (255, 60, 40), bevel=1, glow=.6)
    for i, (a, b) in enumerate(((-1, -1), (1, -1), (-1, 1), (1, 1))):
        x, y = a * 9.8, b * 7.8; d = r.d_oval(X(x), Y(y), 5.4, 5.4); an = np.arctan2(r.Y - Y(y), r.X - X(x)); ph = frame * np.pi / 4 + i * .6
        blade = np.cos((an - ph) * 2) > .72
        r.put(np.where(blade | (d > -.9), d, 1.), 10, (206, 212, 220), bevel=.6, spec=.5); r.oval(X(x), Y(y), 1.4, 1.4, 11, DARK, bevel=.6)

def civil(r, cx, cy, kind):
    """0 blue sedan, 1 green wagon, 2 white van, 3 gray pickup: 22 x 40"""
    X = lambda v: cx + v; Y = lambda v: cy + v
    c = [(64, 104, 206), (86, 176, 92), (222, 224, 226), (142, 146, 152)][kind]; lt = tuple(min(255, int(v * 1.12) + 8) for v in c); L = [0, 0, 1.5, 0][kind]
    for x in (-8.8, 8.8): wheel(r, X(x), Y(-11), 3.4, 8.5); wheel(r, X(x), Y(11), 3.4, 8.5)
    r.box(X(-9), Y(-19 - L), X(9), Y(19 + L), 4.6, c, r=4 if kind != 2 else 2.4, bevel=2.6, spec=.75)
    if kind in (0, 1, 3): r.box(X(-6.4), Y(-16.4), X(6.4), Y(-7), 5.6, lt, r=2, bevel=1.6, spec=.75)
    top = {0: (-6, 8), 1: (-6, 15.4), 2: (-12, 18), 3: (-6, 3)}[kind]
    glass(r, [(X(-7), Y(top[0] - .6)), (X(7), Y(top[0] - .6)), (X(6), Y(top[0] + 4)), (X(-6), Y(top[0] + 4))], 7)
    if kind == 0: glass(r, [(X(-6), Y(6.4)), (X(6), Y(6.4)), (X(6.8), Y(10.4)), (X(-6.8), Y(10.4))], 7)
    if kind == 1: glass(r, [(X(-6), Y(14)), (X(6), Y(14)), (X(6.6), Y(17)), (X(-6.6), Y(17))], 7)
    r.box(X(-6.4), Y(top[0] + 3.4), X(6.4), Y(top[1] - 1), 8.4, lt, r=1.6, bevel=1.8, spec=.7)
    if kind == 1:
        for x in (-4.6, 4.6): r.line(X(x), Y(-1), X(x), Y(12), .7, 9.4, STEEL, spec=.8)
        r.box(X(-3), Y(1), X(3), Y(9), 10.6, (150, 98, 54), r=.8, bevel=1)                               # luggage: getting out
    if kind == 2:
        for y in (-3, 3, 9): r.box(X(-6), Y(y), X(6), Y(y + .9), 8.8, (184, 188, 194), r=.2, bevel=.3)
    if kind == 3:
        r.box(X(-6.8), Y(4.4), X(6.8), Y(17.4), 3.4, (58, 60, 66), r=.8, bevel=.6, force=True); r.box(X(-5.4), Y(6), X(1), Y(12), 6, (160, 122, 74), r=.6, bevel=.8); r.oval(X(3), Y(13.6), 2.6, 2.6, 5.6, (70, 110, 160), bevel=1)
    lamps(r, X(-6), X(6), Y(-17.8 - L), (255, 246, 206), 5.4, .7, 3, 1.6); lamps(r, X(-6), X(6), Y(17.8 + L), (206, 32, 30), 5.4, .5, 3.4, 1.4)

def jugg(r, cx, cy, hurt=False):
    """the Juggernaut: a war rig as wide as a house, 84 x 82"""
    X = lambda v: cx + v; Y = lambda v: cy + v; red = (150, 34, 30); iron = (92, 88, 90)
    for x in (-36, 36):
        for y in (-22, -6, 12, 28): wheel(r, X(x), Y(y), 8, 14.5, 3.4)
    r.box(X(-33), Y(-28), X(33), Y(36), 6, iron, r=3, bevel=2.6, spec=.45, wear=.8)
    r.poly([(X(-38), Y(-30)), (X(-20), Y(-38)), (X(20), Y(-38)), (X(38), Y(-30)), (X(35), Y(-25)), (X(-35), Y(-25))], 9, (120, 114, 112), bevel=2.6, spec=.6, wear=.7)
    for x in range(-34, 35, 7): y = -38 + max(0, abs(x) - 20) * .44; r.poly([(X(x - 2), Y(y + 3)), (X(x), Y(y - 3)), (X(x + 2), Y(y + 3))], 10, (206, 202, 196), bevel=1.2, spec=.9)
    r.box(X(-13), Y(-29), X(13), Y(-6), 12, red, r=3, bevel=3, spec=.5, wear=.35)                        # cab
    glass(r, [(X(-10.5), Y(-20)), (X(10.5), Y(-20)), (X(9), Y(-14.4)), (X(-9), Y(-14.4))], 14, (70, 40, 30)); r.box(X(-9.6), Y(-14.6), X(9.6), Y(-6.6), 15, (176, 44, 36), r=2, bevel=2, spec=.5, wear=.3)
    for x in (-16.5, 16.5): r.line(X(x), Y(-26), X(x), Y(-10), 2, 14, STEEL, spec=1.); r.oval(X(x), Y(-10), 2.4, 2.4, 16, (28, 26, 26), bevel=.8)
    r.box(X(-15), Y(-3), X(15), Y(34), 11, (112, 30, 28), r=2, bevel=2.4, spec=.35, wear=.6)              # the garage
    for y in (2, 26): r.box(X(-15), Y(y), X(15), Y(y + 2.6), 12.6, (70, 66, 68), r=.4, bevel=1, spec=.6)
    r.oval(X(0), Y(14.6), 8, 7.4, 13, (226, 216, 196), bevel=2.6, spec=.3); r.box(X(-4.4), Y(18), X(4.4), Y(24), 13, (226, 216, 196), r=1.4, bevel=1.2, spec=.3)   # a skull
    for x in (-3.4, 3.4): r.paint(r.d_oval(X(x), Y(14.6), 2.4, 2.6), (30, 14, 12))
    r.paint(r.d_poly([(X(-1.2), Y(19.4)), (X(0), Y(16.8)), (X(1.2), Y(19.4))]), (30, 14, 12))
    for x in (-2.4, 0, 2.4): r.paint(r.d_box(X(x - .35), Y(20.6), X(x + .35), Y(24), .1), (30, 14, 12))
    for x in (-24.5, 24.5):                                                                           # turrets, aimed back
        r.oval(X(x), Y(8), 9, 8.6, 12, (84, 82, 88), bevel=2.6, spec=.6, wear=.4); r.oval(X(x), Y(7), 5, 4.8, 15, red, bevel=2, spec=.6)
        for k in (-2, 2): r.line(X(x + k), Y(10), X(x + k), Y(30), 1.5, 15, (62, 62, 70), spec=.9); r.box(X(x + k - 2), Y(27.6), X(x + k + 2), Y(31.4), 15.4, (38, 38, 44), r=.6, bevel=.8)
    for x in (-31, 31): r.box(X(x - 1.6), Y(-20), X(x + 1.6), Y(-6), 9, (190, 150, 50), r=.4, bevel=.6)
    lamps(r, X(-24), X(24), Y(-29), (255, 214, 130), 11, .8, 6, 2.6); lamps(r, X(-28), X(28), Y(35), (226, 34, 30), 9, .6, 6, 2)
    if hurt:
        for x, y, q in ((-20, -14, 7), (12, 2, 8), (27, 24, 6), (-9, 30, 7), (3, -24, 6), (-28, 16, 5)):
            r.paint(r.d_oval(X(x), Y(y), q, q * .85) + r.grain * 9, (22, 18, 16), .85, .05); r.paint(r.d_oval(X(x), Y(y), q * .4, q * .35) + r.grain * 5, (255, 130, 40), .9)

def wreck(r, cx, cy):
    """what is left: burnt metal"""
    X = lambda v: cx + v; Y = lambda v: cy + v
    for x, y in ((-9, -10), (9, -12), (-10, 12)): wheel(r, X(x), Y(y), 4, 9.5, 2)
    r.poly([(X(-8), Y(-17)), (X(5), Y(-19)), (X(10), Y(-8)), (X(8), Y(3)), (X(10), Y(16)), (X(-3), Y(19)), (X(-10), Y(13)), (X(-8), Y(-2))], 4.5, (56, 48, 44), bevel=2, spec=.15, wear=.8)
    r.poly([(X(-5), Y(-5)), (X(5), Y(-6)), (X(6), Y(7)), (X(-6), Y(6))], 6.4, (38, 34, 33), bevel=1.6, spec=.1, wear=.5); r.oval(X(1), Y(-11), 3, 3, 6, (90, 86, 84), bevel=1.4)
    r.paint(r.d_oval(X(0), Y(0), 8, 12) + r.grain * 14, (18, 15, 14), .7)

# ------------------------------------------------------------------ fire and smoke
def ramp(t, stops):
    t = np.clip(t, 0, 1); out = np.zeros(t.shape + (3,))
    for k in range(3): out[..., k] = np.interp(t, [q[0] for q in stops], [q[1][k] for q in stops])
    return out
FIRE = [(0, (34, 26, 26)), (.22, (96, 30, 18)), (.42, (208, 62, 18)), (.62, (255, 138, 30)), (.8, (255, 214, 92)), (1, (255, 252, 226))]

def boom(w, h, sx, sy, frame, frames, seed):
    """a ball of fire that swells, breaks up and turns to smoke -> rgb, mask"""
    pw, ph = max(1, round(w * sx)), max(1, round(h * sy)); W, H = pw * 4, ph * 4; t = (frame + .5) / frames
    y, x = np.mgrid[0:H, 0:W]; x = (x / W - .5) * 2; y = (y / H - .5) * 2; n = fractal(H, W, W / 4, seed) - .5; n2 = fractal(H, W, W / 9, seed + 5 + frame) - .5
    ang = np.arctan2(y, x); r = np.hypot(x, y) / (.42 + .55 * t ** .5) + n * 1.05 + n2 * (.35 + .6 * t) + .06 * np.sin(ang * 7 + seed)
    body = 1.05 - r; heat = body * 1.7 * (1.12 - t * 1.05) + (.42 - t * .62) + n2 * .5
    keep = body > (.02 + max(0, t - .45) * 1.35 + (n2 + .5) * max(0, t - .3) * .9)
    c = ramp(heat, FIRE); smoke = np.array((74, 68, 68.)) * (1 + n2[..., None] * .8) * (1 - .25 * y[..., None]); k = np.clip((t - .35) * 1.9, 0, 1) * np.clip(1 - heat * 1.6, 0, 1); c = c * (1 - k[..., None]) + smoke * k[..., None]
    a = keep.reshape(ph, 4, pw, 4).mean((1, 3)); rgb = (c * keep[..., None]).reshape(ph, 4, pw, 4, 3).mean((1, 3)) / np.maximum(a, .01)[..., None]
    return np.clip(rgb, 0, 255).astype(np.uint8), a >= .5

def puff(w, h, sx, sy, frame, frames, seed, col=(120, 116, 114)):
    """smoke or dust, thinning into a dither"""
    pw, ph = max(1, round(w * sx)), max(1, round(h * sy)); t = (frame + .5) / frames
    y, x = np.mgrid[0:ph, 0:pw]; u = ((x + .5) / pw - .5) * 2; v = ((y + .5) / ph - .5) * 2; n = fractal(ph, pw, max(2, pw / 3), seed + frame) - .5
    d = np.hypot(u, v) / (.45 + .5 * t) + n * .7; dens = np.clip(1.15 - d, 0, 1) * (1 - t * .72)
    bayer = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16 + .03
    m = dens * 1.25 > bayer[y % 4, x % 4]; c = np.array(col, float)[None, None] * (1.12 - .3 * (u + v)[..., None] * .5 + n[..., None] * .5) * (1 - t * .25)
    return np.clip(c, 0, 255).astype(np.uint8), m
