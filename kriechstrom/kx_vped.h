/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Grigorii Bezborodov
 * KRIECHSTROM for VIBE FM: the VIBE's own pedals, fourteen more beside the core's thirteen, each one a thing none of
 * those does (tests/vped_cmp.c measures them against all thirteen). They go on the places the FM-1's project does not hold (a
 * track's pedals 2 and 3, the input's, the master's); a track's first pedal is its project INSERT and keeps the core's
 * types. Each is our own, made from what such a box is heard to do:
 *   SNAP   a transient shaper: the attack of each hit pushed up or down, its body apart; a drive after
 *   ROT    grit made of the sidebands alone: a tiny line read wobbling (a sine or a band of noise) and still, the
 *          difference added to the dry, so the note stays and a rot grows around it
 *   SHIFT  a frequency shifter in a delay's loop: every partial moved by the same Hz, spirals up or down each repeat
 *   GRIND  two stages of lopsided drive with a resonant peak between them (PEAK), and a feedback that howls only
 *          while there is sound (a gate on the input closes it ~0.4 s after)
 *   GRAIN  a grain delay: grains of the line an eighth back, pitched (an octave up at the start), sprayed, fed back
 *   ACID   an envelope filter: the level opens a resonant low-pass
 *   VOWEL  three formants through A E I O U, swept once a bar
 *   TREM   a harmonic tremolo: the lows and the highs by turns, in time
 *   EQ     three bands, +-15 dB
 *   ROTOR  a rotating speaker, horn and drum, SLOW or FAST
 *   SPRING a spring tank: each hit a chirp, the lows later
 *   LOSS   an echo down a bad line: its packets lost, repeated, crushed
 *   STUTR  each new hit's start played again at once, then a drone of it
 *   AMP    a valve amp, its supply sagging, into a 4x12
 * Off or at MIX 0: the sound bit for bit (nothing runs). A type change fades the old one out, clears, fades the new
 * one in. The audio flow only. */

enum { VP_SNAP, VP_ROT, VP_SHIFT, VP_GRIND, VP_GRAIN,          /* 0.5.22 (stored as 14 .. 18: append only) */
       VP_ACID, VP_VOWEL, VP_TREM, VP_EQ, VP_ROTOR, VP_SPRING, VP_LOSS, VP_STUTR, VP_AMP, VP_N };
#define KX_PT_N (IT_N + VP_N)                     /* every pedal type: the core's, then ours */
static const char *const VP_NAME[VP_N] = {"SNAP", "ROT", "SHIFT", "GRIND", "GRAIN", "ACID", "VOWEL", "TREM", "EQ",
                                          "ROTOR", "SPRING", "LOSS", "STUTR", "AMP"};

/* ---- the controls: A B C as each one means them ------------------------------------------------------------------ */
static const char *const VP_TIMES[8] = {"JET", "1/32", "1/16", "1/8T", "1/8", "1/8.", "1/4", "1/2"};
static const char *const VP_RATES[7] = {"1/2", "1/4", "1/4T", "1/8", "1/8T", "1/16", "1/32"};
static const char *const VP_SPEEDS[2] = {"SLOW", "FAST"};
#define VU(l, f, df) {l, f, 0, 127, df, 0, 0}
#define VB(l, df) {l, F_BIPCT, -64, 63, df, 0, 0}
#define VE(l, n, nn, df) {l, F_ENUM, 0, nn - 1, df, n, 0}
static const param_desc_t VP_DESC[VP_N][3] = {
    {VB("ATK", 40), VB("BODY", -16), VU("DRIVE", F_PCT, 0)},
    {VU("FREQ", F_PCT, 70), VU("NOISE", F_PCT, 90), VU("AMT", F_PCT, 70)},
    {VB("SHIFT", 20), VU("FDBK", F_PCT, 80), VE("TIME", VP_TIMES, 8, 2)},
    {VU("DRIVE", F_PCT, 70), VU("PEAK", F_PCT, 50), VU("FDBK", F_PCT, 40)},
    {{"PITCH", F_INT, -12, 12, 12, 0, "st"}, VU("SPRAY", F_PCT, 20), VU("FDBK", F_PCT, 50)},
    {VU("FREQ", F_PCT, 30), VB("ENV", 44), VU("RES", F_PCT, 90)},
    {VU("VOWEL", F_PCT, 0), VU("MOVE", F_PCT, 70), VU("RES", F_PCT, 70)},
    {VE("RATE", VP_RATES, 7, 3), VU("DEPTH", F_PCT, 100), VU("SHAPE", F_PCT, 30)},
    {{"LOW", F_INT, -15, 15, 0, 0, "dB"}, {"MID", F_INT, -15, 15, 0, 0, "dB"}, {"HIGH", F_INT, -15, 15, 0, 0, "dB"}},
    {VE("SPEED", VP_SPEEDS, 2, 1), VU("DRIVE", F_PCT, 40), VU("HORN", F_PCT, 80)},
    {VU("DECAY", F_PCT, 80), VU("TONE", F_PCT, 70), VU("DRIP", F_PCT, 80)},
    {VE("TIME", VP_TIMES, 8, 5), VU("LOSS", F_PCT, 70), VU("FDBK", F_PCT, 60)},
    {VU("LEN", F_PCT, 40), {"REPS", F_INT, 1, 8, 4, 0, 0}, VU("DRONE", F_PCT, 50)},
    {VU("GAIN", F_PCT, 70), VU("TONE", F_PCT, 60), VU("SAG", F_PCT, 70)},
};
#undef VU
#undef VB
#undef VE
static const param_desc_t *kx_pdesc(int32_t ty, uint32_t k)   /* any type's A B C */
{
    if (ty >= IT_N && ty < KX_PT_N)
        return &VP_DESC[ty - IT_N][k];
    return ins_desc(ty, k);
}
static const char *kx_ptname(int32_t ty)
{
    return ty >= IT_N && ty < KX_PT_N ? VP_NAME[ty - IT_N] : N_ITYPE[clamp(ty, 0, IT_N - 1)];
}

