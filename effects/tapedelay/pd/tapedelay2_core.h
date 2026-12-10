// TapeDelay2 by Chris Johnson (airwindows), MIT license (LICENSE-airwindows), from
// github.com/airwindows/airwindows plugins/LinuxVST/src/TapeDelay2 (b2b3533b): the processing of
// TapeDelay2Proc.cpp (float path) taken out of the VST class for tapedelay~; the only change: the dither
// takes ldexp(1, e) instead of pow(2, e) (the same value, cheaper on the Bela).
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdlib>

struct TapeDelay2Core {
    // the six controls of the plugin, 0..1: Time, Regen, Freq, Reso, Flutter, Dry/Wet
    float A = 1.0f, B = 0.0f, C = 0.5f, D = 0.0f, E = 0.0f, F = 1.0f;
    double sampleRate = 44100.0;

    double dL[88211], dR[88211];
    double prevSampleL = 0, delayL = 0, sweepL = 0, regenFilterL[9] = {}, outFilterL[9] = {}, lastRefL[10] = {};
    double prevSampleR = 0, delayR = 0, sweepR = 0, regenFilterR[9] = {}, outFilterR[9] = {}, lastRefR[10] = {};
    int cycle = 0;
    uint32_t fpdL = 1, fpdR = 1;

    TapeDelay2Core() { reset(); }
    void reset() {
        for (int x = 0; x < 88211; x++) { dL[x] = 0.0; dR[x] = 0.0; }
        prevSampleL = delayL = sweepL = 0.0;
        prevSampleR = delayR = sweepR = 0.0;
        for (int x = 0; x < 9; x++) {
            regenFilterL[x] = outFilterL[x] = 0.0;
            regenFilterR[x] = outFilterR[x] = 0.0;
        }
        for (int x = 0; x < 10; x++) { lastRefL[x] = 0.0; lastRefR[x] = 0.0; }
        cycle = 0;
        fpdL = 1; while (fpdL < 16386) fpdL = uint32_t(rand()) * 7919u + 16387u;
        fpdR = 1; while (fpdR < 16386) fpdR = uint32_t(rand()) * 7907u + 16391u;
    }
    // the delay of the tape loop at the current Time, in ms (Flutter and its wobble aside)
    double delayMs() const {
        double overallscale = sampleRate / 44100.0;
        int cycleEnd = int(std::floor(overallscale));
        if (cycleEnd < 1) cycleEnd = 1;
        if (cycleEnd > 4) cycleEnd = 4;
        const double baseSpeed = (std::pow(A, 4) * 25.0) + 1.0;
        return 1000.0 * (88200.0 / baseSpeed) * cycleEnd / sampleRate;
    }

