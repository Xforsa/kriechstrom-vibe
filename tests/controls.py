#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# KRIECHSTROM for VIBE FM: the controls without pads, by the SDK's UI guide (tests/run.sh).
#   controls.py script FILE.json     the script for tools/kx-test.mjs
#   controls.py check DIR            what the firmware said it shows (state.json) and played (audio.wav)
import json, sys, wave, array, math
B = dict(F1=0, F2=1, F3=2, F4=3, F5=4, F6=5, SHIFT=6, ENTER=9, K1=10, K5=14, K6=15, RETURN=16, HOME=17, LEFT=18, MENU=19,
         RIGHT=20, STOP=22, PLAY=23, PUSH=24)
A, SND, DATA = 4, 5, 6

class Script:
    def __init__(self): self.t, self.st = 1.5, []
    def ev(self, *a): self.st.append({"t": round(self.t, 3), "ev": list(a)})
    def down(self, k): self.ev(3, B[k], 1, 0); self.t += 0.05
    def up(self, k): self.ev(3, B[k], 0, 0); self.t += 0.2
    def b(self, k): self.down(k); self.up(k)
    def e(self, i, d, n=1):
        for _ in range(n): self.ev(4, i, 0, d); self.t += 0.06
        self.t += 0.1
    def tap(self, x, y): self.ev(16, 0, 1, y * 512 + x); self.ev(16, 2, 0, y * 512 + x); self.t += 0.25
    def s(self, name): self.t += 0.1; self.st.append({"t": round(self.t, 3), "state": name, "shot": name}); self.t += 0.1

def script(f):
    s = Script()
    s.e(A, 1); s.b('F2'); s.t += 0.5; s.s('start')          # (A on the start screen: nothing behind it)
    s.e(A, 1, 2); s.s('a2'); s.e(A, -1); s.s('a1'); s.e(A, -1, 5); s.s('a0')   # A: the track
    s.e(SND, 1); s.s('b1'); s.e(SND, -1); s.s('b0')          # B: its sound
    s.down('SHIFT'); s.e(SND, 1); s.up('SHIFT'); s.s('engine'); s.b('F6')
    s.down('SHIFT'); s.e(A, -1, 4); s.up('SHIFT'); s.s('level')
    s.down('SHIFT'); s.s('shift'); s.b('F3'); s.up('SHIFT'); s.s('mute'); s.down('SHIFT'); s.b('F3'); s.up('SHIFT'); s.s('unmute')
    s.b('HOME'); s.s('home'); s.b('PUSH'); s.s('menu')       # HOME, ENTER: MENU
    s.b('RETURN')
    s.b('K6'); s.s('steps'); s.e(A, 1, 3); s.s('step'); s.e(SND, 1, 2); s.s('note')
    s.b('F4'); s.b('F4'); s.s('drum')                        # T4, the drums: off, hit, accent and back
    for k in range(3): s.e(SND, -1)
    s.s('doff'); s.e(SND, 1); s.s('dhit'); s.e(SND, 1); s.s('dacc'); s.e(SND, -1); s.s('dhit2'); s.e(SND, -1); s.s('doff2')
    s.b('RIGHT'); s.b('RIGHT'); s.s('events'); s.tap(60, 98 + 17 + 6); s.s('evrow'); s.b('RIGHT'); s.s('song')
    s.tap(60 + 8 + 60 + 10, 96 + 16 + 18 + 6); s.s('songrow'); s.b('RIGHT'); s.s('spine')
    s.down('SHIFT'); s.s('spshift'); s.b('F1'); s.up('SHIFT')
    s.b('MENU'); s.tap(4 + 3 * 95 + 40, 96 + 20); s.s('mixer')
    s.b('PUSH'); s.s('mxmute'); s.b('PUSH'); s.s('mxun'); s.down('SHIFT'); s.b('PUSH'); s.up('SHIFT'); s.s('solo')
    s.down('SHIFT'); s.b('PUSH'); s.up('SHIFT'); s.s('unsolo')
    s.b('MENU'); s.tap(4 + 3 * 95 + 40, 96 + 44 + 20); s.e(0, 1, 5); s.s('padfx')
    s.b('PLAY'); s.t += 2.0; s.mark = s.t
    s.down('ENTER'); s.t += 2.4; s.s('held'); s.up('ENTER'); s.t += 2.4
    json.dump({"seconds": s.t, "steps": s.st, "mark": s.mark}, open(f, 'w'))

