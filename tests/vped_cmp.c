/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Grigorii Bezborodov
 * The VIBE's own pedals (kriechstrom/kx_vped.h) against the core's: none of the five may sound as one of the old ones.
 * Three sounds go through each: the chord (tests/chord.wav), a beat (a kick on each beat, a hat between) and a steady
 * sine. Of every core pedal (but INFCT, a sidechain) 16 settings of A and B are tried, and the one nearest to the new
 * pedal is taken: its distance is the RMS of the difference, in dB, of the two sounds' third-octave spectra (each
 * against its own total) and of their 10 ms envelopes. Each new pedal must stay at least MIN_DB from every old one, and
 * do the one thing it is for:
 *   SNAP   the beat's crest (peak over RMS) up by a half with ATK up (SMASH takes it down)
 *   ROT    a sine comes out with a fifth of its energy or more away from its note (the old pedals keep a sine a sine)
 *   SHIFT  a sine of 220 Hz comes out with its strongest partial moved by the shift
 *   GRIND  after the sound stops, its feedback dies (no latch): silent 0.6 s later
 *   GRAIN  a burst of 220 Hz comes back an octave up, an eighth later
 * And on the chord none may come out more than 3 dB louder or 6 dB quieter than it went in.
 *   vped_cmp tests/chord.wav   (prints a line per pedal; exit 1 on any failure) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#define KX_REF 1
#include "../kriechstrom/kx_core.h"
#undef __attribute__

