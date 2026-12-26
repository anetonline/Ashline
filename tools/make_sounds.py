#!/usr/bin/env python3
"""Ashline sound effects: writes src/sound_data.c and src/sound_ids.h.
Every sound is built here from noise, ringing modes and moving
filters -- no recordings.  Needs numpy, and ffmpeg to pack them.

  python3 tools/make_sounds.py [--wav DIR]     (--wav: also save them, to listen)

They are 32 kHz mono IMA ADPCM .wav files, which every libsndfile reads.
SyncTERM keeps them in its cache, so each is sent once per BBS."""
import sys, subprocess, hashlib, pathlib, tempfile
import numpy as np
SR = 32000; ROOT = pathlib.Path(__file__).resolve().parent.parent
rng = np.random.RandomState(1)
def T(d): return np.arange(int(d * SR)) / SR
def noise(d): return rng.randn(int(d * SR))
def curve(d, *pts):
    """straight lines through (second, value)"""
    return np.interp(T(d), [p[0] for p in pts], [p[1] for p in pts])
def decay(d, t, a=.002): x = T(d); return np.minimum(1, x / a) * np.exp(-x / t)
def shape(x, gain):
    """filter that changes with time: gain(freqs, seconds) -> amplitude"""
    n, h = 1024, 256; w = np.hanning(n + 1)[:n]; p = np.concatenate([np.zeros(n), x, np.zeros(2 * n)]); out = np.zeros(len(p)); f = np.fft.rfftfreq(n, 1 / SR)
    for i in range(0, len(p) - n, h): out[i:i + n] += np.fft.irfft(np.fft.rfft(p[i:i + n] * w) * gain(f, max(0, (i - n / 2) / SR)), n) * w
    return out[n:n + len(x)] / 1.5
def band(x, c, octs=.6):
    """keep around c Hz (a number, or (second, Hz) points)"""
    c = [(0, c), (9, c)] if np.isscalar(c) else c; a, b = [p[0] for p in c], np.log2([p[1] for p in c]); return shape(x, lambda f, t: np.exp(-((np.log2(np.maximum(f, 10)) - np.interp(t, a, b)) / octs) ** 2))
def low(x, c): return shape(x, lambda f, t: 1 / (1 + (f / c) ** 4))
def high(x, c): return shape(x, lambda f, t: 1 - 1 / (1 + (f / c) ** 4))
def ring(d, modes, a=.0008):
    """struck metal, wood, glass: (Hz, seconds to die, loudness)"""
    x = T(d); return sum(g * np.sin(2 * np.pi * f * x + i) * np.exp(-x / t) for i, (f, t, g) in enumerate(modes)) * np.minimum(1, x / a)
def thump(d, f0, f1, t): x = T(d); f = f1 + (f0 - f1) * np.exp(-x / .025); return np.sin(2 * np.pi * np.cumsum(f) / SR) * decay(d, t)
def mix(d, *parts):
    """(second, loudness, sound)"""
    o = np.zeros(int(d * SR))
    for at, g, s in parts: i = int(at * SR); n = min(len(s), len(o) - i); o[i:i + n] += s[:n] * g
    return o
def n1(x): return x / (np.abs(x).max() + 1e-9)
def drive(x, k): return np.tanh(n1(x) * k) / np.tanh(k)
def room(x, t=.25, wet=.2, bright=4000):
    n = int(t * 3 * SR); ir = low(noise(t * 3) * np.exp(-np.arange(n) / SR / t), bright); ir[:int(.008 * SR)] = 0; ir /= np.sqrt((ir ** 2).sum()); m = len(x) + n; f = np.fft.rfft(x, 2 ** int(np.ceil(np.log2(m)))) * np.fft.rfft(ir, 2 ** int(np.ceil(np.log2(m)))); return x + np.fft.irfft(f)[:len(x)] * wet
