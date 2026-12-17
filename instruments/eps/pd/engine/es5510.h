// Ensoniq ES5510 "ESP" effects DSP, standalone.
// Ported from MAME src/devices/cpu/es5510/es5510.cpp (license: BSD-3-Clause, copyright holder
// Christian Brunschen), without the MAME device framework. Changes against MAME (behaviour the
// EPS-16 PLUS / ASR-10 effects need, after the ES5510 data sheet as summarised in the ASR-10
// emulator notes by dudumil): the skip test sees the flags of the instruction before; ABS keeps
// Z, ASL2/ASL8 keep C, LS15 puts bit 8 of its operand into C; skippable instructions never
// change the CCR; delay and table addresses are formed in whole words (the base bits below
// MEMSIZ and the fraction of an offset do not count); the delay modulus is (DLENGTH >> MEMSIZ)
// + 1 words; with HALT the END instruction is finished and the DOL FIFO emptied.
#pragma once
#include "es5510_frame.h"
#include <atomic>
#include <cstdint>
#include <vector>

namespace eps {

class ES5510 {
public:
    static constexpr int kDramWords = 1 << 20;
    ES5510();
    void reset();

    // the host interface, register n = (address - base) / 2 on the 68000 side
    uint8_t hostRead(int reg);
    void hostWrite(int reg, uint8_t data);

    // serial ports 0..7 = SER0L SER0R SER1L SER1R SER2L SER2R SER3L SER3R
    int16_t serial(int i) const { return s_.ser[i & 7]; }
    void setSerial(int i, int16_t v) { s_.ser[i & 7] = v; }   // read by the program from the next frame

    void setHalt(bool h) { haltLine_ = h; }
    bool halted() const { return state_ == Halted; }

    // one sample period: run from the program counter to END (at most 160 instructions)
    void runFrame();

    uint64_t instruction(int i) const { return instr_[i]; }
    int32_t gpr(int i) const { return s_.regs[i]; }
    void setDramWords(int words) { s_.dramMask = words - 1; }   // a power of two
    // the words of the delay line (its modulus): how long the effect can hold a sound
    int delayWords() const { return (s_.c.dlength >> s_.c.memshift) + 1; }

    // a hash of everything the program can change (tests: interpreter against compiled code)
    uint64_t fingerprint(bool withDram = true) const;

    // ---- compiled programs (es5510_compile.h) ----------------------------------------------
    // The program as it runs now: the decoded instructions up to END (after analyse) and a
    // key that changes whenever an instruction does.
    using Frame = void (*)(esp::State *);
    struct Program { int length = 0; const esp::Dec *dec = nullptr; uint64_t key = 0; };
    Program program();
    // A frame function made for the program with that key (null: none). runFrame uses it while
    // the program is unchanged and the chip runs from 0 to END; else the interpreter. The
    // object must live as long as the chip may use it (EspCompiler keeps its own); it is one
    // atomic pointer, so it can be set while the audio thread runs.
    struct Compiled { Frame fn = nullptr; uint64_t key = 0; };
    void setCompiled(const Compiled *c) { compiled_.store(c, std::memory_order_release); }
    bool usingCompiled() const { return lastCompiled_; }

private:
    enum State { Running, Halted };
    using Dec = esp::Dec;
    using Ram = esp::Ram;

    void decode(int i);
    void analyse();                    // which reads are used (after the program changed)
    int32_t readReg(uint8_t reg) { return esp::readReg(s_, s_.c, reg); }
    void writeReg(uint8_t reg, int32_t value) { esp::writeReg(s_, s_.c, reg, value); }
    void endOfProgram();

    State state_ = Halted;
    bool haltLine_ = false;
    esp::State s_;
    bool dirty_ = true;
    int length_ = 160;                 // instructions up to END (after analyse)
    uint64_t key_ = 0;                 // of the program (after analyse)
    std::atomic<const Compiled *> compiled_{nullptr};
    bool lastCompiled_ = false;
    uint64_t instr_[160] = {};
    Dec dec_[160] = {};
    std::vector<int16_t> dram_;
    int32_t dolLatch_ = 0, dilLatch_ = 0, gprLatch_ = 0;
    uint32_t dadrLatch_ = 0;
    uint64_t instrLatch_ = 0;
    uint8_t ramSel_ = 0, hostControl_ = 0x04, hostSerial_ = 0;
};

}  // namespace eps
