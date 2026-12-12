// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71

/*
  juno.h -- Roland Juno-60, top level

  Assembles what the panel is divided into:

      JunoDco      the digitally clocked oscillator, one per voice
      JunoFilter   the IR3109 low-pass, one per voice
      JunoHpf      the switched high-pass -- one, after the sum
      JunoEnv      the contour generator, one per voice
      JunoLfo      the low-frequency oscillator -- one, for the instrument
      JunoVoice    a voice card
      JunoChorus   the two bucket-brigade lines

  The division of labour follows the instrument: what a Juno has six of lives
  in JunoVoice, and what it has one of lives here. That is not tidiness for its
  own sake -- the high-pass filter and the chorus really are single circuits
  after the voices are summed, and building them per voice would both cost six
  times as much and sound wrong.

  The public interface follows the rest of the family so the bridge and the
  host test see the shape of object they always have.
*/

#ifndef JUNO_H
#define JUNO_H

#include "juno_defs.h"
#include "juno_params.h"
#include "juno_presets.h"
#include "juno_voice.h"
#include "juno_fx.h"
#include "juno_arp.h"

class Juno
{
public:
    Juno();

    void setSampleRate(float sampleRate);

    /* Renders I2S_BUFFER_WORDS frames; argument order as in the rest of the
     * family: (r, l). */
    void process(int16_t* outputs_r, int16_t* outputs_l);
    void processFloat(float* out_l, float* out_r, int frames);

    /* --- MIDI ----------------------------------------------------------- */
    void noteOn(int32_t note, int32_t velocity);
    void noteOff(int32_t note);
    bool processMidiController(uint8_t cc, uint8_t value);
    void setPitchBend(int32_t bend14);      /* 0..16383, centre 8192 */

    /* juno~ additions. Velocity to level and to cutoff, each 0..1 and 0 as on
     * the instrument; the modulation wheel as on a Juno-106, 0..1. */
    void setVelocitySens(float level, float cutoff) { velLevel_ = level; velCutoff_ = cutoff; }
    void setModWheel(float w) { vp_.modLfo = w * w * 0.5f; }
    /* juno~ additions for the Juno-106 model: its high-pass, chorus, longer
     * contour and LFO delay, louder sub and noise; an LFO rate in Hz and the
     * VCA level as a gain, both overriding the panel when >= 0. */
    void setModel106(bool on);
    void setLfoRateHz(float hz) { lfo_.setRateHz(hz > 0.0f ? hz : 0.0f); }
    void setVcaGain(float g) { vcaGain_ = g; applyParameter(JUNO_VCA_LEVEL); }
    /* juno~ additions: spread between the six voice cards, 0..1 (0 = all
     * alike), and the hiss of the chorus lines, 0..1. */
    void setCalibration(float amount);
    void setChorusNoise(float amount) { chorus_.setNoise(amount); }
    void resetVoices();
    void stopVoices();
    /* juno~ addition, to find notes that go missing: what the voice assignment did since the
     * last look. retrig: a key already sounding again (its voice reused); stolenRel: a
     * releasing voice cut for a new key; stolenHeld: a voice taken from a key still held
     * (more than six keys); offMissed: a key released that no voice held. */
    struct Check { uint32_t ons = 0, offs = 0, retrig = 0, stolenRel = 0, stolenHeld = 0, offMissed = 0; };
    /* juno~ addition: how keys reach the voices. POLY 1 (as the Juno-106): in turn, a released
     * key rings on until its voice is needed, the one released longest ago goes first; POLY 2
     * (Juno-106): the voice released last is used again (the same key mostly on the same
     * voice), releases are cut; MONO: one voice, the last key; UNISON: all six on the last
     * key, spread by detune (0..1 = 0..+-25 cents). */
    enum Assign { kPoly1 = 0, kPoly2 = 1, kMono = 2, kUnison = 3 };
    /* juno~ addition: CV modulation for the next processFloat (per sample, or null): pitch
     * and cutoff in octaves, resonance and pulse width in their 0..1 range, the VCA as a gain
     * offset (1 + x) */
    enum { kCvPitch = 0, kCvCutoff, kCvRes, kCvPwm, kCvVca, kCvCount };
    const float* cvm_[kCvCount] = {};
    void setAssign(int mode);
    void setUnisonDetune(float amount);
    Check check_;
    int heldVoices() const;
    void resetControllers();

