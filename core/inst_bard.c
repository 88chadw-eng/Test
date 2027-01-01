/* h1 - BARD: the medieval one. Eight old instruments, all of them recordings of real ones (smp.h): three
 * plucked, on the strings of str.h; two bowed, two reeds and a little pipe organ, held for as long as the
 * key is. Over a drone that is recorded too. And a page from a manuscript that writes itself: every note
 * is penned as a square neume on a four-line staff, under a great illuminated initial, with a vine up
 * each margin that flowers on the notes you hold and something small and odd going along the bottom, as
 * there always was.
 *
 *   K1 DRONE   the bourdon under everything             the ground line thickens and hums
 *   K2 COURSE  a second string, pipe or reed beside it   everything written gets a twin
 *   K3 BITE    harder quill, harder reed: brighter       a broader nib, thorns on the vines
 *   K4 AGE     out of tune, breathy, dull                the page wears: flakes, foxing, a shaky hand
 */
#include "internal.h"
#include "dsp.h"
#include "smp.h"
#include "str.h"

/* ---- sound ------------------------------------------------------------------------------
 * What stands in for what: the lute is a gut-strung lyre (COURSE strings it in pairs, as a lute is), the
 * gurdy a cello under a turning wheel, the rebec an erhu (both are small fiddles of two or three gut
 * strings), the shawm a shehnai, its sister. The harp, psaltery, bagpipe and organ are themselves. */
enum { PLUCK, HELD };
typedef struct BAlgo {
    uint8_t kind, bank;
    f32 level;
    f32 ring;                                    /* plucked: decay, against the recording's */
    uint8_t dbank[3];                            /* the drone: three recordings, */
    f32 doff[3];                                 /* how far above the key's root two octaves down, */
    f32 dlev[3];                                 /* and how loud */
} BAlgo;

#define D_STRINGS {SMP_BASSBOW, SMP_CELLO, SMP_CELLO}, {0.0f, 7.02f, 12.07f}, {1.0f, 0.6f, 0.4f}
static const BAlgo BA[NALGO] = {
    /* LUTE     */ {PLUCK, SMP_LUTE, 1.0f, 0.6f, D_STRINGS},
    /* HARP     */ {PLUCK, SMP_FOLKHARP, 1.0f, 1.0f, D_STRINGS},
    /* PSALTERY */ {PLUCK, SMP_PSALTERY, 0.9f, 1.0f, D_STRINGS},
    /* GURDY    */ {HELD, SMP_CELLO, 1.0f, 0.0f, D_STRINGS},
    /* REBEC    */ {HELD, SMP_FIDDLE, 1.0f, 0.0f, D_STRINGS},
    /* SHAWM    */ {HELD, SMP_SHAWM, 0.9f, 0.0f, {SMP_SHAWM, SMP_SHAWM, SMP_SHAWM}, {12.0f, 19.02f, 24.05f}, {1.0f, 0.35f, 0.3f}},
    /* BAGPIPE  */ {HELD, SMP_PIPES, 0.9f, 0.0f, {SMP_PIPES, SMP_PIPES, SMP_PIPES}, {12.0f, 24.03f, 23.97f}, {1.0f, 0.6f, 0.4f}},
    /* ORGAN    */ {HELD, SMP_ORGAN, 1.0f, 0.0f, {SMP_ORGAN, SMP_ORGAN, SMP_ORGAN}, {0.0f, 12.02f, 19.0f}, {1.0f, 0.7f, 0.3f}},
};

#define B_PLUCK 3.4f             /* a string's level against the other instruments */
#define B_HELD 2.0f
#define B_DRONE 1.1f
#define B_DHOLD 1.2f                      /* seconds the drone holds after the last note */
#define B_DFADE 0.6f                      /* then it falls by 1/e every this many seconds */
#define B_FADE 48                /* samples in which a string that is plucked again lets go of what it held */

static struct {
    int algo;
    f32 drone, course, bite, age, gs, ts, tilt, edge, kl, air;
} B;
static Svf drone_f, nose_f;
static SmpR drone_r[3];
static f32 drone_s[2], drone_lv, drone_hold, wheel_ph;
static volatile int sounding;

static void bard_block(const Blk *b)
{
    const BAlgo *a = &BA[b->algo];
    B.algo = b->algo;
    B.drone = b->k[0];
    B.course = b->k[1];
    B.bite = b->k[2];
    B.age = b->k[3];
    /* plucked: at BITE's middle and no AGE the string is the recording's */
    B.gs = (1.0f - 0.45f * B.age) * (0.75f + 0.5f * B.bite);
    B.ts = a->ring * (1.0f - 0.5f * B.age);
    B.tilt = B.bite < 0.5f ? lerpf(0.15f, 1.0f, B.bite * 2.0f) : 1.0f + (B.bite - 0.5f) * 3.0f;
    /* held: BITE lifts the top or takes it off, AGE dulls it and lets the air through */
    B.edge = (B.bite - 0.5f) * (B.bite > 0.5f ? 3.0f : 1.6f);
    B.kl = onepole_k(1.0f / (H1_TAU * (1200.0f + 9000.0f * (1.0f - B.age) * (1.0f - B.age))), b->sr);
    B.air = 0.004f + 0.05f * B.age * B.age;
    wheel_ph = fractf(wheel_ph + 3.1f * b->step);
    svf_set(&drone_f, 500.0f + 2500.0f * B.bite, 1.0f, b->isr);
    svf_set(&nose_f, 1250.0f, 2.2f, b->isr);
}

