#!/usr/bin/env python3
"""Ashline soundtrack: seven original pieces, written as notation here and
turned into Standard MIDI Files (format 1) embedded in src/music_data.c.
SyncTERM 2.0 plays them through its MIDI synth, looping each track.

    python3 tools/make_music.py          (rewrites src/music_data.c)
    python3 tools/make_music.py --mid D  (also writes the .mid files to D, to listen)

Notation: "D5/2" = note D octave 5 for 2 eighths; "r/2" a rest; chords are
lists. Octave 4 starts at middle C (MIDI 60).  Every bar is checked to add up
to eight eighths."""
import sys, os


PPQ = 96
EIGHTH = PPQ // 2
NOTES = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}


def pitch(n):
    base = NOTES[n[0]]
    i = 1
    while n[i] in '#b':
        base += 1 if n[i] == '#' else -1
        i += 1
    return 12 * (int(n[i:]) + 1) + base


def parse(seq):
    """'D5/2 E5/1 r/1 [D4,F#4,A4]/8' -> [(pitches, eighths)]"""
    out = []
    for tok in seq.split():
        what, dur = tok.split('/')
        if what == 'r':
            out.append(([], float(dur)))
        elif what.startswith('['):
            out.append(([pitch(p) for p in what[1:-1].split(',')], float(dur)))
        else:
            out.append(([pitch(what)], float(dur)))
    return out


def vlq(v):
    b = [v & 0x7F]
    v >>= 7
    while v:
        b.insert(0, (v & 0x7F) | 0x80)
        v >>= 7
    return bytes(b)


def track(events):
    """events: (tick, priority, bytes) -> MTrk chunk"""
    events.sort(key=lambda e: (e[0], e[1]))
    data, now = b'', 0
    for t, _, ev in events:
        data += vlq(t - now) + ev
        now = t
    data += vlq(0) + b'\xff\x2f\x00'
    return b'MTrk' + len(data).to_bytes(4, 'big') + data


def voice(seq, ch, program, vel, gate=0.9, repeat=1):
    ev = [(0, 0, bytes([0xC0 | ch, program]))]
    t = 0
    for _ in range(repeat):
        for ps, d in parse(seq):
            length = int(d * EIGHTH)
            for p in ps:
                ev.append((t, 2, bytes([0x90 | ch, p, vel])))
                ev.append((t + max(1, int(length * gate)), 1, bytes([0x80 | ch, p, 0])))
            t += length
    return ev, t