    void    setVolume(uint8_t value);       /* 0..127 -> the master */
    uint8_t getVolume() const;

    /* Master volume. An instrument setting rather than part of a patch, so it
     * lives in the second half of the parameter list -- see JUNO_PARAM_COUNT
     * in juno_params.h. */
    void  setMasterVolume(float v) { setParameter(JUNO_MASTER, v); }
    float masterVolume() const     { return master_; }

    /* --- Patches --------------------------------------------------------- */
    int32_t getProgramCount() const { return JUNO_NPROGRAMS; }
    int32_t getProgram() const      { return curProgram_; }
    void    setProgram(int32_t program);
    void    getProgramName(char* name) const;

    /* --- Parameters, each 0..1 ------------------------------------------- */
    /* Everything, patch parameters and instrument settings together. */
    int32_t getParameterCount() const { return JUNO_TOTAL_COUNT; }
    void    setParameter(int32_t index, float value);
    float   getParameter(int32_t index) const
    {
        return (index >= 0 && index < JUNO_TOTAL_COUNT) ? p_[index] : 0.0f;
    }
    void    getParameterName(int32_t index, char* text) const;
    void    getParameterDisplay(int32_t index, char* text) const;

    /* --- Diagnostics ----------------------------------------------------- */
    int activeVoices() const;

private:
    void applyParameter(int id);
    void applyAll();
    int  allocate(int note);
    void arpNoteOn(int note);
    void arpNoteOff(int note);

    JunoVoice       voice_[JUNO_VOICES];
    JunoVoiceParams vp_;
    JunoLfo         lfo_;
    JunoHpf         hpf_;
    JunoChorus      chorus_;
    JunoArp         arp_;

    /* Output stage, after the chorus. */
    JunoDCBlock  dcL_, dcR_;
    JunoBiquadLP dec_[4];      /* decimation, on the summed voices (juno~: elliptic, juno_decim.h) */
    JunoNoise    hiss_;

    float p_[JUNO_TOTAL_COUNT] = {};

    /* Cached values that are not simply a copy of a parameter. */
    float volume_    = 0.5f;   /* the patch's VCA level */
    float master_    = 1.0f;   /* the instrument's, not the patch's */
    float bendNorm_  = 0.0f;
    float bendRange_ = 2.0f;
    float tuneSemis_ = 0.0f;
    int   transpose_ = 0;
    bool  lfoAuto_   = true;
    float velLevel_  = 0.0f;   /* juno~ additions */
    bool  model106_  = false;
    float vcaGain_   = -1.0f;
    float subTrim_   = 1.0f;
    float noiseTrim_ = 1.0f;
    float velCutoff_ = 0.0f;
    bool  sustain_   = false;
    bool  arpOn_     = false;
    bool  hold_      = false;

    /* Which voice took which note, and in what order, for the stealing rule
     * and for round-robin assignment. */
    uint32_t stamp_ = 0;
    uint32_t taken_[JUNO_VOICES] = {};
    uint32_t released_[JUNO_VOICES] = {};   /* juno~: when each voice's key went up (stamp_) */
    int      assign_ = kPoly1;
    float    uniDetune_ = 0.0f;
    int      keys_[16] = {};                 /* MONO / UNISON: the keys held, the last on top */
    int      nkeys_ = 0;
    int      lastVel_ = 127;
    void     monoPlay(int note, int velocity, bool fresh);
    void     applyUnisonPitch();
    bool     pedalHeld_[JUNO_VOICES] = {};
    int      nextVoice_ = 0;

    float   samplerate_ = (float) SAMPLING_RATE;
    int32_t curProgram_ = 0;
};

#endif /* JUNO_H */