/* where a second string, pipe or reed sits against the first */
static f32 beside(f32 pitch)
{
    if (B.algo == 7 || (B.algo == 0 && pitch < 57.0f))           /* the organ's 4-foot rank; a lute's low courses */
        return 12.0f + 0.04f;
    return 0.07f + 0.1f * B.age;
}

static void bard_note(Voice *v, const Blk *b)
{
    const BAlgo *a = &BA[B.algo];
    f32 pitch = v->target + b->bend;
    if (!v->u[2]) v->u[2] = 0xBA4D0001u + v->idx * 7919u;
    v->q[1] = (uint32_t)smp_pick(a->bank, pitch);
    v->s[8] = 1.0f;                              /* the attack: the dog barks, the piper flicks a grace note */
    if (a->kind == PLUCK) {
        const SmpZone *z = &smp_zones[v->q[1]];
        Str s;
        smp_fit(z, pitch, &v->ph[4], &v->ph[5]);
        str_set(&s, mtof(pitch), 0.5f, 1.0f, b->sr);
        smp_start(&v->r[0]);                     /* the pluck starts */
        v->q[0] = smp_inc(z, pitch, b->isr);
        v->q[2] = (uint32_t)s.len + 4u;          /* and for one trip round, what the string held is let go */
        v->s[13] = (f32)v->q[2];
        v->s[12] = 0.0f;
        return;
    }
    v->q[3] = (uint32_t)smp_pick(a->bank, pitch + beside(pitch));
    if (B.algo == 6 && v->env >= 0.001f)         /* BAGPIPE: it cannot stop between notes */
        return;
    smp_start(&v->r[0]);
    smp_start(&v->r[1]);
    v->r[1].idx = 37;                            /* (the second player is never quite with the first) */
    v->ph[3] = 0.0f;
    if (v->env < 0.001f)
        v->s[0] = v->s[1] = v->s[4] = v->s[5] = 0.0f;
}

static void pluck_render(Voice *v, const Blk *b, f32 *out, int n, f32 pitch)
{
    const BAlgo *a = &BA[B.algo];
    const SmpZone *z = smp_zone(a->bank, v->q[1], pitch);
    f32 *line = ks_line[v->idx][0], *line2 = ks_line[v->idx][1];
    f32 e[CTRL], tl = v->s[12], c = B.course * 0.9f, hiss = B.age * B.age * 0.004f, lev = a->level * B_PLUCK;
    f32 g = clampf(v->ph[4] * B.gs, 0.05f, 0.985f), t60 = clampf(v->ph[5], 0.05f, 20.0f) * B.ts;
    Str s1, s2;
    uint32_t w = v->u[0] & STR_MASK, w2 = v->u[1] & STR_MASK, kill = v->q[2];
    int i, two = c > 0.01f;

    str_set(&s1, mtof(pitch), g, t60, b->sr);
    str_set(&s2, mtof(pitch + beside(pitch)), g, t60 * 0.85f, b->sr);
    if (!smp_done(z, &v->r[0])) {                /* the recorded pluck at the note's speed, and BITE: what with */
        smp_read(z, &v->r[0], v->q[0], z->gain, e, n, 0);
        for (i = 0; i < n; i++) {
            tl += 0.16f * (e[i] - tl);
            e[i] = tl + B.tilt * (e[i] - tl);
        }
    } else
        for (i = 0; i < n; i++)
            e[i] = 0.0f;
    for (i = 0; i < n; i++) {
        f32 fb = str_back(line, w, &s1, &v->s[0]), o, o2 = 0.0f;
        int old = kill != 0;
        if (kill) {                              /* (the first trip round still carries the last note) */
            fb *= maxf(0.0f, 1.0f - (v->s[13] - (f32)kill) * (1.0f / (f32)B_FADE));
            kill--;
        }
        o = e[i] + fb;
        line[w] = o;
        w = (w + 1u) & STR_MASK;
        if (two) {                               /* COURSE: the string beside it, plucked with it */
            o2 = e[i] * 0.85f + (old ? 0.0f : str_back(line2, w2, &s2, &v->s[2]));
            line2[w2] = o2;
            w2 = (w2 + 1u) & STR_MASK;
        }
        out[i] = (o + c * o2 + hiss * noise_s(&v->u[2])) * lev;
    }
    v->u[0] = w;
    v->u[1] = w2;
    v->q[2] = kill;
    v->s[12] = tl;
}