/* ---- a pedal's state ------------------------------------------------------------------------------------------- */
#define VP_LINE 65536u                            /* each one's line: 1.49 s (a power of two) */
#define VP_MASK (VP_LINE - 1u)
#define VP_INST 18                                /* tracks 4 x 2, the input 3 x 2 sides, the master 2 x 2 sides */
typedef struct {
    float w;                                      /* the wet share now */
    int type;                                     /* the one running (VP_*), -1 none */
    uint32_t rng, wp, n;                          /* noise; the line's next write; samples run */
    float *ln;
    float f[96];                                  /* its filters and followers (each type its own, below) */
} kx_vp_t;
static float kx_vp_pool[VP_INST][VP_LINE];
static kx_vp_t kx_vp[VP_INST];

static void kx_vp_boot(void)
{
    uint32_t i;
    for (i = 0; i < VP_INST; i++)
        kx_vp[i].type = -1, kx_vp[i].ln = kx_vp_pool[i], kx_vp[i].rng = 0x1234567u + (i / 2u) * 977u;
}
static float vp_rnd(kx_vp_t *s)                   /* -1 .. 1 */
{
    s->rng = s->rng * 1664525u + 1013904223u;
    return (float)(int32_t)s->rng * (1.0f / 2147483648.0f);
}
static float vp_u(kx_vp_t *s) { return vp_rnd(s) * 0.5f + 0.5f; }   /* 0 .. 1 */
static float vp_op(float hz) { float a = 6.2831853f * hz / (float)FS; return a > 1.0f ? 1.0f : a; }   /* one-pole */
static float vp_read(const kx_vp_t *s, float back)   /* the line, `back` samples behind the write, cubic */
{
    float p = (float)s->wp - back, fr;
    int32_t i;
    float a, b, c, d;
    while (p < 0.0f)
        p += (float)VP_LINE;
    i = (int32_t)p, fr = p - (float)i;
    a = s->ln[(uint32_t)(i - 1) & VP_MASK], b = s->ln[(uint32_t)i & VP_MASK];
    c = s->ln[(uint32_t)(i + 1) & VP_MASK], d = s->ln[(uint32_t)(i + 2) & VP_MASK];
    return b + 0.5f * fr * (c - a + fr * (2.0f * a - 5.0f * b + 4.0f * c - d + fr * (3.0f * (b - c) + d - a)));
}
static float vp_note(int k)                       /* VP_TIMES in samples */
{
    static const float BEATS[8] = {0.0f, 0.125f, 0.25f, 1.0f / 3.0f, 0.5f, 0.75f, 1.0f, 2.0f};
    float b = (float)beat_samples() * BEATS[clamp(k, 0, 7)];
    if (k <= 0)
        b = 44.0f;                                /* (JET: a millisecond) */
    return vd_minf(b, (float)VP_LINE - 8.0f);
}
static float vp_soft(float x) { return x / (1.0f + vd_absf(x)); }

