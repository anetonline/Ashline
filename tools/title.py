"""Ashline -- the title painting, 640 x 384: the road, the same vehicles as in
the game stood up from their height maps, and a burning horizon.  Used by
tools/make_art.py."""
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter
from relief import Relief, fractal, blur, SS
import vehicles as V, ground as G

W, H, K = 640, 384, 2                                 # drawn at K times the size
HZ = 150 * K                                          # the horizon
CAM_H, FOC, PITCH = 74., 330. * K, .0

def lerp(x, xs, cs): return np.stack([np.interp(x, xs, [c[k] for c in cs]) for k in range(3)], -1)

def sky():
    h, w = HZ + 8, W * K; y = np.arange(h)[:, None] / h; x = np.arange(w)[None] / w
    c = lerp(np.broadcast_to(y, (h, w)), [0, .35, .62, .82, 1], [(18, 14, 26), (58, 26, 40), (138, 48, 34), (232, 112, 38), (255, 196, 96)])
    n = fractal(h, w, 210 * K, 5, 6); n2 = fractal(h, w, 90 * K, 9, 5); smoke = np.clip((n * .7 + n2 * .5 + .22 - y * .75) * 2.6 - .75, 0, 1); under = np.clip((np.roll(smoke, -7 * K, 0) - smoke) * 3 + .1, 0, 1)
    c = c * (1 - smoke[..., None] * .86) + (np.array((30, 22, 28.)) * smoke[..., None] + np.array((240, 100, 34.)) * (under * smoke * (y ** 1.2))[..., None]) * .86
    d = np.hypot((x - .5) * w, (y - 1.02) * h * 1.25) / (150 * K); return np.clip(c + np.array((255, 170, 70.)) * np.exp(-d * d * 1.4)[..., None] * .75, 0, 255)

def skyline(c):
    """ruined towers and burning hills against the glow"""
    h, w = c.shape[:2]; r = np.random.RandomState(8); im = Image.fromarray(np.clip(c, 0, 255).astype(np.uint8)); d = ImageDraw.Draw(im)
    ridge = HZ - (fractal(4, w, 130 * K, 3, 5)[0] * 40 + 3) * K * (.35 + 1.1 * np.abs(np.arange(w) / w - .5)); d.polygon([(0, HZ + 9)] + [(i, ridge[i]) for i in range(0, w, 2)] + [(w, HZ + 9)], fill=(58, 24, 26))
    for side in (0, 1):
        x = 4 * K if side == 0 else 440 * K
        while x < (206 * K if side == 0 else 636 * K):
            bw, bh = r.randint(12, 26) * K, r.randint(22, 74) * K; near = 1 - abs((x / w) - .5) * .7; col = (26, 14, 20); top = HZ + 4 - bh
            pts = [(x, HZ + 9), (x, top + r.randint(0, 9) * K)] + [(x + bw * q / 4, top + r.randint(0, 12) * K) for q in (1, 2, 3)] + [(x + bw, top + r.randint(0, 14) * K), (x + bw, HZ + 9)]; d.polygon(pts, fill=col)
            for wy in range(top + 14 * K, HZ - 4 * K, 7 * K):
                for wx in range(x + 3 * K, x + bw - 3 * K, 5 * K):
                    if r.rand() < .17: d.rectangle([wx, wy, wx + 2 * K, wy + 3 * K], fill=(255, 170 + r.randint(50), 70) if r.rand() < .7 else (180, 70, 30))
            x += bw + r.randint(1, 9) * K
    a = np.asarray(im).astype(float)
    for fx in (40, 118, 214, 470, 548, 606):              # fires along the ground
        yy, xx = np.mgrid[HZ - 60 * K:HZ + 8, 0:w]; g = np.exp(-((xx - fx * K) / (26. * K)) ** 2 - ((yy - HZ) / (20. * K)) ** 2); a[HZ - 60 * K:HZ + 8] += np.array((255, 120, 36.)) * g[..., None] * .8
    return np.clip(a, 0, 255)

