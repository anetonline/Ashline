"""Ashline -- a small top-down renderer.  Things are built as height maps from
boxes, domes and tubes, each with a color and a material, then lit from the
upper left with shine, soft contact shadows and a cast shadow.  Needs numpy
and Pillow.  Used by tools/make_art.py.

Units are pixels of an 8x16 character cell screen; y runs down the screen and
vehicles face up.  Relief(w, h, sx, sy) renders for other cell sizes."""
import numpy as np
from PIL import Image

SS = 5                                                # supersampling
LIGHT = np.array([-.46, -.62, .80]); LIGHT = LIGHT / np.linalg.norm(LIGHT)
ROAD = (62, 62, 68)                                   # what soft edges blend over


def blur(a, r):
    """a cheap gaussian: three box passes"""
    r = int(max(1, round(r)))
    for ax in (0, 1):
        for _ in range(3):
            p = np.pad(a, [(r + 1, r) if i == ax else (0, 0) for i in range(a.ndim)], 'edge')
            c = np.cumsum(p, ax)
            hi = np.take(c, range(2 * r + 1, c.shape[ax]), ax); lo = np.take(c, range(0, c.shape[ax] - 2 * r - 1), ax)
            a = (hi - lo) / (2 * r + 1)
    return a


def value_noise(h, w, cell, seed, wrap=True):
    """smooth noise 0..1, repeating at the edges"""
    r = np.random.RandomState(seed); gy, gx = max(1, round(h / cell)), max(1, round(w / cell))
    g = r.rand(gy, gx); y = np.arange(h) * gy / h; x = np.arange(w) * gx / w
    y0, x0 = y.astype(int), x.astype(int); fy, fx = y - y0, x - x0
    fy, fx = fy * fy * (3 - 2 * fy), fx * fx * (3 - 2 * fx)
    a = g[y0 % gy][:, x0 % gx]; b = g[y0 % gy][:, (x0 + 1) % gx]; c = g[(y0 + 1) % gy][:, x0 % gx]; d = g[(y0 + 1) % gy][:, (x0 + 1) % gx]
    return (a * (1 - fx) + b * fx) * (1 - fy[:, None]) + (c * (1 - fx) + d * fx) * fy[:, None]


def fractal(h, w, cell, seed, octs=4):
    out = np.zeros((h, w)); amp, tot = 1., 0.
    for k in range(octs):
        out += amp * value_noise(h, w, max(1.01, cell / 2 ** k), seed + k * 17); tot += amp; amp *= .5
    return out / tot


