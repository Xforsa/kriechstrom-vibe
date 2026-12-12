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
#include "../kriechstrom/kx_vped.h"

#define SR 44100
#define LEN (SR * 4)
#define MIN_DB 3.0f
static float sig[3][LEN];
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
    static const char *NM[VP_N] = {"SNAP", "ROT", "SHIFT", "GRIND", "GRAIN"};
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
    }
    for (vt = 0; vt < VP_N; vt++) {
        float best = 1e9f;
        int bty = 0, ba = 0, bb = 0, ty, a, b, s;
        const param_desc_t *d0 = &VP_DESC[vt][0], *d1 = &VP_DESC[vt][1], *d2 = &VP_DESC[vt][2];
        static float vo[3][LEN];
        for (s = 0; s < 3; s++)
            run_vp(vt, d0->def, d1->def, d2->def, sig[s], vo[s]);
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
                static float x[LEN];
                float tail, held;
                memcpy(x, sig[0], sizeof x);
                for (i = SR * 2; i < LEN; i++)
                    x[i] = 0.0f;
                run_vp(vt, d0->def, d1->def, 127, x, out);
                held = rms(out, SR, SR * 2);
                tail = rms(out, SR * 2 + SR * 6 / 10, LEN);
                own = held > 0.05f && tail < held * 0.001f;
                snprintf(why, sizeof why, "level %.3f, 0.6 s after the sound %.6f", held, tail);
                break;
            }
            default: {
                static float x[LEN];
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
            float lv = 20.0f * log10f(rms(vo[0], SR / 2, LEN) / rms(sig[0], SR / 2, LEN));
            int lok = lv > -6.0f && lv < 3.0f;      /* (never much louder than what goes in) */
            printf("%-6s nearest old: %-6s (A %3d B %3d) %.1f dB apart %s; %s %s; level %+.1f dB %s\n", NM[vt],
                   N_ITYPE[bty], ba, bb, best, ok ? "ok" : "TOO CLOSE", why, own ? "ok" : "FAIL", lv, lok ? "ok" : "FAIL");
            fails += !ok + !own + !lok;
        }
    }
    return fails ? 1 : 0;
}