static void held_render(Voice *v, const Blk *b, f32 *out, int n, f32 pitch)
{
    const BAlgo *a = &BA[B.algo];
    const SmpZone *z = smp_zone(a->bank, v->q[1], pitch), *z2;
    f32 dt = (f32)n * b->isr, atk = v->s[8], lp = v->s[4], hp = v->s[5], fade = v->ph[3], lev = a->level * B_HELD, p2;
    f32 kh = onepole_k(1.0f / (H1_TAU * 900.0f), b->sr), amp = 1.0f, buzz = 0.0f, nose = 0.0f, lo, bp;
    int i;

    if (B.algo == 4) {                           /* REBEC: the bow's vibrato comes in late */
        v->ph[2] = fractf(v->ph[2] + 5.6f * dt);
        pitch += 0.16f * tsin(v->ph[2]) * sat(v->age * 2.5f - 0.5f);
    }
    if (B.algo == 6)                             /* BAGPIPE: between two notes it flicks a grace note */
        pitch += v->age < 0.03f ? 5.0f : (v->age < 0.058f ? -2.0f : 0.0f);
    if (B.algo == 3) {                           /* GURDY: the wheel turns, and the dog barks at the start of a note */
        amp = 1.0f - 0.14f * (0.5f + 0.5f * tsin(wheel_ph));
        buzz = atk * (0.5f + 2.5f * B.bite);
        nose = 0.5f;
    }
    if (B.algo == 5 || B.algo == 6)              /* the reeds: blown harder, they rasp */
        buzz = maxf(0.0f, B.bite - 0.5f) * 1.2f;
    smp_read(z, &v->r[0], smp_inc(z, pitch, b->isr), z->gain, out, n, 0);
    if (B.course > 0.01f) {
        p2 = pitch + beside(pitch);
        z2 = smp_zone(a->bank, v->q[3], p2);
        smp_read(z2, &v->r[1], smp_inc(z2, p2, b->isr), z2->gain * B.course * (B.algo == 7 ? 0.6f : 0.8f), out, n, 1);
    }
    for (i = 0; i < n; i++) {
        f32 x = out[i] * amp;
        if (nose > 0.0f) {                       /* the gurdy's small box */
            SVF_TICK(nose_f, &v->s[0], x, lo, bp);
            (void)lo;
            x = x * 0.85f + bp * nose_f.k * nose;
        }
        if (buzz > 0.01f)
            x = softclip(x * (1.0f + 6.0f * buzz)) / (1.0f + 1.5f * buzz);
        hp += kh * (x - hp);
        x += B.edge * (x - hp);                  /* BITE */
        lp += B.kl * (x - lp);                   /* AGE */
        fade += (1.0f - fade) * 0.008f;
        out[i] = (lp + B.air * noise_s(&v->u[2])) * fade * lev;
    }
    v->s[4] = lp;
    v->s[5] = hp;
    v->ph[3] = fade;
    v->s[8] = atk * (1.0f - onepole_k(0.09f, b->sr / (f32)n));
}

static void bard_render(Voice *v, const Blk *b, f32 *out, int n)
{
    f32 pitch = v->pitch + b->bend;
    if (n > CTRL) n = CTRL;
    sounding = 1;
    /* AGE: every string and pipe wanders by itself */
    v->s[10] += (rng_s(&v->u[2]) - v->s[10]) * 0.02f;
    v->s[9] += (v->s[10] - v->s[9]) * 0.05f;
    pitch += B.age * (v->s[9] * 0.9f + (v->r1 - 0.5f) * 0.35f);
    if (BA[B.algo].kind == PLUCK)
        pluck_render(v, b, out, n, pitch);
    else
        held_render(v, b, out, n, pitch);
}

/* The drone: recordings too, two octaves under the key's root and above it. It comes in under the first
 * note and, once the playing stops, holds for B_DHOLD seconds (a gap between phrases keeps it) and then
 * dies away over a few seconds, the way a wheel runs down or a bag empties. */
static void bard_post(const Blk *b, f32 *l, f32 *r, int n)
{
    const BAlgo *a = &BA[B.algo];
    f32 root = 36.0f + (f32)st.keys[0] + b->bend, lv = B.drone * B.drone * B_DRONE, d[CTRL];
    f32 want, k, lo, bp;
    int i, j;
    if (n > CTRL) n = CTRL;
    if (sounding)
        drone_hold = B_DHOLD;
    else if (drone_hold > 0.0f)
        drone_hold -= (f32)n * b->isr;
    want = drone_hold > 0.0f ? 1.0f : 0.0f;
    k = want > drone_lv ? 0.004f : b->isr * (1.0f / B_DFADE);
    sounding = 0;
    if (lv * drone_lv <= 0.0005f) {
        drone_lv += (want - drone_lv) * minf(1.0f, k * (f32)n);
        return;
    }
    if (a->kind == PLUCK || B.algo == 3 || B.algo == 4)          /* strings: the wheel that bows them */
        lv *= 1.0f - 0.12f * (0.5f + 0.5f * tsin(wheel_ph));
    for (j = 0; j < 3; j++) {
        f32 p = root + a->doff[j];
        const SmpZone *z = &smp_zones[smp_pick(a->dbank[j], p)];
        smp_read(z, &drone_r[j], smp_inc(z, p, b->isr), z->gain * a->dlev[j], d, n, j > 0);
    }
    for (i = 0; i < n; i++) {
        f32 x;
        SVF_TICK(drone_f, drone_s, d[i], lo, bp);
        (void)bp;
        drone_lv += (want - drone_lv) * k;
        x = lo * lv * drone_lv;
        l[i] += x;
        r[i] += x;
    }
}


