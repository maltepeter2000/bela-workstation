/* p8tape_test: the tape format (pd/p8tape.h). The factory dump (presets/poly800mk2-factory.syx)
 * written as a tape and read back: at 44.1 / 48 / 22.05 kHz, quiet (-34 dB), inverted, with
 * noise, through a WAV file. With an argument: a tape recording to read (its sum must hold). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "p8tape.h"

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static int factory(unsigned char ram[P8TAPE_RAM])
{
    FILE *f = fopen("pd/presets/poly800mk2-factory.syx", "rb");
    if (!f) return 0;
    unsigned char b[6000];
    const size_t n = fread(b, 1, sizeof b, f);
    fclose(f);
    if (n < 4 + 2 * P8TAPE_RAM) return 0;
    for (int k = 0; k < P8TAPE_RAM; k++) ram[k] = (unsigned char)(b[4 + 2 * k] | b[5 + 2 * k] << 4);
    return 1;
}

static int roundtrip(const unsigned char *ram, float sr, float gain, float noise)
{
    const long n = p8tape_encode(ram, sr, 0);
    float *x = malloc((size_t)n * sizeof *x);
    p8tape_encode(ram, sr, x);
    unsigned r = 1;
    for (long k = 0; k < n; k++) {
        r = r * 1664525u + 1013904223u;
        x[k] = x[k] * gain + noise * ((float)(r >> 8) / 8388608.f - 1.f);
    }
    p8tape_dec d;
    p8tape_dec_init(&d, sr);
    for (long k = 0; k < n; k += 256) p8tape_dec_feed(&d, x + k, (int)(n - k < 256 ? n - k : 256));
    free(x);
    return d.ok && !memcmp(d.ram, ram, P8TAPE_RAM);
}

int main(int argc, char **argv)
{
    unsigned char ram[P8TAPE_RAM], back[P8TAPE_RAM];
    CHECK(factory(ram), "no factory dump");
    const long n = p8tape_encode(ram, 44100.f, 0);
    CHECK(n > 44100 * 20 && n < 44100 * 30, "length %ld samples", n);
    CHECK(roundtrip(ram, 44100.f, 1.f, 0.f), "44.1 kHz");
    CHECK(roundtrip(ram, 48000.f, 1.f, 0.f), "48 kHz");
    CHECK(roundtrip(ram, 22050.f, 1.f, 0.f), "22.05 kHz");
    CHECK(roundtrip(ram, 44100.f, 0.04f, 0.f), "quiet");
    CHECK(roundtrip(ram, 44100.f, -1.f, 0.f), "inverted");
    CHECK(roundtrip(ram, 44100.f, 0.5f, 0.05f), "noise");
    CHECK(p8tape_write_wav("/tmp/p8tape_test.wav", ram), "write");
    memset(back, 0, sizeof back);
    CHECK(p8tape_read_wav("/tmp/p8tape_test.wav", back) && !memcmp(back, ram, P8TAPE_RAM), "WAV round trip");
    remove("/tmp/p8tape_test.wav");
    if (argc > 1) CHECK(p8tape_read_wav(argv[1], back), "%s: no good dump", argv[1]);
    printf(fails ? "p8tape_test: %d failed\n" : "p8tape_test: ok\n", fails);
    return fails ? 1 : 0;
}
