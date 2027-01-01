/* h1 - URCHIN: the FM instrument. Two modulators crossfading under one carrier, eight ways to
 * wire them, and a spiny round thing whose outline is itself an FM waveform wrapped in a circle.
 *
 *   K1 RATIO   which overtones the modulator adds      the wiggles riding on his spines
 *   K2 DEPTH   how hard it modulates                   how long and how bent the spines are
 *   K3 FUZZ    modulator feedback, towards noise       his outline bristles
 *   K4 TAIL    how long the brightness (and the note) rings on       rings nested inside him, and
 *                                                      how far the echoes of each note travel
 * Every note pushes a spine out at its place on the clock of twelve pitches, so a chord is a shape.
 */
#include "internal.h"
#include "dsp.h"

/* ---- sound ------------------------------------------------------------------------------ */
typedef struct UAlgo {
    f32 crat;                    /* carrier ratio */
    f32 rat[6];                  /* RATIO walks through these */
    f32 idx;                     /* modulation at full DEPTH, in turns */
    f32 adec;                    /* how fast the note itself dies, 0 = it sustains */
    f32 matt;                    /* seconds for the modulation to arrive (brass) */
    uint8_t mode;                /* 0 plain, 1 two carriers, 2 organ stack, 3 ring, 4 carrier feedback */
} UAlgo;

static const UAlgo UA[NALGO - 1] = {
    /* KEYS  */ {1.0f, {1.0f, 2.0f, 3.0f, 5.0f, 7.0f, 14.0f}, 0.50f, 0.9f, 0.0f, 0},
    /* BELL  */ {1.0f, {1.41f, 2.0f, 2.76f, 3.5f, 5.4f, 7.1f}, 0.60f, 0.7f, 0.0f, 1},
    /* BASS  */ {0.5f, {0.5f, 1.0f, 1.5f, 2.0f, 3.0f, 4.0f}, 0.90f, 0.25f, 0.0f, 0},
    /* BRASS */ {1.0f, {0.5f, 1.0f, 1.0f, 2.0f, 3.0f, 4.0f}, 0.70f, 0.0f, 0.07f, 1},
    /* ORGAN */ {1.0f, {1.0f, 2.0f, 3.0f, 4.0f, 6.0f, 8.0f}, 0.35f, 0.0f, 0.0f, 2},
    /* GLASS */ {1.0f, {4.0f, 5.0f, 6.0f, 7.0f, 9.0f, 11.0f}, 0.38f, 0.5f, 0.0f, 1},
    /* METAL */ {1.0f, {1.5f, 2.33f, 3.14f, 4.71f, 6.3f, 8.2f}, 0.70f, 0.8f, 0.0f, 3},
    /* CHAOS */ {1.0f, {0.5f, 1.01f, 1.99f, 3.03f, 5.1f, 7.77f}, 1.00f, 0.0f, 0.0f, 4},
};

static struct {
    int algo;
    f32 ra, rb, wb;              /* the two modulator slots and the weight of the second */
    f32 index, fb, mrate, floor, along;
} B;

static void urchin_block(const Blk *b)
{
    const UAlgo *a = &UA[b->algo];
    f32 x = b->k[0] * 4.999f, fr, t = b->k[3];
    int i = (int)x;
    fr = x - (f32)i;
    B.algo = b->algo;

    /* even ratios live in slot A, odd ones in slot B: a slot only changes ratio while it is silent */
    B.ra = a->rat[2 * ((i + 1) / 2)];
    B.rb = a->rat[2 * (i / 2) + 1];
    B.wb = (i & 1) ? 1.0f - fr : fr;
    B.index = b->k[1] * sqrtfx(b->k[1]) * a->idx;
    B.fb = b->k[2] * b->k[2] * 0.3f;
    B.mrate = 1.0f / (0.04f * exp2fx(t * 7.0f));          /* 40 ms .. 5 s */
    B.floor = t > 0.96f ? 1.0f : 0.06f + 0.5f * t * t;
    B.along = exp2fx(2.0f - t * 4.0f);                    /* the note's own decay: 4x .. 1/4x */
}