class View:
    """x right, z up, y away from the camera; the ground at z 0"""
    def __init__(s): s.c = np.zeros((H * K, W * K, 3)); s.depth = np.full((H * K, W * K), 1e9)
    def plane(s):
        yy, xx = np.mgrid[HZ + 1:H * K, 0:W * K]; dist = CAM_H * FOC / (yy - HZ); X = (xx - W * K / 2) * dist / FOC; Y = dist
        g = G.ground(0); u = (X + 6000).astype(int) % 464; u = np.where(u >= 232, 463 - u, u); v = (-Y).astype(int) % 192; c = g[v, u]
        rd, rm = G.road(0); half = 118; bend = 0; e = half - np.abs(X - bend); on = e > -15; ex = np.where(X < bend, 16 + e, 271 - e).astype(int).clip(0, 287); rv = (-Y).astype(int) % 128; k = on & rm[rv, ex]; c = np.where(k[..., None], rd[rv, ex], c)
        for lx in (-39, 39): m = (np.abs(X - lx) < 2.4) & ((Y % 128) < 64); c = np.where(m[..., None], (216, 190, 120), c)
        far = np.clip(Y / 1900, 0, 1)[..., None]; dusk = np.array((.80, .60, .56)); c = c * dusk * (1 - far * .55) + np.array((250, 128, 52.)) * far * .8; shine = np.exp(-(X / (Y * .16 + 30)) ** 2) * np.clip(Y / 900, 0, 1); c += np.array((255, 140, 50.)) * shine[..., None] * .35
        s.c[HZ + 1:] = np.clip(c, 0, 255); s.depth[HZ + 1:] = Y
    def stand(s, f, w, h, x, y, scale=1., tall=1.9, glow=1., rot=0, extra=()):
        """draw a vehicle's height map as a solid, w x h, its middle at (x, y)"""
        r = Relief(w, h, rot=rot, seed=3); f(r, w / 2, h / 2, *extra); col = r.light() ; z = r.z * tall * scale; a = r.a; yy, xx = np.nonzero(a)
        gy, gx = np.gradient(r.z); wx = x + (xx / SS - w / 2) * scale; wy = y - (yy / SS - h / 2) * scale; zz = z[yy, xx]; cc = col[yy, xx] * np.array((1.0, .86, .82)) * glow
        sh = s._px(wx + 9 * scale, wy - 3 * scale, np.zeros_like(wx)); m = (sh[0] >= 0) & (sh[0] < W * K - 1) & (sh[1] > HZ) & (sh[1] < H * K - 1)
        shade = np.zeros((H * K, W * K)); shade[sh[1][m], sh[0][m]] = 1; shade = blur(shade, 2.2 * K); s.c *= 1 - .62 * np.clip(shade * 1.6, 0, 1)[..., None]
        order = np.argsort(-wy)
        for t in np.linspace(0, 1, 26):                  # from the ground up: walls, then the top itself
            px, py = s._px(wx, wy, zz * t); d = wy; ok = (px >= 0) & (px < W * K - 1) & (py >= 0) & (py < H * K - 1); o = order[ok[order]]; k = (.34 + .5 * t) if t < 1 else 1.
            for ox in (0, 1):
                for oy in (0, 1):
                    X, Y = px[o] + ox, py[o] + oy; hit = d[o] <= s.depth[Y, X] + 1.5; s.c[Y[hit], X[hit]] = cc[o][hit] * k; s.depth[Y[hit], X[hit]] = d[o][hit]
    def _px(s, x, y, z): y = np.maximum(y, 5.); return (W * K / 2 + x * FOC / y).astype(int), (HZ + (CAM_H - z) * FOC / y).astype(int)
    def fire(s, x, y, z, size, frame, seed):
        px, py = s._px(np.array([x * 1.]), np.array([y * 1.]), np.array([z * 1.])); q = int(size * FOC / y); a, m = V.boom(q, q, 1, 1, frame, 8, seed); x0, y0 = int(px[0]) - q // 2, int(py[0]) - q // 2
        g = np.exp(-(((np.arange(W * K) - px[0]) / (q * .9)) ** 2)[None] - (((np.arange(H * K) - py[0]) / (q * .7)) ** 2)[:, None]); s.c += np.array((255, 120, 30.)) * g[..., None] * .42
        for yy in range(max(0, y0), min(H * K, y0 + q)): xs = slice(max(0, x0), min(W * K, x0 + q)); mm = m[yy - y0, xs.start - x0:xs.stop - x0]; s.c[yy, xs][mm] = a[yy - y0, xs.start - x0:xs.stop - x0][mm]