def sweep(d, *pts): return 2 * np.pi * np.cumsum(curve(d, *pts)) / SR
def saw(ph): return 2 * ((ph / (2 * np.pi)) % 1) - 1
def steel(d, f, t): return ring(d, [(f * r, t * q, g) for r, q, g in ((1, 1, .6), (1.483, .8, .9), (2.09, .75, .8), (2.756, .6, .9), (3.41, .5, .6), (4.27, .42, .6), (5.404, .3, .5), (6.61, .25, .35), (7.9, .18, .3))])

# ---- the sounds ----
def cannon(v): d = .22; return drive(mix(d, (0, 1., thump(d, 330 - 40 * v, 90, .025)), (0, .9, n1(band(noise(d), 1700 + 300 * v, 1.1) * decay(d, .018))), (.0, .35, n1(steel(d, 1900 + 230 * v, .02))), (.012, .4, n1(low(noise(d), 700) * decay(d, .05)))), 1.8)
def rocket(): d = 1.1; return mix(d, (0, .8, n1(low(noise(d), 900) * decay(d, .06))), (0, .8, n1(band(noise(d), [(0, 700), (.25, 2600), (1.1, 1100)], .9) * curve(d, (0, .2), (.12, 1), (.5, .6), (1.1, 0)))), (0, .35, thump(d, 160, 55, .09)))
def spit(): d = .34; return drive(np.sin(sweep(d, (0, 1250), (.34, 260)) + 2.4 * np.sin(sweep(d, (0, 170), (.34, 90)))), 2) * decay(d, .11) + .3 * n1(band(noise(d), 2600, .8)) * decay(d, .03)
def bossgun(): d = .7; return room(mix(d, *[(t, g, mix(.4, (0, 1., thump(.4, 200, 42, .07)), (0, .8, n1(low(noise(.4), 1300) * decay(.4, .045))), (0, .25, n1(steel(.4, 430, .05))))) for t, g in ((0, 1), (.07, .8), (.14, .9))]), .3, .25, 3000)
def clang(v): d = .3; f = (980, 1310, 760)[v]; return mix(d, (0, .8, n1(steel(d, f, .07))), (0, .6, n1(band(noise(d), 3600, .8) * decay(d, .007))), (0, .3, thump(d, 260, 120, .02)))
def boom(v): d = 1.; return drive(room(mix(d, (0, 1.1, thump(d, 170 - 25 * v, 40, .14)), (0, 1., n1(low(noise(d), 1700) * decay(d, .07))), (.02, .7, n1(low(noise(d), 380) * decay(d, .26))), *[(rng.uniform(.06, .5), rng.uniform(.1, .35), steel(.15, rng.uniform(700, 2300), .03)) for _ in range(7)]), .3, .25, 2600), 1.6)
def bigboom(v): d = 1.9; return drive(room(mix(d, (0, 1.3, thump(d, 130 - 15 * v, 27, .34)), (0, 1., n1(low(noise(d), 1500) * decay(d, .1))), (.03, 1., n1(low(noise(d), 210) * decay(d, .55))), (.11, .5, n1(low(noise(1.4), 900) * decay(1.4, .12))), *[(rng.uniform(.15, 1.2), rng.uniform(.08, .3), steel(.2, rng.uniform(500, 2100), .05)) for _ in range(12)]), .6, .35, 2200), 2.)
def glass(d, n, lo=2600, hi=7600, spread=.35): return mix(d, *[(rng.uniform(0, spread) ** 1.3, rng.uniform(.2, 1), ring(.2, [(f, .03, 1), (f * 1.7, .02, .5)])) for f in rng.uniform(lo, hi, n)])
def crash(v): d = .8; return room(mix(d, (0, 1., thump(d, 190 - 30 * v, 58, .08)), (0, 1., n1(band(noise(d), 1000 + 300 * v, 1.2) * decay(d, .06))), (.01, .5, n1(steel(d, 520 + 140 * v, .12))), (.03, .35, n1(glass(d - .05, 14)))), .2, .2, 5000)
def civilian(): d = 1.4; h = sum(np.sign(np.sin(2 * np.pi * f * T(.5))) for f in (392, 494)) * curve(.5, (0, 0), (.02, 1), (.42, 1), (.5, 0)); return mix(d, (0, .8, crash(1)), (.42, .32, n1(low(h, 2600))), (1.0, .2, n1(low(h[:int(.3 * SR)], 2600))))
def wall(): d = .7; g = n1(band(noise(d), [(0, 1900), (.5, 1100)], .5) * curve(d, (0, 1), (.4, .7), (.7, 0)) * (1 + .5 * n1(low(noise(d), 60)))); return mix(d, (0, 1., thump(d, 150, 60, .07)), (0, .8, g), (0, .5, n1(steel(d, 610, .14))), (0, .7, n1(low(noise(d), 900) * decay(d, .05))))
def skid(v): d = .8; x = T(d); w = 1 + .03 * n1(low(noise(d), 30)); f = curve(d, (0, 980 + 160 * v), (.8, 700 + 100 * v)); s = sum(g * np.sin(2 * np.pi * np.cumsum(f * r * w) / SR + 1.4 * np.sin(2 * np.pi * 87 * x)) for r, g in ((1, 1), (1.31, .7), (1.97, .4))); return (n1(s) * .7 + .5 * n1(band(noise(d), 1500, .6))) * curve(d, (0, 0), (.04, 1), (.5, .7), (.8, 0))
def emp(): d = 1.5; x = T(d); return room(mix(d, (0, 1., thump(d, 90, 30, .3)), (0, .7, drive(np.sin(sweep(d, (0, 2600), (.25, 240), (1.5, 60)) + 3.5 * np.sin(2 * np.pi * 61 * x)), 2.5) * decay(d, .35)), (0, .5, n1(band(noise(d), [(0, 7000), (.7, 700)], .7) * decay(d, .25))), *[(rng.uniform(.1, 1.), rng.uniform(.1, .3), n1(high(noise(.05), 3000)) * decay(.05, .008)) for _ in range(16)]), .5, .3)
def nitro(): d = 1.8; return drive(mix(d, (0, .8, n1(band(noise(d), [(0, 300), (.25, 2400), (1.8, 900)], 1.) * curve(d, (0, 0), (.08, 1), (.9, .6), (1.8, 0)))), (0, .7, n1(saw(sweep(d, (0, 60), (.7, 170), (1.8, 120)))) * curve(d, (0, 0), (.1, 1), (1., .6), (1.8, 0))), (0, .6, thump(d, 120, 40, .15))), 1.5)
def caltrop(): d = .6; return mix(d, *[(t, g, ring(.12, [(f, .02, 1), (f * 1.62, .014, .7), (f * 2.7, .008, .4)])) for t, g, f in zip(np.sort(rng.uniform(0, .42, 15)), rng.uniform(.35, 1, 15), rng.uniform(2300, 5200, 15))])
def mine(): d = .45; b = ring(.1, [(1480, .04, 1), (2960, .02, .3)], .003); return mix(d, (0, .8, thump(d, 240, 110, .03)), (0, .4, n1(steel(d, 880, .05))), (.14, .5, b), (.28, .5, b))
def tone(d, f, t, a=.004): return ring(d, [(f, t, 1), (f * 2, t * .6, .4), (f * 3, t * .4, .22), (f * 1.004, t, .5)], a)
def notes(d, *n): return mix(d, *[(t, g, tone(min(d - t, .7), f, .16)) for t, g, f in n])
def pickup(): return notes(.6, (0, .6, 659.3), (.07, .7, 880), (.14, .8, 1318.5)) + .12 * mix(.6, (0, 1., thump(.3, 220, 110, .03)))
def fuel(): d = .9; g = mix(d, *[(i * .11, 1 - i * .1, np.sin(sweep(.13, (0, 210 + 40 * i), (.06, 420 + 60 * i), (.13, 260 + 40 * i))) * curve(.13, (0, 0), (.03, 1), (.13, 0))) for i in range(5)]); return mix(d, (0, .8, g), (.3, .5, notes(.55, (0, .8, 784), (.08, 1, 1046.5))))
def repair(): d = .95; r = mix(.42, *[(i * .035, .8, ring(.05, [(2100, .008, 1), (3300, .005, .7)]) + .3 * n1(noise(.05)) * decay(.05, .004)) for i in range(11)]); return mix(d, (0, .7, r), (.42, .7, n1(steel(.4, 1500, .1))), (.5, .5, notes(.45, (0, 1, 880), (.07, 1, 1174.7))))
def shield(): d = 1.; x = T(d); return room(n1(sum(np.sin(sweep(d, (0, 220 * r), (.35, 660 * r), (1., 700 * r)) + .8 * np.sin(2 * np.pi * 7 * x)) / (1 + i) for i, r in enumerate((1, 1.5, 2.01)))) * curve(d, (0, 0), (.25, 1), (1., 0)), .4, .35)
def empty(): d = .16; return mix(d, (0, 1., ring(.08, [(900, .012, 1), (1700, .008, .6)])), (.07, .7, ring(.08, [(700, .012, 1), (1300, .008, .6)])))
def select(): d = .12; return ring(d, [(1450, .016, 1), (2310, .01, .7), (3900, .005, .5)]) + .35 * n1(high(noise(d), 1500)) * decay(d, .004)
def overheat(): d = 1.1; return mix(d, (0, .8, n1(high(noise(d), 2600) * curve(d, (0, 0), (.05, 1), (.5, .5), (1.1, 0)))), *[(i * .13, .45, n1(low(np.sign(np.sin(2 * np.pi * 740 * T(.07))), 3000)) * curve(.07, (0, 0), (.01, 1), (.06, 1), (.07, 0))) for i in range(3)])
def wreck(): d = 2.6; return drive(room(mix(d, (0, .8, skid(1)), (.28, 1., crash(0)), (.4, 1.1, bigboom(0)), (.95, .5, crash(1)), (1.3, .35, glass(.8, 18, spread=.6)), *[(1.2 + i * .19 + i * i * .02, .3 * .8 ** i, steel(.4, 640 + 40 * i, .1)) for i in range(5)]), .4, .2, 4000), 1.4)
def splash(): d = 1.7; return room(mix(d, (0, .6, thump(d, 120, 45, .1)), (.0, 1., n1(band(noise(d), [(0, 1400), (.2, 2600), (1.7, 700)], 1.2) * curve(d, (0, 0), (.03, 1), (.35, .5), (1.7, 0)))), *[(rng.uniform(.4, 1.3), rng.uniform(.1, .3), np.sin(sweep(.12, (0, a), (.12, a * 2.2))) * decay(.12, .03, .008)) for a in rng.uniform(180, 520, 12)]), .3, .2)
def respawn(): d = 1.4; k = saw(sweep(.5, (0, 38), (.5, 44))) * (1 + n1(np.sin(2 * np.pi * 11 * T(.5)))); return drive(mix(d, (0, .5, n1(low(k, 900))), (.42, 1., n1(low(saw(sweep(.95, (0, 55), (.3, 150), (.95, 85))) + .5 * noise(.95), 1100) * curve(.95, (0, 0), (.06, 1), (.4, .8), (.95, 0))))), 1.8)
def beep(f, d, c=3000): return n1(low(np.sign(np.sin(2 * np.pi * f * T(d))), c)) * curve(d, (0, 0), (.006, 1), (d - .01, 1), (d, 0))
def lowfuel(): return mix(.8, *[(t, .6, beep(587, .11, 2200)) for t in (0, .2, .4)])
def warn(): d = 2.6; x = T(d); f = 520 + 240 * np.sin(2 * np.pi * .8 * x - 1.57); return room(n1(low(saw(2 * np.pi * np.cumsum(f) / SR) + saw(2 * np.pi * np.cumsum(f * 1.008) / SR), 2400)) * curve(d, (0, 0), (.1, 1), (2.2, 1), (2.6, 0)), .6, .35, 2600)
def horn(): d = 2.2; s = sum(saw(2 * np.pi * f * T(d) + i) for i, f in enumerate((92.5, 116.5, 138.6, 185, 233))); return room(drive(low(s, 1500), 2.4) * curve(d, (0, 0), (.06, 1), (1.7, 1), (2.2, 0)), .6, .3, 1800)
def bossdown(): d = 3.6; return drive(room(mix(d, (0, 1., bigboom(0)), (.35, .9, boom(0)), (.62, 1.1, bigboom(1)), (1.1, .8, boom(1)), (1.45, .5, crash(0)), (1.7, .3, glass(1., 26, spread=.8)), (.2, .5, thump(3., 70, 22, .9))), .7, .3, 2400), 1.7)
def brass(f, d, a=.02): x = T(d); e = curve(d, (0, 0), (a, 1), (a + .06, .8), (max(a + .07, d - .09), .72), (d, 0)); p = 2 * np.pi * f * x; return sum(np.sin(k * p * (1 + .0007 * (k % 3))) * e ** (1 + k * .22) / k for k in range(1, 12))
def sector(): d = 1.9; return room(mix(d, *[(t, g, brass(f, n)) for t, n, g, f in ((0, .14, .6, 440), (.15, .14, .6, 440), (.3, .14, .6, 440), (.45, 1.2, .6, 587.3), (.45, 1.2, .4, 440), (.45, 1.2, .4, 370), (.45, 1.2, .5, 146.8))]), .5, .3, 4500)
def hurt(v): d = .32; return mix(d, (0, 1., thump(d, 210 - 40 * v, 75, .04)), (0, .7, n1(band(noise(d), 1400 - 300 * v, 1.) * decay(d, .03))), (0, .4, n1(steel(d, 560 + 90 * v, .05))))
def wasp(): d = 1.3; x = T(d); f = curve(d, (0, 150), (.55, 205), (1.3, 120)); return low(saw(2 * np.pi * np.cumsum(f) / SR) + saw(2 * np.pi * np.cumsum(f * 1.34) / SR), 2600) * curve(d, (0, 0), (.45, 1), (1.3, 0)) * (1 + .3 * np.sin(2 * np.pi * 24 * x))
def chain(): return notes(.42, (0, .8, 1046.5), (.05, 1, 1568))
def win(): d = 2.6; return room(mix(d, *[(t, g, brass(f, n)) for t, n, g, f in ((0, .16, .6, 392), (.17, .16, .6, 523.3), (.34, .16, .6, 659.3), (.51, .4, .6, 784), (.51, .4, .4, 523.3), (.93, .2, .6, 698.5), (1.14, 1.3, .6, 1046.5), (1.14, 1.3, .4, 784), (1.14, 1.3, .4, 659.3), (1.14, 1.3, .5, 130.8))]), .5, .3, 5000)
def lose(): d = 2.7; return room(mix(d, *[(t, g, brass(f, n, .05)) for t, n, g, f in ((0, .5, .5, 293.7), (0, .5, .4, 220), (.52, .5, .5, 277.2), (.52, .5, .4, 207.7), (1.04, .5, .5, 261.6), (1.04, .5, .4, 196), (1.56, 1.1, .5, 220), (1.56, 1.1, .4, 146.8), (1.56, 1.1, .5, 73.4))]), .6, .35, 3000)