static void urchin_note(Voice *v, const Blk *b)
{
    (void)b;
    if (v->env < 0.001f) {
        v->ph[0] = v->ph[1] = v->ph[2] = v->ph[3] = 0.0f;
        v->s[0] = v->s[1] = v->s[2] = v->s[3] = 0.0f;
        v->s[4] = 1.0f;
    }
}

static void urchin_render(Voice *v, const Blk *b, f32 *out, int n)
{
    const UAlgo *a = &UA[B.algo];

    f32 pitch = v->pitch + b->bend, f, dc, da, db, dd;
    f32 ks = clampf(exp2fx((60.0f - pitch) * (1.0f / 24.0f)), 0.3f, 1.6f);
    f32 menv, I = v->s[0], I1, dI, amp = v->s[4], amp1, damp;
    f32 pc = v->ph[0], pa = v->ph[1], pb = v->ph[2], pd = v->ph[3];
    f32 za = v->s[1], zb = v->s[2], zo = v->s[3], wa = 1.0f - B.wb, wb = B.wb, fb = B.fb;
    int i, mode = a->mode;

    if (mode == 4)                               /* CHAOS never plays it straight */
        pitch += 0.35f * tsin(v->age * (3.0f + 5.0f * v->r1)) * v->r2;
    f = mtof(pitch);
    dc = minf(f * a->crat * b->isr, 0.45f);
    da = minf(f * B.ra * b->isr, 0.45f);
    db = minf(f * B.rb * b->isr, 0.45f);
    dd = minf(dc * (mode == 3 ? 3.53f : 1.0035f), 0.45f);

    menv = B.floor + (1.0f - B.floor) * exp2fx(-v->age * B.mrate * 1.4427f);
    if (a->matt > 0.0f)
        menv *= 0.25f + 0.75f * sat(v->age / a->matt);
    I1 = B.index * ks * menv * VEL_FM(v);        /* (played softer, less bright) */
    dI = (I1 - I) / (f32)n;
    amp1 = a->adec > 0.0f ? exp2fx(-v->age * a->adec * B.along * (0.5f + 0.5f / ks)) : 1.0f;
    damp = (amp1 - amp) / (f32)n;

    for (i = 0; i < n; i++) {
        f32 ma = tsin(pa + fb * za), mb = tsin(pb + fb * zb), mod, o;
        za = 0.5f * (za + ma);
        zb = 0.5f * (zb + mb);
        mod = (wa * ma + wb * mb) * I;
        switch (mode) {
        default: o = tsin(pc + mod); break;
        case 1: o = 0.5f * (tsin(pc + mod) + tsin(pd + mod)); break;
        case 2: o = 0.5f * tsin(pc + 0.3f * mod) + 0.32f * tsin(2.0f * pc + mod) + 0.2f * tsin(4.0f * pc + mod); break;
        case 3: o = 1.4f * tsin(pc + mod) * (0.35f + 0.65f * tsin(pd)); break;
        case 4:
            o = tsin(pc + mod + 0.22f * zo * (0.3f + I));
            zo = 0.5f * (zo + o);
            break;
        }
        out[i] = o * amp;
        I += dI;
        amp += damp;
        pc += dc; if (pc >= 1.0f) pc -= 1.0f;
        pa += da; if (pa >= 1.0f) pa -= 1.0f;
        pb += db; if (pb >= 1.0f) pb -= 1.0f;
        pd += dd; if (pd >= 1.0f) pd -= 1.0f;
    }
    v->ph[0] = pc; v->ph[1] = pa; v->ph[2] = pb; v->ph[3] = pd;
    v->s[0] = I; v->s[1] = za; v->s[2] = zb; v->s[3] = zo; v->s[4] = amp;
}

/* ---- picture ---------------------------------------------------------------------------- */
#define UN 120
#define NECHO 6
static const uint8_t LOBES[NALGO - 1] = {7, 5, 4, 6, 12, 9, 11, 5};
static const uint8_t EYES[NALGO - 1] = {1, 1, 1, 2, 3, 1, 2, 5};
static const f32 EYE_POS[6][5][2] = {
    {{0, 0}},
    {{0, 0}},
    {{-17, 0}, {17, 0}},
    {{0, -15}, {-15, 11}, {15, 11}},
    {{-14, -14}, {14, -14}, {-14, 14}, {14, 14}},
    {{0, 0}, {-24, -8}, {24, -8}, {-13, 20}, {13, 20}},
};
static const f32 EYE_R[6] = {0, 19, 13, 11, 10, 9};