/* ---- each type, one sample: x in, the wet out (a..c 0..1 or the enum's index) ---------------------------------- */
/* SNAP: f[0] fast, f[1] slow, f[2] the gain */
static float vp_snap(kx_vp_t *s, float x, const int16_t *v)
{
    float ak = (float)clamp(v[1], -64, 63) / 64.0f, sk = (float)clamp(v[2], -64, 63) / 64.0f;
    float dr = (float)clamp(v[3], 0, 127) / 127.0f, m = vd_absf(x), tr, q, g;
    s->f[0] += (m - s->f[0]) * (m > s->f[0] ? 0.25f : 0.0012f);
    s->f[1] += (m - s->f[1]) * (m > s->f[1] ? 0.0015f : 0.00012f);
    tr = s->f[0] > 1e-6f ? vd_clamp((s->f[0] - s->f[1]) / s->f[0], 0.0f, 1.0f) : 0.0f;
    q = ak * tr + sk * (1.0f - tr);
    g = q >= 0.0f ? 1.0f + 3.0f * q : 1.0f + 0.75f * q;
    g = vd_clamp(g, 0.05f, 4.0f);
    s->f[2] += (g - s->f[2]) * 0.06f;
    x *= s->f[2];
    if (dr > 0.0f) {
        float k = 1.0f + dr * 7.0f;
        x = vd_tanh(x * k) / vd_sqrt(k);
    }
    return x;
}

/* ROT: f[0] f[1] the noise's band-pass, f[2] the sine's phase, f[3] the band's level */
static float vp_rot(kx_vp_t *s, float x, const int16_t *v)
{
    float hz = 30.0f * vd_exp2((float)clamp(v[1], 0, 127) / 127.0f * 8.6f), nz = (float)clamp(v[2], 0, 127) / 127.0f;
    float amt = (float)clamp(v[3], 0, 127) / 127.0f, g, sn, nm, m, still, wob;
    g = vd_minf(6.2831853f * hz / (float)FS, 1.2f);
    s->f[0] += g * s->f[1];                       /* (a state-variable band-pass at hz, its output f[1]) */
    s->f[1] += g * (vp_rnd(s) * 1.6f - s->f[0] - 1.0f * s->f[1]);
    s->f[2] += hz / (float)FS;
    if (s->f[2] >= 1.0f)
        s->f[2] -= 1.0f;
    sn = vd_sin(s->f[2]);
    s->f[3] += (s->f[1] * s->f[1] - s->f[3]) * 0.0005f;   /* (the band's level: its wobble as deep as the sine's) */
    nm = vd_clamp(s->f[1] / vd_sqrt(s->f[3] + 1e-9f) * 0.6f, -1.0f, 1.0f);
    m = sn + (nm - sn) * nz;
    s->ln[s->wp & VP_MASK] = x;
    still = vp_read(s, 56.0f);
    wob = vp_read(s, 56.0f + amt * 52.0f * m);
    return x + (wob - still) * 1.6f;             /* (the dry whole, the grit beside it: no comb) */
}

/* SHIFT: two chains of all-passes 90 degrees apart (8 stages, each x1 x2 y1 y2: f[0..31]), f[32] the oscillator,
 * f[33] the loop's out, f[34] f[35] the loop's tone, f[36] the second chain's one sample */
static const float VP_HA[8] = {0.47940086f, 0.87621849f, 0.97659758f, 0.99749792f,   /* (the stages' a squared) */
                               0.16175849f, 0.73302906f, 0.94534970f, 0.99059917f};
static float vp_ap(float *st, float a, float x)  /* y = a (x + y[n-2]) - x[n-2] */
{
    float y = a * (x + st[3]) - st[1];
    st[1] = st[0], st[0] = x, st[3] = st[2], st[2] = y;
    return y;
}
static float vp_shift(kx_vp_t *s, float x, const int16_t *v)
{
    float sh = (float)clamp(v[1], -64, 63) / 64.0f, fb = (float)clamp(v[2], 0, 127) / 127.0f * 0.92f;
    float hz = sh * sh * sh * 1500.0f, in, re, im, d, y;
    int i;
    in = x + vp_soft(s->f[33] * 1.2f) * fb;
    s->ln[s->wp & VP_MASK] = in;
    d = vp_read(s, vp_note(v[3]));
    s->f[34] += (d - s->f[34]) * vp_op(7000.0f);   /* the loop's tone */
    s->f[35] += (s->f[34] - s->f[35]) * vp_op(40.0f);
    d = s->f[34] - s->f[35];
    re = d, im = d;
    for (i = 0; i < 4; i++)
        re = vp_ap(&s->f[i * 4], VP_HA[i], re);
    for (i = 4; i < 8; i++)
        im = vp_ap(&s->f[i * 4], VP_HA[i], im);
    y = s->f[36], s->f[36] = re;                  /* (the first chain a sample later: the pair 90 degrees apart) */
    s->f[32] += hz / (float)FS;
    s->f[32] -= (float)(int32_t)s->f[32];
    if (s->f[32] < 0.0f)
        s->f[32] += 1.0f;
    y = y * vd_sin(s->f[32] + 0.25f) - im * vd_sin(s->f[32]);
    s->f[33] = y;
    return y;
}