BLOCK = 1017                                     # samples in a 512-byte ADPCM block: whole blocks, or the loop would have a gap in it
def engine(k):
    """a V8 at speed k of 8: exactly periodic, so it loops without a seam"""
    n = BLOCK * 20; f = np.fft.rfftfreq(n, 1 / SR); s = np.zeros(len(f), complex); r = np.random.RandomState(40 + k); fire = 52 + 15.5 * k; m = max(1, int(round(fire / 8 / f[1])))
    body = lambda q: .22 + np.exp(-((q - 95) / 60) ** 2) + .8 * np.exp(-((q - 240 - 12 * k) / 110) ** 2) + .32 * np.exp(-((q - 760 - 40 * k) / 330) ** 2)
    for h in range(1, 400):
        q = h * m * f[1]
        if q > 4200: break
        s[h * m] = (1. if h % 8 == 0 else .34 if h % 4 == 0 else .13) * r.uniform(.6, 1.2) * np.exp(2j * np.pi * r.rand()) * body(q) / (h / 8) ** .55
    a = (r.randn(len(f)) + 1j * r.randn(len(f))) * (.012 + .003 * k) * np.exp(-((np.log2(np.maximum(f, 20)) - np.log2(420 + 110 * k)) / 1.3) ** 2); x = np.fft.irfft(s + a, n); x = np.tanh(x / np.abs(x).max() * 2.1)
    return x / np.sqrt((x ** 2).mean()) * 10 ** (-19.5 / 20)
