// eps_host_gfx — pictures on the LCXL3 display (OLED 128 x 64): in the ENV, FILTER, LFO and
// PERFORM menus, turning an envelope, filter or LFO control draws its curve on the stationary
// display, with name and value on the top line. The drawings are eps~'s Launchkey ones
// (common/gfx/lkgfx.h, 128 x 48), placed on rows 12..59; sent as the firmware takes them:
// F0 00 20 29 02 15 09 35 <64 rows x 19 bytes, 7 pixels a byte, bit 6 the leftmost> F7.
// The device answers each picture; the next is sent at most every 60 ms (only the newest).
#include "eps_host.h"
#if __has_include("lkgfx.h")                         // the flat Bela project (dist_native copies it)
#include "lkgfx.h"
#else
#include "../../../../common/gfx/lkgfx.h"
#endif

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>

namespace eps {

// 1 envelope, 2 filter, 3 LFO, 0 none: by the parameter or macro a cell drives
int Host::gfxKind(const LcxCell &c) const {
    const std::string t = c.target;
    if (c.kind == 'e' && t.compare(0, 2, "e_") == 0) return 1;
    if (c.kind == 'm' && t.compare(0, 3, "env") == 0 && t.find("mod") == std::string::npos) return 1;
    if (c.kind == 'm' && t == "keylevel") return 1;
    if ((c.kind == 'e' && (t == "w_fmode" || t == "w_cut1" || t == "w_cut2" || t == "w_res")) ||
        (c.kind == 'm' && (t == "cut2res" || t == "fkey"))) return 2;
    if (c.kind == 'e' && (t == "w_lwave" || t == "w_lspeed" || t == "w_ldepth" || t == "w_ldelay" || t == "w_lmode")) return 3;
    if (c.kind == 'm' && t == "lfodepth") return 3;
    if (c.kind == 'e' && (t == "w_sst" || t == "w_send" || t == "w_lst" || t == "w_lend" || t == "w_lpos" ||
                          t == "w_sstf" || t == "w_sendf" || t == "w_lstf" || t == "w_lendf" || t == "w_lposf")) return 5;
    return 0;
}

// Which envelope a cell shows: ENV1-3 by its name, else the one of the ENV menu.
int Host::gfxEnv(const LcxCell &c) const {
    const std::string t = c.target;
    if (c.kind == 'm' && t.size() > 3 && t.compare(0, 3, "env") == 0 && std::isdigit(static_cast<unsigned char>(t[3]))) return t[3] - '1';
    if (c.kind == 'm' && t == "keylevel") return 2;
    return lcx_.env;
}

void Host::gfxDraw(int kind, int env, const std::string &title, Lcx3::Bytes &out) {
    lkg_t g;
    lkg_clear(&g, title.c_str());
    const Sampler *s = tracks_[sel_].sampler.get();
    const WaveSample *w = nullptr;
    if (s) {
        auto it = s->instrument().waveSamples.find(editor_.ws);
        if (it != s->instrument().waveSamples.end()) w = &it->second;
    }
    if (w && kind == 1) {
        const Envelope &e = env == 2 ? w->ampEnv : (env == 0 ? w->pitchEnv : w->filterEnv);
        auto wd = [](int v) { return 2.0f + 40.0f * std::pow(v / 99.0f, 1.7f); };
        const float lvl[6] = {e.hardLevel[1] / 127.f, e.hardLevel[2] / 127.f, e.hardLevel[3] / 127.f,
                              e.hardLevel[4] / 127.f, std::max(0, e.level5) / 127.f, 0.f};
        const float ws[6] = {wd(e.time[1]), wd(e.time[2]), wd(e.time[3]), wd(e.time[4]), wd(e.time[5]), wd(e.time[6])};
        lkg_env(&g, 6, e.hardLevel[0] / 127.f, lvl, ws, e.mode == 1 ? -1 : 3, 16.0f, nullptr);
    } else if (w && kind == 2) {
        const bool ladder = w->filterMode == 4 || s->engine() == Sampler::kEngineMirage;
        const int mode = w->filterMode & 3;
        const int n1 = ladder ? 4 : (mode & 1) ? 3 : 2, n2 = ladder ? 0 : (mode & 1) ? 1 : 2;
        const bool hp = !ladder && (mode & 2) == 0;
        const float q = ladder ? std::clamp(w->resonance + s->resonance(), 0, 127) / 127.f : 0.f;
        const float f1 = std::clamp(w->filterCutoff[0], 0, 150) / 140.f, f2 = std::clamp(w->filterCutoff[1], 0, 150) / 140.f;
        float v[LKG_W];
        for (int i = 0; i < LKG_W; ++i) {
            const float t = float(i) / (LKG_W - 1);
            const float r1 = std::pow(1000.f, t - f1), r2 = std::pow(1000.f, t - f2);
            float m = 1.f / std::sqrt(1.f + std::pow(r1, 2.f * n1));
            const float d2 = std::sqrt(1.f + std::pow(r2, 2.f * n2));
            m *= hp ? std::pow(r2, float(n2)) / d2 : 1.f / d2;
            if (ladder) m *= 1.f + 6.f * q * q * std::exp(-30.f * (t - f1) * (t - f1));
            v[i] = std::clamp(20.f * std::log10(std::max(m, 1e-6f)), -48.f, 6.f);
        }
        lkg_plot(&g, v, LKG_W, -48.f, 6.f);
        lkg_hdots(&g, 0, LKG_W - 1, int(lroundf(lkg_ly(48.f / 54.f))), 4);
    } else if (w && kind == 5) {                     // the wavesample: its data, the points dotted
        const WaveSample *o = s->instrument().pcmOwner(*w);
        const std::vector<int16_t> none;
        const std::vector<int16_t> &p = o ? o->pcm : none;
        if (!p.empty()) {
            // the whole sample from its start to its end; a short loop zoomed would need more pages
            const size_t a = std::min<size_t>(w->sampleStart, p.size() - 1), b = std::min<size_t>(size_t(w->sampleEnd) + 1, p.size());
            const size_t len = b > a ? b - a : 1;
            const float mid = (LKG_TOP + LKG_BOT) / 2, half = (LKG_BOT - LKG_TOP) / 2;
            for (int x = 0; x < LKG_W; ++x) {
                const size_t i0 = a + len * size_t(x) / LKG_W, i1 = std::max(i0 + 1, a + len * size_t(x + 1) / LKG_W);
                int lo = 0, hi = 0;
                for (size_t i = i0; i < i1 && i < p.size(); ++i) { lo = std::min<int>(lo, p[i]); hi = std::max<int>(hi, p[i]); }
                lkg_line(&g, float(x), mid - hi / 32768.f * half, float(x), mid - lo / 32768.f * half);
            }
            auto mark = [&](uint32_t pos) {
                if (pos < a || pos > b) return;
                lkg_vdots(&g, int((pos - a) * (LKG_W - 1) / len), int(LKG_TOP), int(LKG_BOT), 2);
            };
            if (w->loopMode >= 2) { mark(w->loopStart); mark(w->loopEnd); }
        }
    } else if (kind == 6) {                          // a row's names: 2 columns of 4 (encoders 1-4, 5-8)
        for (int e = 0; e < 8; ++e) {
            const LcxCell &c = lcx_.cell(std::clamp(gfxLegendRow_ - 1, 0, 2), e);
            std::string n = c.kind ? c.name : "-";
            for (char &ch : n) ch = char(std::toupper(static_cast<unsigned char>(ch)));
            if (n.size() > 10) n.erase(std::remove(n.begin(), n.end(), ' '), n.end());   // LOOPMODSRC
            if (n.size() > 10) n.resize(10);
            lkg_text(&g, (e / 4) * 67, 10 + (e % 4) * 9, n.c_str());
        }
    } else if (kind == 7) {                          // a plugin row's 8 names: 2 columns of 4, as kind 6
        for (int e = 0; e < 8; ++e) {
            std::string n = gfxNames_[e].empty() ? "-" : gfxNames_[e];
            for (char &ch : n) ch = char(std::toupper(static_cast<unsigned char>(ch)));
            if (n.size() > 10) n.resize(10);
            lkg_text(&g, (e / 4) * 67, 10 + (e % 4) * 9, n.c_str());
        }
    } else if (kind == 4) {                          // SAMPLE: the level, -57 .. 0 dB over the width
        const int wd = std::clamp(int((gfxLevelDb_ + 57.f) / 57.f * LKG_W), 0, LKG_W);
        lkg_rect(&g, 0, 12, LKG_W, 16);
        if (wd > 0) lkg_fill(&g, 0, 12, wd, 16);
        if (rec_.thresh > 0) lkg_vdots(&g, std::clamp(rec_.thresh * LKG_W / 20, 1, LKG_W - 2), 9, 31, 2);
        lkg_text2(&g, 2, 33, gfxLine2_.c_str());
    } else if (w && kind == 3) {
        const int wave = std::clamp(w->lfoWaveform, 0, 6);
        const float cycles = 1.f + w->lfoSpeed / 14.f, fade = 0.6f * w->lfoDelay / 99.f;
        const float depth = 0.15f + 0.85f * w->lfoDepth / 127.f;
        float v[LKG_W];
        for (int i = 0; i < LKG_W; ++i) {
            const float t = float(i) / (LKG_W - 1);
            const float ph = std::fmod(t * cycles, 1.f);
            const float tri = ph < 0.5f ? 4.f * ph - 1.f : 3.f - 4.f * ph;
            const float sine = std::sin(2.f * float(M_PI) * ph);
            float sv = 0.f;
            switch (wave) {
                case 0: sv = tri; break;
                case 1: sv = 0.5f * (tri + sine); break;
                case 2: sv = sine; break;
                case 3: sv = 0.5f * (tri + 1.f); break;
                case 4: sv = 0.5f * (sine + 1.f); break;
                case 5: sv = 1.f - 2.f * ph; break;
                default: sv = ph < 0.5f ? 1.f : -1.f; break;
            }
            v[i] = sv * (fade > 0.f ? std::clamp(t / fade, 0.f, 1.f) : 1.f) * depth;
        }
        lkg_plot(&g, v, LKG_W, -1.f, 1.f);
        lkg_hdots(&g, 0, LKG_W - 1, int(lroundf(lkg_ly(0.5f))), 4);
    }
    // 128 x 48 (pages of 8 rows) -> 64 rows of 19 bytes, rows 12..59
    out.assign({0xF0, 0x00, 0x20, 0x29, 0x02, 0x15, 0x09, 0x35});
    for (int r = 0; r < 64; ++r) {
        const int y = r - 12;
        for (int b = 0; b < 19; ++b) {
            uint8_t v = 0;
            for (int k = 0; k < 7; ++k) {
                const int x = b * 7 + k;
                if (y >= 0 && y < LKG_H && x < LKG_W && (g.fb[y >> 3][x] >> (y & 7) & 1)) v |= uint8_t(0x40 >> k);
            }
            out.push_back(v);
        }
    }
    out.push_back(0xF7);
}

// A menu opened (ENV, FILTER, LFO): its curve at once (with the lock held).
void Host::gfxMenu() {
    if (lcx_.mode != Lcx3::Edit || lcx_.cmdOpen || lcx_.legend) return;
    const std::string id = lcx_.current().id;
    const int kind = id == "ENV" ? 1 : id == "FILTER" ? 2 : id == "LFO" ? 3 : id == "WAVE" ? 5 : 0;
    if (!kind) return;
    gfxKind_ = kind;
    gfxEnvNow_ = lcx_.env;
    gfxTitle_ = kind == 1 ? "ENV" + std::to_string(lcx_.env + 1) : id;
    gfxPending_ = true;
}

// After a cell changed (with the lock held): its picture, sent from tick.
void Host::gfxCell(const LcxCell &c, const std::string &name, const std::string &value) {
    const int kind = gfxKind(c);
    if (!kind || lcx_.mode != Lcx3::Edit || lcx_.cmdOpen) return;
    gfxKind_ = kind;
    gfxEnvNow_ = gfxEnv(c);
    gfxTitle_ = up20(name + " " + value);
    gfxPending_ = true;
}

void Host::gfxTick(double nowMs) {
    if (!gfxPending_ || nowMs - gfxSentMs_ < 60.0) return;
    // without the lock: the picture only reads what this (the control) thread alone changes, and
    // drawing a long waveform takes a while
    Lcx3::Bytes b;
    gfxPending_ = false;
    gfxSentMs_ = nowMs;
    gfxDraw(gfxKind_, gfxEnvNow_, gfxTitle_, b);
    send(b);
    gfxShowing_ = true;
    flush();
}

}  // namespace eps
