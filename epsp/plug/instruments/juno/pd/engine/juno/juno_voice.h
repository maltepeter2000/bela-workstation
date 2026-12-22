// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71

/*
  juno_voice.h -- one of the six voice cards

  DCO -> IR3109 low-pass -> amplifier, with one contour generator feeding the
  amplifier and, through an amount and a polarity switch, the filter.

  Six of these exist and they are identical; everything shared -- the LFO, the
  high-pass filter, the chorus -- sits above them in JunoEngine, exactly as it
  does in the instrument, where the HPF and chorus are single circuits after
  the voices are summed.

  A voice knows nothing about which note is playing where. It is handed a note
  and a gate, and the allocator above decides who gets what.
*/

#ifndef JUNO_VOICE_H
#define JUNO_VOICE_H

#include "juno_defs.h"
#include "juno_dsp.h"
#include "juno_dco.h"
#include "juno_filter.h"
#include "juno_env.h"

/* Settings shared by all six voices. Held once in the engine and passed in by
 * reference, so a panel change does not have to be written six times. */
struct JunoVoiceParams {
    /* DCO */
    float octave     = 0.0f;    /* range switch, in octaves relative to 8'  */
    bool  saw        = true;
    bool  pulse      = false;
    bool  subOn      = false;
    float subLevel   = 0.0f;
    float noise      = 0.0f;
    float pwm        = 0.0f;    /* panel amount                             */
    int   pwmMode    = 0;       /* 0 LFO, 1 manual, 2 contour               */
    float dcoLfo     = 0.0f;    /* LFO to pitch                             */
    float modLfo     = 0.0f;    /* juno~ addition: the modulation wheel, LFO
                                 * to pitch without the delay               */

    /* VCF */
    float cutoffOct  = 5.0f;    /* octaves above JUNO_CUTOFF_MIN_HZ         */
    float resonance  = 0.0f;
    float envAmount  = 0.0f;
    float envPolarity= 1.0f;    /* +1 or -1                                 */
    float lfoOct     = 0.0f;    /* LFO to cutoff, in octaves either side */
    float keyFollow  = 0.0f;

    /* ENV / VCA */

    /* Global pitch: master tune and the bender, in semitones. */
    float pitchSemis = 0.0f;
};

/* juno~ addition: CV modulation of one sample (the same for every voice): the pitch as a
 * ratio, cutoff in octaves, resonance and pulse width in their 0..1 range, the VCA as a gain */
struct JunoVoiceMod { float pitchMul = 1.0f, cutOct = 0.0f, res = 0.0f, pwm = 0.0f, vca = 1.0f; };

class JunoVoice
{
public:
    void init(float sampleRate, uint32_t seed)
    {
        osSr_ = sampleRate * (float) JUNO_OVERSAMPLE;
        dco_.init(osSr_, seed);
        vcf_.init(osSr_);
        /* Its own seed, so six voices do not hiss in lockstep. */
        hiss_.seed(seed ^ 0x9E3779B9u);
        env_.init(sampleRate);
        /*
         * The gate is a second contour rather than a setting on the first.
         * The instrument has one contour generator, and the VCA switch chooses
         * between it and a plain gate -- for the amplifier only. Folding the
         * gate into the contour, as this did, forced the sustain to full for
         * the filter as well, and a gate-mode patch with the sustain slider
         * anywhere below the top ran with its filter wide open: three and a
         * half octaves out on the probe, and four of the six worst patches in
         * the bank comparison were gate-mode ones. Roland's plugin puts the
         * filter's corner in the same place whichever way the switch is set.
         */
        amp_.init(sampleRate);
        amp_.setSustain(1.0f);
        amp_.setGateShape();
        note_   = JUNO_CENTER_NOTE;
        active_ = false;
        invOsSr_ = 1.0f / osSr_;
    }

    void reset()
    {
        vcf_.reset();
        env_.reset();
        amp_.reset();
        active_ = false;
        held_   = false;
    }

    /* --- Allocation ----------------------------------------------------- */
    /* juno~ addition: gain and cutoff offset from the key velocity. The
     * instrument has neither, so the defaults leave it as it was. */
    void noteOn(int note, const JunoVoiceParams& p, float velGain = 1.0f,
                float velOct = 0.0f)
    {
        velGain_ = velGain;
        velOct_  = velOct;
        note_   = note;
        active_ = true;
        held_   = true;
        updatePitch(p);
        env_.gateOn();
        if (gateMode_) amp_.gateOn();
    }