/* GRIND: f[0] the first stage's high-pass, f[1] f[2] the peak, f[3] the low-pass, f[4] f[5] DC, f[6] the gate,
 * f[7] the loop's low-pass, f[8] the gate's hold, f[9] f[10] the levels in and out */
static float vp_diode(float x) { return x > 0.0f ? vd_tanh(x) : vd_tanh(x * 0.4f) * 1.4f; }   /* (lopsided: even and odd) */
static float vp_grind(kx_vp_t *s, float x, const int16_t *v)
{
    float dr = (float)clamp(v[1], 0, 127) / 127.0f, fb = (float)clamp(v[3], 0, 127) / 127.0f * 0.85f;
    float k = vd_exp2(dr * 6.0f), y, g, m, back;
    m = vd_absf(x);                               /* the gate: open while the sound is there */
    if (m > 0.016f)
        s->f[8] = 0.4f * (float)FS;
    else if (s->f[8] > 0.0f)
        s->f[8] -= 1.0f;
    s->f[6] += ((s->f[8] > 0.0f ? 1.0f : 0.0f) - s->f[6]) * 0.0008f;
    back = vp_read(s, 1020.0f);
    s->f[7] += (back - s->f[7]) * vp_op(3000.0f);
    y = vp_diode((x + vp_soft(s->f[7]) * fb * s->f[6]) * k);
    s->f[0] += (y - s->f[0]) * vp_op(120.0f);
    y -= s->f[0];
    g = vd_minf(6.2831853f * 250.0f * vd_exp2((float)clamp(v[2], 0, 127) / 127.0f * 3.7f) / (float)FS, 1.0f);
    s->f[1] += g * s->f[2];                       /* the peak between the stages (PEAK: 250 Hz .. 3.2 kHz), resonant */
    s->f[2] += g * (y - s->f[1] - 0.35f * s->f[2]);
    y = vd_tanh((y + s->f[2] * 2.0f) * (1.0f + dr * 3.0f));
    s->f[3] += (y - s->f[3]) * vp_op(6500.0f);
    y = s->f[3];
    s->f[5] = y - s->f[4] + 0.999f * s->f[5];
    s->f[4] = y;
    s->ln[s->wp & VP_MASK] = s->f[5];
    s->f[9] += (m * m - s->f[9]) * 0.0003f;       /* the level kept: the drive changes the sound, not how loud */
    s->f[10] += (s->f[5] * s->f[5] - s->f[10]) * 0.0003f;
    g = vd_sqrt((s->f[9] + 1e-9f) / (s->f[10] + 1e-9f)) * 1.2f;
    return s->f[5] * vd_minf(g, 1.0f);
}

/* GRAIN: two grains (each: f[g*4] its place behind the write, +1 its rate, +2 its age, +3 its length), f[8] the next
 * launch, f[9] the feedback's high-pass, f[10] the wet before */
static float vp_grain(kx_vp_t *s, float x, const int16_t *v)
{
    float pr = vd_exp2((float)clamp(v[1], -12, 12) / 12.0f), spray = (float)clamp(v[2], 0, 127) / 127.0f;
    float fb = (float)clamp(v[3], 0, 127) / 127.0f * 0.9f, wet = 0.0f, per = 0.04f * (float)FS, in;
    int g;
    s->f[9] += (s->f[10] - s->f[9]) * vp_op(20.0f);
    in = x + vp_soft((s->f[10] - s->f[9]) * 1.1f) * fb;
    s->ln[s->wp & VP_MASK] = in;
    s->f[8] -= 1.0f;
    if (s->f[8] <= 0.0f) {                        /* a new grain, where the older one ends */
        int o = s->f[2] > s->f[6] ? 0 : 1;
        float len = per * 2.0f, back = vp_note(4) + spray * 0.3f * (float)FS * vp_u(s);
        if (pr > 1.0f)
            back += len * (pr - 1.0f);
        s->f[o * 4] = vd_minf(back, (float)VP_LINE - len * 3.0f);
        s->f[o * 4 + 1] = pr, s->f[o * 4 + 2] = 0.0f, s->f[o * 4 + 3] = len;
        s->f[8] = per;
    }
    for (g = 0; g < 2; g++) {
        float *G = &s->f[g * 4];
        if (G[3] > 0.0f && G[2] < G[3]) {
            float u = G[2] / G[3], win = 0.5f - 0.5f * vd_sin(u + 0.25f);   /* (Hann: two halfway apart sum to one) */
            wet += vp_read(s, G[0]) * win;
            G[0] += 1.0f - G[1];
            G[2] += 1.0f;
        }
    }
    s->f[10] = wet;
    return wet;
}