/* the SDK's math, as plain libm (the measures here are of the sound, not of the bits) */
static float vd_sin(float ph) { return sinf(ph * 6.2831853f); }
static float vd_exp2(float x) { return exp2f(x); }
static float vd_tanh(float x) { return tanhf(x); }
static float vd_pow(float a, float b) { return powf(a, b); }
static float vd_absf(float x) { return fabsf(x); }
static float vd_minf(float a, float b) { return a < b ? a : b; }
static float vd_clamp(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static float vd_sqrt(float x) { return sqrtf(x); }
static float vd_maxf_(float a, float b) { return a > b ? a : b; }
static float vd_maxf(float a, float b) { return a > b ? a : b; }
#include "../kriechstrom/kx_vped.h"

#define SR 44100
#define LEN (SR * 4)
#define MIN_DB 3.0f
static float sig[3][LEN], noise[LEN];
static float out[LEN], ref[LEN];

static void run_core(int ty, int a, int b, const float *x, float *y)
{
    track_t *t = &trk[0];
    int32_t blk[CTL];
    uint32_t i, k;
    memset(&ins[0], 0, sizeof ins[0]);
    t->p[P_ITYPE] = (int16_t)ty, t->p[P_IA] = (int16_t)a, t->p[P_IB] = (int16_t)b;
    t->p[P_IC] = (int16_t)ins_desc(ty, 2)->def, t->p[P_IMIX] = 127;
    for (i = 0; i < LEN; i += CTL) {
        for (k = 0; k < CTL; k++)
            blk[k] = (int32_t)(x[i + k] * 32768.0f);
        track_insert(t, blk, CTL);
        for (k = 0; k < CTL; k++)
            y[i + k] = (float)blk[k] / 32768.0f;
    }
}
static void run_vp(int vt, int a, int b, int c, const float *x, float *y)
{
    static kx_vp_t s;
    int16_t v[5];
    int32_t blk[CTL];
    uint32_t i, k;
    if (!s.ln)
        kx_vp_boot(), s = kx_vp[0];
    s.w = 0.0f, s.type = -1;
    v[0] = (int16_t)(IT_N + vt), v[1] = (int16_t)a, v[2] = (int16_t)b, v[3] = (int16_t)c, v[4] = 127;
    for (i = 0; i < LEN; i += CTL) {
        for (k = 0; k < CTL; k++)
            blk[k] = (int32_t)(x[i + k] * 32768.0f);
        kx_vp_run(&s, v, blk, CTL);
        for (k = 0; k < CTL; k++)
            y[i + k] = (float)blk[k] / 32768.0f;
    }
}

/* ---- measures ---------------------------------------------------------------------------------------------------- */
#define NF 4096
static void fft(float *re, float *im, int n)
{
    int i, j = 0, len, k;
    for (i = 1; i < n; i++) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j) {
            float t = re[i]; re[i] = re[j]; re[j] = t;
            t = im[i]; im[i] = im[j]; im[j] = t;
        }
    }
    for (len = 2; len <= n; len <<= 1) {
        float a = -6.2831853f / (float)len;
        for (i = 0; i < n; i += len)
            for (k = 0; k < len / 2; k++) {
                float wr = cosf(a * (float)k), wi = sinf(a * (float)k);
                float xr = re[i + k + len / 2] * wr - im[i + k + len / 2] * wi;
                float xi = re[i + k + len / 2] * wi + im[i + k + len / 2] * wr;
                re[i + k + len / 2] = re[i + k] - xr, im[i + k + len / 2] = im[i + k] - xi;
                re[i + k] += xr, im[i + k] += xi;
            }
    }
}
static void power(const float *y, double *p)      /* the averaged power spectrum of 0.5 .. 3.5 s, NF/2 bins */
{
    static float re[NF], im[NF];
    int at, i;
    memset(p, 0, sizeof(double) * NF / 2);
    for (at = SR / 2; at + NF <= SR * 7 / 2; at += NF / 2) {
        for (i = 0; i < NF; i++)
            re[i] = y[at + i] * (0.5f - 0.5f * cosf(6.2831853f * (float)i / NF)), im[i] = 0.0f;
        fft(re, im, NF);
        for (i = 0; i < NF / 2; i++)
            p[i] += (double)re[i] * re[i] + (double)im[i] * im[i];
    }
}
#define NB 24
static void bands(const float *y, float *db)      /* third octaves from 63 Hz, each against the total */
{
    static double p[NF / 2];
    double tot = 1e-20, b[NB] = {0};
    int i, k;
    power(y, p);
    for (i = 1; i < NF / 2; i++) {
        float hz = (float)i * SR / NF;
        k = (int)floorf(3.0f * log2f(hz / 56.0f));
        if (k >= 0 && k < NB)
            b[k] += p[i], tot += p[i];
    }
    for (k = 0; k < NB; k++)
        db[k] = 10.0f * log10f((float)(b[k] / tot) + 1e-9f);
}
#define NE (LEN / 441)
static void env(const float *y, float *db)        /* 10 ms levels, each against the whole */
{
    double tot = 1e-20;
    int f, i;
    for (f = 0; f < NE; f++) {
        double s = 0;
        for (i = 0; i < 441; i++)
            s += (double)y[f * 441 + i] * y[f * 441 + i];
        db[f] = (float)s, tot += s;
    }
    for (f = 0; f < NE; f++)
        db[f] = 10.0f * log10f((float)(db[f] / tot) * NE + 1e-6f);
}
static float dist(const float *a, const float *b)
{
    float ba[NB], bb[NB], ea[NE], eb[NE], s = 0.0f, e = 0.0f;
    int k;
    bands(a, ba), bands(b, bb), env(a, ea), env(b, eb);
    for (k = 0; k < NB; k++)
        s += (ba[k] - bb[k]) * (ba[k] - bb[k]);
    for (k = SR / 2 / 441; k < NE; k++)
        e += (vd_maxf_(ea[k], -40.0f) - vd_maxf_(eb[k], -40.0f)) * (vd_maxf_(ea[k], -40.0f) - vd_maxf_(eb[k], -40.0f));
    return sqrtf(s / NB) + sqrtf(e / (NE - SR / 2 / 441));
}
static float rms(const float *y, int a, int b)
{
    double s = 0;
    int i;
    for (i = a; i < b; i++)
        s += (double)y[i] * y[i];
    return (float)sqrt(s / (b - a));
}
static float crest(const float *y)
{
    float pk = 0.0f;
    int i;
    for (i = SR / 2; i < LEN; i++)
        pk = fabsf(y[i]) > pk ? fabsf(y[i]) : pk;
    return pk / (rms(y, SR / 2, LEN) + 1e-9f);
}
static float peak_hz(const float *y, float *away)  /* the strongest bin's Hz; *away: the share outside +-30 Hz of it */
{
    static double p[NF / 2];
    double tot = 0, near = 0, best = 0;
    int i, bi = 1;
    power(y, p);
    for (i = 1; i < NF / 2; i++) {
        tot += p[i];
        if (p[i] > best)
            best = p[i], bi = i;
    }
    for (i = 1; i < NF / 2; i++)
        if (fabsf((float)(i - bi) * SR / NF) <= 30.0f)
            near += p[i];
    if (away)
        *away = (float)(1.0 - near / (tot + 1e-20));
    return (float)bi * SR / NF;
}

