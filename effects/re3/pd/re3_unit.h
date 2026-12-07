// SPDX-License-Identifier: GPL-3.0-or-later
// re3_unit.h: the Roland RE-3 of Gearmulator (DigiSpace, third_party/gearmulator in effects/dep5: the 8097
// firmware on the mcs96 core, the MB87126 chip and the analog path shared with the DEP-5) without the plugin
// framework. It does what digiSpaceLib::Device does (ronaldo/digispace/digiSpaceLib/device.cpp): the firmware has
// no SysEx, so the mode is recalled with a program change and every knob is set by moving its pot, one knob at a
// time, each like a quick turn of the real one.
//
// The firmware's factory reset (about 40 s of emulated time) runs once; its battery RAM is kept as re3.nvram in the
// library folder, and later boots start from it.
//
// Not thread-safe: the Pd object calls it from one thread at a time (the worker, or Pd when the worker is idle).
#pragma once

#include "digiSpaceLib/board.h"
#include "digiSpaceLib/firmware.h"
#include "digiSpaceLib/patch.h"
#include "digiSpaceLib/rom.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

namespace re3 {

using digiSpaceLib::Board;
using digiSpaceLib::KnobCount;
using digiSpaceLib::Param;

constexpr int kParams = int(Param::Count);
constexpr int kMemories = int(digiSpaceLib::Rom::FactoryMemoryCount);

class Unit {
public:
    static std::unique_ptr<Unit> boot(const std::string& folder, float rate, std::string& err) {
        std::unique_ptr<Unit> u(new Unit());
        try {
            u->rom_ = std::make_unique<digiSpaceLib::Rom>(folder);
        } catch (const std::exception& e) {
            err = e.what();
            return nullptr;
        }
        if (!u->rom_->isDigiSpace()) { err = "not an RE-3 firmware image"; return nullptr; }
        const std::string nv = (folder.empty() || folder.back() == '/' ? folder : folder + "/") + "re3.nvram";
        Board::BatteryRam ram{};
        bool cached = false;
        if (FILE* f = std::fopen(nv.c_str(), "rb")) {
            cached = std::fread(ram.data(), 1, ram.size(), f) == ram.size();
            std::fclose(f);
        }
        if (cached && u->start(&ram, rate)) return u;
        // no cache, or it did not boot into a mode: the firmware's own factory reset, then keep its RAM
        u.reset(new Unit());
        u->rom_ = std::make_unique<digiSpaceLib::Rom>(folder);
        if (!u->start(nullptr, rate)) { err = "RE-3 factory reset failed"; return nullptr; }
        if (FILE* f = std::fopen(nv.c_str(), "wb")) {   // a read-only folder: the reset runs again next time
            std::fwrite(u->resetRam_.data(), 1, u->resetRam_.size(), f);
            std::fclose(f);
        }
        return u;
    }

    void setRate(float rate) {
        if (rate > 0 && rate != rate_) {
            rate_ = rate;
            board_->setHostRate(uint32_t(rate + 0.5f));
        }
    }
    int get(int p) const { return p >= 0 && p < kParams ? patch_[Param(p)] : 0; }
    void set(int p, int v) {
        if (p >= 0 && p < kParams && patch_.set(Param(p), v) && Param(p) >= Param::InputLevel) analogDirty_ = true;
    }
    // Factory memory k (0..24: mode k / 5, memory k % 5 + 1), as its mode and knob positions. The analog settings stay.
    bool recall(int k) {
        const auto m = rom_->factoryMemory(size_t(k));
        if (!m) return false;
        for (int p = 0; p < int(Param::InputLevel); ++p) patch_.set(Param(p), (*m)[Param(p)]);
        return true;
    }
    void clear() { board_->clearDram(); }