/* ---- picture ---------------------------------------------------------------------------- */
#define NNM 54
typedef struct Neume {
    uint8_t staff, live, down, tied;
    uint8_t voice;
    uint32_t serial;
    f32 x, y, born, gone;
} Neume;
static Neume nm[NNM];
static int nm_w, cur_staff;
static f32 cur_x, last_t, last_y, ears, pagel, drone_vis;
static f32 bud[12];
static uint32_t seen_s[NVOICE];
static const char *const INITIAL[NALGO] = {"L", "H", "P", "G", "R", "S", "B", "O"};
static const f32 STAFF[3][3] = {{92.0f, 228.0f, 26.0f}, {28.0f, 228.0f, 98.0f}, {28.0f, 228.0f, 146.0f}};   /* x0, x1, top line */
#define SGAP 7.0f

static f32 hsh(uint32_t n) { n = (n ^ 61u) ^ (n >> 16); n *= 9u; n ^= n >> 4; n *= 0x27d4eb2du; n ^= n >> 15; return (f32)(n & 0xFFFFu) * (1.0f / 65536.0f); }

static f32 pitch_dy(f32 pitch)
{
    f32 d = clampf(pitch - 50.0f, -200.0f, 200.0f);
    while (d > 30.0f) d -= 12.0f;
    while (d < -3.0f) d += 12.0f;
    return 3.0f * SGAP + 5.0f - d * 1.0f;        /* below the top line */
}

/* a leaf: a sharp little almond, from the stem at (x, y) pointing along (dx, dy) */
static void leaf(f32 x, f32 y, f32 dx, f32 dy, f32 len, f32 a)
{
    f32 xy[8], px = -dy, py = dx, w = len * 0.32f;
    xy[0] = x; xy[1] = y;
    xy[2] = x + dx * len * 0.45f + px * w; xy[3] = y + dy * len * 0.45f + py * w;
    xy[4] = x + dx * len; xy[5] = y + dy * len;
    xy[6] = x + dx * len * 0.45f - px * w; xy[7] = y + dy * len * 0.45f - py * w;
    g_fill(xy, 4, a * 0.85f);
    g_line(x, y, xy[4], xy[5], 1.0f, a);
}

/* one margin's vine, from (x, y0) down to (x, y1). side = which way the first leaf leans. */
static void vine(f32 x, f32 y0, f32 y1, int first_bud, const Vis *vis, f32 course, f32 bite, f32 shake)
{
    f32 xy[2 * 34], t = vis->t, len = y1 - y0;
    int i, n = 33, twin;
    for (twin = 0; twin < 2; twin++) {
        f32 sgn = twin ? -1.0f : 1.0f, a = twin ? course : 1.0f;
        if (a < 0.03f)
            continue;
        for (i = 0; i <= n; i++) {
            f32 u = (f32)i / (f32)n, y = y0 + len * u;
            xy[2 * i] = x + sgn * 3.6f * sin_turns(y * (1.0f / 30.0f) + 0.02f * sin_turns(t * 0.11f + u)) + shake * (hsh((uint32_t)(i * 7 + twin)) - 0.5f) * 1.5f;
            xy[2 * i + 1] = y;
        }
        g_poly(xy, n + 1, 0, twin ? 1.1f : 1.7f, (twin ? 0.65f : 0.9f) * a);
    }
    for (i = 0; i < 9; i++) {                    /* leaves, thorns and six buds, turn about */
        f32 y = y0 + len * ((f32)i + 0.5f) / 9.0f, sx = x + 3.6f * sin_turns(y * (1.0f / 30.0f)), side = (i & 1) ? 1.0f : -1.0f;
        f32 sway = 0.03f * sin_turns(t * 0.23f + (f32)i * 0.31f), dx = side * cos_turns(0.09f + sway), dy = -sin_turns(0.09f + sway);
        if (i % 3 == 1) {                        /* a bud: it opens while its pitch sounds */
            int pc = first_bud + i / 3;
            f32 o = bud[pc % 12], bx = sx + dx * 6.0f, by = y + dy * 6.0f;
            int k;
            g_line(sx, y, bx, by, 1.0f, 0.8f);
            if (o > 0.04f)
                for (k = 0; k < 5; k++) {
                    f32 an = (f32)k / 5.0f + t * 0.05f;
                    g_disc(bx + cos_turns(an) * 3.6f * o, by + sin_turns(an) * 3.6f * o, 1.0f + 1.7f * o, 0.6f + 0.4f * o);
                }
            g_disc(bx, by, 1.5f + 0.8f * o, 1.0f);
        } else
            leaf(sx, y, dx, dy, 7.5f + 1.5f * sin_turns(t * 0.17f + (f32)i), 0.8f);
        if (bite > 0.35f) {                      /* BITE: thorns */
            f32 tl = (bite - 0.35f) * 9.0f;
            g_line(sx, y + 5.0f, sx - side * tl, y + 5.0f - tl * 0.5f, 1.0f, 0.9f);
        }
    }
}

