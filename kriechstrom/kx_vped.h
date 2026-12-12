/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Grigorii Bezborodov
 * KRIECHSTROM for VIBE FM: the VIBE's own pedals, five more beside the core's thirteen, each one a thing none of those
 * does (tests/vped_cmp.c measures them against all thirteen). They go on the places the FM-1's project does not hold (a
 * track's pedals 2 and 3, the input's, the master's); a track's first pedal is its project INSERT and keeps the core's
 * types. Each is our own, made from what such a box is heard to do:
 *   SNAP   a transient shaper: the attack of each hit pushed up or down, its body apart; a drive after
 *   ROT    grit made of the sidebands alone: a tiny line read wobbling (a sine or a band of noise) and still, the
 *          difference added to the dry, so the note stays and a rot grows around it
 *   SHIFT  a frequency shifter in a delay's loop: every partial moved by the same Hz, spirals up or down each repeat
 *   GRIND  two stages of lopsided drive with a resonant peak between them (PEAK), and a feedback that howls only
 *          while there is sound (a gate on the input closes it ~0.4 s after)
 *   GRAIN  a grain delay: grains of the line an eighth back, pitched (an octave up at the start), sprayed, fed back
 * Off or at MIX 0: the sound bit for bit (nothing runs). A type change fades the old one out, clears, fades the new
 * one in. The audio flow only. */

enum { VP_SNAP, VP_ROT, VP_SHIFT, VP_GRIND, VP_GRAIN, VP_N };
#define KX_PT_N (IT_N + VP_N)                     /* every pedal type: the core's, then ours */
static const char *const VP_NAME[VP_N] = {"SNAP", "ROT", "SHIFT", "GRIND", "GRAIN"};

/* ---- the controls: A B C as each one means them ------------------------------------------------------------------ */
static const char *const VP_TIMES[8] = {"JET", "1/32", "1/16", "1/8T", "1/8", "1/8.", "1/4", "1/2"};
#define VU(l, f, df) {l, f, 0, 127, df, 0, 0}
#define VB(l, df) {l, F_BIPCT, -64, 63, df, 0, 0}
#define VE(l, n, nn, df) {l, F_ENUM, 0, nn - 1, df, n, 0}
static const param_desc_t VP_DESC[VP_N][3] = {
    {VB("ATK", 40), VB("BODY", -16), VU("DRIVE", F_PCT, 0)},
    {VU("FREQ", F_PCT, 70), VU("NOISE", F_PCT, 90), VU("AMT", F_PCT, 70)},
    {VB("SHIFT", 20), VU("FDBK", F_PCT, 80), VE("TIME", VP_TIMES, 8, 2)},
    {VU("DRIVE", F_PCT, 70), VU("PEAK", F_PCT, 50), VU("FDBK", F_PCT, 40)},
    {{"PITCH", F_INT, -12, 12, 12, 0, "st"}, VU("SPRAY", F_PCT, 20), VU("FDBK", F_PCT, 50)},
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
        default: y = vp_grain(s, x, v); break;
        }
        s->wp++, s->n++;
        y = x + (y - x) * s->w;
        y = vd_clamp(y, -1.99f, 1.99f) * 32768.0f;
        b[i] = (int32_t)y;
    }
    if (s->w < 0.0005f && target <= 0.0f)
        s->w = 0.0f;
}
