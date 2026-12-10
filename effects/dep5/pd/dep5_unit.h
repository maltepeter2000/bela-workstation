// SPDX-License-Identifier: GPL-3.0-or-later
// dep5_unit.h: the Roland DEP-5 of Gearmulator (CandyVerb, third_party/gearmulator: the 8097 firmware on the
// mcs96 core, the MB87126 reverb chip, the MB654119 chorus and the analog path) without the plugin framework.
// It does what candyVerbLib::Device does (ronaldo/candyverb/candyVerbLib/device.cpp): a parameter reaches the
// firmware as the unit's own APR SysEx over the emulated MIDI input, never as a written RAM value, and what the
// firmware clamps comes back into the patch once it has settled.
//
// Not thread-safe: the Pd object calls it from one thread at a time (the worker, or Pd when the worker is idle).
#pragma once

#include "candyVerbLib/board.h"
#include "candyVerbLib/firmware.h"
#include "candyVerbLib/patch.h"
#include "candyVerbLib/rom.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace dep5 {

using candyVerbLib::Board;
using candyVerbLib::Param;

constexpr int kParams = int(Param::Count);
constexpr int kMemories = int(candyVerbLib::sysex::MemoryCount);

class Unit {
public:
    // The ROM from the library folder (dep5_combined_1.6.bin, or firmware 1.6 as one file or its two EPROM lanes
    // under any name: Gearmulator recognises them by MD5), then the boot: 2 s of emulated time.
    static std::unique_ptr<Unit> boot(const std::string& folder, float rate, std::string& err) {
        std::unique_ptr<Unit> u(new Unit());
        try {
            u->rom_ = std::make_unique<candyVerbLib::Rom>(folder);
        } catch (const std::exception& e) {
            err = e.what();
            return nullptr;
        }
        u->board_ = std::make_unique<Board>(*u->rom_);
        u->fw_ = std::make_unique<candyVerbLib::Firmware>(*u->board_);
        // host full scale as jack volts, the same in and out (device.cpp: StreamVolts)
        candyVerbLib::AnalogIo::Calibration cal;
        cal.inputVoltsPerFullScale = cal.outputVoltsPerFullScale = 0.35;
        u->board_->configureAnalog(cal);
        u->setRate(rate);
        u->board_->runStates(2 * Board::CpuStateRate);
        const auto edit = u->fw_->edit();
        u->patch_.fromApr(edit);
        u->delivered_ = edit;
        u->applyAnalog();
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
        if (p < 0 || p >= kParams || !patch_.set(Param(p), v)) return;
        if (Param(p) >= Param::InputLevel) analogDirty_ = true;
        else aprDirty_ = true;
    }
    // Factory memory k (0..98): 1-29 from the ROM, 30-99 from Roland's chart. The analog settings stay.
    bool recall(int k) {
        const auto m = rom_->factoryMemory(size_t(k));
        if (!m) return false;
        patch_.recall(*m);
        aprDirty_ = true;
        return true;
    }
    // The delay memories of the reverb and the chorus, silent
    void clear() { board_->clearDram(); }

    void process(const float* inL, const float* inR, float* outL, float* outR, int n) {
        if (analogDirty_) applyAnalog();
        deliver();
        const auto& cal = board_->analogIo().calibration();
        const double gi = cal.inputVoltsPerFullScale, go = 1.0 / cal.outputVoltsPerFullScale;
        for (int i = 0; i < n; ++i) {
            const auto v = board_->processHostFrame({inL[i] * gi, inR[i] * gi});
            outL[i] = float(v[0] * go);
            outR[i] = float(v[1] * go);
        }
        const auto frames = board_->audioFrames();
        const uint64_t elapsed = frames >= frames_ ? frames - frames_ : frames;
        frames_ = frames;
        if (delivered_ && !board_->pendingMidiBytes()) {
            settle_ += uint32_t(elapsed);
            checkSettled();
        }
    }

    // The parameters the firmware changed (it clamps reverb time per type, Q, level ...) since the last call
    std::vector<int> takeChanged() {
        std::vector<int> c;
        c.swap(changed_);
        return c;
    }

private:
    Unit() = default;

    void applyAnalog() {
        const auto scale = [](uint16_t pc) { return uint16_t((pc * 1023 + 50) / 100); };
        board_->setInputAttenuator(scale(patch_[Param::InputLevel]));
        board_->setBalance(scale(patch_[Param::Balance]));
        board_->setLowLevel(true);
        analogDirty_ = false;
    }
    // one APR at a time at 31.25 kbaud; edits meanwhile only change the patch, the next APR carries them all
    void deliver() {
        if (!aprDirty_ || board_->pendingMidiBytes()) return;
        aprDirty_ = false;
        const auto apr = patch_.toApr();
        if (delivered_ && *delivered_ == apr) return;
        board_->receiveMidi(candyVerbLib::sysex::makeApr(apr, fw_->channel()));
        delivered_ = apr;
        settle_ = 0;
    }
    void checkSettled() {
        if (aprDirty_ || settle_ < Board::SampleRate * 3 / 10) return;
        const auto edit = fw_->edit();
        if (edit != *delivered_)
            for (const Param p : patch_.fromApr(edit)) changed_.push_back(int(p));
        delivered_.reset();
    }

    std::unique_ptr<candyVerbLib::Rom> rom_;
    std::unique_ptr<Board> board_;
    std::unique_ptr<candyVerbLib::Firmware> fw_;
    candyVerbLib::Patch patch_;
    std::optional<candyVerbLib::sysex::Parameters> delivered_;
    bool aprDirty_ = false, analogDirty_ = true;
    uint32_t settle_ = 0;
    uint64_t frames_ = 0;
    float rate_ = 0;
    std::vector<int> changed_;
};

inline std::string memoryName(int k) { return std::string(candyVerbLib::factoryMemoryName(size_t(k))); }

}  // namespace dep5
