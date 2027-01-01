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
    f32 dt=vis->dt, t=vis->t, lev=vis->level, a=t*(0.025f+0.07f*vis->k[2]);
    f32 x=120.0f+38.0f*cos_turns(a), y=120.0f+38.0f*sin_turns(a*1.37f);
    int i;
    if(vis->fresh) lissa_phase=0.0f;
    lissa_phase=fractf(lissa_phase+dt*(0.04f+0.2f*lev));
    g_arc(120.0f,120.0f,49.0f,a,a+0.48f,2.0f,0.65f);
    g_arc(120.0f,120.0f,31.0f,-a*0.73f,-a*0.73f+0.38f,1.5f,0.45f);
    /* A tiny two-winged resident rides the oscillator paths. */
    {
        f32 flap = 0.55f + 0.45f * sin_turns(t * (0.8f + 0.7f * vis->k[1]));
        f32 cx = 120.0f + 5.0f * sin_turns(a * 0.7f);
        f32 cy = 120.0f + 4.0f * cos_turns(a * 0.9f);
        g_ellipse(cx - 9.0f, cy - 2.0f, 10.0f, 5.0f + 5.0f * flap, 1.4f, 0.55f);
        g_ellipse(cx + 9.0f, cy - 2.0f, 10.0f, 5.0f + 5.0f * flap, 1.4f, 0.55f);
        g_ellipse(cx, cy + 1.0f, 3.0f, 10.0f, 0.0f, 0.95f);
        g_disc(cx - 1.0f, cy - 2.0f, 1.0f, 0.25f);
        g_disc(cx + 1.0f, cy - 2.0f, 1.0f, 0.25f);
        g_arc(cx - 2.0f, cy - 9.0f, 5.0f, 0.55f, 0.85f, 1.0f, 0.7f);
        g_arc(cx + 2.0f, cy - 9.0f, 5.0f, 0.15f, 0.45f, 1.0f, 0.7f);
    }
    g_glow(x,y,13.0f,0.18f+0.3f*lev);
    g_disc(x,y,6.0f+3.0f*lev,0.95f);
    g_disc(240.0f-x,240.0f-y,4.0f,0.7f);
    for(i=0;i<3;i++) {
        f32 r=17.0f+12.0f*(f32)i+5.0f*sin_turns(lissa_phase+(f32)i/3.0f);
        g_arc(120.0f,120.0f,r,a*0.4f+(f32)i*0.31f,a*0.4f+(f32)i*0.31f+0.24f,1.0f,0.22f+0.12f*lev);
    }
}
const InstDef inst_lissa = {
    "LISSA", {112, 190, 206},
    {"RATIO","CROSS","FOLD","LPG"},
    {"LISSA"},
    {{35, 28, 8, 58}, 0, {0, 38, 58, 35}, {0, 55, 0, 0}, {0, 4, 0, 42}, {0, 3, 1, 60}, {0, 0, 0}},
    0.30f, lissa_block, lissa_note, lissa_render, 0, lissa_draw,
};
