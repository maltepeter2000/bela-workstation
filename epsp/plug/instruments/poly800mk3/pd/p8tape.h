/* p8tape: the Poly-800 II tape interface as audio (Peter 2026-12-23): programs in, out.
 *
 * The format (measured on a recording of a Poly-800 II bank, checked by its sum):
 *   every bit is one half wave of the square: 1 = 0.3234 ms, 0 = 0.6916 ms
 *   leader: about 2.8 s of 0 (4097 half waves), then 639 bytes FF
 *   a byte: start bit 0, eight data bits (lowest first), two stop bits 1
 *   data: 42 (KORG), 0C (POLY-800 II), the RAM (2688 bytes, as in the sysex dump), the 8-bit sum
 *   of the RAM; then 320 bytes FF and about 2.5 s of 0
 *
 *   p8tape_dec      reads it from audio, sample by sample (an input or a file): any rate from
 *                   22 kHz, any level from about -40 dBFS, either polarity
 *   p8tape_encode   writes it as audio (a mono square, level 0.5)
 */
#ifndef P8TAPE_H
#define P8TAPE_H

#ifdef __cplusplus
extern "C" {
#endif

#define P8TAPE_RAM 0xA80

typedef struct p8tape_dec {
    float sr, peak, thr;          /* rate, running peak, hysteresis threshold */
    int   pol;                    /* the half wave's sign: +1 / -1, 0 none yet */
    long  since;                  /* samples since the last crossing */
    int   state;                  /* 0 idle (waiting for a start bit), 1..8 data bits, 9 stop */
    int   byte, nbits;
    int   phase;                  /* 0 waiting for 42, 1 for 0C, 2 the RAM, 3 the sum, 4 done */
    int   n;                      /* RAM bytes so far */
    unsigned char ram[P8TAPE_RAM];
    unsigned sum;
    int   ok;                     /* 1: a whole dump with a good sum is in ram */
    int   bad;                    /* 1: a dump ended with a bad sum */
    long  bytes;                  /* bytes seen (to show that something arrives) */
} p8tape_dec;

void p8tape_dec_init(p8tape_dec *d, float sr);
/* feed samples; returns 1 when a good dump has just completed (then d->ram, d->ok) */
int  p8tape_dec_feed(p8tape_dec *d, const float *x, int n);

/* the samples of a tape of this RAM at rate sr: out may be 0 to ask for the length */
long p8tape_encode(const unsigned char ram[P8TAPE_RAM], float sr, float *out);

/* a mono 16-bit WAV (any rate, first channel of more): 1 and the RAM if it holds a good dump */
int  p8tape_read_wav(const char *path, unsigned char ram[P8TAPE_RAM]);
/* the RAM as a tape, 44.1 kHz mono 16-bit: 1 if written */
int  p8tape_write_wav(const char *path, const unsigned char ram[P8TAPE_RAM]);

#ifdef __cplusplus
}
#endif
#endif