    void process(const float* inL, const float* inR, float* outL, float* outR, int n) {
        if (analogDirty_) applyAnalog();
        const auto frames = board_->audioFrames();
        const uint32_t elapsed = uint32_t(frames >= frames_ ? frames - frames_ : frames);
        frames_ = frames;
        update(elapsed);
        const auto& cal = board_->analogIo().calibration();
        const double gi = cal.inputVoltsPerFullScale, go = 1.0 / cal.outputVoltsPerFullScale;
        for (int i = 0; i < n; ++i) {
            const auto v = board_->processHostFrame({inL[i] * gi, inR[i] * gi});
            outL[i] = float(v[0] * go);
            outR[i] = float(v[1] * go);
        }
    }
    std::vector<int> takeChanged() { return {}; }   // the RE-3 takes every value as it is

private:
    static constexpr unsigned Secho1 = 0, Secho3 = 2, RechoFirst = 3;
    static constexpr int KnobStep = 51;
    static constexpr size_t ReverbKnob = size_t(Param::Reverb) - size_t(Param::Warmth);
    static constexpr uint32_t RecallSettleFrames = Board::SampleRate / 10;
    static constexpr uint32_t RecallTimeoutFrames = Board::SampleRate * 2;
    static constexpr uint32_t KnobRetryFrames = Board::SampleRate / 10;
    static constexpr uint32_t HandlerStartFrames = Board::SampleRate / 100;
    static constexpr uint16_t BatteryChannel = 3, BatteryOk = 1000;

    Unit() = default;

    // device.cpp's constructor; _ram: a battery RAM from an earlier factory reset (nullptr: run the reset)
    bool start(const Board::BatteryRam* ram, float rate) {
        board_ = std::make_unique<Board>(*rom_, ram);
        fw_ = std::make_unique<digiSpaceLib::Firmware>(*board_);
        Board::AnalogIo::Calibration cal;
        cal.inputVoltsPerFullScale = cal.outputVoltsPerFullScale = 0.35;
        board_->configureAnalog(cal);
        setRate(rate);
        board_->setAnalog(BatteryChannel, BatteryOk);
        if (!ram) {
            board_->factoryReset();
            if (fw_->memory() != 0 || fw_->mode() != 1) return false;
            resetRam_ = board_->batteryRam();
        }
        board_->runStates(6 * Board::CpuStateRate);   // the boot banner scrolls for about 4.5 s
        const auto mode = fw_->mode();
        if (mode < 1 || mode > digiSpaceLib::ModeCount) return false;
        mode_ = mode - 1u;
        patch_.set(Param::Mode, int(mode_));
        for (size_t k = 0; k < KnobCount; ++k) {
            const auto value = fw_->knobValue(k);
            knobs_[k] = value <= 99 ? digiSpaceLib::knobAdc(value) : -1;
            if (knobs_[k] >= 0) {
                patch_.set(Param(size_t(Param::Warmth) + k), knobs_[k]);
                positionKnob(k, uint16_t(knobs_[k]));
            }
        }
        if (const auto m = rom_->factoryMemory(0)) patch_ = *m;
        applyAnalog();
        return true;
    }

    void applyAnalog() {
        const auto scale = [](uint16_t pc) { return uint16_t((pc * 1023 + 50) / 100); };
        board_->setInputAttenuator(scale(patch_[Param::InputLevel]));
        board_->setBalance(scale(patch_[Param::Balance]));
        analogDirty_ = false;
    }