static f32 rad[UN], cs_tab[UN][2];
static struct { f32 s, life, rot; } echo[NECHO];
static f32 kick, kickv, rot, rotv, bump[12], lev, look[2], lookv[2], blink, since, phase2;
static uint32_t seen;
static int cs_ready, spin_dir = 1;

static APART f32 spine(int algo, f32 th, f32 mlo, f32 mfr, f32 I, f32 t)
{
    /* RATIO: every step up adds two spines, the outline melting from one count to the next */
    f32 L = (f32)LOBES[algo] + 2.0f * (mlo - 1.0f);
    f32 w = L * th;
    f32 m0 = sin_turns(mlo * th + phase2), m1 = sin_turns((mlo + 1.0f) * th - phase2);
    f32 md = I * (m0 + (m1 - m0) * mfr);
    f32 s = sin_turns(w + md);
    if (mfr > 0.001f)
        s += (sin_turns(w + 2.0f * th + md) - s) * mfr;
    switch (algo) {
    default: return s;                                             /* KEYS: soft lobes */
    case 1: return 2.0f * absf(s) - 1.0f;                          /* BELL: scallops */
    case 2: return clampf(s * 2.6f, -1.0f, 1.0f);                  /* BASS: fat blocks */
    case 3: return s > 0.0f ? s * s * 1.3f : s * 0.3f;             /* BRASS: flares */
    case 4: return s * 0.7f;                                       /* ORGAN: fine teeth */
    case 5: s = maxf(s, 0.0f); s *= s; return s * s * 1.5f - 0.15f;   /* GLASS: needles */
    case 6: return 0.7f * (s + 0.5f * sin_turns(2.0f * w + 2.0f * I * m0) + 0.33f * sin_turns(3.0f * w));   /* METAL: a gear */
    case 7: return s * (0.4f + 0.9f * sin_turns(2.0f * th + t * 0.13f)) + 0.4f * sin_turns(3.0f * th - t * 0.21f);   /* CHAOS */
    }
}

static APART void outline(f32 scale, f32 turn, int stepv, f32 w, f32 a)
{
    f32 xy[2 * UN + 2], cd = cos_turns(turn), sd = sin_turns(turn);
    int i, n = 0;
    for (i = 0; i < UN; i += stepv) {
        f32 r = rad[i] * scale;
        xy[2 * n] = 120.0f + (cs_tab[i][0] * cd - cs_tab[i][1] * sd) * r;
        xy[2 * n + 1] = 120.0f + (cs_tab[i][1] * cd + cs_tab[i][0] * sd) * r;
        n++;
    }
    g_poly(xy, n, 1, w, a);
}

static APART void eyes(int count, f32 sc, const Vis *vis)
{
    f32 r = EYE_R[count] * sc, shut = blink < 0.0f ? 0.12f : 1.0f;
    int i;
    if (sc <= 0.02f)
        return;
    for (i = 0; i < count; i++) {
        f32 ex = 120.0f + EYE_POS[count][i][0] * sc, ey = 120.0f + EYE_POS[count][i][1] * sc;
        f32 lx = look[0], ly = look[1];
        if (count == 5 && i) {                   /* CHAOS: everybody looks somewhere else */
            lx = 0.7f * sin_turns(vis->t * 0.31f + (f32)i * 0.21f) + 0.3f * look[0];
            ly = 0.7f * sin_turns(vis->t * 0.23f + (f32)i * 0.37f) + 0.3f * look[1];
        }
        g_mode(G_PAINT);
        g_disc(ex, ey, r + 4.0f, 0.0f);
        g_ellipse(ex, ey, r, r * shut, 0.0f, 1.0f);
        if (shut > 0.5f) {
            f32 pr = r * (0.46f + 0.2f * lev);
            g_disc(ex + lx * (r - pr - 1.0f), ey + ly * (r - pr - 1.0f), pr, 0.0f);
            g_disc(ex + lx * (r - pr - 1.0f) - pr * 0.35f, ey + ly * (r - pr - 1.0f) - pr * 0.35f, pr * 0.28f, 1.0f);
        }
        g_mode(G_MAX);
    }
}