/* ---- the second five and four (0.5.23) ------------------------------------------------------------------------ */
static float vp_n(const int16_t *v, int k) { return (float)clamp(v[k], 0, 127) / 127.0f; }
static float vp_tan(float hz)                     /* tan(pi hz / FS), the TPT filters' g (hz kept under 0.45 FS) */
{
    float t = vd_minf(hz, 0.45f * (float)FS) / (float)FS * 0.5f;
    return vd_sin(t) / vd_sin(t + 0.25f);
}
/* a TPT state-variable filter: st[0] st[1] its states; k 2 / Q; out[0] low, out[1] band, out[2] high */
static void vp_svf(float *st, float g, float k, float x, float *out)
{
    float h = 1.0f / (1.0f + g * (g + k)), hp = (x - (k + g) * st[0] - st[1]) * h, bp = g * hp + st[0], lp;
    st[0] = g * hp + bp;
    lp = g * bp + st[1];
    st[1] = g * bp + lp;
    out[0] = lp, out[1] = bp, out[2] = hp;
}
static float vp_period(int k)                     /* VP_RATES in samples */
{
    static const float BEATS[7] = {2.0f, 1.0f, 2.0f / 3.0f, 0.5f, 1.0f / 3.0f, 0.25f, 0.125f};
    return vd_maxf((float)beat_samples() * BEATS[clamp(k, 0, 6)], 32.0f);
}

/* ACID: an envelope filter. The level of what comes in (1 ms up, 120 ms down) opens a resonant low-pass from FREQ (60 Hz
 * .. 4 kHz) by ENV (up to five octaves, either way), RES up to a squeal; a soft drive before it, a little in its loop.
 * f[0] the envelope, f[1] f[2] the filter */
static float vp_acid(kx_vp_t *s, float x, const int16_t *v)
{
    float base = 60.0f * vd_exp2(vp_n(v, 1) * 6.06f), env = (float)clamp(v[2], -64, 63) / 64.0f;
    float res = vp_n(v, 3), m = vd_absf(x), o[3], hz;
    s->f[0] += (m - s->f[0]) * (m > s->f[0] ? 0.02f : 0.00019f);
    hz = base * vd_exp2(env * 5.0f * vd_minf(s->f[0] * 4.0f, 1.0f));
    vp_svf(&s->f[1], vp_tan(vd_clamp(hz, 30.0f, 16000.0f)), 2.0f - 1.94f * res, vd_tanh(x * 1.6f) * 0.8f, o);
    s->f[1] = vd_tanh(s->f[1]);                   /* (the loop growls when it is pushed) */
    return o[0] * (0.7f + res * 0.25f);
}

/* VOWEL: three formants (band-passes at a vowel's F1 F2 F3) gliding through A E I O U by VOWEL, MOVE sweeping them once
 * a bar round it, RES how narrow. f[0..5] the filters, f[6] the sweep's phase */
static const float VP_FMT[5][3] = {{800, 1150, 2900}, {400, 1700, 2600}, {280, 2250, 2900}, {450, 800, 2830},
                                   {325, 700, 2530}};
static float vp_vowel(kx_vp_t *s, float x, const int16_t *v)
{
    float pos, fr, k = 2.0f / (2.0f + vp_n(v, 3) * 14.0f), y = 0.0f, o[3];
    static const float GN[3] = {1.0f, 0.7f, 0.35f};
    int i, j;
    s->f[6] += 1.0f / (4.0f * (float)beat_samples());
    s->f[6] -= (float)(int32_t)s->f[6];
    pos = vd_clamp(vp_n(v, 1) * 4.0f + vp_n(v, 2) * 2.0f * vd_sin(s->f[6]), 0.0f, 3.999f);
    j = (int)pos, fr = pos - (float)j;
    if (j > 3)
        j = 3, fr = 1.0f;
    for (i = 0; i < 3; i++) {
        float hz = VP_FMT[j][i] + (VP_FMT[j + 1][i] - VP_FMT[j][i]) * fr;
        vp_svf(&s->f[i * 2], vp_tan(hz), k, x, o);
        y += o[1] * k * GN[i];
    }
    return y * 2.6f;
}

/* TREM: a harmonic tremolo: the lows and the highs (split at 700 Hz) rise and fall by turns, in time (RATE), DEPTH how
 * far, SHAPE from a sine to a square. f[0] the split, f[1] the phase */
static float vp_trem(kx_vp_t *s, float x, const int16_t *v)
{
    float d = vp_n(v, 2), sh = vp_n(v, 3), m, lo, hi;
    s->f[1] += 1.0f / vp_period(v[1]);
    s->f[1] -= (float)(int32_t)s->f[1];
    m = vd_sin(s->f[1]);
    m = vd_tanh(m * (1.0f + sh * 12.0f)) / vd_tanh(1.0f + sh * 12.0f);
    s->f[0] += (x - s->f[0]) * vp_op(700.0f);
    lo = s->f[0], hi = x - lo;
    return lo * (1.0f - d * (0.5f + 0.5f * m)) + hi * (1.0f - d * (0.5f - 0.5f * m));
}