ENGINES = 8

# id: (loudness, [the versions of it])
S = {'CANNON': (-20, [lambda: cannon(0), lambda: cannon(1)]), 'ROCKET': (-17, [rocket]), 'SPIT': (-21, [spit]), 'BOSSGUN': (-17, [bossgun]), 'CLANG': (-21, [lambda: clang(0), lambda: clang(1), lambda: clang(2)]),
     'BOOM': (-15, [lambda: boom(0), lambda: boom(1)]), 'BIGBOOM': (-12.5, [lambda: bigboom(0), lambda: bigboom(1)]), 'CIVILIAN': (-16, [civilian]), 'CRASH': (-15, [lambda: crash(0), lambda: crash(1)]), 'WALL': (-16, [wall]),
     'SKID': (-21, [lambda: skid(0), lambda: skid(1)]), 'EMP': (-14, [emp]), 'NITRO': (-15, [nitro]), 'CALTROP': (-22, [caltrop]), 'MINE': (-21, [mine]), 'PICKUP': (-19, [pickup]), 'FUEL': (-19, [fuel]), 'REPAIR': (-19, [repair]), 'SHIELD': (-19, [shield]),
     'EMPTY': (-24, [empty]), 'SELECT': (-25, [select]), 'OVERHEAT': (-20, [overheat]), 'WRECK': (-12, [wreck]), 'SPLASH': (-15, [splash]), 'RESPAWN': (-17, [respawn]), 'LOWFUEL': (-22, [lowfuel]), 'WARN': (-18, [warn]), 'HORN': (-15, [horn]), 'BOSSDOWN': (-11.5, [bossdown]),
     'SECTOR': (-17, [sector]), 'HURT': (-18, [lambda: hurt(0), lambda: hurt(1)]), 'WASP': (-23, [wasp]), 'CHAIN': (-24, [chain]), 'WIN': (-16, [win]), 'LOSE': (-17, [lose])}
