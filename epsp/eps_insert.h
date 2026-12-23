// eps_insert: the insert effects of a track (TRACK MODE S2, INSERT 1 / INSERT 2; Peter 2026-12-23).
//   D50 CHORUS 1 .. D50 DIMENSION  the D-50's chorus unit, all eight panel types (d5_effects.h)
//   JUNO I / II / I+II             the Juno-60 chorus board (juno_fx.h, as juno~ plays it)
//   P800 CHORUS 1 / 2, FLANGER     the Poly-800 II digital delay with its delay presets (poly800~)
//   P800 PHASER                    a phaser in the same style: the DDL's triangle LFO and rate law
//                                  over six allpass stages (the Poly-800 has none)
//   VARIMU / BUTTERCOMP2           the compressors of Airwindows (MIT, eps_airwin): a vari-mu
//                                  leveller and the bipolar ButterComp2 (Peter 2026-12-23)
//   OPTO LEVELER                   an opto leveller in the manner of the LA-2A (eps_opto)
// VARIMU, BUTTERCOMP2 and OPTO LEVELER are the dynamics: a track runs them after the modulations. Type 16 was
// COMP (Signalsmith Basics), gone on Peter's word (2026-12-23): sessions read it as OFF.
// Every type has up to four parameters 0..127, set to its preset when the type is chosen; the
// P800 types carry RESONANCE (the feedback of the line, beyond the original's 70 %).
// An InsertFx works on one stereo pair (a track has four: the EPS buses); the chorus units are
// mono in, stereo out, as the originals: the pair's dry stays stereo, the wet is added.
#pragma once
#include <memory>
#include <string>

namespace eps {

enum InsType {
    kInsOff = 0,
    kInsD50 = 1,        // 1..8: the D-50's panel types
    kInsJuno = 9,       // 9..11: I, II, I+II
    kInsP800 = 12,      // 12 CHORUS 1, 13 CHORUS 2, 14 FLANGER, 15 PHASER
    kInsRetired = 16,   // (was COMP: read as OFF, stepped over)
    kInsVariMu = 17,
    kInsButter = 18,
    kInsOpto = 19,
    kInsCount = 20
};

struct InsertDef {
    const char *name;           // as the display shows it (<= 12 characters)
    const char *param[4];       // "" unused
    int preset[4];              // the values the type starts with
};
const InsertDef &insertDef(int type);
inline bool insertDynamics(int type) { return type >= kInsVariMu && type < kInsCount; }
// the type d steps on (over the retired one); a retired or unknown type: OFF
int insertStep(int type, int d);
inline int insertValid(int type) { return type < 0 || type >= kInsCount || type == kInsRetired ? kInsOff : type; }
// a parameter in its unit ("1.8 HZ", "-20 DB", "4.0:1" ...)
std::string insertText(int type, int param, int value);

class InsertFx {
public:
    InsertFx(float sampleRate, int maxBlock);
    ~InsertFx();
    InsertFx(const InsertFx &) = delete;
    InsertFx &operator=(const InsertFx &) = delete;
    // the audio thread, every block: the type (a change starts it fresh), the parameters and
    // MIX 0..127: the effect's share (127 the effect as it is, 0 the dry signal; Shift + the
    // INSERT encoder, Peter 2026-12-23), glides over a block
    void set(int type, const int p[4], int mix = 127);
    void process(float *l, float *r, int n);   // in place
    void reset();
private:
    void run(float *l, float *r, int n);   // the effect alone, 100 %
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace eps