/* EQ: three bands, each +-15 dB: a shelf under 120 Hz, a bell at 1.2 kHz, a shelf over 5 kHz. f[0] f[1] the low split,
 * f[2] f[3] the bell, f[4] f[5] the high split */
static float vp_db(int b) { return vd_exp2((float)clamp(b, -15, 15) / 6.0206f); }
static float vp_eq(kx_vp_t *s, float x, const int16_t *v)
{
    float o[3], lo, hi, y;
    vp_svf(&s->f[0], vp_tan(120.0f), 1.414f, x, o);
    lo = o[0];
    vp_svf(&s->f[4], vp_tan(5000.0f), 1.414f, x, o);
    hi = o[2];
    vp_svf(&s->f[2], vp_tan(1200.0f), 1.1f, x, o);
    y = x + (vp_db(v[1]) - 1.0f) * lo + (vp_db(v[3]) - 1.0f) * hi + (vp_db(v[2]) - 1.0f) * o[1] * 1.1f;
    return y;
}

/* ROTOR: a rotating speaker: a horn for the highs and a drum for the lows (split at 800 Hz), each turning (SLOW about
 * 0.8 Hz, FAST about 6.5; the horn gets there in a second, the drum in four), heard as it comes and goes: louder and
 * nearer, quieter and further (a doppler). A valve's drive before it (DRIVE), HORN the balance. The lines: the horn's in
 * the line's lower half, the drum's in the upper. f[0] the split, f[1] f[2] the rotors' speeds, f[3] f[4] their phases */
static float vp_half(const kx_vp_t *s, uint32_t base, float back)
{
    float p = (float)(s->wp & 32767u) - back, fr, a, b;
    int32_t i;
    if (p < 0.0f)
        p += 32768.0f;
    i = (int32_t)p, fr = p - (float)i;
    a = s->ln[base + ((uint32_t)i & 32767u)], b = s->ln[base + ((uint32_t)(i + 1) & 32767u)];
    return a + (b - a) * fr;
}
static float vp_rotor(kx_vp_t *s, float x, const int16_t *v)
{
    int fast = clamp(v[1], 0, 1);
    float dr = vp_n(v, 2), hb = vp_n(v, 3), k = 1.0f + dr * 9.0f, lo, hi, ph, pd, h, d;
    x = vd_tanh(x * k + 0.1f * dr) / vd_tanh(k) - vd_tanh(0.1f * dr) / vd_tanh(k);
    s->f[0] += (x - s->f[0]) * vp_op(800.0f);
    lo = s->f[0], hi = x - lo;
    s->f[1] += ((fast ? 6.7f : 0.8f) - s->f[1]) * (1.0f / (0.8f * (float)FS));
    s->f[2] += ((fast ? 5.9f : 0.7f) - s->f[2]) * (1.0f / (4.0f * (float)FS));
    s->f[3] += s->f[1] / (float)FS, s->f[3] -= (float)(int32_t)s->f[3];
    s->f[4] += s->f[2] / (float)FS, s->f[4] -= (float)(int32_t)s->f[4];
    ph = vd_sin(s->f[3]), pd = vd_sin(s->f[4]);
    s->ln[s->wp & 32767u] = hi;
    s->ln[32768u + (s->wp & 32767u)] = lo;
    h = vp_half(s, 0u, 140.0f + 26.0f * ph) * (0.7f + 0.3f * ph);
    d = vp_half(s, 32768u, 140.0f + 12.0f * pd) * (0.85f + 0.15f * pd);
    return (h * (0.4f + hb * 1.2f) + d * (1.6f - hb * 1.2f)) * 0.5f;
}

/* SPRING: a spring tank: each hit comes back as a chirp (the lows later than the highs: 24 stretched all-passes, DRIP
 * how much) round a loop of 37 ms, DECAY how long it rings, TONE how bright; a little of the spring's own boing on the
 * hit. The all-passes' states live in the line's top (each 4 ins, 4 outs). f[0] the loop's out, f[1] the tone, f[2] the
 * low cut */
