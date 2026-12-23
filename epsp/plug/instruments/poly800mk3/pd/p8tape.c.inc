/* p8tape: the Poly-800 II tape interface as audio, see p8tape.h. */
#include "p8tape.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define T1_MS 0.3234f                 /* a 1: one half wave */
#define T0_MS 0.6916f                 /* a 0 */
#define TMID_MS 0.5075f               /* between the two */
#define TMIN_MS 0.12f                 /* shorter: a glitch, not a half wave */
#define TMAX_MS 2.0f                  /* longer: no signal, start over */
#define LEAD0 4097                    /* half waves of 0 before, */
#define SYNC_FF 639                   /* bytes FF before the data, */
#define TAIL_FF 320                   /* after it, */
#define TAIL0 3548                    /* half waves of 0 at the end */

void p8tape_dec_init(p8tape_dec *d, float sr)
{
    memset(d, 0, sizeof *d);
    d->sr = sr > 1000.f ? sr : 44100.f;
}

static void dec_byte(p8tape_dec *d, int b)
{
    d->bytes++;
    switch (d->phase) {
    case 0: if (b == 0x42) d->phase = 1; break;
    case 1: d->phase = b == 0x0C ? 2 : b == 0x42 ? 1 : 0; d->n = 0; d->sum = 0; break;
    case 2:
        d->ram[d->n++] = (unsigned char)b;
        d->sum += (unsigned)b;
        if (d->n == P8TAPE_RAM) d->phase = 3;
        break;
    case 3:
        if ((d->sum & 0xFFu) == (unsigned)b) d->ok = 1; else d->bad = 1;
        d->phase = 4;
        break;
    default: break;
    }
}

static void dec_bit(p8tape_dec *d, int bit)
{
    if (d->state == 0) {                      /* idle: a 0 starts a byte */
        if (!bit) { d->state = 1; d->byte = 0; d->nbits = 0; }
        return;
    }
    if (d->state <= 8) {
        d->byte |= bit << d->nbits++;
        d->state++;
        if (d->state == 9) dec_byte(d, d->byte);
        return;
    }
    d->state = 0;                             /* the stop bit (a 0 here: out of step, idle again) */
}

int p8tape_dec_feed(p8tape_dec *d, const float *x, int n)
{
    const float ms = 1000.f / d->sr;
    int done = 0;
    for (int i = 0; i < n; i++) {
        const float v = x[i], a = fabsf(v);
        d->peak = a > d->peak ? a : d->peak * 0.99995f;
        d->thr = d->peak * 0.25f;
        if (d->thr < 0.004f) d->thr = 0.004f;
        d->since++;
        const int s = v > d->thr ? 1 : v < -d->thr ? -1 : 0;
        if (!s || s == d->pol) continue;
        if (d->pol) {
            const float t = (float)d->since * ms;
            if (t >= TMIN_MS) {
                if (t > TMAX_MS) d->state = 0;
                else {
                    const int was = d->ok;
                    dec_bit(d, t < TMID_MS);
                    if (d->ok && !was) done = 1;
                }
                d->since = 0;
                d->pol = s;
            }
            continue;
        }
        d->pol = s;
        d->since = 0;
    }
    return done;
}

/* ---- writing */
typedef struct { float *out; long n; double t, step1, step0; int level; } t_enc;

static void enc_half(t_enc *e, int bit)
{
    const double end = e->t + (bit ? e->step1 : e->step0);
    const long a = (long)floor(e->t + 0.5), b = (long)floor(end + 0.5);
    for (long k = a; k < b; k++) if (e->out) e->out[k] = e->level ? 0.5f : -0.5f;
    e->t = end;
    e->n = b;
    e->level = !e->level;
}

static void enc_byte(t_enc *e, int b)
{
    enc_half(e, 0);
    for (int k = 0; k < 8; k++) enc_half(e, (b >> k) & 1);
    enc_half(e, 1);
    enc_half(e, 1);
}

long p8tape_encode(const unsigned char ram[P8TAPE_RAM], float sr, float *out)
{
    t_enc e = {out, 0, 0.0, (double)sr * (double)T1_MS / 1000.0, (double)sr * (double)T0_MS / 1000.0, 1};
    unsigned sum = 0;
    for (int k = 0; k < LEAD0; k++) enc_half(&e, 0);
    for (int k = 0; k < SYNC_FF; k++) enc_byte(&e, 0xFF);
    enc_byte(&e, 0x42);
    enc_byte(&e, 0x0C);
    for (int k = 0; k < P8TAPE_RAM; k++) { enc_byte(&e, ram[k]); sum += ram[k]; }
    enc_byte(&e, (int)(sum & 0xFFu));
    for (int k = 0; k < TAIL_FF; k++) enc_byte(&e, 0xFF);
    for (int k = 0; k < TAIL0; k++) enc_half(&e, 0);
    return e.n;
}

