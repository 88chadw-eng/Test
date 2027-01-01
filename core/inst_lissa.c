/* h1 - LISSA: a standalone pair of coupled oscillators, folded through an LPG-like gate. */
#include "internal.h"
#include "dsp.h"

static struct { f32 ra, rb, cross, weight; } L;

static void lissa_block(const Blk *b)
{
    L.ra = 0.5f + 3.5f * b->k[0];
    L.rb = 1.0f + 5.0f * b->k[0];
    L.cross = 0.02f + 1.55f * b->k[1] * b->k[1];
    L.weight = 0.2f + 0.6f * b->k[2];
}
static void lissa_note(Voice *v, const Blk *b)
{
    (void)b;
    if (v->env < 0.001f) {
        v->ph[0] = v->ph[1] = v->ph[2] = 0.0f;
        v->s[4] = 1.0f;
        v->s[5] = v->s[6] = v->s[7] = 0.0f;
    }
}
static void lissa_render(Voice *v, const Blk *b, f32 *out, int n)
{
    f32 f = mtof(v->pitch + b->bend);
    f32 d0 = minf(f * b->isr, 0.42f), d1 = minf(f * L.ra * b->isr, 0.42f), d2 = minf(f * L.rb * b->isr, 0.42f);
    f32 p0=v->ph[0], p1=v->ph[1], p2=v->ph[2];
    f32 fold=1.0f+6.0f*b->k[2], fuzz=b->k[2], tail=b->k[3];
    f32 amp=v->s[4], lp=v->s[5], lp2=v->s[6], fb=v->s[7], gate=v->env;
    f32 cutoff=180.0f+11200.0f*(gate * sqrtfx(gate))*(0.10f+0.90f*tail);
    f32 alpha=onepole_k(1.0f/(H1_TAU*cutoff),b->sr);
    f32 aa=onepole_k(1.0f/(H1_TAU*(8.0f+75.0f*tail)),b->sr);
    int i;
    if (v->env < 0.001f && amp == 0.0f) amp=1.0f;
    for(i=0;i<n;i++) {
        f32 a0=tsin(p0+L.cross*tsin(p1));
        f32 a1=tsin(p1+L.cross*0.72f*tsin(p2));
        f32 x=0.5f*(a0+a1)*fold;
        x=x>1.0f?2.0f-x:(x < -1.0f?-2.0f-x:x);
        x=clampf(x,-1.0f,1.0f);
        x=softclip((x+fb*(0.12f+0.78f*fuzz)*fuzz)*(1.0f+2.8f*fuzz));
        fb=x;
        amp+=aa*(gate-amp);
        lp+=alpha*(x-lp); lp2+=alpha*(lp-lp2);
        out[i]=lp2*amp*(0.65f+0.35f*L.weight);
        p0+=d0; if(p0>=1.0f)p0-=1.0f;
        p1+=d1; if(p1>=1.0f)p1-=1.0f;
        p2+=d2; if(p2>=1.0f)p2-=1.0f;
    }
    v->ph[0]=p0; v->ph[1]=p1; v->ph[2]=p2;
    v->s[4]=amp; v->s[5]=lp; v->s[6]=lp2; v->s[7]=fb;
}
static f32 lissa_phase;
static SMALL void lissa_draw(const Vis *vis)
{
    f32 path[48 * 2], t = vis->t, lev = vis->level;
    f32 phase, spread, twist, pulse;
    int i;
    if (vis->fresh) lissa_phase = 0.0f;
    lissa_phase = fractf(lissa_phase + vis->dt * (0.035f + 0.18f * lev));
    phase = lissa_phase * 6.2831853f;
    spread = 38.0f + 15.0f * vis->k[0];
    twist = 1.0f + 3.0f * vis->k[1];
    pulse = 0.5f + 0.5f * sin_turns(t * (0.12f + 0.35f * vis->k[2]));

    /* Printed-paper field, registration marks and a bold modular instrument frame. */
    g_rect(18.0f, 39.0f, 204.0f, 162.0f, 0.94f);
    g_rect(18.0f, 39.0f, 204.0f, 5.0f, 0.24f);
    g_rect(18.0f, 196.0f, 204.0f, 5.0f, 0.24f);
    g_line(28.0f, 52.0f, 28.0f, 188.0f, 1.0f, 0.28f);
    g_line(212.0f, 52.0f, 212.0f, 188.0f, 1.0f, 0.28f);
    g_text(34.0f, 32.0f, "LISSA / PHASE STUDY", 8.0f, 1.0f, 0.95f, 0);
    g_text(34.0f, 214.0f, "CROSS MODULATION  -  01", 7.0f, 1.0f, 0.85f, 0);

    /* The two oscillator paths are drawn as interlocking printed ribbons. */
    for (i = 0; i < 48; i++) {
        f32 u = (f32)i / 47.0f;
        f32 a = u * 6.2831853f;
        path[i * 2] = 120.0f + spread * sin_turns(u);
        path[i * 2 + 1] = 120.0f + (spread * 0.72f) * sin_turns(twist * u + phase * 0.15915494f);
    }
    g_poly(path, 48, 0, 5.0f, 0.20f);
    g_poly(path, 48, 0, 2.2f, 0.86f);
    for (i = 0; i < 48; i++) {
        f32 u = (f32)i / 47.0f;
        path[i * 2] = 120.0f + (spread * 0.72f) * sin_turns(twist * u + 0.25f);
        path[i * 2 + 1] = 120.0f + spread * sin_turns(u + phase * 0.15915494f);
    }
    g_poly(path, 48, 0, 3.0f, 0.55f);

    /* A small signal lamp travels the outer orbit; the central patch socket breathes with LPG. */
    {
        f32 a = phase * 0.15915494f;
        f32 x = 120.0f + 70.0f * cos_turns(a);
        f32 y = 120.0f + 52.0f * sin_turns(a * 1.5f);
        g_ring(120.0f, 120.0f, 72.0f, 1.0f, 0.28f);
        g_disc(x, y, 4.0f + 2.0f * lev, 0.96f);
        g_disc(120.0f, 120.0f, 9.0f + 5.0f * pulse, 0.25f);
        g_ring(120.0f, 120.0f, 13.0f + 5.0f * pulse, 2.0f, 0.92f);
        g_disc(120.0f, 120.0f, 3.0f, 0.15f);
    }
    /* Patch points and tiny registration dots make it feel like a page from a field manual. */
    for (i = 0; i < 4; i++) {
        f32 x = 48.0f + (f32)i * 48.0f;
        g_ring(x, 180.0f, 5.0f, 1.5f, i == 2 ? 0.82f : 0.38f);
        g_disc(x, 180.0f, 1.8f, 0.16f);
    }
    g_line(48.0f, 169.0f, 192.0f, 169.0f, 1.0f, 0.24f);
}
const InstDef inst_lissa = {
    "LISSA", {112, 190, 206},
    {"RATIO","CROSS","FOLD","LPG"},
    {"LISSA"},
    {{35, 28, 8, 58}, 0, {0, 38, 58, 35}, {0, 55, 0, 0}, {0, 4, 0, 42}, {0, 3, 1, 60}, {0, 0, 0}},
    0.30f, lissa_block, lissa_note, lissa_render, 0, lissa_draw,
};
