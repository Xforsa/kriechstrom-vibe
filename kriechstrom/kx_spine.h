/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Grigorii Bezborodov
 * KRIECHSTROM for VIBE FM: SPINE, the song's backbone, on the VIBE's screen. The music is the core's (krst_spine.c, since
 * KRIECHSTROM 0.6: the key as heard or set, a progression of up to eight chords, the followers' sequenced notes moved to
 * each chord's root and onto their scale), its settings the project's (song.g G_SPON .. G_SPC0 + 7), as on the FM-1.
 * This is the page's side: the names, the DICE, the keys' live move, the key heard (the audio flow, every 8th block).
 *   SEQ > SPINE: ENC 1 on / off, ENC 2 the key (AUTO: as heard in the notes), ENC 3 the bars a step, ENC 4 the steps;
 *   DATA the chosen step's chord, ENTER the next step, F5 DICE a progression in the MOOD; pads 1-4: who follows.
 * The drum tracks never follow. Off, the tracks play as written. */

static const char *const SP_KEYN[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static const char *const SP_RMIN[7] = {"i", "ii", "III", "iv", "v", "VI", "VII"};
static const char *const SP_RMAJ[7] = {"I", "ii", "iii", "IV", "V", "vi", "vii"};
static int kx_sp_sel;                             /* the step chosen on the page */
static const char *kx_sp_roman(int deg) { return (sp_minor ? SP_RMIN : SP_RMAJ)[clamp(deg, 0, 6)]; }

/* vibe.cfg before 0.6 kept SPINE as the VIBE's own setting: at the start (alone, before any audio: kx_store.h
 * kx_cfg_boot), into the session's project, and the old ones back to rest */
static int kx_sp_migrate(void)
{
    static const uint8_t G[13] = {G_SPON, G_SPKEY, G_SPBARS, G_SPLEN, G_SPFOL, G_SPC0, G_SPC0 + 1, G_SPC0 + 2,
                                  G_SPC0 + 3, G_SPC0 + 4, G_SPC0 + 5, G_SPC0 + 6, G_SPC0 + 7};
    uint32_t i, any = 0;
    for (i = 0; i < 13u; i++)
        any |= kx_ic[IC_SP_ON + i] != IC_DESC[IC_SP_ON + i].def;
    if (!any)
        return 0;
    for (i = 0; i < 13u; i++) {
        song.g[G[i]] = (int16_t)clamp(kx_ic[IC_SP_ON + i], GP[G[i]].min, GP[G[i]].max);
        kx_ic[IC_SP_ON + i] = IC_DESC[IC_SP_ON + i].def;
    }
    return 1;
}
/* the audio flow, each block: the key as heard (the core's scan, every 8th) */
static void kx_spine_block(void) { spine_poll(); }