def check(d):
    z = json.load(open(d + '/state.json')); bad = []
    def ok(name, v):
        if not v: bad.append(name)
    sel = lambda n: int(z[n]['par']['mix_select']) if 'mix_select' in z[n]['par'] else None
    mute = lambda n: [int(z[n]['par']['mix_%d_mute' % k]) for k in (1, 2, 3, 4)]
    lev = lambda n: z[n]['par']['mix_1_level']
    ok('start', sel('start') == 1)
    ok('A track', [sel('a2'), sel('a1'), sel('a0')] == [3, 2, 1])
    ok('B sound', z['b1']['value'] != z['a0']['value'] and z['b0']['value'] == z['a0']['value'])
    ok('SHIFT+B engine', z['engine']['name'] != z['b0']['name'])
    ok('SHIFT+A level', lev('level') == lev('engine') - 12)
    ok('SHIFT captions', z['shift']['f'][:4] == ['MUTE 1', 'MUTE 2', 'MUTE 3', 'MUTE 4'] and z['mute']['f'][:4] == ['T1', 'T2', 'T3', 'T4'])
    ok('SHIFT+F mute', mute('mute') == [0, 0, 1, 0] and mute('unmute') == [0] * 4)
    ok('HOME ENTER', z['menu']['page'] == 'MENU')
    ok('SEQ A step', int(z['step']['value'][0]) == int(z['steps']['value'][0]) + 3 and sel('step') == 1)
    ok('SEQ B note', z['note']['value'][1] not in ('-', z['step']['value'][1]))
    ok('drum B', [z[n]['value'][2:] for n in ('doff', 'dhit', 'dacc', 'dhit2', 'doff2')] ==
       [['OFF', '-'], ['ON', '-'], ['ON', 'ACC'], ['ON', '-'], ['OFF', '-']])
    ok('AUTOMATION tap', z['evrow']['value'] != z['events']['value'])
    ok('SONG tap', z['songrow']['value'][:2] == ['2', 'T2'])
    ok('SPINE captions', z['spshift']['f'][:4] == ['FOLL 1', 'FOLL 2', 'FOLL 3', 'FOLL 4'])
    ok('MIXER', [mute(n) for n in ('mxmute', 'mxun', 'solo', 'unsolo')] == [[0, 0, 0, 1], [0] * 4, [1, 1, 1, 0], [0] * 4])
    ok('rings', all(r is not None for r in z['a0']['ring'][:4]) and z['mixer']['ring'][6] is not None and z['start']['ring'][4] is None)
    ok('rings on steps', z['dacc']['ring'][2:4] == [1, 1] and z['doff']['ring'][2:4] == [0, 0] and z['song']['ring'][:4] == [None] * 4)
    w = wave.open(d + '/audio.wav'); a = array.array('h'); a.frombytes(w.readframes(w.getnframes())); a = a[0::2]; sr = w.getframerate()
    b = array.array('h'); w = wave.open(d + '-dry/audio.wav'); b.frombytes(w.readframes(w.getnframes())); b = b[0::2]
    m = json.load(open(d + '.json'))['mark']
    def dif(x, y): r = range(int(x * sr), int(y * sr), 3); return math.sqrt(sum((a[i] - b[i]) ** 2 for i in r) / (sum(b[i] ** 2 for i in r) + 1))
    ok('ENTER holds the effect %.2f %.2f' % (dif(m - 1, m), dif(m + 0.5, m + 2)), dif(m - 1, m) < 0.01 and dif(m + 0.5, m + 2) > 0.1)
    for n in bad: print('controls:', n)
    return 1 if bad else 0

if sys.argv[1] == 'script':
    script(sys.argv[2])
    j = json.load(open(sys.argv[2])); j['steps'] = [x for x in j['steps'] if x.get('ev', [0, 0])[:2] != [3, B['ENTER']]]
    json.dump(j, open(sys.argv[2].replace('.json', '-dry.json'), 'w'))
else:
    sys.exit(check(sys.argv[2]))