def finish(x, db):
    """trim the silence, set how loud the loudest quarter second is, and round off the peaks"""
    x = x - x.mean(); k = np.nonzero(np.abs(x) > np.abs(x).max() * .003)[0]; x = x[max(0, k[0] - 16):k[-1] + 1].copy(); n = min(len(x), 320); x[-n:] *= np.linspace(1, 0, n); w = SR // 4; p = np.convolve(high(x, 60) ** 2, np.ones(w) / w); x = x * 10 ** (db / 20) / np.sqrt(p.max()); a = np.abs(x); return np.where(a > .6, np.sign(x) * (.6 + .36 * np.tanh((a - .6) / .36)), x)
def pack(x):
    with tempfile.TemporaryDirectory() as t:
        p = subprocess.run(['ffmpeg', '-v', 'error', '-f', 's16le', '-ar', str(SR), '-ac', '1', '-i', '-', '-c:a', 'adpcm_ima_wav', '-block_size', '512', '-bitexact', '-map_metadata', '-1', '-y', t + '/a.wav'], input=(np.clip(x, -1, 1) * 32767).astype('<i2').tobytes(), check=True); return open(t + '/a.wav', 'rb').read()
def main():
    out = ['/* Ashline -- the sound effects.  Generated by tools/make_sounds.py: do not edit. */', '#include "sound_ids.h"', '']; tab = []; first = []; total = 0
    for name, (db, vs) in S.items():
        first.append((len(tab), len(vs)))
        for i, f in enumerate(vs):
            rng.seed(sum(name.encode()) * 7 + i); x = finish(f(), db); z = pack(x); total += len(z); ident = '%s%d' % (name.lower(), i)
            if '--wav' in sys.argv: d = pathlib.Path(sys.argv[sys.argv.index('--wav') + 1]); d.mkdir(parents=True, exist_ok=True); (d / (ident + '.wav')).write_bytes(z)
            sp = np.abs(np.fft.rfft(x)) ** 2; fr = np.fft.rfftfreq(len(x), 1 / SR); print('%-9s %.2fs peak %.2f center %5d Hz %6d bytes' % (ident, len(x) / SR, np.abs(x).max(), (sp * fr).sum() / sp.sum(), len(z)))
            out.append('static const unsigned char %s[] = {' % ident); out += [','.join(map(str, z[j:j + 32])) + ',' for j in range(0, len(z), 32)]; out.append('};'); tab.append('    { "ashline-%s-%s.wav", %s, %d },' % (ident, hashlib.sha256(z).hexdigest()[:8], ident, len(z)))
    engines = len(tab)
    for k in range(ENGINES):                      # these loop: no trimming, no fading
        z = pack(engine(k)); total += len(z); ident = 'engine%d' % k
        if '--wav' in sys.argv: (d / (ident + '.wav')).write_bytes(z)
        out.append('static const unsigned char %s[] = {' % ident); out += [','.join(map(str, z[j:j + 32])) + ',' for j in range(0, len(z), 32)]; out.append('};'); tab.append('    { "ashline-%s-%s.wav", %s, %d },' % (ident, hashlib.sha256(z).hexdigest()[:8], ident, len(z)))
    out += ['const SoundFile g_sound_files[SOUND_FILES] = {'] + tab + ['};', '/* first file, how many versions */', 'const unsigned char g_sound_of[SFX_COUNT][2] = { %s };' % ', '.join('{ %d, %d }' % f for f in first), '']; (ROOT / 'src/sound_data.c').write_text('\n'.join(out))
    (ROOT / 'src/sound_ids.h').write_text('\n'.join(['/* Ashline -- the sound effects.  Generated by tools/make_sounds.py: do not edit. */', '#ifndef ASH_SOUND_IDS_H', '#define ASH_SOUND_IDS_H', 'enum {'] + ['    SFX_%s,' % n for n in S] + ['    SFX_COUNT', '};', '#define SOUND_FILES %d' % len(tab), '#define ENGINE_FIRST %d            /* the engine, slow to fast */' % engines, '#define ENGINE_N %d' % ENGINES, 'typedef struct { const char *file; const unsigned char *data; unsigned size; } SoundFile;', 'extern const SoundFile g_sound_files[SOUND_FILES];', 'extern const unsigned char g_sound_of[SFX_COUNT][2];', '#endif', '']))
    print('%d sounds, %d files, %d KB' % (len(S), len(tab), total // 1024))
if __name__ == '__main__': main()