    /*
     * The unmodulated phase increment. Only the note, the master tune, the
     * bender and the range switch move it, and all four are events rather than
     * per-sample values -- so this is cached instead of being worked out again
     * every sample. Six calls into exp2f per sample was most of the difference
     * between the prototype's 59 % estimate and the 74 % the first version of
     * this engine actually cost.
     */
    void updatePitch(const JunoVoiceParams& p)
    {
        const float semis = (float) note_ + p.pitchSemis + p.octave * 12.0f;
        baseInc_ = junoNoteToHz(semis) * invOsSr_;
    }

    void noteOff()
    {
        held_ = false;
        env_.gateOff();
        if (gateMode_) amp_.gateOff();
    }

    bool isHeld() const   { return held_; }
    bool isActive() const { return active_; }
    int  note() const     { return note_; }

    /* How far through its life the voice is, for the stealing rule: a
     * releasing voice with a quiet contour is the cheapest one to take. */
    float claim() const   { return gateMode_ ? amp_.value() : env_.value(); }

    void setEnvTimeScale(float k) { env_.setTimeScale(k); }   /* juno~ addition */

    void setEnvelope(float a, float d, float s, float r)
    {
        env_.setAttack(a);
        env_.setDecay(d);
        env_.setSustain(s);
        env_.setRelease(r);
    }

    /*
     * Switching the source under a sounding note has to leave it sounding, so
     * the gate joins in wherever the key already is.
     */
    void setGateMode(bool on)
    {
        if (on == gateMode_) return;
        gateMode_ = on;
        if (on && active_) { if (held_) amp_.gateOn(); else amp_.gateOff(); }
    }