/* ---- who lives at the bottom of the page: a snail, a hare or a wyrm ---------------------------
 * None of them slides. Each has a little life of its own: it rests, looks about, makes up its mind,
 * goes a short way in its own gait, turns round at the edge of its ground or when it feels like it,
 * and starts at a note. */
enum { CR_REST, CR_GO, CR_LAND, CR_TURN };
static struct {
    f32 x, dir, t, dur, x0, x1, hgt, gait, tilt, head, amp, rear;
    uint8_t state, left, pose, kind, ready;
} cr;
#define CR_XMIN 46.0f
#define CR_XMAX 160.0f

static void cr_go(int kind, uint32_t *rng)
{
    cr.state = CR_GO;
    cr.t = 0.0f;
    cr.x0 = cr.x;
    if (kind == 1) {                             /* a hop */
        cr.dur = 0.3f + 0.08f * rng_f(rng);
        cr.x1 = clampf(cr.x + cr.dir * (13.0f + 11.0f * rng_f(rng)), CR_XMIN - 4.0f, CR_XMAX + 4.0f);
        cr.hgt = 6.0f + 5.0f * rng_f(rng);
    } else                                       /* a stretch of crawling */
        cr.dur = kind == 0 ? 2.5f + 5.0f * rng_f(rng) : 1.2f + 2.8f * rng_f(rng);
}

static void cr_rest(int kind, uint32_t *rng)
{
    uint32_t r = rng_next(rng) >> 8;
    cr.state = CR_REST;
    cr.t = 0.0f;
    cr.dur = (kind == 1 ? 0.7f : 1.2f) + 2.8f * rng_f(rng);
    cr.pose = (uint8_t)(r % 5u < 2u ? 0 : (r % 5u < 4u ? 1 : 2));     /* just sitting; looking about; busy with something */
}

static void cr_update(int kind, const Vis *vis, int note)
{
    f32 dt = vis->dt, want_tilt = 0.0f, want_head = 0.0f, want_amp = 1.0f, want_rear = 0.0f;
    uint32_t *rng = vis->rng;
    if (!cr.ready || vis->fresh || cr.kind != kind) {
        if (!cr.ready || vis->fresh) {
            cr.x = 70.0f + 60.0f * rng_f(rng);
            cr.dir = 1.0f;
        }
        cr.kind = (uint8_t)kind;
        cr.ready = 1;
        cr.gait = 0.0f;
        cr_rest(kind, rng);
    }
    cr.t += dt;
    switch (cr.state) {
    default:
    case CR_REST:
        if (kind == 1) {                         /* the hare sits up to look, or puts its nose down to the grass */
            if (cr.pose == 1) want_tilt = 0.13f * sat(cr.t * 3.0f) * sat((cr.dur - cr.t) * 3.0f);
            if (cr.pose == 2) want_head = 1.0f;
        } else if (kind == 0) {                  /* the snail draws its horns in, or feels the air */
            if (cr.pose == 2) want_head = 1.0f;
            if (cr.pose == 1) want_rear = 1.0f;
        } else {                                 /* the wyrm lies nearly still, or rears */
            want_amp = 0.35f;
            if (cr.pose != 0) want_rear = 1.0f;
        }
        if (note && kind == 1 && cr.t > 0.12f)   /* a note startles the hare into going */
            cr.dur = minf(cr.dur, cr.t + 0.1f * rng_f(rng));
        if (cr.t >= cr.dur) {
            int out = (cr.x > CR_XMAX && cr.dir > 0.0f) || (cr.x < CR_XMIN && cr.dir < 0.0f);
            if (out || (rng_next(rng) >> 8) % 5u == 0u) {
                cr.state = CR_TURN;
                cr.t = 0.0f;
                cr.dur = kind == 1 ? 0.22f : 0.7f;
            } else {
                cr.left = (uint8_t)(kind == 1 ? (rng_next(rng) >> 8) % 4u : 0u);
                cr_go(kind, rng);
            }
        }
        break;
    case CR_TURN:                                /* it gathers itself, and comes out facing the other way */
        want_head = 1.0f;
        want_amp = 0.15f;
        if (cr.t >= cr.dur * 0.5f && cr.left != 99u) {
            cr.dir = -cr.dir;
            cr.left = 99u;
        }
        if (cr.t >= cr.dur) {
            cr.left = (uint8_t)(kind == 1 ? 1u + (rng_next(rng) >> 8) % 3u : 0u);
            cr_go(kind, rng);
        }
        break;
    case CR_GO:
        if (kind == 1) {
            f32 q = sat(cr.t / cr.dur);
            cr.x = lerpf(cr.x0, cr.x1, q * (1.6f - 0.6f * q));
            want_tilt = (0.5f - q) * 0.16f;      /* nose up as it leaves the ground, down as it comes back */
            if (cr.t >= cr.dur) {
                cr.x = cr.x1;
                cr.state = CR_LAND;
                cr.t = 0.0f;
                cr.dur = 0.07f + 0.12f * rng_f(rng);
            }
        } else {
            f32 sp = kind == 0 ? 0.5f : 1.1f, pull;
            cr.gait = fractf(cr.gait + dt * sp);
            pull = kind == 0 ? maxf(0.0f, sin_turns(cr.gait)) : 0.75f + 0.25f * sin_turns(cr.gait * 2.0f);     /* the snail goes a pull at a time */
            cr.x += cr.dir * dt * (kind == 0 ? 7.5f * pull * pull : 17.0f * pull) * sat(cr.t * 3.0f) * sat((cr.dur - cr.t) * 3.0f);
            if (cr.t >= cr.dur || (cr.x > CR_XMAX + 6.0f && cr.dir > 0.0f) || (cr.x < CR_XMIN - 6.0f && cr.dir < 0.0f))
                cr_rest(kind, rng);
        }
        break;
    case CR_LAND:
        want_tilt = -0.03f;
        if (cr.t >= cr.dur) {
            int out = (cr.x > CR_XMAX && cr.dir > 0.0f) || (cr.x < CR_XMIN && cr.dir < 0.0f);
            if (cr.left && !out) {
                cr.left--;
                cr_go(kind, rng);
            } else
                cr_rest(kind, rng);
        }
        break;
    }
    cr.tilt += (want_tilt - cr.tilt) * minf(1.0f, dt * 14.0f);
    cr.head += (want_head - cr.head) * minf(1.0f, dt * (kind == 0 ? 3.0f : 7.0f));
    cr.amp += (want_amp - cr.amp) * minf(1.0f, dt * 4.0f);
    cr.rear += (want_rear - cr.rear) * minf(1.0f, dt * 3.5f);
}

