// eps_airwin: two compressors of Airwindows (Chris Johnson), ported for the inserts
// (eps_insert; Peter 2026-12-23: a leveller that catches peaks and colours, little CPU).
//   VariMu       "a more organic variation on Pressure": vari-mu, it grips harder the hotter the
//                input; A intensity, B speed, C output (dry/wet: the insert's MIX); C above 1
//                boosts after the plugin's output stage (the plugin only cuts; Peter 2026-12-23)
//   ButterComp2  four compressors per channel, bipolar and interleaved; its release slows while
//                the output is hot, it soaks up a little treble; A compress, B output (0.5 = unity)
// The algorithms as in airwindows/airwindows plugins/LinuxVST/src/{VariMu,ButterComp2}/*Proc.cpp
// (processReplacing), rewritten as classes; left out: the 32-bit float dither at the very end.
//
// MIT License, Copyright (c) 2018 Chris Johnson (airwindows):
// Permission is hereby granted, free of charge, to any person obtaining a copy of this software
// and associated documentation files (the "Software"), to deal in the Software without
// restriction, including without limitation the rights to use, copy, modify, merge, publish,
// distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the
// Software is furnished to do so, subject to the following conditions: The above copyright
// notice and this permission notice shall be included in all copies or substantial portions of
// the Software. THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A
// PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE
// LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
// OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
// DEALINGS IN THE SOFTWARE.
#pragma once

namespace eps {

class AwVariMu {
public:
    double A = 0.0, B = 0.5, C = 1.0;          // intensity, speed (0..1), output (0..2)
    void reset();
    void process(float *l, float *r, int n, double sampleRate);
private:
    double muVaryL = 1, muAttackL = 0, muNewSpeedL = 0, muSpeedAL = 10000, muSpeedBL = 10000;
    double muCoefficientAL = 1, muCoefficientBL = 1, previousL = 0;
    double muVaryR = 1, muAttackR = 0, muNewSpeedR = 0, muSpeedAR = 10000, muSpeedBR = 10000;
    double muCoefficientAR = 1, muCoefficientBR = 1, previousR = 0;
    bool flip = false;
    int noiseL = 0, noiseR = 850010;
};

class AwButterComp2 {
public:
    double A = 0.0, B = 0.5;                    // compress, output (0..1)
    void reset();
    void process(float *l, float *r, int n, double sampleRate);
private:
    double controlAposL = 1, controlAnegL = 1, controlBposL = 1, controlBnegL = 1;
    double targetposL = 1, targetnegL = 1, lastOutputL = 0;
    double controlAposR = 1, controlAnegR = 1, controlBposR = 1, controlBnegR = 1;
    double targetposR = 1, targetnegR = 1, lastOutputR = 0;
    bool flip = false;
    int noiseL = 0, noiseR = 850010;
};

}  // namespace eps
