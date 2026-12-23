/* cvmod.h - CV modulation routes for the plugins of epsp (juno~, poly800~), C and C++.
 *
 * The 8 CV inputs (the Bela Gem Multi's analog inputs, 0..1) reach a plugin as 8 signal
 * inlets; eps~'s MOD matrix tells it which input moves which target how far:
 *     cvmod clear
 *     cvmod <target> <cv 1-8> <amount -100..100> <bi 0|1>
 * Per block, cvmod_block() makes one buffer per target in use: the sum over its routes of
 * amount * (UNI: cv, BI: 2 cv - 1), times the target's scale (its unit at 100 %, e.g. octaves).
 * The inputs are smoothed lightly (one pole at about 2 kHz: steps of the converter go, audio-rate
 * modulation stays). Targets without a route get no buffer (null): nothing to compute.
 */
#ifndef CVMOD_H
#define CVMOD_H

#include <math.h>
#include <string.h>

#define CVMOD_INS 8
#define CVMOD_ROUTES 16
#define CVMOD_TARGETS 12

typedef struct { int cv, tgt; float amt; int bi; } cvmod_route_t;

typedef struct {
    cvmod_route_t r[CVMOD_ROUTES];
    int n;
    float lp[CVMOD_INS], k;           /* smoothing state, coefficient */
    float fs;
} cvmod_t;

static inline void cvmod_init(cvmod_t *m, float fs)
{
    memset(m, 0, sizeof *m);
    m->fs = fs > 0.0f ? fs : 44100.0f;
    m->k = 1.0f - expf(-2.0f * 3.14159265f * 2000.0f / m->fs);
}

static inline void cvmod_set_fs(cvmod_t *m, float fs)
{
    if (fs <= 0.0f) return;
    m->fs = fs;
    m->k = 1.0f - expf(-2.0f * 3.14159265f * 2000.0f / fs);
}

static inline void cvmod_clear(cvmod_t *m) { m->n = 0; }

/* a route; target by its index in names (ntargets of them); 0: done, -1: unknown target */
static inline int cvmod_add(cvmod_t *m, const char *target, int cv, float amount, int bi,
                            const char *const *names, int ntargets)
{
    int t = -1;
    for (int i = 0; i < ntargets; i++) if (!strcmp(names[i], target)) t = i;
    if (t < 0) return -1;
    if (m->n >= CVMOD_ROUTES || cv < 1 || cv > CVMOD_INS) return 0;
    m->r[m->n].cv = cv - 1;
    m->r[m->n].tgt = t;
    m->r[m->n].amt = (amount < -100.0f ? -100.0f : amount > 100.0f ? 100.0f : amount) / 100.0f;
    m->r[m->n].bi = bi != 0;
    m->n++;
    return 0;
}

/* in: the 8 inputs (may be null); out[t]: buffers of n (written for the targets in use);
 * use[t]: set to 1 for those, 0 for the others; scale[t]: the target's unit at 100 % */
static inline void cvmod_block(cvmod_t *m, const float *const *in, int n, float *const *out, int *use,
                               const float *scale, int ntargets)
{
    int needed[CVMOD_INS] = {0};
    for (int t = 0; t < ntargets; t++) use[t] = 0;
    for (int j = 0; j < m->n; j++) { needed[m->r[j].cv] = 1; use[m->r[j].tgt] = 1; }
    for (int t = 0; t < ntargets; t++) if (use[t]) memset(out[t], 0, sizeof(float) * (size_t)n);
    for (int c = 0; c < CVMOD_INS; c++) {
        if (!needed[c]) continue;
        float s = m->lp[c];
        const float *x = in[c];
        for (int i = 0; i < n; i++) {
            const float v = x ? x[i] : 0.0f;
            s += m->k * (v - s);
            for (int j = 0; j < m->n; j++) {
                const cvmod_route_t *r = &m->r[j];
                if (r->cv != c) continue;
                out[r->tgt][i] += r->amt * scale[r->tgt] * (r->bi ? 2.0f * s - 1.0f : s);
            }
        }
        if (!(s > -10.0f && s < 10.0f)) s = 0.0f;   /* no NaN (-ffast-math on the Bela) */
        m->lp[c] = s;
    }
}

#endif