static void creature(int kind, f32 gy, const Vis *vis, f32 lev)
{
    f32 t = vis->t, x = cr.x, f = cr.dir;
    int i;
    if (kind == 0) {                             /* the snail: a shell that is one long spiral */
        f32 xy[2 * 26], pull = cr.state == CR_GO ? sin_turns(cr.gait) : 0.0f, reach = 3.0f * pull * sat(cr.t * 2.0f);     /* the head goes first, the shell is hauled after */
        f32 in = sat(maxf(cr.head, ears * 1.4f)), cx = x - f * reach * 0.5f, cy = gy - 12.5f - 0.6f * absf(pull), nx = x + f * (14.0f + reach), ny = gy - 3.0f;
        f32 hx = nx + f * 5.0f * (1.0f - in), hy = ny - (6.0f + 2.5f * cr.rear) * (1.0f - in);
        for (i = 0; i < 26; i++) {
            f32 u = (f32)i / 25.0f, r = 11.0f * (1.0f - 0.82f * u), an = 0.5f - u * 2.3f;
            xy[2 * i] = cx + f * cos_turns(an) * r;
            xy[2 * i + 1] = cy + sin_turns(an) * r;
        }
        g_poly(xy, 26, 0, 1.8f, 1.0f);
        g_line(cx + f * 6.5f, cy - 8.5f, cx + f * 9.5f, cy - 2.0f, 1.0f, 0.75f);                 /* the growth lines of the shell */
        g_line(cx - f * 1.0f, cy - 10.8f, cx + f * 1.0f, cy - 7.0f, 1.0f, 0.75f);
        g_line(cx - f * 8.0f, cy - 7.0f, cx - f * 5.5f, cy - 4.0f, 1.0f, 0.75f);
        g_beam(x - f * (15.0f + reach * 0.3f), gy - 1.6f, x - f * 6.0f, gy - 2.5f, 1.4f, 4.0f, 1.0f, 1.0f, 0.0f);     /* the foot: a tail that tapers, */
        g_line(x - f * 6.0f, gy - 2.5f, nx, gy - 2.5f, 4.0f, 1.0f);
        g_line(nx - f * 1.0f, ny, hx, hy, 3.2f, 1.0f);                                         /* a neck, */
        for (i = 0; i < 2; i++) {                /* and two horns that feel for the music, and shrink from it when it comes */
            f32 wv = 0.05f * sin_turns(t * (0.5f + 0.3f * cr.rear) + (f32)i * 0.3f) * (1.0f + 1.5f * cr.rear), an = 0.2f - (f32)i * 0.1f + wv;
            f32 L = (7.0f + 4.0f * lev + 2.0f * cr.rear) * (1.0f - 0.85f * in), tx = hx + f * cos_turns(an) * L, ty = hy - sin_turns(an) * L;
            g_line(hx, hy, tx, ty, 1.2f, 1.0f);
            g_disc(tx, ty, 1.6f, 1.0f);
        }
    } else if (kind == 1) {                      /* the hare */
        f32 q = cr.state == CR_GO ? sat(cr.t / cr.dur) : 0.0f, air = cr.state == CR_GO ? 4.0f * q * (1.0f - q) : 0.0f;
        f32 c = cos_turns(cr.tilt), sn = sin_turns(cr.tilt), bx = x, by = gy - 9.5f - cr.hgt * air - 5.0f * maxf(cr.tilt, 0.0f) * (1.0f - air) * 8.0f;
        f32 nod = cr.head * (1.0f - air), ea, tw = cr.state == CR_REST ? maxf(0.0f, sin_turns(t * 0.37f + cr.x * 0.1f) - 0.93f) * 14.0f : 0.0f;
#define HX(lx, ly) (bx + f * ((lx) * c + (ly) * sn))
#define HY(lx, ly) (by + (ly) * c - (lx) * sn)
        f32 hdx = 11.0f + 2.0f * nod, hdy = -8.0f + 9.0f * nod + 0.6f * sin_turns(t * 3.0f) * nod;
        /* the hind leg: folded under it when it sits, flung out behind in the air, reaching for the ground as it lands */
        if (air > 0.05f) {
            f32 back = sat(1.0f - q * 1.6f), fwd = sat(q * 2.0f - 1.0f);
            g_line(HX(-6.0f, 3.0f), HY(-6.0f, 3.0f), HX(-9.0f - 7.0f * back + 9.0f * fwd, 7.5f + 2.0f * fwd), HY(-9.0f - 7.0f * back + 9.0f * fwd, 7.5f + 2.0f * fwd), 3.0f, 1.0f);
            g_line(HX(5.0f, 2.0f), HY(5.0f, 2.0f), HX(9.0f + 5.0f * (1.0f - back), 6.0f + 3.0f * fwd), HY(9.0f + 5.0f * (1.0f - back), 6.0f + 3.0f * fwd), 2.2f, 1.0f);
        } else {
            g_line(bx - f * 9.0f, gy - 1.6f, bx + f * 0.5f, gy - 1.6f, 3.0f, 1.0f);            /* a long foot flat on the ground */
            g_line(HX(6.0f, 2.0f), HY(6.0f, 2.0f), bx + f * (7.5f + 20.0f * maxf(cr.tilt, 0.0f)), cr.tilt > 0.05f ? HY(9.0f, 5.0f) : gy - 1.2f, 2.2f, 1.0f);
        }
        g_disc(HX(-5.0f, 0.5f), HY(-5.0f, 0.5f), 7.4f, 1.0f);                                  /* haunch */
        g_line(HX(-3.0f, -0.5f), HY(-3.0f, -0.5f), HX(6.0f, -1.5f), HY(6.0f, -1.5f), 11.0f, 1.0f);   /* barrel */
        g_disc(HX(-12.5f, -3.0f), HY(-12.5f, -3.0f), 2.7f, 1.0f);                              /* scut */
        g_line(HX(7.0f, -3.5f), HY(7.0f, -3.5f), HX(hdx - 1.0f, hdy + 1.0f), HY(hdx - 1.0f, hdy + 1.0f), 6.0f, 1.0f);   /* neck */
        g_disc(HX(hdx, hdy), HY(hdx, hdy), 4.7f, 1.0f);
        g_disc(HX(hdx + 3.4f, hdy + 1.6f), HY(hdx + 3.4f, hdy + 1.6f), 2.7f, 1.0f);            /* muzzle */
        /* the ears: laid back in the air, up at a sound, and one of them twitches when nothing is happening */
        ea = 0.33f + 0.1f * air - 0.1f * ears - 0.05f * cr.head * 0.0f;
        for (i = 0; i < 2; i++) {
            f32 an = ea + (f32)i * 0.045f - (i ? tw * 0.05f : 0.0f) + 0.01f * sin_turns(t * 0.21f + (f32)i), L = 15.0f - (f32)i * 1.5f;
            f32 rx = hdx - 1.5f + (f32)i * 1.6f, ry = hdy - 3.2f, mx = rx + cos_turns(an) * L * 0.55f, my = ry - sin_turns(an) * L * 0.55f, tx = rx + cos_turns(an + 0.02f) * L, ty = ry - sin_turns(an + 0.02f) * L;
            g_line(HX(rx, ry), HY(rx, ry), HX(mx, my), HY(mx, my), 3.0f, 1.0f);
            g_beam(HX(mx, my), HY(mx, my), HX(tx, ty), HY(tx, ty), 3.0f, 1.2f, 1.0f, 1.0f, 0.0f);
        }
        g_mode(G_PAINT);
        g_disc(HX(hdx + 1.2f, hdy - 1.0f), HY(hdx + 1.2f, hdy - 1.0f), 1.1f, 0.0f);            /* an eye */
        g_arc(HX(-5.0f, 0.5f), HY(-5.0f, 0.5f), 5.2f, f > 0.0f ? 0.62f : 0.68f, f > 0.0f ? 0.82f : 0.88f, 1.0f, 0.0f);   /* the line of the thigh */
        g_mode(G_MAX);
#undef HX
#undef HY
    } else {                                     /* the wyrm: a line with opinions */
        f32 xy[2 * 20], hx, hy, k = cr.gait, lift = 9.0f * cr.rear, fl = maxf(0.0f, sin_turns(t * 0.9f)) * (0.3f + 0.7f * cr.rear) + ears;
        for (i = 0; i < 20; i++) {
            f32 u = (f32)i / 19.0f;
            xy[2 * i] = x + f * (-22.0f + 40.0f * u - 3.0f * cr.rear * u * u);
            xy[2 * i + 1] = gy - 6.5f - 5.0f * cr.amp * sin_turns(u * 1.6f - k * 2.0f) * (0.4f + 0.6f * u) * (1.0f - 0.5f * cr.rear * u) - lift * u * u * u;
        }
        g_beam(xy[0] - f * 7.0f, gy - 3.0f, xy[0], xy[1], 1.0f, 3.4f, 1.0f, 1.0f, 0.0f);       /* the tail comes to a point */
        g_poly(xy, 20, 0, 3.4f, 1.0f);
        hx = xy[38]; hy = xy[39];
        leaf(hx - f * 2.0f, hy, f, -0.12f - 0.2f * cr.rear, 10.0f, 1.0f);
        g_line(hx + f * 8.0f, hy - 1.0f - 2.0f * cr.rear, hx + f * (10.0f + 7.0f * sat(fl)), hy - 3.0f - 2.0f * cr.rear, 1.0f, 1.0f);       /* the tongue */
        g_line(hx + f * 8.0f, hy - 1.0f - 2.0f * cr.rear, hx + f * (10.0f + 7.0f * sat(fl)), hy + 1.5f - 2.0f * cr.rear, 1.0f, 1.0f);
        for (i = 4; i < 16; i += 4)              /* and a few spines */
            g_line(xy[2 * i], xy[2 * i + 1] - 1.5f, xy[2 * i] - f * 2.0f, xy[2 * i + 1] - 6.5f, 1.2f, 0.9f);
        g_mode(G_PAINT);
        g_disc(hx + f * 3.0f, hy - 0.5f - 0.6f * cr.rear, 0.9f, 0.0f);
        g_mode(G_MAX);
    }
}

