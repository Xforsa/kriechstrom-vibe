#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# KRIECHSTROM for VIBE FM: the stage's tests (tests/run.sh).
#   stage.py script SONG.json DRAG.json   the scripts for tools/kx-test.mjs
#   stage.py song DIR                     the rings and the STEPS page while a SONG plays, against what MIDI OUT sent
#   stage.py drag DIR                     a knob and the tempo dragged out of their boxes, against a drag inside them
import json, math, sys
B = dict(F1=0, F2=1, F3=2, F4=3, F5=4, K6=15, LEFT=18, MENU=19, RIGHT=20, PUSH=24)
DOWN, MOVE, UP, WHEEL = 0, 1, 2, 3
STEP = 0.15                                       # a sixteenth at the demo's 100 BPM
SECTION = 64 * STEP
AT = 3.2                                          # a section's shot, this far into it
# the stage's layout (kriechstrom/kx_stage.h)
CX, CY, R0, TH, RSTEP = 640, 344, 120, 38, 44
RGB = [(0xE0, 0x30, 0x1C), (0xE8, 0xA2, 0x3A), (0xD9, 0xD2, 0xC2), (0x78, 0x96, 0xB0)]   # (kx_ui.h TRK_RGB)

class Script:
    def __init__(self):
        self.t, self.st = 1.5, []
        self.b('F2'); self.t += 0.5               # (the start screen: the demo song)
        self.ev(19, DOWN, 1, 600 * 4096 + 1000); self.ev(19, UP, 0, 600 * 4096 + 1000); self.t += 0.2   # SCREEN WEAR off
    def ev(self, *a): self.st.append({"t": round(self.t, 3), "ev": list(a)})
    def b(self, k): self.ev(3, B[k], 1, 0); self.t += 0.03; self.ev(3, B[k], 0, 0); self.t += 0.2
    def e(self, i, d, n=1):
        for _ in range(n): self.ev(4, i, 0, d); self.t += 0.03
        self.t += 0.1
    def ptr(self, i, x, y, v=None): self.ev(19, i, int(i != UP), y * 4096 + x if v is None else v); self.t += 0.02
    def drag(self, pts, dt=0.02):                 # (dt 0: the moves all before the next block of sound, as a fast hand's)
        self.ptr(DOWN, *pts[0])
        for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
            n = max(abs(x1 - x0), abs(y1 - y0)) // 8
            for i in range(1, n + 1): self.ptr(MOVE, x0 + (x1 - x0) * i // n, y0 + (y1 - y0) * i // n); self.t += dt - 0.02
        self.ptr(UP, *pts[-1]); self.t += 0.2
    def shot(self, name, at=None, kind="shot"): self.st.append({"t": round(self.t if at is None else at, 3), kind: name}); self.t += 0.1
    def save(self, f): json.dump({"seconds": self.t + 0.5, "steps": sorted(self.st, key=lambda s: s["t"])}, open(f, 'w'))

def scripts(song, drag):
    s = Script()
    s.b('MENU'); s.e(6, 1, 5); s.b('PUSH'); s.e(2, 1)     # MIDI OUT on
    s.b('K6'); s.b('RIGHT'); s.b('RIGHT'); s.b('RIGHT')   # SEQ > SONG
    s.e(1, 1, 2); s.e(2, 1, 2)                            # section 1: T3 silent ("-")
    s.b('F5'); p = s.t - 0.23                             # PLAY
    s.b('LEFT'); s.b('LEFT'); s.b('LEFT')                 # SEQ > STEPS
    # sections: 1 the break, 2 the theme twice, 3 the drive twice
    for n, at in (('1', 0.0), ('2', SECTION), ('3', 3 * SECTION)):
        s.t = p + at + AT
        s.shot('ring' + n, kind="stage_shot")
        s.b('F1'); s.shot('t1_' + n); s.b('F4'); s.shot('t4_' + n)
    s.t = p + 4 * SECTION + 1
    s.save(song)
    d = Script()
    # WALL (x 1112-1252, y 156-278): 104 px up inside its box; the same from near its top, over DAMAGE; by way of CHAR;
    # by way of the rings
    back = [(1180, 170), (1180, 274)]
    d.drag([(1180, 270), (1180, 166)]); d.shot('wall_in', kind="stage_shot")
    d.drag(back); d.shot('wall_back', kind="stage_shot")
    d.drag([(1180, 180), (1180, 76)]); d.shot('wall_up', kind="stage_shot")
    d.drag(back); d.drag([(1180, 270), (1020, 270), (1020, 166)]); d.shot('wall_side', kind="stage_shot")
    d.drag(back); d.drag([(1180, 270), (700, 270), (700, 166)]); d.shot('wall_out', kind="stage_shot")
    d.drag(back); d.drag([(1180, 270), (1180, 166)], 0); d.shot('wall_fast', kind="stage_shot")
    d.drag(back); d.drag([(1180, 270), (1180, 219), (1180, 166)], 0.007); d.shot('wall_odd', kind="stage_shot")
    # INPUT (100, 0 .. 127): 80 px down and back, over CHAR
    d.shot('input_0', kind="stage_shot"); d.drag([(1020, 140), (1020, 220)]); d.shot('input_down', kind="stage_shot")
    d.drag([(1020, 140), (1020, 60)]); d.shot('input_back', kind="stage_shot")
    # the tempo, its drag ending over the knobs
    d.drag([(60, 110), (60, 70)]); d.shot('bpm_in', kind="stage_shot")
    d.drag([(60, 70), (60, 110)]); d.drag([(60, 110), (1100, 110), (1100, 70)]); d.shot('bpm_far', kind="stage_shot")
    d.save(drag)

def load(f):
    from PIL import Image
    return Image.open(f).convert('RGB')

def lit(p, c, lo):                                # the track's colour, at least lo of it, or an accent's (towards white). A TIE
    g = min(1, max(p) / max(c))                   # is half as bright as a note: lo is over it; the drums have no ties
    acc = [v * 0.55 + 255 * 0.45 for v in c]
    return (g >= lo and max(abs(a - b * g) for a, b in zip(p, c)) < 26) or max(abs(a - b) for a, b in zip(p, acc)) < 26

def song(d):
    on, held, down = {}, {}, {}
    ev = [(x['t'], *x['bytes']) for x in json.load(open(d + '/midi.json')) if x['bytes'][0] & 0xE0 == 0x80]
    t0 = min(e[0] for e in ev)
    for t, st, note, vel in ev:
        s, ch = (t - t0) / STEP, st & 15
        if st & 0x10 and vel:
            s = round(s)
            on.setdefault((s // 64, ch), set()).add(s % 64)
            down[ch, note] = s
        elif (ch, note) in down:                  # (the same note again while it is held: legato, no new NOTE ON)
            for i in range(down.pop((ch, note)) + 1, math.ceil(s)): held.setdefault((i // 64, ch), set()).add(i % 64)
    bad = []
    for n, sec in (('1', 0), ('2', 1), ('3', 3)):
        im = load(d + '/ring%s.png' % n)
        heard = [on.get((sec, k), set()) for k in range(4)]
        for k in range(4):
            ln = 16 if n == '1' and k == 2 else 64       # (a silent track: a bar of nothing)
            c, seen = RGB[k], set()
            for s in range(ln):
                for r in range(R0 + k * RSTEP + 1, R0 + k * RSTEP + TH):      # lit right across the step, at one radius
                    an = [(s + 0.5 + o) / ln * 2 * math.pi for o in (-0.25, 0, 0.25)]
                    if all(any(lit(im.getpixel((round(CX + math.sin(a) * q), round(CY - math.cos(a) * q))), c, 0.35 if k == 3 else 0.7) for q in (r, r + 0.5, r + 1)) for a in an):
                        seen.add(s)
            hand = (AT / STEP) % ln / ln                # (under the hand and its trail: not looked at)
            play = {s for s in range(ln) if -0.16 < ((s + 0.5) / ln - hand + 0.5) % 1 - 0.5 < 0.06}
            silent = seen - heard[k] - held.get((sec, k), set())
            if (silent | heard[k] - seen) - play: bad.append(('ring', n, 'T%d' % (k + 1), 'drawn', sorted(seen), 'heard', sorted(heard[k])))
        for k in (0, 3):                          # the STEPS page: its overview, a tick a step
            im2 = load(d + '/t%d_%s.png' % (k + 1, n))
            seen = {s for s in range(64) if max(im2.getpixel((52 + s * 422 // 64 + 2, 101))) > 70}
            if len((seen ^ heard[k])) > 1:        # (the step playing is white, hit or not)
                bad.append(('STEPS', n, 'T%d' % (k + 1), 'drawn', sorted(seen), 'heard', sorted(heard[k])))
    if bad: print(*bad, sep='\n')
    return not bad

def drag(d):
    knob = lambda n: load(d + '/%s.png' % n).crop((1114, 158, 1250, 276)).tobytes()
    bpm = lambda n: load(d + '/%s.png' % n).crop((18, 72, 90, 116)).convert('L').point(lambda v: 255 * (v > 128)).tobytes()   # (its plate lets the rain through)
    bad = [n for n in ('wall_up', 'wall_side', 'wall_out', 'wall_fast', 'wall_odd') if knob(n) != knob('wall_in')]
    inp = lambda n: load(d + '/%s.png' % n).crop((964, 28, 1096, 142)).tobytes()
    bad += ['input'] if inp('input_0') != inp('input_back') or inp('input_0') == inp('input_down') else []
    bad += ['the knob does not turn'] if knob('wall_in') == knob('wall_back') else []
    bad += ['tempo'] if bpm('bpm_far') != bpm('bpm_in') else []
    if bad: print(*bad)
    return not bad

if sys.argv[1] == 'script': scripts(*sys.argv[2:4])
else: sys.exit(0 if {'song': song, 'drag': drag}[sys.argv[1]](sys.argv[2]) else 1)
