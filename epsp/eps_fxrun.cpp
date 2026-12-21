// eps_fxrun — see eps_fxrun.h.
#include "eps_fxrun.h"

#include <algorithm>
#include <cmath>

namespace eps {

bool instrumentEffect(const Instrument &in, std::vector<uint8_t> &out) {
    out.clear();
    const size_t size = in.image.size() * 2;
    if (size < 648) return false;
    auto byte = [&](size_t i) { return uint8_t(uint16_t(in.image[i / 2]) >> ((i & 1) ? 0 : 8)); };
    const uint32_t off = uint32_t(byte(647) >> 4 & 15) << 20 | uint32_t(byte(644)) << 12 |
                         uint32_t(byte(646)) << 4 | (byte(647) & 15);
    if (off < 648 || off + 8 > size) return false;
    const uint32_t len = (uint32_t(byte(off + 2) << 8 | byte(off + 3)) >> 4) << 12 |
                         (uint32_t(byte(off) << 8 | byte(off + 1)) >> 4);
    if (len < 0x100 || off + len > size) return false;
    out.resize(len);
    for (uint32_t i = 0; i < len; ++i) out[i] = byte(off + i);
    return true;
}

void FxRunner::reset() {
    clock_ = next_ = t0_ = t1_ = 0;
    std::fill(prev_, prev_ + 6, 0.f);
    o0_[0] = o0_[1] = o1_[0] = o1_[1] = 0;
    asleep_ = false;
    quietIn_ = quietOut_ = 0;
    lastL_ = lastR_ = 0;
}

void FxRunner::process(double sr, const float *const *in, int n, float *el, float *er) {
    if (!m.loaded()) {
        std::fill(el, el + n, 0.f);
        std::fill(er, er + n, 0.f);
        return;
    }
    constexpr float kQuiet = 1.0f / 65536.f;
    bool silent = true;
    for (int c = 0; c < 6 && silent; ++c)
        for (int i = 0; i < n; ++i)
            if (std::fabs(in[c][i]) >= kQuiet) { silent = false; break; }
    if (!silent || !idleOn) { quietIn_ = 0; asleep_ = false; }
    else quietIn_ += n;
    if (asleep_) {
        std::fill(el, el + n, o1_[0]);
        std::fill(er, er + n, o1_[1]);
        return;
    }
    bool outQuiet = true;
    const double step = sr / m.rate();
    auto pcm = [](float v) {
        v *= 32768.f;
        return int16_t(v > 32767.f ? 32767 : (v < -32768.f ? -32768 : std::lrint(v)));
    };
    for (int i = 0; i < n; ++i) {
        float cur[6];
        for (int k = 0; k < 6; ++k) cur[k] = in[k][i];
        while (next_ <= clock_ + 1.0) {
            const float f = float(next_ - clock_);
            int16_t s6[6];
            for (int k = 0; k < 6; ++k) s6[k] = pcm(prev_[k] + (cur[k] - prev_[k]) * f);
            int16_t ol, orr;
            m.frame(s6, ol, orr);
            if ((ol != lastL_ || orr != lastR_) && (std::abs(ol) > 8 || std::abs(orr) > 8)) outQuiet = false;
            lastL_ = ol;
            lastR_ = orr;
            o0_[0] = o1_[0]; o0_[1] = o1_[1];
            o1_[0] = ol / 32768.f; o1_[1] = orr / 32768.f;
            t0_ = t1_;
            t1_ = next_;
            next_ += step;
        }
        std::copy(cur, cur + 6, prev_);
        clock_ += 1.0;
        const double span = t1_ - t0_;
        float g = span > 0 ? float((clock_ - 1.0 - t0_) / span) : 1.f;
        g = g < 0.f ? 0.f : (g > 1.f ? 1.f : g);
        el[i] = o0_[0] + (o1_[0] - o0_[0]) * g;
        er[i] = o0_[1] + (o1_[1] - o0_[1]) * g;
    }
    if (clock_ > 1e9) { clock_ -= 1e9; next_ -= 1e9; t0_ -= 1e9; t1_ -= 1e9; }
    quietOut_ = outQuiet ? quietOut_ + n : 0;
    if (idleOn && quietIn_ > 0) {
        const double memory = double(m.esp().delayWords()) / m.rate() + 0.5;
        if (quietIn_ >= memory * sr && quietOut_ >= 0.5 * sr) asleep_ = true;
    }
}

}  // namespace eps
