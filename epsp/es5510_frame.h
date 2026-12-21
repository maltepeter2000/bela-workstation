// The ES5510 "ESP" sample period, shared by the interpreter (es5510.cpp) and the code that
// es5510_compile generates for one program: one definition of what an instruction does, so
// both give the same bits. Ported from MAME src/devices/cpu/es5510/es5510.cpp (license:
// BSD-3-Clause, copyright holder Christian Brunschen); the changes against MAME are listed in
// es5510.h.
//
// This file must stay self-contained (only <cstdint>): it is also compiled on the device,
// together with a generated program (es5510_compile.cpp embeds it).
#pragma once
#include <cstdint>

#ifndef ESP_INLINE
#define ESP_INLINE __attribute__((always_inline)) inline
#endif

namespace eps {
namespace esp {

constexpr uint8_t kN = 1 << 7, kC = 1 << 6, kV = 1 << 5, kLT = 1 << 4, kZ = 1 << 3, kNot = 1 << 2;
constexpr uint8_t kFlagMask = kN | kC | kV | kLT | kZ;
constexpr int kCmp = 4, kEnd = 15;
constexpr int kSink = 256;   // regs[kSink]: where writes to the constants go

enum : uint8_t { SrcReg = 1, SrcDelay = 2, SrcBoth = 3 };
enum RamCycle : uint8_t { Read, Write, Dump };
enum RamAccess : uint8_t { Delay, TableA, TableB, Io };

// an instruction taken apart once (when written)
struct Dec {
    uint8_t cReg, dReg, aReg, bReg, op, aluSrc, aluDst, macSrc, macDst;
    RamCycle cycle;
    RamAccess access;
    bool skippable, accumulate, twoOperands;
    // where an operand is read / a result written in regs (-1: a special register, the slow
    // way), and whether the RAM cycle reads a word some instruction uses (ES5510::analyse)
    int16_t rA, rB, rC, rD, wA, wC;
    bool load;
};

struct Ram { int32_t address = 0; bool io = false, load = false; RamCycle cycle = Read; };
// the instruction N-1 in the pipeline: its operands (ALU a b, multiplier c e) and whether its
// results are written (its decoded form is State::pd)
struct Pipe { int32_t a = 0, b = 0, c = 0, e = 0; bool aluWrite = false, macWrite = false; };

// the chip's registers apart from the GPRs, and the pipeline
struct Core {
    int64_t machl = 0;
    bool mov = false;                       // the MAC overflowed
    int16_t dil = 0;
    uint8_t ccr = 0, cmr = 0, pc = 0;
    int32_t memsiz = 0xffffff, memmask = 0, memincrement = 0x1000000;
    int memshift = 24;
    int32_t dlength = 0, abase = 0, bbase = 0, dbase = 0, sigreg = 0;
    int mulshift = 2;
    int16_t dol[2] = {};
    int dolCount = 0;
    Ram r0, r1, r2;                         // RAM cycles N, N-1, N-2
    Pipe pp;
};

struct State {
    // one register file: the GPRs (0-191), the serial ports as the program reads them
    // (234-241, int16 * 256), the constants 252-254, 255 = 0 and a sink (256), so an operand
    // is one load
    int32_t regs[260] = {};
    int16_t ser[8] = {};                    // SER0L SER0R SER1L ... SER3R
    int16_t *dram = nullptr;
    int dramMask = 0;
    Core c;
    Dec pd{};                               // the instruction N-1 (across the end of a frame)
};

ESP_INLINE uint8_t flagTo(uint8_t ccr, uint8_t f, bool s) { return s ? uint8_t(ccr | f) : uint8_t(ccr & ~f); }
ESP_INLINE int32_t sext24(int32_t v) { return int32_t(uint32_t(v) << 8) >> 8; }   // bit 23 up

ESP_INLINE int32_t add(int32_t a, int32_t b, uint8_t &flags) {
    const int32_t aSign = a & 0x00800000, bSign = b & 0x00800000;
    const int32_t result = a + b;
    const int32_t rSign = result & 0x00800000;
    const bool overflow = aSign == bSign && aSign != rSign;
    const bool negative = rSign != 0;
    flags = flagTo(flags, kC, (result & 0x01000000) != 0);
    flags = flagTo(flags, kN, negative);
    flags = flagTo(flags, kZ, (result & 0x00ffffff) == 0);
    flags = flagTo(flags, kV, overflow);
    flags = flagTo(flags, kLT, overflow != negative);
    return result & 0x00ffffff;
}
ESP_INLINE int32_t saturate(int32_t value, uint8_t &flags, bool negative) {
    if (!(flags & kV)) return value;
    flags = flagTo(flags, kN, negative);
    flags &= ~kZ;
    return negative ? 0x00800000 : 0x007fffff;
}
ESP_INLINE int32_t negate(int32_t v) { return ((v ^ 0x00ffffff) + 1) & 0x00ffffff; }
// ASL2 / ASL8: the carry stays as it was
ESP_INLINE int32_t asl(int32_t value, int shift, uint8_t &flags) {
    const int64_t shifted = int64_t(sext24(value)) * (int64_t(1) << shift);
    const bool overflow = shifted > 0x007fffffLL || shifted < -0x00800000LL;
    const int32_t r = overflow ? (shifted < 0 ? 0x00800000 : 0x007fffff) : int32_t(shifted) & 0x00ffffff;
    flags = flagTo(flags, kV, overflow);
    flags = flagTo(flags, kN, (r & 0x00800000) != 0);
    flags = flagTo(flags, kZ, r == 0);
    return r;
}

ESP_INLINE int32_t aluOp(uint8_t op, int32_t a, int32_t b, uint8_t &flags) {
    switch (op) {
    case 0x0: { int32_t t = add(a, b, flags); return saturate(t, flags, (a & 0x00800000) != 0); }
    case 0x1: { int32_t t = add(a, negate(b), flags); return saturate(t, flags, (a & 0x00800000) != 0); }
    case 0x2: return add(a, b, flags);
    case 0x3: return add(a, negate(b), flags);
    case 0x4: add(a, negate(b), flags); return a;
    case 0x5: a &= b; flags = flagTo(flagTo(flags, kN, (a & 0x00800000) != 0), kZ, a == 0); return a;
    case 0x6: a |= b; flags = flagTo(flagTo(flags, kN, (a & 0x00800000) != 0), kZ, a == 0); return a;
    case 0x7: a ^= b; flags = flagTo(flagTo(flags, kN, (a & 0x00800000) != 0), kZ, a == 0); return a;
    case 0x8: {   // ABS (ones' complement), Z stays
        const bool neg = (b & 0x00800000) != 0;
        flags &= ~kN;
        flags = flagTo(flags, kC, neg);
        return neg ? (0x00ffffff ^ b) : b;
    }
    case 0x9: return b;
    case 0xa: return asl(b, 2, flags);
    case 0xb: return asl(b, 8, flags);
    case 0xc:   // LS15: C = bit 8 of the operand
        flags &= ~kN;
        flags = flagTo(flags, kC, (b & 0x100) != 0);
        return int32_t(uint32_t(b) << 15) & 0x007fffff;
    case 0xd: return add(0x007fffff, negate(b), flags);
    case 0xe:
        flags = flagTo(flags, kN, (b & 0x00800000) != 0);
        flags = flagTo(flags, kC, (b & 1) != 0);
        return (b >> 1) | (b & 0x00800000);
    }
    return 0;
}

ESP_INLINE int32_t wordAddress(const Core &c, int32_t base, int32_t offset) {
    const int32_t words = 0x00ffffff >> c.memshift;   // address bits above MEMSIZ
    return (((base & c.memmask) >> c.memshift) + ((offset & c.memmask) >> c.memshift)) & words;
}

// any register as the program reads it
ESP_INLINE int32_t readReg(const State &s, const Core &c, uint8_t reg) {
    if (reg < 0xc0) return s.regs[reg];
    switch (reg) {
    case 234: return int32_t(s.ser[1]) * 256;   // SER0R
    case 235: return int32_t(s.ser[0]) * 256;   // SER0L
    case 236: return int32_t(s.ser[3]) * 256;
    case 237: return int32_t(s.ser[2]) * 256;
    case 238: return int32_t(s.ser[5]) * 256;
    case 239: return int32_t(s.ser[4]) * 256;
    case 240: return int32_t(s.ser[7]) * 256;
    case 241: return int32_t(s.ser[6]) * 256;
    case 242: return c.mov ? (c.machl < 0 ? 0 : 0x00ffffff) : int32_t(c.machl & 0x00ffffff);
    case 243: return c.mov ? (c.machl < 0 ? 0x00800000 : 0x007fffff) : int32_t((c.machl >> 24) & 0x00ffffff);
    case 244: return int32_t(c.dil) * 256;
    case 245: return c.dlength;
    case 246: return c.abase;
    case 247: return c.bbase;
    case 248: return c.dbase;
    case 249: return c.sigreg;
    case 250: return c.ccr << 16;
    case 251: return c.cmr << 16;
    case 252: return 0x00ffffff;
    case 253: return 0x00800000;
    case 254: return 0x007fffff;
    }
    return 0;
}

// any register written by the host or the program (the serial ports: the port only; the
// program's write also updates the read copy in regs, see write)
ESP_INLINE void writeReg(State &s, Core &c, uint8_t reg, int32_t value) {
    value &= 0x00ffffff;
    if (reg < 0xc0) { s.regs[reg] = value; return; }
    switch (reg) {
    case 234: s.ser[1] = int16_t(value >> 8); break;
    case 235: s.ser[0] = int16_t(value >> 8); break;
    case 236: s.ser[3] = int16_t(value >> 8); break;
    case 237: s.ser[2] = int16_t(value >> 8); break;
    case 238: s.ser[5] = int16_t(value >> 8); break;
    case 239: s.ser[4] = int16_t(value >> 8); break;
    case 240: s.ser[7] = int16_t(value >> 8); break;
    case 241: s.ser[6] = int16_t(value >> 8); break;
    case 242: {   // MACL
        int64_t v = (c.machl & (int64_t(0xffffff) << 24)) | value;
        c.machl = ((v & 0xffffffffffffLL) ^ 0x800000000000LL) - 0x800000000000LL;
        break;
    }
    case 243: {   // MACH
        int64_t v = (c.machl & 0xffffff) | int64_t(value) << 24;
        c.machl = ((v & 0xffffffffffffLL) ^ 0x800000000000LL) - 0x800000000000LL;
        c.mov = false;
        break;
    }
    case 244: {   // MEMSIZ when written
        int n = 0;
        for (int32_t x = value; x & 1; x >>= 1) ++n;
        c.memshift = n;
        c.memsiz = 0x00ffffff >> (24 - n);
        c.memmask = 0x00ffffff & ~c.memsiz;
        c.memincrement = 1 << n;
        c.dbase &= c.memmask;
        break;
    }
    case 245: c.dlength = value; break;
    case 246: c.abase = value; break;
    case 247: c.bbase = value; break;
    case 248: c.dbase = value; break;
    case 249: c.sigreg = value; c.mulshift = (c.sigreg >> 22 & 1) ? 1 : 2; break;
    case 250: c.ccr = uint8_t(value >> 16) & kFlagMask; break;
    case 251: c.cmr = uint8_t(value >> 16) & (kFlagMask | kNot); break;
    }
}

// the program's write: a serial port also into its read copy, 255 nowhere
ESP_INLINE void write(State &s, Core &c, uint8_t reg, int32_t v) {
    static constexpr uint8_t kSerIndex[8] = {1, 0, 3, 2, 5, 4, 7, 6};   // 234..241: SER0R SER0L ...
    if (reg < 0xc0) { s.regs[reg] = v & 0x00ffffff; return; }
    if (reg >= 234 && reg <= 241) {
        const int16_t x = int16_t((v & 0x00ffffff) >> 8);
        s.ser[kSerIndex[reg - 234]] = x;
        s.regs[reg] = int32_t(x) * 256;
        return;
    }
    if (reg == 255) return;
    writeReg(s, c, reg, v);
}

ESP_INLINE void writeDol(Core &c, int32_t value) {
    const int16_t v = int16_t(value >> 8);
    if (c.dolCount >= 2) { c.dol[0] = c.dol[1]; c.dol[1] = v; }
    else c.dol[c.dolCount++] = v;
}

// regs 234-241 from the serial ports, and the constants (each frame, before it runs)
ESP_INLINE void serialRegs(State &s) {
    static constexpr uint8_t kSerIndex[8] = {1, 0, 3, 2, 5, 4, 7, 6};
    for (int k = 0; k < 8; ++k) s.regs[234 + k] = int32_t(s.ser[kSerIndex[k]]) * 256;
    s.regs[252] = 0x00ffffff;
    s.regs[253] = 0x00800000;
    s.regs[254] = 0x007fffff;
    s.regs[255] = 0;
}

// One instruction (index ipc, decoded in) with the pipeline as on the chip: RAM cycles N-2 /
// N-1 / N, the ALU and multiplier results of N-1 (pv: the decoded N-1, set to &in). At END
// onEnd() runs (the end of the program: DBASE, PC, halt) between starting the ALU cycle and
// the RAM cycle N-1, as on the chip. Returns whether in was END.
template <class OnEnd>
ESP_INLINE bool step(State &s, Core &c, const Dec &in, const Dec *&pv, unsigned ipc, OnEnd &&onEnd) {
    int32_t *const regs = s.regs;
    int16_t *const dram = s.dram;
    const int dmask = s.dramMask;
#define ESP_RD(slot, r) ((slot) >= 0 ? regs[slot] : readReg(s, c, (r)))
#define ESP_WR(slot, r, v) do { if ((slot) >= 0) regs[slot] = (v) & 0x00ffffff; else write(s, c, (r), (v)); } while (0)
    const bool end = in.op == kEnd;
    c.r2 = c.r1;
    c.r1 = c.r0;
    // RAM cycle N-2 (a read): the data lands in DIL
    if (c.r2.load) c.dil = c.r2.io ? 0 : dram[c.r2.address & dmask];
    // start of RAM cycle N (the address only where it is read or written)
    c.r0.cycle = in.cycle;
    c.r0.load = in.load;
    c.r0.io = in.access == Io;
    const int32_t offset = regs[ipc];
    if (in.load || in.cycle == Write) switch (in.access) {
    case Delay: {   // (base + offset) modulo the delay length; mostly one subtraction
        const uint32_t mod = uint32_t(c.dlength >> c.memshift) + 1;
        uint32_t a = uint32_t((c.dbase & c.memmask) >> c.memshift) + uint32_t((offset & c.memmask) >> c.memshift);
        if (a >= mod) { a -= mod; if (a >= mod) a %= mod; }
        c.r0.address = int32_t(a);
        break;
    }
    case TableA: c.r0.address = wordAddress(c, c.abase, offset); break;
    case TableB: c.r0.address = wordAddress(c, c.bbase, offset); break;
    case Io: c.r0.address = offset & 0x00fffff0; break;
    }
    // the ALU result of N-1 and its flags: the flags count for the skip test of N
    int32_t aluResult = 0;
    if (c.pp.aluWrite) {
        uint8_t flags = c.ccr;
        aluResult = aluOp(pv->op, c.pp.a, c.pp.b, flags);
        if (!pv->skippable) c.ccr = flags;   // a skippable instruction never changes the CCR
    }
    bool skip = false;
    if (in.skippable) {
        skip = (c.ccr & c.cmr & kFlagMask) != 0;
        if (c.cmr & kNot) skip = !skip;
    }
    // write the multiplier result of N-1
    if (c.pp.macWrite) {
        const int64_t product = int64_t(sext24(c.pp.c)) * int64_t(sext24(c.pp.e)) * (int64_t(1) << c.mulshift);
        const int64_t result = pv->accumulate ? product + c.machl : product;
        c.mov = result < -(int64_t(1) << 47) || result >= (int64_t(1) << 47);
        c.machl = result;
        const int32_t t = c.mov ? (c.machl < 0 ? 0x00800000 : 0x007fffff) : int32_t((result >> 24) & 0xffffff);
        if (pv->macDst & SrcReg) ESP_WR(pv->wC, pv->cReg, t);
        if (pv->macDst & SrcDelay) writeDol(c, t);
    }
    // start the multiplier cycle N
    const int32_t mc = in.macSrc == SrcReg ? ESP_RD(in.rC, in.cReg) : int32_t(c.dil) * 256;
    const int32_t md = ESP_RD(in.rD, in.dReg);
    // write the ALU result of N-1
    if (c.pp.aluWrite && pv->op != kCmp) {
        if (pv->aluDst & SrcReg) ESP_WR(pv->wA, pv->aReg, aluResult);
        if (pv->aluDst & SrcDelay) writeDol(c, aluResult);
    }
    // start the ALU cycle N
    pv = &in;
    c.pp.c = mc;
    c.pp.e = md;
    c.pp.macWrite = !skip;
    c.pp.aluWrite = !end && (!skip || in.op == kCmp);
    if (end) {
        onEnd();
    } else if (!in.twoOperands) {
        c.pp.b = in.aluSrc == SrcReg ? ESP_RD(in.rB, in.bReg) : int32_t(c.dil) * 256;
    } else {
        c.pp.a = in.aluSrc == SrcReg ? ESP_RD(in.rA, in.aReg) : int32_t(c.dil) * 256;
        c.pp.b = ESP_RD(in.rB, in.bReg);
    }
    // RAM cycle N-1: a write puts the front of the DOL FIFO out, a write or dump ejects it
    if (c.r1.cycle != Read) {
        if (c.r1.cycle == Write && !c.r1.io) dram[c.r1.address & dmask] = c.dol[0];
        c.dol[0] = c.dol[1];
        if (c.dolCount > 0) --c.dolCount;
    }
#undef ESP_RD
#undef ESP_WR
    return end;
}

// END while running (the host does not halt the chip): DBASE steps back, PC to 0
ESP_INLINE void endRunning(Core &c) {
    c.dbase -= c.memincrement;
    if (c.dbase < 0) c.dbase = c.dlength;
    c.pc = 0;
}

}  // namespace esp
}  // namespace eps