def drums(pattern, bars, vel=90):
    """pattern: {note: 'x...x...'} one char per sixteenth, 16 per bar"""
    ev, s = [], PPQ // 4
    for bar in range(bars):
        for note, pat in pattern.items():
            for i, c in enumerate(pat):
                if c in 'xX':
                    t = (bar * 16 + i) * s
                    v = vel if c == 'x' else min(127, vel + 25)
                    ev.append((t, 2, bytes([0x99, note, v])))
                    ev.append((t + s // 2, 1, bytes([0x89, note, 0])))
    return ev


def song(bpm, parts, length):
    tempo = int(60_000_000 / bpm)
    head = [(0, 0, b'\xff\x51\x03' + tempo.to_bytes(3, 'big')), (0, 0, b'\xff\x58\x04\x04\x02\x18\x08')]
    chunks = [track(head)] + [track(p) for p in parts]
    # a silent marker at the very end so every loop is exactly `length` long
    chunks.append(track([(length, 0, b'\xff\x06\x03end')]))
    return b'MThd' + (6).to_bytes(4, 'big') + (1).to_bytes(2, 'big') + len(chunks).to_bytes(2, 'big') + PPQ.to_bytes(2, 'big') + b''.join(chunks)


def arps(chords, pattern):
    """each chord (list of note names) spread as eighths by index pattern"""
    out = []
    for ch in chords:
        for i in pattern:
            out.append(ch[i] + '/1')
    return ' '.join(out)



def bars(seq, n):
    """check a line adds up to n bars of 8 eighths"""
    total = sum(d for _, d in parse(seq))
    if abs(total - n * 8) > 1e-6: sys.exit('a part is %g eighths long, not %d' % (total, n * 8))
    return seq


def chord_line(chords, pattern):
    """a chord per bar, played in the rhythm `pattern` ('x/1 x/1 r/1 ...')"""
    out = []
    for c in chords:
        out.append(' '.join(('[%s]/%s' % (c, d)) if w == 'x' else 'r/%s' % d for w, d in (t.split('/') for t in pattern.split())))
    return ' '.join(out)


def bassline(roots, pattern):
    """per bar: each step is 'r' (root), 'o' (octave up), 'f' (fifth) or '-' (rest), an eighth each"""
    up = lambda n, k: n[:-1] + str(int(n[-1]) + k)
    fifth = {'C': 'G', 'D': 'A', 'E': 'B', 'F': 'C', 'G': 'D', 'A': 'E', 'B': 'F#'}
    out = []
    for r in roots:
        name = r[:-1]; octv = int(r[-1])
        f = fifth[name[0]] + ('b' if name.endswith('b') and name[0] != 'B' else '')
        f = {'Bb': 'F', 'Ab': 'Eb', 'Db': 'Ab', 'Eb': 'Bb'}.get(name, f)
        if name == 'B': f = 'F#'
        if name.endswith('#'): f = {'C#': 'G#', 'F#': 'C#', 'G#': 'D#'}[name]
        fo = octv + (1 if 'CDEFGAB'.index(f[0]) < 'CDEFGAB'.index(name[0]) else 0)
        for s in pattern:
            out.append({'r': r + '/1', 'o': up(r, 1) + '/1', 'f': '%s%d/1' % (f, fo), '-': 'r/1'}[s])
    return ' '.join(out)


def pads(chords): return bars(' '.join('[%s]/8' % c for c in chords), len(chords))
def roots(chords, down=1):
    out = []
    for c in chords: n = c.split(',')[0]; out.append(n[:-1] + str(int(n[-1]) - down))
    return out
def timp(notes, pattern): return ' '.join((n + '/1') if s == 'x' else 'r/1' for n in notes for s in pattern)


GTR, BASS, SYN = 30, 38, 81             # distorted guitar, synth bass, saw lead
ROCK = {36: 'x...x...x.x.x...', 38: '....x.......x...', 42: 'x.x.x.x.x.x.x.x.', 49: 'x...............'}
def fifths(rt): return [','.join((n, F5[n[:-1]] % (int(n[-1]) + (n[0] in 'FGAB'))) + (n[:-1] + str(int(n[-1]) + 1),)) for n in rt]
F5 = {'C': 'G%d', 'D': 'A%d', 'E': 'B%d', 'F': 'C%d', 'G': 'D%d', 'A': 'E%d', 'B': 'F#%d', 'Bb': 'F%d', 'Eb': 'Bb%d', 'Ab': 'Eb%d', 'C#': 'G#%d', 'F#': 'C#%d', 'G#': 'D#%d'}
def low1(rt): return [n[:-1] + str(int(n[-1]) - 1) for n in rt]


# ---------------------------------------------------------------- title
# "The Ashline" -- E minor, 96 bpm, 16 bars.  A lone guitar over a burning sky.
def title():
    r = ['E3', 'E3', 'C3', 'D3', 'E3', 'G3', 'A3', 'B2', 'C3', 'D3', 'E3', 'E3', 'A3', 'C3', 'B2', 'E3']
    ch = {'E3': 'E3,B3,E4,G4', 'C3': 'C3,G3,C4,E4', 'D3': 'D3,A3,D4,F#4', 'G3': 'G3,B3,D4,G4', 'A3': 'A3,C4,E4,A4', 'B2': 'B2,F#3,B3,D#4'}
    mel = bars('E4/3 G4/1 B4/4 ' 'A4/1 G4/1 F#4/2 E4/4 ' 'E4/2 G4/2 C5/3 B4/1 ' 'A4/6 F#4/2 ' 'G4/3 A4/1 B4/2 E5/2 ' 'D5/3 B4/1 G4/4 ' 'A4/2 C5/2 E5/3 D5/1 ' 'D#5/4 B4/4 '
               'E5/3 D5/1 C5/2 G4/2 ' 'F#5/3 E5/1 D5/4 ' 'B4/2 E5/2 G5/3 F#5/1 ' 'E5/8 ' 'A5/3 G5/1 E5/2 C5/2 ' 'G5/3 E5/1 C5/4 ' 'F#5/2 D#5/2 B4/2 F#5/2 ' 'E5/8', 16)
    return song(96, [voice(mel, 0, 29, 92, .97)[0], voice(pads([ch[x] for x in r]), 1, 89, 62, 1.)[0], voice(bars(bassline(low1(r), 'r---r-f-'), 16), 2, 33, 88, .9)[0], voice(bars(arps([ch[x].split(',') for x in r], [0, 2, 3, 2, 1, 2, 3, 2]), 16), 3, 27, 46, .9)[0],
                     drums({36: 'x.......x.x.....', 38: '........x.......', 42: 'x...x...x...x...', 49: 'x...............'}, 16, 54)], 16 * 8 * EIGHTH), 16, 96


# ---------------------------------------------------------------- dustbowl
# "Dust and Diesel" -- A minor pentatonic, 144 bpm, 16 bars.  Desert rock.
def dustbowl():
    r = ['A2', 'A2', 'C3', 'D3', 'A2', 'A2', 'G2', 'A2', 'F2', 'G2', 'A2', 'A2', 'F2', 'G2', 'E2', 'E2']
    mel = bars('A4/1 C5/1 D5/1 E5/1 r/1 D5/1 C5/2 ' 'A4/3 G4/1 A4/4 ' 'C5/1 D5/1 E5/1 G5/1 r/1 E5/1 D5/2 ' 'D5/6 r/2 ' 'A5/2 G5/1 E5/1 D5/1 C5/1 D5/2 ' 'E5/3 D5/1 C5/2 A4/2 ' 'G4/1 A4/1 C5/1 D5/1 E5/1 D5/1 C5/1 G4/1 ' 'A4/6 r/2 '
               'F5/3 E5/1 C5/2 A4/2 ' 'G5/3 F5/1 D5/4 ' 'E5/1 G5/1 A5/2 G5/1 E5/1 D5/2 ' 'E5/6 r/2 ' 'A5/2 F5/2 C5/2 F5/2 ' 'B5/2 G5/2 D5/4 ' 'E5/1 E5/1 r/1 E5/1 G#5/2 B5/2 ' 'E5/6 r/2', 16)
    return song(144, [voice(mel, 0, 29, 84, .85)[0], voice(bars(chord_line(fifths(r), 'x/1 x/1 r/1 x/1 r/1 x/1 x/1 r/1'), 16), 1, GTR, 70, .6)[0], voice(bars(bassline(low1(r), 'rrrorrfr'), 16), 2, 34, 96, .8)[0], drums(ROCK, 16, 78)], 16 * 8 * EIGHTH), 16, 144


# ---------------------------------------------------------------- rust city
# "Rust City Nights" -- C minor, 132 bpm, 16 bars.  Synths and neon.
def rustcity():
    r = ['C3', 'C3', 'Ab2', 'Bb2', 'C3', 'C3', 'F2', 'G2', 'Ab2', 'Bb2', 'C3', 'Eb3', 'F2', 'Ab2', 'G2', 'G2']
    ch = {'C3': ['C4', 'Eb4', 'G4', 'C5'], 'Ab2': ['Ab3', 'C4', 'Eb4', 'Ab4'], 'Bb2': ['Bb3', 'D4', 'F4', 'Bb4'], 'F2': ['F3', 'Ab3', 'C4', 'F4'], 'G2': ['G3', 'B3', 'D4', 'G4'], 'Eb3': ['Eb4', 'G4', 'Bb4', 'Eb5']}
    mel = bars('G5/4 Eb5/2 F5/2 ' 'G5/3 F5/1 Eb5/2 C5/2 ' 'C5/2 Eb5/2 Ab5/4 ' 'F5/3 Eb5/1 D5/4 ' 'G5/4 C6/3 Bb5/1 ' 'G5/3 F5/1 Eb5/4 ' 'F5/2 Ab5/2 G5/2 F5/2 ' 'D5/6 r/2 '
               'Eb5/2 C5/1 Eb5/1 Ab5/4 ' 'F5/2 D5/1 F5/1 Bb5/4 ' 'G5/1 G5/1 r/1 G5/1 C6/2 G5/2 ' 'Bb5/3 Ab5/1 G5/4 ' 'Ab5/3 G5/1 F5/2 C5/2 ' 'Eb5/2 Ab5/2 C6/4 ' 'B5/3 G5/1 D5/2 G5/2 ' 'G5/6 r/2', 16)
    return song(132, [voice(mel, 0, SYN, 74, .9)[0], voice(bars(arps([ch[x] for x in r], [0, 1, 2, 3, 2, 1, 2, 3]), 16), 1, 90, 58, .5)[0], voice(bars(bassline(low1(r), 'rrorrror'), 16), 2, BASS, 98, .6)[0], voice(pads([','.join(ch[x][:3]) for x in r]), 3, 50, 44, 1.)[0],
                      drums({36: 'x...x...x...x...', 40: '....x.......x...', 42: '..x...x...x...x.', 39: '............x...'}, 16, 78)], 16 * 8 * EIGHTH), 16, 132


# ---------------------------------------------------------------- spillway
# "Over the Spillway" -- D dorian, 150 bpm, 16 bars.  Fast and open.
def spillway():
    r = ['D3', 'D3', 'G2', 'G2', 'D3', 'D3', 'C3', 'C3', 'Bb2', 'C3', 'D3', 'D3', 'G2', 'Bb2', 'A2', 'A2']
    mel = bars('D5/2 A5/2 G5/2 F5/2 ' 'E5/3 F5/1 D5/4 ' 'D5/2 B5/2 A5/2 G5/2 ' 'F5/3 E5/1 D5/4 ' 'D5/2 A5/2 D6/3 C6/1 ' 'A5/3 G5/1 F5/2 D5/2 ' 'E5/2 G5/2 C6/3 B5/1 ' 'G5/6 r/2 '
               'D6/3 C6/1 Bb5/2 F5/2 ' 'E6/3 D6/1 C6/2 G5/2 ' 'F6/2 E6/1 D6/1 A5/4 ' 'D6/6 r/2 ' 'B5/2 D6/2 G5/4 ' 'Bb5/2 D6/2 F6/4 ' 'E6/3 C#6/1 A5/2 C#6/2 ' 'E6/6 r/2', 16)
    return song(150, [voice(mel, 0, 80, 66, .85)[0], voice(bars(chord_line(fifths(r), 'x/3 x/3 x/2'), 16), 1, GTR, 58, .9)[0], voice(bars(bassline(low1(r), 'rorofoRo'.lower()), 16), 2, BASS, 94, .6)[0], voice(pads(fifths(r)), 3, 51, 48, 1.)[0],
                      drums({36: 'x.....x.x.....x.', 38: '....x.......x...', 42: 'x.x.x.x.x.x.x.x.', 51: '..x...x...x...x.'}, 16, 76)], 16 * 8 * EIGHTH), 16, 150


# ---------------------------------------------------------------- blackpine
# "Blackpine" -- F# minor, 126 bpm, 16 bars.  Something is out there.
def blackpine():
    r = ['F#2', 'F#2', 'D3', 'C#3', 'F#2', 'F#2', 'B2', 'C#3', 'D3', 'E3', 'F#2', 'A2', 'B2', 'D3', 'C#3', 'C#3']
    mel = bars('r/2 C#5/2 F#5/4 ' 'E5/1 D5/1 C#5/2 A4/4 ' 'r/2 D5/2 F#5/3 A5/1 ' 'G#5/4 F5/4 ' 'r/2 F#5/2 A5/2 C#6/2 ' 'B5/3 A5/1 F#5/4 ' 'D5/2 F#5/2 B5/3 A5/1 ' 'G#5/6 r/2 '
               'A5/3 F#5/1 D5/4 ' 'B5/3 G#5/1 E5/4 ' 'C#6/2 A5/2 F#5/2 A5/2 ' 'E5/4 C#5/4 ' 'D5/2 F#5/2 B5/2 D6/2 ' 'C#6/3 A5/1 F#5/4 ' 'F5/2 G#5/2 C#6/2 B5/2 ' 'G#5/6 r/2', 16)
    return song(126, [voice(mel, 0, 82, 60, .95)[0], voice(bars(bassline(r, 'rr-rr-rr'), 16), 1, GTR, 72, .5)[0], voice(bars(bassline(low1(r), 'r-rr-rr-'), 16), 2, BASS, 98, .7)[0], voice(pads(fifths(r)), 3, 91, 52, 1.)[0],
                      drums({36: 'x..x..x...x..x..', 38: '........x.......', 42: 'x.x.x.x.x.x.x.x.', 41: '..............xx', 49: 'x...............'}, 16, 72)], 16 * 8 * EIGHTH), 16, 126


# ---------------------------------------------------------------- boss
# "Juggernaut" -- E phrygian, 168 bpm, 16 bars.  As heavy as it gets.
def boss():
    r = ['E2', 'E2', 'F2', 'E2', 'E2', 'E2', 'G2', 'F2', 'A2', 'A2', 'Bb2', 'A2', 'C3', 'B2', 'F2', 'E2']
    mel = bars('E5/1 E5/1 r/1 F5/1 E5/2 B4/2 ' 'D5/1 C5/1 B4/2 E5/4 ' 'F5/1 F5/1 r/1 G5/1 F5/2 C5/2 ' 'E5/8 ' 'E5/1 E5/1 r/1 G5/1 B5/2 G5/2 ' 'F5/1 E5/1 D5/2 E5/4 ' 'G5/2 B5/2 D6/4 ' 'C6/2 A5/2 F5/4 '
               'A5/1 A5/1 r/1 C6/1 E6/2 C6/2 ' 'B5/1 A5/1 G#5/2 A5/4 ' 'Bb5/2 D6/2 F6/4 ' 'E6/3 C6/1 A5/4 ' 'E6/2 C6/2 G5/2 C6/2 ' 'D#6/2 B5/2 F#5/2 B5/2 ' 'C6/2 A5/2 F5/2 C5/2 ' 'B4/2 E5/2 G#5/2 B5/2', 16)
    return song(168, [voice(mel, 0, SYN, 78, .8)[0], voice(bars(chord_line(fifths(r), 'x/1 x/1 x/1 r/1 x/1 x/1 r/1 x/1'), 16), 1, GTR, 84, .45)[0], voice(bars(bassline(low1(['E3' if x == 'E2' else x for x in r]), 'rrrrrrrr'), 16), 2, 34, 104, .7)[0], voice(bars(chord_line(fifths(r), 'x/8'), 16), 3, 61, 62, .8)[0],
                      drums({36: 'x.xxx.x.x.xxx.x.', 38: '....x.......x..x', 42: 'x.x.x.x.x.x.x.x.', 49: 'x.......x.......'}, 16, 86)], 16 * 8 * EIGHTH), 16, 168


# ---------------------------------------------------------------- results
# "Embers" -- E minor, 80 bpm, 8 bars.  The engine ticking as it cools.
def results():
    ch = ['E3,B3,E4,G4', 'C3,G3,C4,E4', 'G3,B3,D4,G4', 'D3,A3,D4,F#4', 'A3,C4,E4,A4', 'C3,G3,C4,E4', 'B2,F#3,B3,D#4', 'E3,B3,E4,G4']
    mel = bars('r/2 B4/2 E5/4 ' 'D5/1 C5/1 G4/2 E4/4 ' 'r/2 D5/2 G5/3 F#5/1 ' 'E5/2 D5/2 A4/4 ' 'r/2 C5/2 E5/2 A5/2 ' 'G5/3 E5/1 C5/4 ' 'B4/2 D#5/2 F#5/4 ' 'E5/8', 8)
    return song(80, [voice(mel, 0, 26, 76, .97)[0], voice(pads(ch), 1, 89, 56, 1.)[0], voice(bars(arps([c.split(',') for c in ch], [0, 1, 2, 3, 2, 3, 1, 2]), 8), 2, 24, 46, .95)[0], voice(bars(bassline(roots(ch), 'r-----f-'), 8), 3, 33, 72, .95)[0]], 8 * 8 * EIGHTH), 8, 80


def main():
    import hashlib
    songs = []
    for f in (title, dustbowl, rustcity, spillway, blackpine, boss, results):        # in the order of MUS_* in src/snd.h
        d, n, bpm = f()
        # the name carries a hash of the notes: SyncTERM keeps the file in its
        # cache for the BBS, and a changed tune must not be mistaken for the old one
        songs.append(('MUSIC_' + f.__name__.upper(), 'ashline-%s-%s.mid' % (f.__name__, hashlib.sha256(d).hexdigest()[:8]), d, n * 4 * 60000 // bpm))
    here = os.path.dirname(os.path.abspath(__file__))
    out = ['/* Generated by tools/make_music.py -- do not edit.  Original compositions',
           ' * for Ashline (Standard MIDI Files, format 1). */', '#include "music.h"', '']
    for sym, name, data, ms in songs:
        out.append('static const unsigned char %s[%d] = {' % (sym, len(data)))
        for i in range(0, len(data), 16):
            out.append('    ' + ','.join('0x%02x' % b for b in data[i:i + 16]) + ',')
        out.append('};')
    out.append('')
    out.append('static const MusicTrack TRACKS[] = {')
    for sym, name, data, ms in songs:
        out.append('    { "%s", %s, sizeof %s, %d },' % (name, sym, sym, ms))
    out.append('};')
    out.append('')
    out.append('const MusicTrack *music_track(int track)')
    out.append('{')
    out.append('    if (track < 1 || track > (int)(sizeof TRACKS / sizeof TRACKS[0])) return 0;')
    out.append('    return &TRACKS[track - 1];')
    out.append('}')
    with open(os.path.join(here, '..', 'src', 'music_data.c'), 'w') as f:
        f.write('\n'.join(out) + '\n')
    if '--mid' in sys.argv:
        d = sys.argv[sys.argv.index('--mid') + 1]
        os.makedirs(d, exist_ok=True)
        for sym, name, data, ms in songs:
            open(os.path.join(d, name), 'wb').write(data)
    for sym, name, data, ms in songs:
        print(name, len(data), 'bytes', ms, 'ms')


if __name__ == '__main__':
    main()