/* ---- WAV files */
static unsigned rd16(const unsigned char *p) { return p[0] | (unsigned)p[1] << 8; }
static unsigned long rd32(const unsigned char *p) { return rd16(p) | (unsigned long)rd16(p + 2) << 16; }

int p8tape_read_wav(const char *path, unsigned char ram[P8TAPE_RAM])
{
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    unsigned char h[12], c[8];
    int ch = 0, bits = 0, fmt = 0, ok = 0;
    float sr = 0.f;
    if (fread(h, 1, 12, f) != 12 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) { fclose(f); return 0; }
    while (fread(c, 1, 8, f) == 8) {
        const unsigned long len = rd32(c + 4);
        if (!memcmp(c, "fmt ", 4)) {
            unsigned char b[40] = {0};
            const size_t m = len < sizeof b ? len : sizeof b;
            if (fread(b, 1, m, f) != m) break;
            if (len > m) fseek(f, (long)(len - m), SEEK_CUR);
            fmt = (int)rd16(b);
            ch = (int)rd16(b + 2);
            sr = (float)rd32(b + 4);
            bits = (int)rd16(b + 14);
            if (fmt == 0xFFFE && len >= 26) fmt = (int)rd16(b + 24);   /* extensible: its sub format */
        } else if (!memcmp(c, "data", 4) && ch > 0 && (fmt == 1 || fmt == 3)) {
            const int bps = bits / 8, frame = bps * ch;
            if (bps < 1 || bps > 4 || (fmt == 3 && bps != 4)) break;
            p8tape_dec d;
            p8tape_dec_init(&d, sr);
            unsigned char buf[4096];
            float x[1024];
            unsigned long left = len;
            while (left >= (unsigned long)frame && !d.ok) {
                size_t want = sizeof buf / (size_t)frame * (size_t)frame;
                if (want > left) want = left / (size_t)frame * (size_t)frame;
                const size_t got = fread(buf, 1, want, f);
                if (got < (size_t)frame) break;
                const int nf = (int)(got / (size_t)frame);
                for (int i = 0; i < nf; i++) {
                    const unsigned char *p = buf + (size_t)i * (size_t)frame;
                    float v;
                    if (fmt == 3) { float g; memcpy(&g, p, 4); v = g; }
                    else if (bps == 1) v = ((float)p[0] - 128.f) / 128.f;
                    else if (bps == 2) v = (float)(short)rd16(p) / 32768.f;
                    else if (bps == 3) v = (float)((int32_t)((uint32_t)(rd16(p) | (unsigned long)p[2] << 16) << 8) >> 8) / 8388608.f;
                    else v = (float)(int32_t)(uint32_t)rd32(p) / 2147483648.f;
                    x[i] = v;
                }
                p8tape_dec_feed(&d, x, nf);
                left -= got;
            }
            if (d.ok) { memcpy(ram, d.ram, P8TAPE_RAM); ok = 1; }
            break;
        } else fseek(f, (long)(len + (len & 1)), SEEK_CUR);
    }
    fclose(f);
    return ok;
}

static void wr16(FILE *f, unsigned v) { fputc((int)(v & 255), f); fputc((int)(v >> 8 & 255), f); }
static void wr32(FILE *f, unsigned long v) { wr16(f, (unsigned)(v & 0xFFFF)); wr16(f, (unsigned)(v >> 16)); }

int p8tape_write_wav(const char *path, const unsigned char ram[P8TAPE_RAM])
{
    const float sr = 44100.f;
    const long n = p8tape_encode(ram, sr, 0);
    float *x = (float *)malloc((size_t)n * sizeof *x);
    if (!x) return 0;
    p8tape_encode(ram, sr, x);
    FILE *f = fopen(path, "wb");
    if (!f) { free(x); return 0; }
    fwrite("RIFF", 1, 4, f); wr32(f, 36ul + (unsigned long)n * 2ul); fwrite("WAVEfmt ", 1, 8, f);
    wr32(f, 16); wr16(f, 1); wr16(f, 1); wr32(f, 44100); wr32(f, 88200); wr16(f, 2); wr16(f, 16);
    fwrite("data", 1, 4, f); wr32(f, (unsigned long)n * 2ul);
    for (long k = 0; k < n; k++) wr16(f, (unsigned)(short)lrintf(x[k] * 32767.f) & 0xFFFFu);
    free(x);
    return fclose(f) == 0;
}
