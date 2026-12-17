// Ensoniq ES5510 "ESP": see es5510.h (ported from MAME, BSD-3-Clause, Christian Brunschen).
// What one instruction does is in es5510_frame.h (shared with the compiled programs).
#include "es5510.h"
#include <algorithm>

namespace eps {
using namespace esp;
namespace {

struct OpSel { uint8_t aluSrc, aluDst, macSrc, macDst; };
constexpr uint8_t R = 1, D = 2, B = 3;
constexpr OpSel kOpSel[16] = {
    {R, R, R, R}, {R, R, R, D}, {R, R, R, B}, {R, R, D, R}, {R, R, D, B}, {R, D, R, R}, {R, D, D, R}, {R, B, R, R},
    {R, B, D, R}, {D, R, R, R}, {D, R, R, D}, {D, R, R, B}, {D, R, D, R}, {D, R, D, B}, {D, B, R, R}, {D, B, D, R},
};
constexpr int kOperands[16] = {2, 2, 2, 2, 2, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 0};

}  // namespace

ES5510::ES5510() : dram_(kDramWords, 0) {
    s_.dram = dram_.data();
    s_.dramMask = kDramWords - 1;
    reset();
}

void ES5510::reset() {
    s_.c.pc = 0;
    std::fill(s_.regs, s_.regs + 0xc0, 0);
    std::fill(std::begin(instr_), std::end(instr_), 0);
    for (int i = 0; i < 160; ++i) decode(i);
    std::fill(dram_.begin(), dram_.end(), int16_t(0));
    state_ = Running;
    dilLatch_ = dolLatch_ = gprLatch_ = 0;
    dadrLatch_ = 0;
    instrLatch_ = 0;
    ramSel_ = 0;
    hostControl_ = 0x04;
    hostSerial_ = 0;
    s_.c.sigreg = 0;
    s_.c.mulshift = 2;
    s_.c.r0 = s_.c.r1 = s_.c.r2 = Ram{};
    s_.c.pp = Pipe{};
    s_.pd = Dec{};
    s_.c.dolCount = 0;
}

uint8_t ES5510::hostRead(int reg) {
    switch (reg) {
    case 0x00: return uint8_t(gprLatch_ >> 16);
    case 0x01: return uint8_t(gprLatch_ >> 8);
    case 0x02: return uint8_t(gprLatch_);
    case 0x03: return uint8_t(instrLatch_ >> 40);
    case 0x04: return uint8_t(instrLatch_ >> 32);
    case 0x05: return uint8_t(instrLatch_ >> 24);
    case 0x06: return uint8_t(instrLatch_ >> 16);
    case 0x07: return uint8_t(instrLatch_ >> 8);
    case 0x08: return uint8_t(instrLatch_);
    case 0x09: return uint8_t(dilLatch_ >> 16);
    case 0x0a: return uint8_t(dilLatch_ >> 8);
    case 0x0b: return 0;
    case 0x0c: return uint8_t(dolLatch_ >> 16);
    case 0x0d: return uint8_t(dolLatch_ >> 8);
    case 0x0e: return 0xff;
    case 0x0f: return uint8_t(dadrLatch_ >> 16);
    case 0x10: return uint8_t(dadrLatch_ >> 8);
    case 0x11: return uint8_t(dadrLatch_);
    case 0x12: return hostControl_ & ~0x04;   // the host may always access (no transfer pending)
    case 0x16: return 0x27;
    }
    return 0;
}

void ES5510::hostWrite(int reg, uint8_t data) {
    switch (reg) {
    case 0x00: gprLatch_ = (gprLatch_ & 0x00ffff) | data << 16; break;
    case 0x01: gprLatch_ = (gprLatch_ & 0xff00ff) | data << 8; break;
    case 0x02: gprLatch_ = (gprLatch_ & 0xffff00) | data; break;
    case 0x03: case 0x04: case 0x05: case 0x06: case 0x07: case 0x08: {
        const int shift = 8 * (8 - reg);
        instrLatch_ = (instrLatch_ & ~(uint64_t(0xff) << shift)) | uint64_t(data) << shift;
        break;
    }
    case 0x0c: dolLatch_ = (dolLatch_ & 0x00ffff) | data << 16; break;
    case 0x0d: dolLatch_ = (dolLatch_ & 0xff00ff) | data << 8; break;
    case 0x0e: dolLatch_ = (dolLatch_ & 0xffff00) | data; break;
    case 0x0f: {
        dadrLatch_ = (dadrLatch_ & 0x00ffff) | uint32_t(data) << 16;
        // DADR is left-justified like the GPR offsets: word = (DADR & mask) >> MEMSIZ
        const int32_t a = (int32_t(dadrLatch_) & s_.c.memmask) >> s_.c.memshift;
        if (ramSel_) dilLatch_ = int32_t(dram_[a & s_.dramMask]) * 256;
        else dram_[a & s_.dramMask] = int16_t(dolLatch_ >> 8);
        break;
    }
    case 0x10: dadrLatch_ = (dadrLatch_ & 0xff00ff) | uint32_t(data) << 8; break;
    case 0x11: dadrLatch_ = (dadrLatch_ & 0xffff00) | data; break;
    case 0x12:
        hostControl_ = (hostControl_ & 0x4) | (data & 0x3);
        if (hostControl_ & 2) {
            if (state_ == Halted) std::fill(dram_.begin(), dram_.end(), int16_t(0));
            hostControl_ &= ~0x2;
        }
        break;
    case 0x14: ramSel_ = data & 0x80; break;
    case 0x18: hostSerial_ = data; break;
    case 0x1f:
        if (haltLine_) state_ = Halted;
        break;
    case 0x80:   // read select: GPR + instruction
        if (data < 0xa0) instrLatch_ = instr_[data];
        if (data < 0xc0) gprLatch_ = s_.regs[data] & 0xffffff;
        else if (data >= 0xea) gprLatch_ = readReg(data);
        break;
    case 0xa0: writeReg(data, gprLatch_); break;
    case 0xc0: if (data < 0xa0) { instr_[data] = instrLatch_ & 0xffffffffffffULL; decode(data); } break;
    case 0xe0:
        if (data < 0xa0) { instr_[data] = instrLatch_ & 0xffffffffffffULL; decode(data); }
        writeReg(data, gprLatch_);
        break;
    }
}

void ES5510::decode(int i) {
    static const RamCycle kCycle[8] = {Read, Write, Read, Write, Read, Dump, Read, Write};
    static const RamAccess kAccess[8] = {Delay, Delay, TableA, TableA, TableB, Delay, Io, Io};
    const uint64_t in = instr_[i];
    Dec &d = dec_[i];
    const int rc = int(in >> 3) & 7;
    d.cycle = kCycle[rc];
    d.access = kAccess[rc];
    const OpSel &sel = kOpSel[(in >> 8) & 0x0f];
    d.aluSrc = sel.aluSrc; d.aluDst = sel.aluDst; d.macSrc = sel.macSrc; d.macDst = sel.macDst;
    d.skippable = (in & 0x80) != 0;
    d.accumulate = ((in >> 6) & 1) != 0;
    d.cReg = uint8_t(in >> 32);
    d.dReg = uint8_t(in >> 40);
    d.aReg = uint8_t(in >> 16);
    d.bReg = uint8_t(in >> 24);
    d.op = uint8_t(in >> 12) & 0x0f;
    d.twoOperands = kOperands[d.op] != 1;
    // GPRs, serial ports and constants are read from regs; writes go there for GPRs, to the
    // sink for the constants and for 255; the serial ports and the rest the slow way
    auto rslot = [](uint8_t r) -> int16_t { return r < 0xc0 || (r >= 234 && r <= 241) || r >= 252 ? int16_t(r) : int16_t(-1); };
    auto wslot = [](uint8_t r) -> int16_t { return r < 0xc0 ? int16_t(r) : (r >= 252 ? int16_t(kSink) : int16_t(-1)); };
    d.rA = rslot(d.aReg); d.rB = rslot(d.bReg); d.rC = rslot(d.cReg); d.rD = rslot(d.dReg);
    d.wA = wslot(d.aReg); d.wC = wslot(d.cReg);
    d.load = d.cycle != Write;
    dirty_ = true;
}

// A read of the RAM lands in DIL two instructions later and stays there until the next read;
// it is only needed if an instruction takes DIL (as an operand or register 244) while it is
// there. The program runs from 0 to END every frame, so that is known before it runs; the
// pipeline goes on across the end of the frame into the next one.
void ES5510::analyse() {
    dirty_ = false;
    int len = 160;
    for (int i = 0; i < 160; ++i) if (dec_[i].op == kEnd) { len = i + 1; break; }
    for (int i = 0; i < 160; ++i) dec_[i].load = false;
    for (int j = 0; j < len; ++j) {
        const Dec &d = dec_[j];
        const bool uses = d.macSrc == SrcDelay || (d.op != kEnd && d.aluSrc == SrcDelay) ||
                          d.aReg == 244 || d.bReg == 244 || d.cReg == 244 || d.dReg == 244;
        if (!uses) continue;
        for (int k = j - 2; k > j - 2 - len; --k) {
            const int kk = ((k % len) + len) % len;
            if (dec_[kk].cycle != Write) { dec_[kk].load = true; break; }
        }
    }
    // beyond END (not run while the program is as it is): as before
    for (int i = len; i < 160; ++i) dec_[i].load = dec_[i].cycle != Write;
    length_ = len;
    uint64_t h = 1469598103934665603ULL;
    for (int i = 0; i < 160; ++i) h = (h ^ instr_[i]) * 1099511628211ULL;
    key_ = h;
}

ES5510::Program ES5510::program() {
    if (dirty_) analyse();
    Program p;
    p.length = dec_[length_ - 1].op == kEnd ? length_ : 0;   // 0: no END, nothing to compile
    p.dec = dec_;
    p.key = key_;
    return p;
}

void ES5510::endOfProgram() {
    if (haltLine_) {
        state_ = Halted;
        hostControl_ &= ~0x04;
    }
    s_.c.dbase -= s_.c.memincrement;
    if (s_.c.dbase < 0) s_.c.dbase = s_.c.dlength;
    if (state_ == Running) s_.c.pc = 0;
}

// One sample period: the instructions from PC to END (es5510_frame.h: step), or the compiled
// program when there is one for it and the frame is the ordinary one (from 0 to END, not
// halting).
void ES5510::runFrame() {
    if (state_ == Halted) {
        if (haltLine_) { hostControl_ &= ~0x04; return; }
        state_ = Running;
        hostControl_ |= 0x04;
        s_.c.pc = 0;
    }
    if (dirty_) analyse();
    serialRegs(s_);
    lastCompiled_ = false;
    const Compiled *cf = compiled_.load(std::memory_order_acquire);
    if (cf && cf->fn && cf->key == key_ && !haltLine_ && s_.c.pc == 0 && dec_[length_ - 1].op == kEnd) {
        cf->fn(&s_);
        lastCompiled_ = true;
        return;
    }
    Core &c = s_.c;
    const Dec *pv = &s_.pd;
    uint8_t pc = c.pc;                  // wraps at 256 as the chip's (pc % 160 below)
    for (int n = 0; n < 160; ++n) {
        const unsigned ipc = pc % 160;
        const bool end = step(s_, c, dec_[ipc], pv, ipc, [&] { c.pc = pc; endOfProgram(); pc = c.pc; });
        if (!end) {
            ++pc;
            continue;
        }
        if (state_ == Halted) {   // HALT: finish END (the pending results), empty the DOL FIFO
            if (c.pp.macWrite) {
                const int64_t p = int64_t(sext24(c.pp.c)) * int64_t(sext24(c.pp.e)) * (int64_t(1) << c.mulshift);
                c.machl = pv->accumulate ? p + c.machl : p;
                c.pp.macWrite = false;
            }
            if (c.r1.cycle == Write && !c.r1.io) dram_[c.r1.address & s_.dramMask] = c.dol[0];
            c.dolCount = 0;
            c.r0 = c.r1 = c.r2 = Ram{};
        }
        break;
    }
    c.pc = pc;
    s_.pd = *pv;
}

uint64_t ES5510::fingerprint(bool withDram) const {
    const Core &c = s_.c;
    uint64_t h = 1469598103934665603ULL;
    auto mix = [&](int64_t v) { h = (h ^ uint64_t(v)) * 1099511628211ULL; };
    for (int i = 0; i < 0xc0; ++i) mix(s_.regs[i]);
    for (int i = 0; i < 8; ++i) mix(s_.ser[i]);
    mix(c.machl); mix(c.mov); mix(c.dil); mix(c.memsiz); mix(c.memmask); mix(c.memshift);
    mix(c.dlength); mix(c.abase); mix(c.bbase); mix(c.dbase); mix(c.sigreg); mix(c.mulshift);
    mix(c.ccr); mix(c.cmr); mix(c.dol[0]); mix(c.dol[1]); mix(c.dolCount); mix(c.pc); mix(state_);
    mix(c.pp.a); mix(c.pp.b); mix(c.pp.c); mix(c.pp.e); mix(c.pp.aluWrite); mix(c.pp.macWrite);
    for (const Ram *r : {&c.r0, &c.r1, &c.r2}) { mix(r->address); mix(r->io); mix(r->load); mix(r->cycle); }
    if (withDram) for (size_t i = 0; i < dram_.size(); ++i) if (dram_[i]) { mix(int64_t(i)); mix(dram_[i]); }
    return h;
}

}  // namespace eps