#define VP_SPA 24
static float vp_spring(kx_vp_t *s, float x, const int16_t *v)
{
    float fb = 0.5f + vp_n(v, 1) * 0.42f, a = -0.35f - vp_n(v, 3) * 0.4f, y;   /* (a < 0: the lows the later) */
    float *st = s->ln + (VP_LINE - VP_SPA * 8u);
    uint32_t p = s->wp & 3u;
    int i;
    s->ln[s->wp & 32767u] = x * 0.6f + s->f[0] * fb;
    y = vp_half(s, 0u, 1630.0f);
    for (i = 0; i < VP_SPA; i++) {                /* y = a x + x[n-4] - a y[n-4] */
        float *q = st + i * 8, o = a * y + q[p] - a * q[4 + p];
        q[p] = y, q[4 + p] = o;
        y = o;
    }
    s->f[1] += (y - s->f[1]) * vp_op(1500.0f + vp_n(v, 2) * 5500.0f);
    s->f[2] += (s->f[1] - s->f[2]) * vp_op(120.0f);
    s->f[0] = vd_tanh(s->f[1] - s->f[2]);
    return s->f[0] * 1.4f;
}

/* LOSS: an echo sent down a bad line: its repeats (TIME) come in packets of 30 ms, and each packet may be lost (LOSS how
 * often): gone, the one before again, or crushed to a buzz; FDBK sends the damaged repeat round again, so it breaks up
 * more each time. f[0] the packet's age, f[1] its fate (0 through, 1 gone, 2 again, 3 crushed), f[2] the held sample,
 * f[3] the loop's out, f[4] the fate before, f[5] the fade */
static float vp_loss(kx_vp_t *s, float x, const int16_t *v)
{
    float t = vp_note(v[1]), ls = vp_n(v, 2), fb = vp_n(v, 3) * 0.9f, P = 0.03f * (float)FS, d, y, w;
    if (t < 600.0f)
        t = 600.0f;
    s->ln[s->wp & VP_MASK] = x + s->f[3] * fb;
    if (s->f[0] <= 0.0f) {                        /* a new packet: its fate */
        float r = vp_u(s);
        s->f[4] = s->f[1], s->f[0] = P;
        s->f[1] = vp_u(s) >= ls * 0.8f ? 0.0f : r < 0.5f ? 1.0f : r < 0.85f ? 2.0f : 3.0f;
    }
    s->f[0] -= 1.0f;
    w = vd_minf((P - s->f[0]) / 48.0f, 1.0f);    /* (48 samples between the old fate and the new) */
    d = vp_read(s, t);
    {
        float a = d, b = d;
        int f;
        for (f = 0; f < 2; f++) {
            int fate = (int)(f ? s->f[1] : s->f[4]);
            float *o = f ? &b : &a;
            if (fate == 1)
                *o = 0.0f;
            else if (fate == 2)
                *o = vp_read(s, t + P);
            else if (fate == 3) {
                if ((s->n & 7u) == 0u)
                    s->f[2] = (float)(int32_t)(d * 12.0f) / 12.0f;
                *o = s->f[2];
            }
        }
        y = a + (b - a) * w;
    }
    s->f[3] = y;
    return x + y;
}

/* STUTR: a stutter that follows the playing: each new hit or note (the level jumping, at most one in 80 ms) has its
 * start (LEN: 15 .. 150 ms) played again REPS times, at once, as it comes; then, under what goes on, that start keeps
 * looping softly and fades (DRONE its level). f[0] f[1] the fast and slow followers, f[2] the hit's place in the line,
 * f[3] the time since it, f[4] the refractory, f[5] the drone's level, f[6] the length now */
static float vp_stutr(kx_vp_t *s, float x, const int16_t *v)
{
    float len = (0.015f + vp_n(v, 1) * 0.135f) * (float)FS, m = vd_absf(x), y = x;
    int reps = clamp(v[2], 1, 8);
    s->ln[s->wp & VP_MASK] = x;
    s->f[0] += (m - s->f[0]) * (m > s->f[0] ? 0.3f : 0.002f);
    s->f[1] += (m - s->f[1]) * 0.0004f;
    if (s->f[4] > 0.0f)
        s->f[4] -= 1.0f;
    else if (s->f[0] > 0.02f && s->f[0] > s->f[1] * 2.5f) {   /* a hit */
        s->f[2] = (float)s->wp, s->f[3] = 0.0f, s->f[4] = 0.08f * (float)FS, s->f[6] = len;
        s->f[5] = vp_n(v, 3) * 0.6f;
    }
    if (s->f[6] > 0.0f) {
        float L = s->f[6], age = s->f[3], ph, g;
        uint32_t at;
        s->f[3] += 1.0f;
        ph = age - L * (float)(int32_t)(age / L);
        at = (uint32_t)s->f[2] + (uint32_t)ph;
        g = vd_minf(vd_minf(ph, L - ph) / 32.0f, 1.0f);   /* (each loop faded in and out: no click) */
        if (age >= L && age < L * (float)(reps + 1))
            y = s->ln[at & VP_MASK] * g;          /* the start again, in place of what comes */
        else if (age >= L * (float)(reps + 1)) {
            y = x + s->ln[at & VP_MASK] * g * s->f[5];
            s->f[5] *= 0.99996f;                  /* (the drone fades over about two seconds) */
            if ((float)s->wp - s->f[2] > (float)VP_LINE - 2.0f * L)
                s->f[6] = 0.0f;
        }
    }
    return y;
}