    // device.cpp: Device::update
    void update(uint32_t frames) {
        if (recalling_) {
            const bool landed = fw_->mode() == mode_ + 1 && fw_->memory() == 1;
            recallFrames_ += frames;
            if (landed) recallSettle_ += frames;
            if (landed ? recallSettle_ < RecallSettleFrames : recallFrames_ < RecallTimeoutFrames) return;
            recalling_ = false;
            if (!landed) modeRecalled_ = false;
            knobs_.fill(-1);
        }
        if (ringDirty_) clearMidiRing();
        for (auto& f : knobFrames_) f += frames;
        if (armed_ < KnobCount) {
            const auto k = armed_;
            if (fw_->knobBaseline(k) != knobs_[k]) {
                if (knobFrames_[k] > KnobRetryFrames) setKnob(k, uint16_t(knobs_[k]));
                return;
            }
            if (!taken_) {
                taken_ = true;
                takenFrames_ = 0;
                return;
            }
            takenFrames_ += frames;
            if (takenFrames_ < HandlerStartFrames || fw_->handlerRunning()) return;
            armed_ = KnobCount;
        }
        const unsigned mode = patch_[Param::Mode];
        if (mode != mode_ || !modeRecalled_) {
            if (mode == Secho3 && !secho3Prepared_) {
                if (recallMode(Secho1)) {
                    secho3Prepared_ = true;
                    modeRecalled_ = false;
                    return;
                }
            } else if (recallMode(mode)) {
                secho3Prepared_ = false;
                return;
            }
        }
        for (size_t i = 0; i < KnobCount; ++i) {
            const auto k = (nextKnob_ + i) % KnobCount;
            const int value = patch_[Param(size_t(Param::Warmth) + k)];
            const bool active = digiSpaceLib::knobActive(k, mode_);
            const bool landed = knobs_[k] >= 0 &&
                                (!active || fw_->knobValue(k) == digiSpaceLib::knobDisplay(unsigned(knobs_[k])));
            if (knobs_[k] == value) {
                if (landed || knobFrames_[k] <= KnobRetryFrames) continue;
                setKnob(k, uint16_t(value));
            } else if (knobs_[k] < 0 || !active || k == ReverbKnob) {
                setKnob(k, uint16_t(value));
            } else if (landed || knobFrames_[k] > KnobRetryFrames) {
                setKnob(k, uint16_t(knobs_[k] + std::clamp(value - knobs_[k], -KnobStep, KnobStep)));
            } else {
                continue;
            }
            nextKnob_ = (k + 1) % KnobCount;
            return;
        }
    }
    bool recallMode(unsigned mode) {
        if (board_->pendingMidiBytes()) return true;
        const auto program = fw_->programFor(uint8_t(mode * 5 + 1));
        if (program < 0) return false;
        if (mode < RechoFirst) fw_->clearRechoShadows();
        const uint8_t msg[] = {uint8_t(0xc0 | fw_->channel()), uint8_t(program)};
        board_->receiveMidi(msg);
        mode_ = mode;
        modeRecalled_ = true;
        armed_ = KnobCount;
        recalling_ = true;
        recallFrames_ = recallSettle_ = 0;
        ringDirty_ = true;
        return true;
    }
    void clearMidiRing() {
        if (board_->pendingMidiBytes() || !fw_->midiRingEmpty()) return;
        fw_->clearMidiRing();
        ringDirty_ = false;
    }
    void positionKnob(size_t k, uint16_t adc) {
        adc = std::min<uint16_t>(adc, digiSpaceLib::KnobMax);
        board_->setAnalog(digiSpaceLib::knobChannel(k), adc);
        fw_->settleKnob(k, adc);
    }
    void setKnob(size_t k, uint16_t adc) {
        adc = std::min<uint16_t>(adc, digiSpaceLib::KnobMax);
        board_->setAnalog(digiSpaceLib::knobChannel(k), adc);
        fw_->armKnob(k, adc);
        knobs_[k] = adc;
        knobFrames_[k] = 0;
        armed_ = k;
        taken_ = false;
    }

    std::unique_ptr<digiSpaceLib::Rom> rom_;
    std::unique_ptr<Board> board_;
    std::unique_ptr<digiSpaceLib::Firmware> fw_;
    digiSpaceLib::Patch patch_;
    bool analogDirty_ = true;
    float rate_ = 0;
    uint64_t frames_ = 0;
    unsigned mode_ = 0;
    std::array<int, KnobCount> knobs_{};
    std::array<uint32_t, KnobCount> knobFrames_{};
    size_t nextKnob_ = 0, armed_ = KnobCount;
    bool taken_ = false;
    uint32_t takenFrames_ = 0;
    bool modeRecalled_ = false, secho3Prepared_ = false, recalling_ = false, ringDirty_ = false;
    uint32_t recallFrames_ = 0, recallSettle_ = 0;
    Board::BatteryRam resetRam_{};   // after the factory reset: written as re3.nvram
};

inline std::string memoryName(int k) {
    static const char* const modes[] = {"SECHO-1", "SECHO-2", "SECHO-3", "RECHO-1", "RECHO-2"};
    char b[32];
    std::snprintf(b, sizeof b, "%02d %s M%d", k + 1, modes[(k / 5) % 5], k % 5 + 1);
    return b;
}

}  // namespace re3