static SMALL void urchin_draw(const Vis *vis)
{
    f32 t = vis->t, depth = vis->k[1], fuzz = vis->k[2], tail = vis->k[3];
    f32 beat = 0.5f + 0.5f * sin_turns(t * (0.18f + 0.25f * depth));
    f32 outer = 49.0f + 7.0f * beat + 9.0f * fuzz;
    int i;
    /* A bold, screen-printed sea urchin: ink disc, radial cut-paper spines and two tiny eyes. */
    g_rect(18.0f, 39.0f, 204.0f, 162.0f, 0.94f);
    g_rect(18.0f, 39.0f, 204.0f, 5.0f, 0.24f);
    g_rect(18.0f, 196.0f, 204.0f, 5.0f, 0.24f);
    g_text(34.0f, 32.0f, "URCHIN / SPINY STUDY", 8.0f, 1.0f, 0.95f, 0);
    g_text(34.0f, 214.0f, "FM  -  12 PITCHES", 7.0f, 1.0f, 0.85f, 0);
    g_ring(120.0f, 120.0f, 76.0f, 1.0f, 0.25f);
    for (i = 0; i < 24; i++) {
        f32 a = (f32)i / 24.0f + t * (0.006f + 0.012f * fuzz);
        f32 x0 = 120.0f + cos_turns(a) * (outer - 4.0f);
        f32 y0 = 120.0f + sin_turns(a) * (outer - 4.0f);
        f32 x1 = 120.0f + cos_turns(a) * (outer + 13.0f + 10.0f * depth);
        f32 y1 = 120.0f + sin_turns(a) * (outer + 13.0f + 10.0f * depth);
        f32 side = 5.0f + 3.0f * fuzz;
        f32 q[6] = {x0 - sin_turns(a) * side, y0 + cos_turns(a) * side,
                    x1, y1,
                    x0 + sin_turns(a) * side, y0 - cos_turns(a) * side};
        g_fill(q, 3, 0.88f);
        g_line(x0, y0, x1, y1, 1.0f, 0.18f);
    }
    g_disc(120.0f, 120.0f, outer, 0.22f);
    g_disc(120.0f, 120.0f, outer - 5.0f, 0.82f);
    g_ellipse(108.0f, 116.0f, 7.0f, 10.0f, 0.0f, 0.98f);
    g_ellipse(132.0f, 116.0f, 7.0f, 10.0f, 0.0f, 0.98f);
    g_disc(108.0f + 2.0f * vis->k[0], 116.0f, 2.2f, 0.12f);
    g_disc(132.0f + 2.0f * vis->k[0], 116.0f, 2.2f, 0.12f);
    g_arc(120.0f, 130.0f, 10.0f + 5.0f * tail, 0.12f, 0.38f, 1.4f, 0.22f);
    for (i = 0; i < 12; i++) {
        f32 a = (f32)i / 12.0f;
        f32 x = 120.0f + 87.0f * cos_turns(a);
        f32 y = 120.0f + 65.0f * sin_turns(a);
        g_disc(x, y, 1.8f + 1.2f * beat, 0.65f);
    }
}

const InstDef inst_urchin = {
    "URCHIN",
    {255, 96, 64},
    {"RATIO", "DEPTH", "FUZZ", "TAIL"},
    {"KEYS", "BELL", "BASS", "BRASS", "ORGAN", "GLASS", "METAL", "CHAOS"},
    {{20, 45, 8, 45}, 0, {0, 40, 60, 30}, {0, 55, 0, 0}, {18, 3, 20, 50}, {0, 3, 1, 60}, {0, 0, 0}},
    0.26f,
    urchin_block, urchin_note, urchin_render, 0, urchin_draw,
};