/* AMP: a guitar amp and its cabinet: GAIN into a valve preamp (lopsided), TONE the presence, the power amp's supply
 * sagging under the loud (SAG: the gain falls and the clip comes sooner), then a 4x12 (low cut ~85 Hz, a thump at 110,
 * no air above ~5 kHz). Its level kept. f[0] the low cut, f[1] the sag, f[2..3] the thump, f[4..5] f[6..7] the cab's
 * low-passes, f[8] f[9] the levels */
static float vp_amp(kx_vp_t *s, float x, const int16_t *v)
{
    float gn = vd_exp2(vp_n(v, 1) * 6.0f), sag = vp_n(v, 3), o[3], y, m = x * x, g;
    s->f[0] += (x - s->f[0]) * vp_op(85.0f);
    y = (x - s->f[0]) * gn / (1.0f + sag * 3.0f * s->f[1]);
    y = vd_tanh(y + 0.2f) - 0.19738f;             /* (the valve's bias: even harmonics) */
    y = vd_tanh(y * (1.5f + sag));
    s->f[1] += (vd_absf(y) - s->f[1]) * (vd_absf(y) > s->f[1] ? 0.002f : 0.00008f);
    vp_svf(&s->f[2], vp_tan(110.0f), 0.8f, y, o);
    y += o[1] * 0.6f;
    vp_svf(&s->f[4], vp_tan(2500.0f + vp_n(v, 2) * 3500.0f), 1.2f, y, o);
    vp_svf(&s->f[6], vp_tan(5200.0f), 1.4f, o[0], o);
    y = o[0];
    s->f[8] += (m - s->f[8]) * 0.0003f, s->f[9] += (y * y - s->f[9]) * 0.0003f;
    g = vd_sqrt((s->f[8] + 1e-9f) / (s->f[9] + 1e-9f)) * 1.2f;
    return y * vd_minf(g, 1.5f);
}

/* ---- a pedal on b (n samples): v its type and values; the core's types leave it fading out ----------------------- */
static void kx_vp_run(kx_vp_t *s, const int16_t *v, int32_t *b, uint32_t n)
{
    int want = v[0] >= IT_N && v[0] < KX_PT_N ? v[0] - IT_N : -1;
    float target = want >= 0 && want == s->type ? (float)clamp(v[4], 0, 127) / 127.0f : 0.0f;
    uint32_t i;
    if (s->w <= 0.0f) {
        if (want < 0) {
            s->type = -1;
            return;                               /* (nothing runs: the sound bit for bit) */
        }
        if (want != s->type || !v[4]) {      /* a new one: cleared, then faded in */
            if (!v[4])
                return;
            memset(s->f, 0, sizeof s->f);
            memset(s->ln, 0, VP_LINE * sizeof(float));
            s->type = want, s->wp = 0, s->n = 0;
            if (want == VP_SNAP)
                s->f[2] = 1.0f;
            target = (float)clamp(v[4], 0, 127) / 127.0f;
        }
    }
    for (i = 0; i < n; i++) {
        float x = (float)b[i] * (1.0f / 32768.0f), y;
        s->w += vd_clamp(target - s->w, -1.0f / 128.0f, 1.0f / 128.0f);
        switch (s->type) {
        case VP_SNAP: y = vp_snap(s, x, v); break;
        case VP_ROT: y = vp_rot(s, x, v); break;
        case VP_SHIFT: y = vp_shift(s, x, v); break;
        case VP_GRIND: y = vp_grind(s, x, v); break;
        case VP_GRAIN: y = vp_grain(s, x, v); break;
        case VP_ACID: y = vp_acid(s, x, v); break;
        case VP_VOWEL: y = vp_vowel(s, x, v); break;
        case VP_TREM: y = vp_trem(s, x, v); break;
        case VP_EQ: y = vp_eq(s, x, v); break;
        case VP_ROTOR: y = vp_rotor(s, x, v); break;
        case VP_SPRING: y = vp_spring(s, x, v); break;
        case VP_LOSS: y = vp_loss(s, x, v); break;
        case VP_STUTR: y = vp_stutr(s, x, v); break;
        default: y = vp_amp(s, x, v); break;
        }
        s->wp++, s->n++;
        y = x + (y - x) * s->w;
        y = vd_clamp(y, -1.99f, 1.99f) * 32768.0f;
        b[i] = (int32_t)y;
    }
    if (s->w < 0.0005f && target <= 0.0f)
        s->w = 0.0f;
}