static SMALL void bard_draw(const Vis *vis)
{
    f32 t = vis->t, level = sat(vis->level * 3.0f);
    f32 pulse = 0.5f + 0.5f * sin_turns(t * 0.17f);
    f32 x, y, a;
    int i;
    /* A small illuminated manuscript: open book, harp and a listening moon. */
    g_dim(1.0f - 0.22f * vis->k[3]);
    g_line(12.0f, 207.0f, 228.0f, 207.0f, 1.5f, 0.75f);
    g_line(18.0f, 211.0f, 222.0f, 211.0f, 1.0f, 0.45f);
    /* Open book leaves. */
    {
        f32 p[12] = {18,72, 112,82, 120,188, 112,178, 18,168, 18,72};
        g_fill(p, 6, 0.22f);
        p[0]=222; p[1]=72; p[2]=128; p[3]=82; p[4]=120; p[5]=188;
        p[6]=128; p[7]=178; p[8]=222; p[9]=168; p[10]=222; p[11]=72;
        g_fill(p, 6, 0.22f);
    }
    g_line(120.0f, 82.0f, 120.0f, 190.0f, 2.0f, 0.85f);
    for (i=0;i<5;i++) {
        y=102.0f+(f32)i*13.0f;
        g_line(29.0f,y,107.0f,y+5.0f,1.0f,0.48f);
        g_line(133.0f,y+5.0f,211.0f,y,1.0f,0.48f);
    }
    /* Harp silhouette rising from the page. */
    g_line(63.0f,164.0f,82.0f,57.0f,3.0f,0.95f);
    g_line(82.0f,57.0f,104.0f,163.0f,2.0f,0.85f);
    g_arc(82.0f,112.0f,57.0f,0.72f,0.98f,2.0f,0.8f);
    for(i=0;i<7;i++) {
        x=70.0f+(f32)i*4.0f;
        g_line(x,91.0f+(f32)i*1.7f, x+((f32)i-3.0f)*2.0f,158.0f,1.0f,0.65f+0.25f*level);
    }
    /* A red-letter initial and a little moon above the book. */
    g_ring(47.0f,45.0f,18.0f+3.0f*level,2.0f,0.9f);
    g_disc(47.0f,45.0f,9.0f,0.9f);
    g_mode(G_PAINT);
    g_disc(190.0f,47.0f,15.0f,0.0f);
    g_mode(G_MAX);
    g_disc(184.0f,43.0f,14.0f,0.85f);
    for(i=0;i<6;i++) {
        a=(f32)i/6.0f+t*0.025f;
        x=120.0f+83.0f*cos_turns(a);
        y=55.0f+25.0f*sin_turns(a);
        g_disc(x,y,1.2f+2.0f*level*(0.5f+0.5f*sin_turns(a+t)),0.75f);
    }
    g_line(20.0f,222.0f,220.0f,222.0f,1.0f,0.4f);
    g_dim(1.0f);
}

const InstDef inst_bard = {
    "BARD",
    {240, 198, 116},
    {"DRONE", "COURSE", "BITE", "AGE"},
    {"LUTE", "HARP", "PSALTERY", "GURDY", "REBEC", "SHAWM", "BAGPIPE", "ORGAN"},
    {{30, 35, 50, 10}, 0, {2, 55, 100, 46}, {0, 55, 0, 0}, {10, 4, 34, 50}, {0, 3, 1, 60}, {0, 0, 0}},
    0.3f,
    bard_block, bard_note, bard_render, bard_post, bard_draw,
};