static float band(const float *y, float lo, float hi)   /* the power in lo .. hi Hz, dB */
{
    static double p[NF / 2];
    double e = 1e-20;
    int i;
    power(y, p);
    for (i = 1; i < NF / 2; i++)
        if ((float)i * SR / NF >= lo && (float)i * SR / NF < hi)
            e += p[i];
    return 10.0f * log10f((float)e);
}
static void onepole(const float *x, float *y, float hz, int high)   /* a one-pole low-pass (or what is above it) */
{
    float a = 1.0f - expf(-6.2831853f * hz / SR), z = 0.0f;
    int i;
    for (i = 0; i < LEN; i++)
        z += (x[i] - z) * a, y[i] = high ? x[i] - z : z;
}
static float corr(const float *a, const float *b, int n)
{
    double ab = 0, aa = 1e-20, bb = 1e-20;
    int i;
    for (i = 0; i < n; i++)
        ab += (double)a[i] * b[i], aa += (double)a[i] * a[i], bb += (double)b[i] * b[i];
    return (float)(ab / sqrt(aa * bb));
}

static int load_wav(const char *fn, float *y)
{
    FILE *f = fopen(fn, "rb");
    unsigned char h[44];
    int16_t s[2];
    int i, ch;
    if (!f || fread(h, 1, 44, f) != 44)
        return 0;
    ch = h[22];
    for (i = 0; i < LEN; i++) {
        if (fread(s, 2, (size_t)ch, f) != (size_t)ch)
            break;
        y[i] = (float)s[0] / 32768.0f;
    }
    fclose(f);
    return 1;
}

