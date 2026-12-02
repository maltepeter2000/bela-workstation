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
    int16_t serial(int i) const { return ser_[i & 7]; }
    void setSerial(int i, int16_t v) { ser_[i & 7] = v; }   // read by the program from the next frame

    void setHalt(bool h) { haltLine_ = h; }
    bool halted() const { return state_ == Halted; }

    // one sample period: run from the program counter to END (at most 160 instructions)
    void runFrame();

    uint64_t instruction(int i) const { return instr_[i]; }
    int32_t gpr(int i) const { return gpr_[i]; }
    void setDramWords(int words) { dramMask_ = words - 1; }   // a power of two
    // the words of the delay line (its modulus): how long the effect can hold a sound
    int delayWords() const { return (dlength_ >> memshift_) + 1; }

private:
    enum State { Running, Halted };
    enum : uint8_t { SrcReg = 1, SrcDelay = 2, SrcBoth = 3 };
    enum RamCycle : uint8_t { Read, Write, Dump };
    enum RamAccess : uint8_t { Delay, TableA, TableB, Io };
    struct Ram { int32_t address = 0; bool io = false, load = false; RamCycle cycle = Read; };

    // an instruction taken apart once (when written), for step()
    struct Dec {
        uint8_t cReg, dReg, aReg, bReg, op, aluSrc, aluDst, macSrc, macDst;
        RamCycle cycle; RamAccess access;
        bool skippable, accumulate, twoOperands;
        // where an operand is read / a result written in regs_ (-1: a special register, the
        // slow way), and whether the RAM cycle reads a word some instruction uses (analyse)
        int16_t rA, rB, rC, rD, wA, wC;
        bool load;
    };
    void decode(int i);
    void analyse();                    // which reads are used (after the program changed)
    void setSerialRegs();              // regs_ 234-241 from ser_
    int32_t readReg(uint8_t reg);
    void writeReg(uint8_t reg, int32_t value);
    void writeDol(int32_t value);
    int32_t aluOp(uint8_t op, int32_t a, int32_t b, uint8_t &flags) const;
    void endOfProgram();
    int32_t wordAddress(int32_t base, int32_t offset) const;

    State state_ = Halted;
    bool haltLine_ = false;
    uint8_t pc_ = 0;
    // one register file: the GPRs (0-191), the serial ports as the program reads them
    // (234-241, int16 * 256), the constants 252-254, 255 = 0 and a sink (256) for writes that
    // go nowhere, so an operand is one load
    static constexpr int kSink = 256;
    int32_t regs_[260] = {};
    int32_t *const gpr_ = regs_;
    bool dirty_ = true;
    uint64_t instr_[160] = {};
    Dec dec_[160] = {};
    std::vector<int16_t> dram_;
    int dramMask_ = kDramWords - 1;
    int16_t ser_[8] = {};
    int64_t machl_ = 0;
    bool macOverflow_ = false;
    int16_t dil_ = 0;
    int32_t memsiz_ = 0xffffff, memmask_ = 0, memincrement_ = 0x1000000;
    int memshift_ = 24;
    int32_t dlength_ = 0, abase_ = 0, bbase_ = 0, dbase_ = 0, sigreg_ = 0;
    int mulshift_ = 2;
    uint8_t ccr_ = 0, cmr_ = 0;
    int16_t dol_[2] = {};
    int dolCount_ = 0;
    int32_t dolLatch_ = 0, dilLatch_ = 0, gprLatch_ = 0;
    uint32_t dadrLatch_ = 0;
    uint64_t instrLatch_ = 0;
    uint8_t ramSel_ = 0, hostControl_ = 0x04, hostSerial_ = 0;
    // the instruction N-1 in the pipeline: its operands (ALU a b, multiplier c e) and whether
    // its results are written
    struct Pipe { Dec d{}; int32_t a = 0, b = 0, c = 0, e = 0; bool aluWrite = false, macWrite = false; };
    Pipe pipe_{};
    Ram ram_, ramP_, ramPP_;
};

}  // namespace eps