    void process(const float* in1, const float* in2, float* out1, float* out2, int sampleFrames) {
        double overallscale = 1.0;
        overallscale /= 44100.0;
        overallscale *= sampleRate;

        int cycleEnd = int(std::floor(overallscale));
        if (cycleEnd < 1) cycleEnd = 1;
        if (cycleEnd > 4) cycleEnd = 4;
        if (cycle > cycleEnd - 1) cycle = cycleEnd - 1;

        double baseSpeed = (std::pow(A, 4) * 25.0) + 1.0;
        double feedback = std::pow(B, 2);

        regenFilterL[0] = regenFilterR[0] = ((std::pow(C, 3) * 0.4) + 0.0001);
        regenFilterL[1] = regenFilterR[1] = std::pow(D, 2) + 0.01;
        double K = std::tan(M_PI * regenFilterR[0]);
        double norm = 1.0 / (1.0 + K / regenFilterR[1] + K * K);
        regenFilterL[2] = regenFilterR[2] = K / regenFilterR[1] * norm;
        regenFilterL[4] = regenFilterR[4] = -regenFilterR[2];
        regenFilterL[5] = regenFilterR[5] = 2.0 * (K * K - 1.0) * norm;
        regenFilterL[6] = regenFilterR[6] = (1.0 - K / regenFilterR[1] + K * K) * norm;

        outFilterL[0] = outFilterR[0] = regenFilterR[0];
        outFilterL[1] = outFilterR[1] = regenFilterR[1] * 1.618033988749894848204586;
        K = std::tan(M_PI * outFilterR[0]);
        norm = 1.0 / (1.0 + K / outFilterR[1] + K * K);
        outFilterL[2] = outFilterR[2] = K / outFilterR[1] * norm;
        outFilterL[4] = outFilterR[4] = -outFilterR[2];
        outFilterL[5] = outFilterR[5] = 2.0 * (K * K - 1.0) * norm;
        outFilterL[6] = outFilterR[6] = (1.0 - K / outFilterR[1] + K * K) * norm;

        double vibSpeed = std::pow(E, 5) * baseSpeed * ((regenFilterR[0] * 0.09) + 0.025);
        double wet = F * 2.0;
        double dry = 2.0 - wet;
        if (wet > 1.0) wet = 1.0;
        if (wet < 0.0) wet = 0.0;
        if (dry > 1.0) dry = 1.0;
        if (dry < 0.0) dry = 0.0;
        // this echo makes 50% full dry AND full wet, not crossfaded

        while (--sampleFrames >= 0) {
            double inputSampleL = *in1;
            double inputSampleR = *in2;
            if (std::fabs(inputSampleL) < 1.18e-23) inputSampleL = fpdL * 1.18e-17;
            if (std::fabs(inputSampleR) < 1.18e-23) inputSampleR = fpdR * 1.18e-17;
            double drySampleL = inputSampleL;
            double drySampleR = inputSampleR;

            cycle++;
            if (cycle == cycleEnd) {
                double speedL = baseSpeed + (vibSpeed * (std::sin(sweepL) + 1.0));
                double speedR = baseSpeed + (vibSpeed * (std::sin(sweepR) + 1.0));
                sweepL += (0.05 * inputSampleL * inputSampleL); if (sweepL > 6.283185307179586) sweepL -= 6.283185307179586;
                sweepR += (0.05 * inputSampleR * inputSampleR); if (sweepR > 6.283185307179586) sweepR -= 6.283185307179586;

                int pos = int(std::floor(delayL));
                double newSample = inputSampleL + dL[pos] * feedback;
                double tempSample = (newSample * regenFilterL[2]) + regenFilterL[7];
                regenFilterL[7] = -(tempSample * regenFilterL[5]) + regenFilterL[8];
                regenFilterL[8] = (newSample * regenFilterL[4]) - (tempSample * regenFilterL[6]);
                newSample = tempSample;

                delayL -= speedL; if (delayL < 0) delayL += 88200.0;
                double increment = (newSample - prevSampleL) / speedL;
                dL[pos] = prevSampleL;
                while (pos != int(std::floor(delayL))) {
                    dL[pos] = prevSampleL;
                    prevSampleL += increment;
                    pos--; if (pos < 0) pos += 88200;
                }
                prevSampleL = newSample;
                pos = int(std::floor(delayL)); inputSampleL = dL[pos];
                tempSample = (inputSampleL * outFilterL[2]) + outFilterL[7];
                outFilterL[7] = -(tempSample * outFilterL[5]) + outFilterL[8];
                outFilterL[8] = (inputSampleL * outFilterL[4]) - (tempSample * outFilterL[6]);
                inputSampleL = tempSample;

                pos = int(std::floor(delayR));
                newSample = inputSampleR + dR[pos] * feedback;
                tempSample = (newSample * regenFilterR[2]) + regenFilterR[7];
                regenFilterR[7] = -(tempSample * regenFilterR[5]) + regenFilterR[8];
                regenFilterR[8] = (newSample * regenFilterR[4]) - (tempSample * regenFilterR[6]);
                newSample = tempSample;

                delayR -= speedR; if (delayR < 0) delayR += 88200.0;
                increment = (newSample - prevSampleR) / speedR;
                dR[pos] = prevSampleR;
                while (pos != int(std::floor(delayR))) {
                    dR[pos] = prevSampleR;
                    prevSampleR += increment;
                    pos--; if (pos < 0) pos += 88200;
                }
                prevSampleR = newSample;
                pos = int(std::floor(delayR)); inputSampleR = dR[pos];
                tempSample = (inputSampleR * outFilterR[2]) + outFilterR[7];
                outFilterR[7] = -(tempSample * outFilterR[5]) + outFilterR[8];
                outFilterR[8] = (inputSampleR * outFilterR[4]) - (tempSample * outFilterR[6]);
                inputSampleR = tempSample;

                if (cycleEnd == 4) {
                    lastRefL[0] = lastRefL[4]; lastRefL[2] = (lastRefL[0] + inputSampleL) / 2;
                    lastRefL[1] = (lastRefL[0] + lastRefL[2]) / 2; lastRefL[3] = (lastRefL[2] + inputSampleL) / 2;
                    lastRefL[4] = inputSampleL;
                    lastRefR[0] = lastRefR[4]; lastRefR[2] = (lastRefR[0] + inputSampleR) / 2;
                    lastRefR[1] = (lastRefR[0] + lastRefR[2]) / 2; lastRefR[3] = (lastRefR[2] + inputSampleR) / 2;
                    lastRefR[4] = inputSampleR;
                }
                if (cycleEnd == 3) {
                    lastRefL[0] = lastRefL[3]; lastRefL[2] = (lastRefL[0] + lastRefL[0] + inputSampleL) / 3;
                    lastRefL[1] = (lastRefL[0] + inputSampleL + inputSampleL) / 3; lastRefL[3] = inputSampleL;
                    lastRefR[0] = lastRefR[3]; lastRefR[2] = (lastRefR[0] + lastRefR[0] + inputSampleR) / 3;
                    lastRefR[1] = (lastRefR[0] + inputSampleR + inputSampleR) / 3; lastRefR[3] = inputSampleR;
                }
                if (cycleEnd == 2) {
                    lastRefL[0] = lastRefL[2]; lastRefL[1] = (lastRefL[0] + inputSampleL) / 2; lastRefL[2] = inputSampleL;
                    lastRefR[0] = lastRefR[2]; lastRefR[1] = (lastRefR[0] + inputSampleR) / 2; lastRefR[2] = inputSampleR;
                }
                if (cycleEnd == 1) { lastRefL[0] = inputSampleL; lastRefR[0] = inputSampleR; }
                cycle = 0;
                inputSampleL = lastRefL[cycle];
                inputSampleR = lastRefR[cycle];
            } else {
                inputSampleL = lastRefL[cycle];
                inputSampleR = lastRefR[cycle];
            }
            switch (cycleEnd) {
                case 4:
                    lastRefL[8] = inputSampleL; inputSampleL = (inputSampleL + lastRefL[7]) * 0.5; lastRefL[7] = lastRefL[8];
                    lastRefR[8] = inputSampleR; inputSampleR = (inputSampleR + lastRefR[7]) * 0.5; lastRefR[7] = lastRefR[8];
                    [[fallthrough]];
                case 3:
                    lastRefL[8] = inputSampleL; inputSampleL = (inputSampleL + lastRefL[6]) * 0.5; lastRefL[6] = lastRefL[8];
                    lastRefR[8] = inputSampleR; inputSampleR = (inputSampleR + lastRefR[6]) * 0.5; lastRefR[6] = lastRefR[8];
                    [[fallthrough]];
                case 2:
                    lastRefL[8] = inputSampleL; inputSampleL = (inputSampleL + lastRefL[5]) * 0.5; lastRefL[5] = lastRefL[8];
                    lastRefR[8] = inputSampleR; inputSampleR = (inputSampleR + lastRefR[5]) * 0.5; lastRefR[5] = lastRefR[8];
                    [[fallthrough]];
                case 1:
                    break;
            }

            if (wet < 1.0) { inputSampleL *= wet; inputSampleR *= wet; }
            if (dry < 1.0) { drySampleL *= dry; drySampleR *= dry; }
            inputSampleL += drySampleL; inputSampleR += drySampleR;

            // 32 bit stereo floating point dither
            int expon; std::frexp(float(inputSampleL), &expon);
            fpdL ^= fpdL << 13; fpdL ^= fpdL >> 17; fpdL ^= fpdL << 5;
            inputSampleL += ((double(fpdL) - uint32_t(0x7fffffff)) * 5.5e-36l * std::ldexp(1.0, expon + 62));
            std::frexp(float(inputSampleR), &expon);
            fpdR ^= fpdR << 13; fpdR ^= fpdR >> 17; fpdR ^= fpdR << 5;
            inputSampleR += ((double(fpdR) - uint32_t(0x7fffffff)) * 5.5e-36l * std::ldexp(1.0, expon + 62));

            *out1 = float(inputSampleL);
            *out2 = float(inputSampleR);
            in1++; in2++; out1++; out2++;
        }
    }
};