class Relief:
    def __init__(s, w, h, sx=1., sy=1., rot=0., seed=1):
        """w x h pixels in 8x16 units; rot: degrees clockwise about the middle"""
        s.w, s.h, s.sx, s.sy = w, h, sx, sy
        s.pw, s.ph = max(1, round(w * sx)), max(1, round(h * sy))
        W, H = s.pw * SS, s.ph * SS
        X, Y = np.meshgrid((np.arange(W) + .5) / W * w, (np.arange(H) + .5) / H * h)
        s.GX, s.GY = X, Y
        a = np.radians(rot); cx, cy = w / 2, h / 2; dx, dy = X - cx, Y - cy
        s.X, s.Y = cx + dx * np.cos(a) + dy * np.sin(a), cy - dx * np.sin(a) + dy * np.cos(a)
        s.z = np.zeros((H, W)); s.a = np.zeros((H, W), bool)
        s.c = np.zeros((H, W, 3)); s.spec = np.zeros((H, W)); s.glow = np.zeros((H, W, 3))
        s.grain = fractal(H, W, 14 * SS, seed) - .5; s.fine = np.random.RandomState(seed).rand(H, W) - .5

    # ---- shapes: signed distances, negative inside
    def d_box(s, x0, y0, x1, y1, r=1.):
        cx, cy = (x0 + x1) / 2, (y0 + y1) / 2; qx = np.abs(s.X - cx) - (x1 - x0) / 2 + r; qy = np.abs(s.Y - cy) - (y1 - y0) / 2 + r
        return np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - r
    def d_oval(s, x, y, rx, ry): return (np.hypot((s.X - x) / rx, (s.Y - y) / ry) - 1) * min(rx, ry)
    def d_line(s, x0, y0, x1, y1, r):
        vx, vy = x1 - x0, y1 - y0; t = np.clip(((s.X - x0) * vx + (s.Y - y0) * vy) / max(1e-6, vx * vx + vy * vy), 0, 1)
        return np.hypot(s.X - x0 - t * vx, s.Y - y0 - t * vy) - r
    def d_poly(s, pts):
        d = np.full(s.X.shape, 1e9); inside = np.zeros(s.X.shape, bool); n = len(pts)
        for i in range(n):
            (x0, y0), (x1, y1) = pts[i], pts[(i + 1) % n]
            vx, vy = x1 - x0, y1 - y0; t = np.clip(((s.X - x0) * vx + (s.Y - y0) * vy) / max(1e-6, vx * vx + vy * vy), 0, 1)
            d = np.minimum(d, np.hypot(s.X - x0 - t * vx, s.Y - y0 - t * vy))
            if y0 != y1: inside ^= ((y0 > s.Y) != (y1 > s.Y)) & (s.X < (x1 - x0) * (s.Y - y0) / (y1 - y0) + x0)
        return np.where(inside, -d, d)

    def put(s, d, z, col, bevel=1.5, rise=None, spec=.35, wear=0., glow=0., dome=0., force=False):
        """raise a shape: z tall, its rim rounded over `bevel` pixels"""
        rise = min(z, bevel) if rise is None else rise
        t = np.clip(-d / max(bevel, .01), 0, 1); h = z - rise * (1 - np.sqrt(1 - (1 - t) ** 2))
        if dome: h = h + dome * np.sqrt(np.clip(-d, 0, None) / max(1e-6, float((-d).max())))
        m = (d < 0) & ((h >= s.z) | force)
        c = np.array(col, float); cc = c[None, None] * (1 + s.fine[..., None] * .05)
        if wear: k = np.clip((s.grain + s.fine * .25) * 4 - .35, 0, 1)[..., None] * wear; cc = cc * (1 - k) + np.array((92, 62, 44.)) * k
        s.z = np.where(m, h, s.z); s.c = np.where(m[..., None], cc, s.c); s.a |= d < 0
        s.spec = np.where(m, spec, s.spec); s.glow = np.where(m[..., None], c * glow, s.glow)
    def box(s, x0, y0, x1, y1, z, col, r=1., **k): s.put(s.d_box(x0, y0, x1, y1, r), z, col, **k)
    def oval(s, x, y, rx, ry, z, col, **k): s.put(s.d_oval(x, y, rx, ry), z, col, **k)
    def line(s, x0, y0, x1, y1, r, z, col, **k): s.put(s.d_line(x0, y0, x1, y1, r), z, col, **{'bevel': r, **k})
    def poly(s, pts, z, col, **k): s.put(s.d_poly(pts), z, col, **k)
    def paint(s, d, col, amount=1., spec=None):
        """color what is already there"""
        m = (d < 0) & s.a; k = (m * amount)[..., None]; s.c = s.c * (1 - k) + np.array(col, float) * k
        if spec is not None: s.spec = np.where(m, spec, s.spec)

    def light(s, relief=1.):
        gy, gx = np.gradient(s.z * relief); gx = gx * SS * s.sx; gy = gy * SS * s.sy
        n = np.stack([-gx, -gy, np.ones_like(gx)], -1); n /= np.linalg.norm(n, axis=-1, keepdims=True)
        diff = np.clip(n @ LIGHT, 0, 1)
        half = LIGHT + np.array([0, 0, 1.]); half /= np.linalg.norm(half)
        sp = np.clip(n @ half, 0, 1) ** 26 * s.spec
        sh = np.ones_like(s.z)                         # what is in the shade of something taller
        for k in range(1, 9):
            dx, dy = int(round(-LIGHT[0] * k * SS * .9)), int(round(-LIGHT[1] * k * SS * .9))
            up = np.zeros_like(s.z); H, W = up.shape
            up[dy:, dx:] = s.z[:H - dy, :W - dx]
            sh = np.minimum(sh, 1 - .5 * np.clip((up - s.z - k * 1.1) / 1.2, 0, 1))
        ao = 1 - np.clip((blur(s.z, 2.2 * SS) - s.z) * .09, 0, .45)
        lit = (.36 + .78 * diff * sh) * ao
        return np.clip(s.c * lit[..., None] + 255 * sp[..., None] * sh[..., None] + s.glow, 0, 255)

    def done(s, shadow=0., outline=.0, over=ROAD, relief=1.):
        """-> (rgb uint8, mask bool).  shadow: how far it throws a dithered
        shadow to the lower right, in pixels"""
        rgb = s.light(relief); a = s.a.astype(float)
        def down(v): return v.reshape(s.ph, SS, s.pw, SS, -1).mean((1, 3))
        al = down(a)[..., 0]; col = down(rgb * a[..., None]) / np.maximum(al, 1e-6)[..., None]
        mask = al >= .5; out = np.where(mask[..., None], col * np.minimum(1, al + .15)[..., None] + np.array(over) * (1 - np.minimum(1, al + .15))[..., None], np.array(over, float))
        if outline:                                    # a dark rim, so it lifts off the road
            edge = mask & ~(np.roll(mask, 1, 0) & np.roll(mask, -1, 0) & np.roll(mask, 1, 1) & np.roll(mask, -1, 1))
            out[edge] *= 1 - outline
        if shadow:
            sm = np.zeros_like(mask); dx, dy = max(1, round(shadow * s.sx)), max(1, round(shadow * .9 * s.sy))
            for k in range(1, max(dx, dy) + 1):
                ox, oy = min(dx, k), min(dy, k); sm[oy:, ox:] |= mask[:s.ph - oy, :s.pw - ox]
            sm &= ~mask; yy, xx = np.mgrid[0:s.ph, 0:s.pw]; near = sm & ((xx + yy) % 2 == 0)
            out[near] = (10, 9, 12); mask = mask | near
        return np.clip(out, 0, 255).astype(np.uint8), mask


def preview(rgb, mask, bg=ROAD):
    im = np.array(bg, np.uint8)[None, None].repeat(rgb.shape[0], 0).repeat(rgb.shape[1], 1); im[mask] = rgb[mask]
    return Image.fromarray(im)