    /*
     * One output sample. lfo is the shared low-frequency oscillator, already
     * scaled by its delay envelope; contourToPwm is the same voice's contour
     * from the previous sample, which is what the Env position of the pulse
     * width mode selector uses.
     */
    /* juno~ change: adds its JUNO_OVERSAMPLE samples at the oversampled rate
     * into acc[] instead of returning the last of them. Upstream kept only the
     * last sample and ran the decimation filter afterwards on that one value,
     * held -- which is decimation without an anti-alias filter followed by a
     * low-pass on a held signal: aliasing as at 1x, and highs taken away. */
    using Mod = JunoVoiceMod;
    void process(const JunoVoiceParams& p, float lfo, float lfoRaw, float* acc, const Mod& m = Mod())
    {
        float e = env_.process();
        /* The filter always gets the contour; only the amplifier is switched. */
        float a = gateMode_ ? amp_.process() : e;

        if (env_.isIdle()) {
            active_ = false;
            return;
        }

        /* juno~ addition, Juno-106 model: the contour and the LFO are
         * computed by the CPU and reach the voice through sample-and-holds
         * that are rewritten once per D/A cycle (4.2 ms, service notes p. 8),
         * so they move in steps. The hold capacitors round the steps a
         * little. */
        if (cvStep_ > 0) {
            if (--cvCount_ <= 0) {
                cvCount_ = cvStep_;
                hE_ = e; hA_ = a; hLfo_ = lfo; hRaw_ = lfoRaw;
            }
            sE_ += cvSmooth_ * (hE_ - sE_);
            sA_ += cvSmooth_ * (hA_ - sA_);
            sLfo_ += cvSmooth_ * (hLfo_ - sLfo_);
            sRaw_ += cvSmooth_ * (hRaw_ - sRaw_);
            e = sE_; a = sA_; lfo = sLfo_; lfoRaw = sRaw_;
        }

        dco_.setIncrement(baseInc_ * calPitch_ * uniPitch_);   /* juno~: calPitch_, uniPitch_ */

        /* --- Pulse width ------------------------------------------------ */
        /* The mode selector decides what moves it: the LFO, nothing, or the
         * contour. The panel control is the depth in the first and last case
         * and the width itself in the middle one. */
        float pw;
        switch (p.pwmMode) {
            case 1:  /* manual */
                pw = JunoDco::widthOf(clampMod(p.pwm + m.pwm));
                break;
            case 2:  /* contour */
                pw = JunoDco::widthOf(clampMod(p.pwm * e + m.pwm));
                break;
            default: /* LFO -- centred, so the width sweeps both ways */
                pw = JunoDco::widthOf(clampMod(p.pwm * (0.5f + 0.5f * lfo) + m.pwm));
                break;
        }
        dco_.setPulseWidth(pw);
        dco_.setLevels(p.saw, p.pulse, p.subOn ? p.subLevel : 0.0f, p.noise);

        /* --- Cutoff ----------------------------------------------------- */
        /* Everything adds in octaves, which is how the control voltages add
         * in the instrument. Key follow is measured from C4. */
        float oct = p.cutoffOct
                  + p.envAmount * p.envPolarity * e * JUNO_CONTOUR_OCTAVES
                  + p.lfoOct * lfo
                  + p.keyFollow * ((float) note_ - (float) JUNO_CENTER_NOTE)
                                * (1.0f / 12.0f)
                  + velOct_ + calOct_    /* juno~: calOct_ */
                  + m.cutOct;            /* juno~: CV */

        vcf_.setCutoffOct(oct);
        vcf_.setResonance(m.res != 0.0f ? clampMod(p.resonance + m.res) * calRes_
                                        : p.resonance * calRes_);   /* juno~: calRes_, CV */

        /* --- Audio ------------------------------------------------------ */
        /* juno~ addition: the wheel's share, from the LFO before its delay. */
        const float pitchMul = ((p.dcoLfo > 0.0f || p.modLfo > 0.0f)
            ? junoExp2Fast((lfo * p.dcoLfo + lfoRaw * p.modLfo)
                           * (JUNO_LFO_DCO_SEMIS / 12.0f))
            : 1.0f) * m.pitchMul;                /* juno~: CV */

        /* The voice card has a noise floor of its own, and it matters: an
         * IR3109 turned up to self-oscillation sings on its own transistor
         * noise. A digital filter fed exactly zero stays at exactly zero
         * however high the resonance, so without this the eight patches of
         * bank 7 -- which the owner's manual describes as having "VCF self-
         * oscillation" for a sound source and which carry no waveform at all
         * -- are silent. It sits inside the loop, where the original's is.
         * Far too quiet to hear on a patch that has an oscillator. */
        const float gain = a * velGain_ * calGain_ * m.vca;   /* juno~: calGain_, CV */
        for (int os = 0; os < JUNO_OVERSAMPLE; ++os)
            acc[os] += gain * vcf_.process(dco_.process(pitchMul) * 0.4f
                                           + hiss_.white() * JUNO_VCF_NOISE_FLOOR);
    }

private:
    static float clampMod(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
    JunoDco    dco_;
    JunoFilter vcf_;
    JunoEnv    env_;
    JunoEnv    amp_;      /* the plain gate, when the VCA switch asks for it */
    JunoNoise  hiss_;          /* the card's own noise, inside the filter */

    int   note_    = JUNO_CENTER_NOTE;
    float baseInc_ = 0.0f;
    bool  active_  = false;
    float velGain_ = 1.0f;     /* juno~ addition */
public:
    /* juno~ additions. CV steps in samples (0 = continuous) and the rounding
     * of the hold capacitors as a one-pole coefficient. */
    void setCvStep(int samples, float smooth)
    {
        cvStep_ = samples; cvCount_ = 0; cvSmooth_ = smooth;
    }
    /* This voice card's own calibration: pitch as a ratio, cutoff in
     * octaves, resonance and level as factors. */
    void setCalibration(float pitch, float oct, float res, float gain)
    {
        calPitch_ = pitch; calOct_ = oct; calRes_ = res; calGain_ = gain;
    }
private:
    int   cvStep_ = 0, cvCount_ = 0;
    float cvSmooth_ = 1.0f;
    float hE_ = 0.0f, hA_ = 0.0f, hLfo_ = 0.0f, hRaw_ = 0.0f;
    float sE_ = 0.0f, sA_ = 0.0f, sLfo_ = 0.0f, sRaw_ = 0.0f;
    float calPitch_ = 1.0f, calOct_ = 0.0f, calRes_ = 1.0f, calGain_ = 1.0f;
    float uniPitch_ = 1.0f;   /* juno~ addition: the voice's detune in UNISON (1 = none) */
public:
    void setUnisonPitch(float mul) { uniPitch_ = mul; }
private:
    float velOct_  = 0.0f;
    bool  held_    = false;
    bool       gateMode_ = false;
    float osSr_    = (float) SAMPLING_RATE * JUNO_OVERSAMPLE;
    float invOsSr_ = 1.0f / ((float) SAMPLING_RATE * JUNO_OVERSAMPLE);
};

#endif /* JUNO_VOICE_H */