int main(int argc, char **argv)
{
    static const int16_t TS[VP_N][3] = {   /* the settings each is heard at (EQ's default is flat: a curve here) */
        {40, -16, 0}, {70, 90, 70}, {20, 80, 2}, {70, 50, 40}, {12, 20, 50}, {30, 44, 90}, {0, 70, 70}, {3, 100, 30},
        {9, -9, 7}, {1, 40, 80}, {80, 70, 80}, {5, 70, 60}, {40, 4, 50}, {70, 60, 70}};
    static float x[LEN], y2[LEN], y3[LEN];
    int only = argc > 2 ? atoi(argv[2]) : -1;
    static const int SET[4] = {16, 56, 96, 127};
    int i, vt, fails = 0;
    float bpm_beat = (float)beat_samples();
    if (argc < 2 || !load_wav(argv[1], sig[0]))
        return 2;
    for (i = 0; i < LEN; i++) {                   /* the beat: a kick each half second, a hat between; the sine */
        int ph = i % (SR / 2), hp = (i + SR / 4) % (SR / 2);
        float t = (float)ph / SR, k = sinf(6.2831853f * (45.0f * t + 15.0f * (1.0f - expf(-t * 30.0f)) / 30.0f * 30.0f)) * expf(-t * 9.0f);
        float hat = hp < SR * 3 / 100 ? ((float)rand() / RAND_MAX - 0.5f) * expf(-(float)hp / (SR * 0.008f)) * 0.5f : 0.0f;
        sig[1][i] = 0.7f * k + hat;
        sig[2][i] = 0.35f * sinf(6.2831853f * 220.0f * (float)i / SR);
        noise[i] = ((float)rand() / RAND_MAX - 0.5f) * 0.5f;
    }
    for (vt = 0; vt < VP_N; vt++) {
        float best = 1e9f;
        int bty = 0, ba = 0, bb = 0, ty, a, b, s;
        const int16_t *T = TS[vt];
        static float vo[3][LEN];
        if (only >= 0 && vt != only)
            continue;
        for (s = 0; s < 3; s++)
            run_vp(vt, T[0], T[1], T[2], sig[s], vo[s]);
        for (ty = 1; ty < IT_N; ty++) {
            if (ty == IT_INFECT)
                continue;
            for (a = 0; a < 4; a++)
                for (b = 0; b < 4; b++) {
                    float dd = 0.0f;
                    for (s = 0; s < 3; s++) {
                        run_core(ty, SET[a], SET[b], sig[s], ref);
                        dd += dist(vo[s], ref);
                    }
                    dd /= 3.0f;
                    if (dd < best)
                        best = dd, bty = ty, ba = SET[a], bb = SET[b];
                }
        }
        {
            int ok = best >= MIN_DB, own = 0;
            char why[96] = "";
            switch (vt) {
            case VP_SNAP: {
                float c0 = crest(sig[1]), c1;
                run_vp(vt, 63, -20, 0, sig[1], out);
                c1 = crest(out);
                own = c1 > c0 * 1.5f;
                snprintf(why, sizeof why, "the beat's crest %.2f -> %.2f", c0, c1);
                break;
            }
            case VP_ROT: {
                float aw;
                peak_hz(vo[2], &aw);
                own = aw > 0.2f;
                snprintf(why, sizeof why, "a sine's energy off its note %.0f %%", aw * 100.0f);
                break;
            }
            case VP_SHIFT: {
                float hz = peak_hz(vo[2], 0);
                own = fabsf(hz - 220.0f) > 20.0f;
                snprintf(why, sizeof why, "220 Hz comes out strongest at %.0f Hz", hz);
                break;
            }
            case VP_GRIND: {
                float tail, held;
                memcpy(x, sig[0], sizeof x);
                for (i = SR * 2; i < LEN; i++)
                    x[i] = 0.0f;
                run_vp(vt, T[0], T[1], 127, x, out);
                held = rms(out, SR, SR * 2);
                tail = rms(out, SR * 2 + SR * 6 / 10, LEN);
                own = held > 0.05f && tail < held * 0.001f;
                snprintf(why, sizeof why, "level %.3f, 0.6 s after the sound %.6f", held, tail);
                break;
            }
            case VP_ACID: {                       /* a struck chord: brighter at the strike than in its tail, far more than dry */
                float r0, r1;
                for (i = 0; i < LEN; i++)
                    x[i] = sig[0][i] * expf(-(float)(i % (SR / 2)) / SR * 8.0f);
                run_vp(vt, T[0], T[1], T[2], x, out);
                {
                    double e[2][2] = {{1e-12, 1e-12}, {1e-12, 1e-12}}, tw[2][2] = {{1e-12, 1e-12}, {1e-12, 1e-12}};
                    int k;
                    onepole(out, y2, 900.0f, 1), onepole(x, y3, 900.0f, 1);
                    for (k = 0; k < 3; k++) {         /* (four poles: what is under it really gone) */
                        static float t2[LEN];
                        onepole(y2, t2, 900.0f, 1), memcpy(y2, t2, sizeof t2);
                        onepole(y3, t2, 900.0f, 1), memcpy(y3, t2, sizeof t2);
                    }
                    for (k = SR / 2; k < LEN; k++) {
                        int ph = k % (SR / 2), w = ph < SR / 20 ? 0 : ph > SR / 4 ? 1 : -1;
                        if (w < 0)
                            continue;
                        e[w][0] += (double)y2[k] * y2[k], e[w][1] += (double)y3[k] * y3[k];
                        tw[w][0] += (double)out[k] * out[k], tw[w][1] += (double)x[k] * x[k];
                    }
                    r1 = (float)((e[0][0] / tw[0][0]) / (e[1][0] / tw[1][0]));
                    r0 = (float)((e[0][1] / tw[0][1]) / (e[1][1] / tw[1][1]));
                }
                own = r1 > r0 * 2.0f;
                snprintf(why, sizeof why, "highs at the strike against the tail: dry x%.1f, ACID x%.1f", r0, r1);
                break;
            }
            case VP_VOWEL: {                      /* noise through A, then through I: the band of I's F2 */
                float a0, a1;
                run_vp(vt, 0, 0, 90, noise, out), a0 = band(out, 2100.0f, 2450.0f) - band(out, 700.0f, 900.0f);
                run_vp(vt, 64, 0, 90, noise, out), a1 = band(out, 2100.0f, 2450.0f) - band(out, 700.0f, 900.0f);
                own = a1 - a0 > 12.0f;
                snprintf(why, sizeof why, "2.2 kHz against 800 Hz: A %+.1f dB, I %+.1f dB", a0, a1);
                break;
            }
            case VP_TREM: {                       /* the lows and the highs of noise: their levels by turns */
                static float el[LEN / 441], eh[LEN / 441];
                int f, k;
                run_vp(vt, T[0], T[1], T[2], noise, out);
                onepole(out, y2, 300.0f, 0), onepole(out, y3, 3000.0f, 1);
                for (f = 0; f < LEN / 441; f++) {
                    double a = 0, b = 0;
                    for (k = 0; k < 441; k++)
                        a += (double)y2[f * 441 + k] * y2[f * 441 + k], b += (double)y3[f * 441 + k] * y3[f * 441 + k];
                    el[f] = (float)sqrt(a), eh[f] = (float)sqrt(b);
                }
                {
                    float ml = 0, mh = 0, c;
                    for (f = 50; f < LEN / 441; f++)
                        ml += el[f], mh += eh[f];
                    ml /= (float)(LEN / 441 - 50), mh /= (float)(LEN / 441 - 50);
                    for (f = 50; f < LEN / 441; f++)
                        el[f] -= ml, eh[f] -= mh;
                    c = corr(el + 50, eh + 50, LEN / 441 - 50);
                    own = c < -0.5f;
                    snprintf(why, sizeof why, "the lows' and the highs' levels correlate %.2f", c);
                }
                break;
            }
            case VP_EQ: {
                float l, m, h;
                run_vp(vt, T[0], T[1], T[2], noise, out);
                l = band(out, 30.0f, 80.0f) - band(noise, 30.0f, 80.0f);
                m = band(out, 1000.0f, 1400.0f) - band(noise, 1000.0f, 1400.0f);
                h = band(out, 9000.0f, 14000.0f) - band(noise, 9000.0f, 14000.0f);
                own = l > 6.0f && m < -6.0f && h > 4.0f;
                snprintf(why, sizeof why, "noise: 50 Hz %+.1f dB, 1.2 kHz %+.1f dB, 11 kHz %+.1f dB", l, m, h);
                break;
            }
            case VP_ROTOR: {                      /* a 2 kHz sine: the horn's turning, heard at about 6.7 Hz */
                static float e[LEN / 441];
                double best = 0, tot = 1e-20;
                int f, k, bf = 0;
                for (i = 0; i < LEN; i++)
                    x[i] = 0.3f * sinf(6.2831853f * 2000.0f * (float)i / SR);
                run_vp(vt, 1, T[1], T[2], x, out);
                for (f = 0; f < LEN / 441; f++) {
                    double a = 0;
                    for (k = 0; k < 441; k++)
                        a += (double)out[f * 441 + k] * out[f * 441 + k];
                    e[f] = (float)sqrt(a);
                }
                for (k = 2; k < 25; k++) {           /* (the levels' spectrum, 1 .. 12 Hz, over 2 .. 4 s) */
                    double re = 0, im = 0;
                    for (f = 200; f < LEN / 441; f++)
                        re += e[f] * cos(6.2831853 * k * 0.5 * f / 100.0), im += e[f] * sin(6.2831853 * k * 0.5 * f / 100.0);
                    tot += re * re + im * im;
                    if (re * re + im * im > best)
                        best = re * re + im * im, bf = k;
                }
                own = bf * 0.5f > 5.5f && bf * 0.5f < 7.5f && best / tot > 0.4;
                snprintf(why, sizeof why, "its level turns at %.1f Hz (%.0f %% of the movement)", bf * 0.5f, best / tot * 100.0);
                break;
            }
            case VP_SPRING: {                     /* a click: its lows come back later than its highs */
                double tl = 0, wl = 1e-20, th = 0, wh = 1e-20;
                int k;
                memset(x, 0, sizeof x);
                x[SR] = 0.9f;
                run_vp(vt, T[0], T[1], T[2], x, out);
                onepole(out, y2, 400.0f, 0), onepole(out, y3, 2500.0f, 1);
                for (k = SR; k < SR + SR * 6 / 100; k++) {   /* (the first trip round the spring) */
                    tl += (double)(k - SR) * y2[k] * y2[k], wl += (double)y2[k] * y2[k];
                    th += (double)(k - SR) * y3[k] * y3[k], wh += (double)y3[k] * y3[k];
                }
                tl /= wl, th /= wh;
                own = (tl - th) / SR * 1000.0 > 3.0;
                snprintf(why, sizeof why, "a click: the lows %.1f ms, the highs %.1f ms", tl / SR * 1000.0, th / SR * 1000.0);
                break;
            }
            case VP_LOSS: {                       /* a steady sine: of its echo's packets, some lost */
                int k, P = SR * 3 / 100, np = 0, lost = 0;
                run_vp(vt, T[0], T[1], 0, sig[2], out);
                for (k = (SR / P + 1) * P; k + P <= LEN; k += P) {   /* (on the packets' own grid) */
                    double e = 0;
                    int j;
                    for (j = k; j < k + P; j++)
                        e += (double)(out[j] - sig[2][j]) * (out[j] - sig[2][j]);
                    np++, lost += sqrt(e / P) < 0.35 * 0.707 * 0.3;
                }
                own = lost * 100 > np * 15 && lost < np * 9 / 10;
                snprintf(why, sizeof why, "of %d packets of the echo %d lost", np, lost);
                break;
            }
            case VP_STUTR: {                      /* the kicks: each one's start comes again after it */
                float c0 = 0.0f, c1 = 0.0f;
                int L = (int)((0.015f + T[0] / 127.0f * 0.135f) * SR), k, n = 0;
                for (k = SR; k + 3 * L < LEN; k += SR / 2, n++) {
                    float best1 = -1.0f, best0 = -1.0f, c;
                    int o;
                    for (o = 0; o < 400; o += 4) {
                        c = corr(out + k + o, out + k + o + L, L);
                        best1 = c > best1 ? c : best1;
                        c = corr(sig[1] + k + o, sig[1] + k + o + L, L);
                        best0 = c > best0 ? c : best0;
                    }
                    if (!n)
                        run_vp(vt, T[0], T[1], T[2], sig[1], out), best1 = -1.0f;
                    c1 += best1, c0 += best0;
                }
                run_vp(vt, T[0], T[1], T[2], sig[1], out);
                c1 = 0.0f, n = 0;
                for (k = SR; k + 3 * L < LEN; k += SR / 2, n++) {
                    float best1 = -1.0f, c;
                    int o;
                    for (o = 0; o < 400; o += 4) {
                        c = corr(out + k + o, out + k + o + L, L);
                        best1 = c > best1 ? c : best1;
                    }
                    c1 += best1;
                }
                c1 /= (float)n, c0 /= (float)n;
                own = c1 > 0.8f && c1 > c0 + 0.2f;
                snprintf(why, sizeof why, "a kick's start against what follows it: dry %.2f, STUTR %.2f", c0, c1);
                break;
            }
            case VP_AMP: {                        /* a cabinet: no air left */
                float a0 = band(sig[0], 8000.0f, 16000.0f) - band(sig[0], 100.0f, 4000.0f);
                float a1 = band(vo[0], 8000.0f, 16000.0f) - band(vo[0], 100.0f, 4000.0f);
                own = a1 < a0 - 6.0f && a1 < -30.0f;
                snprintf(why, sizeof why, "air over 8 kHz: dry %+.1f dB, AMP %+.1f dB", a0, a1);
                break;
            }
            default: {
                double e440 = 0, e220 = 0;
                int at = (int)(bpm_beat * 0.5f), n0 = SR, k;
                memset(x, 0, sizeof x);
                for (i = n0; i < n0 + SR / 10; i++)
                    x[i] = 0.4f * sinf(6.2831853f * 220.0f * (float)i / SR);
                run_vp(vt, 12, 0, 0, x, out);
                for (k = n0 + at; k < n0 + at + SR / 10; k++) {   /* (the wet's octave, against its fundamental) */
                    double y = out[k] - x[k];
                    e440 += y * sinf(6.2831853f * 440.0f * (float)k / SR), e220 += y * sinf(6.2831853f * 220.0f * (float)k / SR);
                }
                {
                    double c440 = 0, c220 = 0;
                    for (k = n0 + at; k < n0 + at + SR / 10; k++) {
                        double y = out[k] - x[k];
                        c440 += y * cosf(6.2831853f * 440.0f * (float)k / SR), c220 += y * cosf(6.2831853f * 220.0f * (float)k / SR);
                    }
                    e440 = sqrt(e440 * e440 + c440 * c440), e220 = sqrt(e220 * e220 + c220 * c220);
                }
                own = e440 > 4.0 * e220 && e440 > 50.0;
                snprintf(why, sizeof why, "an eighth later: 440 Hz %.0f, 220 Hz %.0f", e440, e220);
                break;
            }
            }
            float lv;
            run_vp(vt, VP_DESC[vt][0].def, VP_DESC[vt][1].def, VP_DESC[vt][2].def, sig[0], out);   /* (as it starts) */
            lv = 20.0f * log10f(rms(out, SR / 2, LEN) / rms(sig[0], SR / 2, LEN));
            int lok = lv > -6.0f && lv < 3.0f;      /* (never much louder than what goes in) */
            printf("%-6s nearest old: %-6s (A %3d B %3d) %.1f dB apart %s; %s %s; level %+.1f dB %s\n", kx_ptname(IT_N + vt),
                   N_ITYPE[bty], ba, bb, best, ok ? "ok" : "TOO CLOSE", why, own ? "ok" : "FAIL", lv, lok ? "ok" : "FAIL");
            fails += !ok + !own + !lok;
        }
    }
    return fails ? 1 : 0;
}