def logo(c, cy=54, size=104):
    k = K; f = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSansCondensed-BoldOblique.ttf', size * k); m = Image.new('L', (W * k, H * k), 0); d = ImageDraw.Draw(m); word = 'ASHLINE'; gap = 7 * k; ws = [d.textlength(ch, font=f) for ch in word]; x = (W * k - sum(ws) - gap * 6) / 2
    for ch, w in zip(word, ws): d.text((x, cy * k), ch, font=f, fill=255, anchor='lm'); x += w + gap
    a = np.asarray(m).astype(float) / 255; dist = np.zeros_like(a); e = m
    for i in range(7): dist += np.asarray(e).astype(float) / 255; e = e.filter(ImageFilter.MinFilter(3))
    z = blur(dist[..., None], 1.5)[..., 0]; gy, gx = np.gradient(z); lit = 1 + np.clip((gx + gy) * 1.5, -.75, 1.); y = (np.arange(H * k) / k - cy + size * .38) / (size * .76)
    n = fractal(H * k, W * k, 26 * k, 31, 5); face = lerp(np.clip(y, 0, 1)[:, None] + (n - .5) * .35, [0, .3, .52, .56, .8, 1], [(255, 250, 214), (255, 206, 92), (250, 128, 30), (120, 30, 14), (220, 84, 22), (255, 190, 80)])
    halo = blur(a[..., None], 16 * k)[..., 0]; c = c * (1 - halo[..., None] * .35) + np.array((255, 84, 16.)) * halo[..., None] * .62
    rim = np.asarray(m.filter(ImageFilter.MaxFilter(2 * 3 * k + 1))).astype(float) / 255; drop = np.roll(np.roll(rim, 5 * k, 0), 4 * k, 1); c = c * (1 - .78 * drop[..., None]); c = c * (1 - rim[..., None]) + np.array((26, 12, 12.)) * rim[..., None]
    return np.clip(c * (1 - a[..., None]) + face * lit[..., None] * a[..., None], 0, 255)

def painting(name=True):
    v = View(); v.plane(); s = skyline(sky()); v.c[:HZ + 2] = s[:HZ + 2]
    v.stand(V.jugg, 92, 92, 6, 700, 1.75, 3.0); v.fire(-96, 640, 44, 120, 3, 3)
    v.stand(V.ram, 34, 58, -92, 470, 1.35, 2.3); v.stand(V.scrapper, 18, 40, 58, 500, 1.4, 2.4); v.stand(V.civil, 28, 48, 104, 590, 1.3, 2.4, extra=(0,)); v.fire(122, 400, 22, 74, 2, 8)
    v.stand(V.spitter, 34, 46, 84, 372, 1.35, 2.3, rot=-14); v.stand(V.wreck, 28, 46, -150, 330, 1.3, 2.2, rot=30); v.fire(-150, 326, 30, 60, 4, 12)
    v.stand(V.scrapper, 18, 40, -44, 306, 1.3, 2.2, rot=5); v.stand(V.player, 32, 56, 14, 246, 1.4, 2.3, 1.12, rot=4)
    c = v.c; r = np.random.RandomState(3)
    for tx in (10, 18):                                  # tracers from the nose cannon
        for ty in (330, 400, 480, 560): a, b = v._px(np.array([tx * 1.]), np.array([ty * 1.]), np.array([18.])), v._px(np.array([tx * 1.]), np.array([ty + 26.]), np.array([18.])); im = Image.fromarray(np.clip(c, 0, 255).astype(np.uint8)); ImageDraw.Draw(im).line([int(a[0][0]), int(a[1][0]), int(b[0][0]), int(b[1][0])], fill=(255, 240, 150), width=2 * K); c = np.asarray(im).astype(float)
    for _ in range(260):                                 # embers
        x, y, q = r.randint(W * K), r.randint(H * K), r.randint(1, 4); c[y:y + q, x:x + q] = np.array((255, 150 + r.randint(90), 60)) * (.6 + .4 * r.rand())
    vy, vx = np.mgrid[0:H * K, 0:W * K]; vig = 1 - .42 * np.clip(np.hypot((vx / (W * K) - .5) * 1.5, (vy / (H * K) - .5) * 1.15) - .32, 0, 1); c = c * vig[..., None]; c = logo(c) if name else c
    return Image.fromarray(np.clip(c, 0, 255).astype(np.uint8)).resize((W, H), Image.LANCZOS)
if __name__ == '__main__':
    import sys; painting().save(sys.argv[1])
