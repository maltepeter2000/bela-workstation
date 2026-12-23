// eps_host_cmd — the command pages of the native host (Shift + menu pad on the LCXL3), in the
// order Peter set on 2026-12-21 (epsp-kommandos-2026-12-21.txt): everything that changes sample
// data under WAVE, in groups (Page Up / Down), the command on R1 E1, its parameters on E2-E8.
// Play runs it. What it shows (Peter, 2026-12-22, claude/epsp-command-feedback.md): commands that
// change how a wavesample sounds give OLD / NEW (Track < / > compare, Play keeps, Shift + Play
// cancels); those that only make, copy, trim or append are done at once with a confirmation;
// deleting or replacing something asks first ("...?  PLAY = YES", Shift + Play: no).
// Every command of the list is native (MAKE SCALE last, 2026-12-21; REDUCE TO SIMPLE dropped:
// there is no SIMPLE instrument any more, Peter 2026-12-22).
#include "eps_host.h"
#include "eps_wave.h"
#include "eps_envtpl.h"
#include "eps_record.h"
#include "eps_ptable.h"
#include <dirent.h>
#include <fstream>
#include <sstream>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace eps {

namespace {

// A parameter of a command: which WaveArgs field, its range, how it is shown.
enum class Arg { Depth, Zone, Zone50, Range, Rate, ScaleStart, ScaleEnd, Smooth, ToLayer, WithData,
                 ToWs, Balance, Clip, TwMode, TwFrames, TwCycle, Template, ToTrack, ToEnv, FxFile,
                 PtKey, PtNote, PtFine, PtLo, PtHi, PtSteps, PtInterval, PtRoot, PtFile, PtDegs, PtDeg, PtDegInt, ChopSens, ChopLimit, SnapWhich, RsKey, RsTime, RsOut, TwFile, TwMode2,
                 AsSrc, AsLo, AsHi, AsCount, AsVel, AsHold, AsRel, AsRoot, AsLoop, AsSize, AsCh, AsIn, AsRate };
// commands the host does itself (not waveCommand): wave = -2 - Special
enum Special { kWsInfo, kEnvTemplate, kEnvCopy, kEnvPaste, kEnvRestore, kInstNew, kInstCopy, kInstDelete, kInstSave,
               kFxLoad, kFxToBank, kFxToInst, kFxSaveBank, kFxDelInst,
               kPtEdit, kPtCopy, kPtDelete, kPtExtrapolate, kPtEqual, kPtScala, kPtRestore, kPtScale,
               kChop, kSnapZero, kCopyLayerParams, kResample, kLoadLayer, kAutoSample };
constexpr int sp(Special s) { return -2 - int(s); }

struct CmdDef {
    const char *group, *name;
    int wave;                       // WaveCmd, -1: not native yet
    std::vector<Arg> args;
};

using W = WaveCmd;
const std::vector<CmdDef> &waveCmds() {
    static const std::vector<CmdDef> k = {
        {"WAVESAMPLES", "NEW WS", int(W::NewWs), {}},
        {"WAVESAMPLES", "COPY WS", int(W::CopyWs), {Arg::ToLayer, Arg::WithData}},
        {"WAVESAMPLES", "DELETE WS", int(W::DeleteWs), {}},
        {"WAVESAMPLES", "COPY PARAMETERS", int(W::CopyParams), {Arg::ToWs}},
        {"WAVESAMPLES", "WS INFORMATION", sp(kWsInfo), {}},
        {"CUT", "TRUNCATE", int(W::Truncate), {}},
        {"CUT", "CHOP", sp(kChop), {Arg::ChopSens, Arg::ChopLimit}},
        {"CUT", "SNAP TO ZERO", sp(kSnapZero), {Arg::SnapWhich}},
        {"LOOP", "CROSSFADE LOOP", int(W::CrossFade), {Arg::Depth, Arg::Zone}},
        {"LOOP", "REVERSE XFADE", int(W::ReverseXFade), {Arg::Depth, Arg::Zone}},
        {"LOOP", "ENSEMBLE XFADE", int(W::EnsembleXFade), {Arg::Depth, Arg::Zone}},
        {"LOOP", "BOWTIE XFADE", int(W::BowtieXFade), {Arg::Depth, Arg::Zone50}},
        {"LOOP", "BIDIR XFADE", int(W::BidirXFade), {Arg::Zone50}},
        {"LOOP", "MAKE LOOP LONGER", int(W::LoopLonger), {Arg::Zone}},
        {"LOOP", "SYNTH LOOP", int(W::SynthLoop), {Arg::Smooth}},
        {"LEVEL", "NORMALIZE", int(W::Normalize), {Arg::Range}},
        {"LEVEL", "FADE IN", int(W::FadeIn), {Arg::Range}},
        {"LEVEL", "FADE OUT", int(W::FadeOut), {Arg::Range}},
        {"LEVEL", "VOLUME SMOOTHING", int(W::Smooth), {Arg::Range, Arg::Smooth}},
        {"LEVEL", "SCALE DATA", int(W::Scale), {Arg::Range, Arg::ScaleStart, Arg::ScaleEnd}},
        {"DATA", "REVERSE DATA", int(W::Reverse), {Arg::Range}},
        {"DATA", "INVERT DATA", int(W::Invert), {Arg::Range}},
        {"DATA", "CLEAR DATA", int(W::Clear), {Arg::Range}},
        {"DATA", "REPLICATE DATA", int(W::Replicate), {Arg::Range}},
        {"DATA", "COPY DATA", int(W::CopyData), {Arg::Range, Arg::ToWs}},
        {"DATA", "ADD DATA", int(W::AddData), {Arg::Range, Arg::ToWs, Arg::Clip}},
        {"COMBINE", "MIX WS", int(W::Mix), {Arg::ToWs, Arg::Balance}},
        {"COMBINE", "MERGE WS", int(W::Merge), {Arg::ToWs, Arg::Zone}},
        {"COMBINE", "SPLICE WS", int(W::Splice), {Arg::ToWs}},
        {"CONVERT", "CONVERT RATE", int(W::ConvertRate), {Arg::Rate}},
        {"CONVERT", "RESAMPLE W EFFECT", sp(kResample), {Arg::RsKey, Arg::RsTime, Arg::RsOut}},
        {"CREATE", "MAKE TRANSWAVE", int(W::Transwave), {Arg::TwMode, Arg::TwFrames, Arg::TwCycle}},
    };
    return k;
}
const std::vector<CmdDef> &layerCmds() {
    static const std::vector<CmdDef> k = {
        {"LAYER", "NEW LAYER", int(W::NewLayer), {}},
        {"LAYER", "COPY LAYER", int(W::CopyLayer), {Arg::WithData}},
        {"LAYER", "DELETE LAYER", int(W::DeleteLayer), {}},
        {"LAYER", "COPY LAYER PARAMS", sp(kCopyLayerParams), {Arg::ToLayer}},
        {"LAYER", "LOAD LAYER", sp(kLoadLayer), {Arg::TwFile, Arg::TwMode2}},   // (TRANSWAVES/, eps_host_twlib)
    };
    return k;
}
const std::vector<CmdDef> &notYet(const char *menu) {
    static std::vector<CmdDef> inst = {{"INST", "CREATE NEW INST", sp(kInstNew), {}},
                                       {"INST", "COPY INSTRUMENT", sp(kInstCopy), {Arg::ToTrack}},
                                       {"INST", "DELETE INSTRUMENT", sp(kInstDelete), {}},
                                       {"INST", "SAVE INSTRUMENT", sp(kInstSave), {}},
                                       {"INST", "AUTO SAMPLE", sp(kAutoSample),   // (eps_host_auto.cpp)
                                        {Arg::AsSrc, Arg::AsLo, Arg::AsHi, Arg::AsCount, Arg::AsVel, Arg::AsHold, Arg::AsRel}},
                                       {"INST", "AUTO SMPL SETUP", sp(kAutoSample),
                                        {Arg::AsRoot, Arg::AsLoop, Arg::AsSize, Arg::AsCh, Arg::AsIn, Arg::AsRate}}};
    static std::vector<CmdDef> pitch = {{"PITCH", "EDIT PITCH TABLE", sp(kPtEdit), {Arg::PtKey, Arg::PtNote, Arg::PtFine}},
                                        {"PITCH", "COPY PITCH TABLE", sp(kPtCopy), {Arg::ToTrack}},
                                        {"PITCH", "DELETE PITCH TABLE", sp(kPtDelete), {}},
                                        {"PITCH", "EXTRAPOLATE", sp(kPtExtrapolate), {Arg::PtLo, Arg::PtHi}},
                                        {"PITCH", "MAKE EQUAL", sp(kPtEqual), {Arg::PtSteps, Arg::PtInterval, Arg::PtRoot}},
                                        {"PITCH", "MAKE SCALE", sp(kPtScale), {Arg::PtDegs, Arg::PtDeg, Arg::PtDegInt, Arg::PtRoot}},
                                        {"PITCH", "LOAD SCALA", sp(kPtScala), {Arg::PtFile, Arg::PtRoot}},
                                        {"PITCH", "RESTORE TABLE", sp(kPtRestore), {}}};
    static std::vector<CmdDef> env = {{"ENV", "TEMPLATE", sp(kEnvTemplate), {Arg::Template}},
                                      {"ENV", "COPY ENVELOPE", sp(kEnvCopy), {}},
                                      {"ENV", "PASTE ENVELOPE", sp(kEnvPaste), {Arg::ToEnv}},
                                      {"ENV", "RESTORE", sp(kEnvRestore), {}}};
    static std::vector<CmdDef> fx = {{"FX", "LOAD EFFECT", sp(kFxLoad), {Arg::FxFile}},
                                     {"FX", "COPY TO BANK", sp(kFxToBank), {}},
                                     {"FX", "COPY TO INST", sp(kFxToInst), {}},
                                     {"FX", "SAVE BANK EFFECT", sp(kFxSaveBank), {}},
                                     {"FX", "DELETE INST EFFECT", sp(kFxDelInst), {}}};
    static std::vector<CmdDef> none;
    if (!std::strcmp(menu, "INST")) return inst;
    if (!std::strcmp(menu, "PITCH")) return pitch;
    if (!std::strcmp(menu, "ENV")) return env;
    if (!std::strcmp(menu, "FX") || !std::strcmp(menu, "FXEDIT")) return fx;
    return none;
}
const std::vector<CmdDef> &cmdsOf(const char *menu) {
    if (!std::strcmp(menu, "WAVE")) return waveCmds();
    if (!std::strcmp(menu, "LAYER")) return layerCmds();
    return notYet(menu);
}

const char *argName(Arg a) {
    switch (a) {
        case Arg::Depth: return "DEPTH";
        case Arg::Zone: case Arg::Zone50: return "FADE ZONE";
        case Arg::Range: return "RANGE";
        case Arg::Rate: return "NEW RATE";
        case Arg::ScaleStart: return "START";
        case Arg::ScaleEnd: return "END";
        case Arg::Smooth: return "SMOOTH";
        case Arg::ToLayer: return "TO LAYER";
        case Arg::WithData: return "COPY";
        case Arg::ToWs: return "TO WS";
        case Arg::Balance: return "BALANCE";
        case Arg::Clip: return "CLIP PREVENT";
        case Arg::TwMode: return "MODE";
        case Arg::TwFrames: return "WAVES";
        case Arg::TwCycle: return "LENGTH";
        case Arg::Template: return "TEMPLATE";
        case Arg::ToTrack: return "TO TRACK";
        case Arg::ToEnv: return "TO ENV";
        case Arg::FxFile: return "FILE";
        case Arg::PtKey: return "KEY";
        case Arg::PtNote: return "NOTE";
        case Arg::PtFine: return "FINE";
        case Arg::PtLo: return "LO";
        case Arg::PtHi: return "HI";
        case Arg::PtSteps: return "STEPS";
        case Arg::PtInterval: return "INTERVAL";
        case Arg::PtRoot: return "ROOT";
        case Arg::PtFile: return "SCALA FILE";
        case Arg::PtDegs: return "DEGREES";
        case Arg::PtDeg: return "DEGREE";
        case Arg::PtDegInt: return "INTERVAL";
        case Arg::ChopSens: return "SENS";
        case Arg::ChopLimit: return "LIMIT";
        case Arg::SnapWhich: return "POINTS";
        case Arg::RsKey: return "KEY";
        case Arg::RsTime: return "TIME";
        case Arg::RsOut: return "OUTPUT";
        case Arg::TwFile: return "FILE";
        case Arg::TwMode2: return "MODE";
        case Arg::AsSrc: return "SOURCE";
        case Arg::AsLo: return "LO KEY";
        case Arg::AsHi: return "HI KEY";
        case Arg::AsCount: return "SAMPLES";
        case Arg::AsVel: return "VEL LAYERS";
        case Arg::AsHold: return "HOLD";
        case Arg::AsRel: return "RELEASE";
        case Arg::AsRoot: return "KEYS";
        case Arg::AsLoop: return "LOOP";
        case Arg::AsSize: return "SIZE";
        case Arg::AsCh: return "EXT MIDI";
        case Arg::AsIn: return "EXT INPUT";
        case Arg::AsRate: return "RATE";
    }
    return "?";
}

}  // namespace

// ---- the command page ---------------------------------------------------------------------

const void *Host::cmdDef() const {
    const auto &l = cmdsOf(cmdMenu_.c_str());
    return l.empty() ? nullptr : &l[size_t(std::clamp(cmdPick_, 0, int(l.size()) - 1))];
}

std::string Host::cmdArgText(int k) {
    const CmdDef *c = static_cast<const CmdDef *>(cmdDef());
    if (!c || k < 0 || k >= int(c->args.size())) return "";
    const WaveArgs &a = wargs_;
    char b[32];
    switch (c->args[size_t(k)]) {
        case Arg::Depth: std::snprintf(b, sizeof b, "%.1f DB", scaleDepthDb(a.depth)); return b;
        case Arg::Zone: case Arg::Zone50: return std::to_string(a.zone) + "%";
        case Arg::Range: {
            static const char *const r[4] = {"SAMPLE", "LOOP", "START TO LOOP", "LOOP TO END"};
            return r[std::clamp(int(a.range), 0, 3)];
        }
        case Arg::Rate: std::snprintf(b, sizeof b, "%.1f KHZ", sampleRateOfIndex(kRecordRateIndex[std::clamp(a.rate, 0, 6)]) / 1000.0); return b;
        case Arg::ScaleStart: return std::to_string(a.scaleStart) + "%";
        case Arg::ScaleEnd: return std::to_string(a.scaleEnd) + "%";
        case Arg::Smooth: {
            static const char *const s[5] = {"VERY FINE", "FINE", "MEDIUM", "COARSE", "VERY COARSE"};
            return s[std::clamp(a.smooth, 0, 4)];
        }
        case Arg::ToLayer: return "LAYER " + std::to_string(a.toLayer + 1);
        case Arg::WithData: return a.withData ? "PARAMS+DATA" : "PARAMS";
        case Arg::ToWs: return "WS " + std::to_string(a.toWs);
        case Arg::Balance: return std::to_string(a.balance);
        case Arg::Clip: return a.clipPrevent ? "ON" : "OFF";
        case Arg::TwMode: {
            static const char *const m[3] = {"RAW", "SPECTRAL", "MORPH"};
            return m[std::clamp(a.twMode, 0, 2)];
        }
        case Arg::TwFrames: return std::to_string(a.twFrames);
        case Arg::TwCycle: return std::to_string(128 << std::clamp(a.twCycle, 0, 2));
        case Arg::Template: {
            const auto &t = envTemplates();
            return t.empty() ? "-" : t[size_t(std::clamp(envTpl_, 0, int(t.size()) - 1))].name;
        }
        case Arg::ToTrack: return "TRACK " + std::to_string(toTrack_ + 1);
        case Arg::ToEnv: return "ENV" + std::to_string(toEnv_ + 1);
        case Arg::FxFile: return fxFiles_.empty() ? "NO FILES" : fxFiles_[size_t(std::clamp(fxFilePick_, 0, int(fxFiles_.size()) - 1))].name;
        case Arg::PtKey: return ptNoteName(pt_.key);
        case Arg::PtNote: case Arg::PtFine: {
            const PitchTable *t = ptTable();
            if (!t) return "STANDARD";
            const double n = t->note(std::clamp(pt_.key - 21, 0, 87));
            char nb[24];
            std::snprintf(nb, sizeof nb, "%s %+d/64", ptNoteName(int(n)).c_str(), int(std::lround((n - std::floor(n)) * 64)));
            return nb;
        }
        case Arg::PtLo: return ptNoteName(pt_.lo);
        case Arg::PtHi: return ptNoteName(pt_.hi);
        case Arg::PtSteps: return std::to_string(pt_.steps);
        case Arg::PtInterval: return intervalText(pt_.interval);
        case Arg::PtRoot: return ptNoteName(pt_.root);
        case Arg::PtFile: return ptFiles_.empty() ? "NO .SCL FILES" : ptFiles_[size_t(std::clamp(pt_.file, 0, int(ptFiles_.size()) - 1))].first;
        case Arg::PtDegs: ptDegrees(); return std::to_string(pt_.deg.size());
        case Arg::PtDeg: ptDegrees(); return std::to_string(pt_.degPick + 1) + " OF " + std::to_string(pt_.deg.size());
        case Arg::PtDegInt: ptDegrees(); return intervalText(pt_.deg[size_t(pt_.degPick)]);
        case Arg::ChopSens: return std::to_string(rec_.chopSens);
        case Arg::ChopLimit: return std::to_string(rec_.chopLimit);
        case Arg::SnapWhich: {
            static const char *const kSn[3] = {"START", "END", "START+END"};
            return kSn[std::clamp(snapWhich_, 0, 2)];
        }
        case Arg::RsKey: return a.rsKey <= 20 ? "ROOT KEY" : ptNoteName(a.rsKey);
        case Arg::RsTime: { char tb[16]; std::snprintf(tb, sizeof tb, "%.1f S", a.rsTime / 10.0); return tb; }
        case Arg::RsOut: {
            static const char *const kO[3] = {"L+R", "LEFT", "RIGHT"};
            return kO[std::clamp(a.rsOut, 0, 2)];
        }
        case Arg::TwFile: return twFiles_.empty() ? "NO TRANSWAVES" : twFiles_[size_t(std::clamp(twFilePick_, 0, int(twFiles_.size()) - 1))].first;
        case Arg::TwMode2: return twMode_ ? "REPLACE" : "ADD";
        case Arg::AsSrc: {
            if (as_.src <= 8) return "EXT";
            const Track &S = tracks_[std::clamp(as_.src, 9, 16) - 1];
            return "T" + std::to_string(as_.src) + " " + (S.plug ? up20(S.plug->name()) : std::string("NO PLUGIN"));
        }
        case Arg::AsLo: return ptNoteName(as_.lo);
        case Arg::AsHi: return ptNoteName(as_.hi);
        case Arg::AsCount: return std::to_string(asNotes().size());
        case Arg::AsVel: return std::to_string(as_.vel);
        case Arg::AsHold: case Arg::AsRel: {
            char tb[16];
            std::snprintf(tb, sizeof tb, "%.1f S", (c->args[size_t(k)] == Arg::AsHold ? as_.hold : as_.rel) / 10.0);
            return tb;
        }
        case Arg::AsRoot: return as_.root ? "BOTTOM" : "CENTER";
        case Arg::AsLoop: return as_.loop ? "ON" : "OFF";
        case Arg::AsSize: { char tb[16]; std::snprintf(tb, sizeof tb, "%.1f MB", as_.size / 10.0); return tb; }
        case Arg::AsCh: return "CH " + std::to_string(as_.ch);
        case Arg::AsIn: {
            static const char *const kI[3] = {"IN 1", "IN 2", "IN 1+2"};
            return kI[std::clamp(as_.in, 0, 2)];
        }
        case Arg::AsRate: std::snprintf(b, sizeof b, "%.1f KHZ", sampleRateOfIndex(kRecordRateIndex[std::clamp(rec_.rate, 0, 6)]) / 1000.0); return b;
    }
    return "";
}

void Host::cmdArgStep(int k0, int d) {
    const int k = k0;
    const CmdDef *c = static_cast<const CmdDef *>(cmdDef());
    if (!c || k < 0 || k >= int(c->args.size())) return;
    WaveArgs &a = wargs_;
    const int s = d > 0 ? 1 : -1;
    switch (c->args[size_t(k)]) {
        case Arg::Depth: a.depth = std::clamp(a.depth + s, 0, 5); break;
        case Arg::Zone: a.zone = std::clamp(a.zone + d, 1, 99); break;
        case Arg::Zone50: a.zone = std::clamp(a.zone + d, 1, 50); break;
        case Arg::Range: a.range = WaveRange(std::clamp(int(a.range) + s, 0, 3)); break;
        case Arg::Rate: a.rate = std::clamp(a.rate + s, 0, 6); break;
        case Arg::ScaleStart: a.scaleStart = std::clamp(a.scaleStart + d, 0, 200); break;
        case Arg::ScaleEnd: a.scaleEnd = std::clamp(a.scaleEnd + d, 0, 200); break;
        case Arg::Smooth: a.smooth = std::clamp(a.smooth + s, 0, 4); break;
        case Arg::ToLayer: {
            const Instrument *in = editInstrument();
            const int n = in ? int(in->layers.size()) : 1;
            a.toLayer = std::clamp(a.toLayer + s, 0, std::max(0, n - 1));
            break;
        }
        case Arg::WithData: a.withData = s > 0; break;
        case Arg::ToWs: {                            // through the instrument's wavesamples
            const Instrument *in = editInstrument();
            if (!in || in->waveSamples.empty()) break;
            std::vector<int> ws;
            for (const auto &w : in->waveSamples) ws.push_back(w.first);
            auto it = std::find(ws.begin(), ws.end(), a.toWs);
            int i = it == ws.end() ? 0 : int(it - ws.begin()) + s;
            a.toWs = ws[size_t(std::clamp(i, 0, int(ws.size()) - 1))];
            break;
        }
        case Arg::Balance: a.balance = std::clamp(a.balance + d * 4, -127, 127); break;
        case Arg::Clip: a.clipPrevent = s > 0; break;
        case Arg::TwMode: a.twMode = std::clamp(a.twMode + s, 0, 2); break;
        case Arg::TwFrames: a.twFrames = std::clamp(a.twFrames + s * 8, 8, 64); break;
        case Arg::TwCycle: a.twCycle = std::clamp(a.twCycle + s, 0, 2); break;
        case Arg::Template: envTpl_ = std::clamp(envTpl_ + s, 0, std::max(0, int(envTemplates().size()) - 1)); break;
        case Arg::ToTrack: toTrack_ = std::clamp(toTrack_ + s, 0, kTracks - 1); break;
        case Arg::ToEnv: toEnv_ = std::clamp(toEnv_ + s, 0, 2); break;
        case Arg::FxFile: fxFilePick_ = std::clamp(fxFilePick_ + s, 0, std::max(0, int(fxFiles_.size()) - 1)); break;
        case Arg::PtKey: pt_.key = std::clamp(pt_.key + s, 21, 108); break;
        case Arg::PtNote: case Arg::PtFine: {          // EDIT PITCH TABLE: the key's note, now
            PitchTable *t = ptTable(true);
            if (!t) break;
            const int key = std::clamp(pt_.key - 21, 0, 87);
            t->set(key, t->note(key) + (c->args[size_t(k0)] == Arg::PtNote ? s : s / 64.0));
            ptTouched();
            break;
        }
        case Arg::PtLo: pt_.lo = std::clamp(pt_.lo + s, 21, 108); break;
        case Arg::PtHi: pt_.hi = std::clamp(pt_.hi + s, 21, 108); break;
        case Arg::PtSteps: pt_.steps = std::clamp(pt_.steps + s, 1, 72); break;
        case Arg::PtInterval: pt_.interval = std::clamp(pt_.interval + s, 0, int(intervalList().size()) - 1); break;
        case Arg::PtRoot: pt_.root = std::clamp(pt_.root + s, 21, 108); break;
        case Arg::PtFile: pt_.file = std::clamp(pt_.file + s, 0, std::max(0, int(ptFiles_.size()) - 1)); break;
        case Arg::PtDegs: {                            // MAKE SCALE: more degrees repeat the octave
            ptDegrees();
            const int n = std::clamp(int(pt_.deg.size()) + s, 1, 24);
            pt_.deg.resize(size_t(n), intervalIndex(2, 1));
            pt_.degPick = std::min(pt_.degPick, n - 1);
            break;
        }
        case Arg::PtDeg: ptDegrees(); pt_.degPick = std::clamp(pt_.degPick + s, 0, int(pt_.deg.size()) - 1); break;
        case Arg::PtDegInt: {
            ptDegrees();
            int &v = pt_.deg[size_t(pt_.degPick)];
            v = std::clamp(v + s, 0, int(intervalList().size()) - 1);
            break;
        }
        case Arg::ChopSens: rec_.chopSens = std::clamp(rec_.chopSens + s, 1, 10); break;
        case Arg::ChopLimit: rec_.chopLimit = std::clamp(rec_.chopLimit + s, 2, 32); break;
        case Arg::SnapWhich: snapWhich_ = std::clamp(snapWhich_ + s, 0, 2); break;
        case Arg::RsKey: a.rsKey = std::clamp(a.rsKey + s, 20, 108); break;
        case Arg::RsTime: a.rsTime = std::clamp(a.rsTime + d, 1, 300); break;
        case Arg::RsOut: a.rsOut = std::clamp(a.rsOut + s, 0, 2); break;
        case Arg::TwFile: twFilePick_ = std::clamp(twFilePick_ + d, 0, std::max(0, int(twFiles_.size()) - 1)); break;
        case Arg::TwMode2: twMode_ = s > 0 ? 1 : 0; break;
        case Arg::AsSrc: if (!as_.phase) as_.src = std::clamp(as_.src + s, 8, 16); break;
        case Arg::AsLo: if (!as_.phase) as_.lo = std::clamp(as_.lo + d, 21, 108); break;
        case Arg::AsHi: if (!as_.phase) as_.hi = std::clamp(as_.hi + d, 21, 108); break;
        case Arg::AsCount: if (!as_.phase) as_.count = std::clamp(int(asNotes().size()) + s, 1, 88); break;
        case Arg::AsVel: if (!as_.phase) as_.vel = std::clamp(as_.vel + s, 1, 8); break;
        case Arg::AsHold: if (!as_.phase) as_.hold = std::clamp(as_.hold + d, 1, 100); break;
        case Arg::AsRel: if (!as_.phase) as_.rel = std::clamp(as_.rel + d, 1, 100); break;
        case Arg::AsRoot: if (!as_.phase) as_.root = s > 0 ? 1 : 0; break;
        case Arg::AsLoop: if (!as_.phase) as_.loop = s > 0 ? 1 : 0; break;
        case Arg::AsSize: if (!as_.phase) as_.size = std::clamp(as_.size + s, 1, 20); break;
        case Arg::AsCh: if (!as_.phase) as_.ch = std::clamp(as_.ch + s, 1, 16); break;
        case Arg::AsIn: if (!as_.phase) as_.in = std::clamp(as_.in + s, 0, 2); break;
        case Arg::AsRate: if (!as_.phase) rec_.rate = std::clamp(rec_.rate + s, 0, 6); break;
    }
}

std::string Host::cmdArgName(int k) {
    const CmdDef *c = static_cast<const CmdDef *>(cmdDef());
    if (!c || k < 0 || k >= int(c->args.size())) return "-";
    return argName(c->args[size_t(k)]);
}

void Host::cmdShow() {
    const CmdDef *c = static_cast<const CmdDef *>(cmdDef());
    std::string state = !c ? "NO COMMANDS" : c->wave == -1 ? "NOT YET" : "PLAY=RUN";
    if (c && c->wave == sp(kAutoSample)) state = as_.phase ? "PLAY = STOP" : asNeed() + " PLAY";
    if (cmdOld_) state = cmdShowingOld_ ? "OLD  PLAY=KEEP" : "NEW  PLAY=KEEP";
    show(std::string("CMD ") + (c ? c->group : cmdMenu_.c_str()), c ? c->name : "-", state);
    labelControls();
}

// The encoders of the command page: R1 E1 the command, R1 E2-E8 its parameters.
void Host::cmdLabels(const std::function<void(int, const std::string &, const std::string &)> &label) {
    const CmdDef *c = static_cast<const CmdDef *>(cmdDef());
    label(Lcx3::kEncoderTarget, "COMMAND", c ? c->name : "-");
    for (int e = 1; e < 24; ++e) {
        const int k = e - 1;
        const bool has = e < 8 && c && k < int(c->args.size());
        label(Lcx3::kEncoderTarget + e, has ? cmdArgName(k) : "-", has ? cmdArgText(k) : "");
    }
}

void Host::cmd(const std::vector<std::string> &w) {
    if (w.size() < 2) return;
    const std::string &a = w[1];
    auto num = [&](size_t i) { return i < w.size() ? std::atoi(w[i].c_str()) : 0; };
    if (a != "run") cmdAsk_ = -1;                     // anything but Play: the question is off
    if (a == "open") {
        if (cmdOld_) cmdEnd(false);
        cmdMenu_ = w.size() > 2 ? w[2] : "";
        cmdPick_ = 0;
        if (editInstrument()) {
            wargs_.toLayer = editor_.layer;
            wargs_.toWs = editor_.ws;
        }
        toEnv_ = editor_.env;
        toTrack_ = sel_;
        if (cmdMenu_ == "PITCH") ptScanFiles();
        if (cmdMenu_ == "LAYER") twScanFiles();
        cmdShow();
    } else if (a == "pick" || a == "group") {
        if (cmdOld_) return;                          // first KEEP or CANCEL
        const auto &l = cmdsOf(cmdMenu_.c_str());
        if (l.empty()) return;
        const int d = num(2) > 0 ? 1 : -1;
        if (a == "pick") cmdPick_ = std::clamp(cmdPick_ + d, 0, int(l.size()) - 1);
        else {                                        // the first command of the next / previous group
            int i = cmdPick_;
            const std::string g = l[size_t(i)].group;
            if (d > 0) { while (i < int(l.size()) && l[size_t(i)].group == g) ++i; if (i >= int(l.size())) i = cmdPick_; }
            else {
                while (i > 0 && l[size_t(i)].group == g) --i;
                const std::string g2 = l[size_t(i)].group;
                while (i > 0 && l[size_t(i - 1)].group == g2) --i;
            }
            cmdPick_ = i;
        }
        cmdShow();
    } else if (a == "arg") {
        const int r = num(2), e = num(3), d = encTame(num(4));   // (raw deltas ran too fast, Peter 2026-12-23)
        if (r != 0 || e < 1 || cmdOld_) return;
        cmdArgStep(e - 1, d);
        ctlTarget_ = Lcx3::kEncoderTarget + e;
        pop(cmdArgName(e - 1), cmdArgText(e - 1));
    } else if (a == "run") cmdRun();
    else if (a == "old" || a == "new") {
        if (!cmdOld_) return;
        const bool old = a == "old";
        if (old != cmdShowingOld_) { std::swap(tracks_[sel_].sampler, cmdOld_); cmdShowingOld_ = old; }
        cmdShow();
    } else if (a == "keep") cmdEnd(true);
    else if (a == "cancel") {
        if (as_.phase) { std::lock_guard<std::mutex> g(mu_); asCancel(); return; }   // AUTO SAMPLE running: stop
        const bool had = cmdOld_ != nullptr;
        cmdEnd(false);
        showMenu();
        if (had) pop("COMMAND", "OLD KEPT");
    }
}

// The question a command asks before it runs, "" none (lock held).
std::string Host::cmdQuestion() {
    const CmdDef *c = static_cast<const CmdDef *>(cmdDef());
    if (!c) return "";
    const Track &T = tracks_[sel_];
    const Sampler *s = T.sampler.get();
    if (c->wave == int(WaveCmd::DeleteWs) && s) return "DELETE WS " + std::to_string(editor_.wsPosition(s->instrument())) + "?";
    if (c->wave == int(WaveCmd::DeleteLayer) && s) return "DELETE LAYER " + std::to_string(editor_.layer + 1) + "?";
    if (c->wave == sp(kInstNew) && s) return "REPLACE " + T.name + "?";
    if (c->wave == sp(kInstCopy) && s && toTrack_ != sel_ && tracks_[toTrack_].sampler)
        return "REPLACE TRACK " + std::to_string(toTrack_ + 1) + "?";
    if (c->wave == sp(kInstDelete) && s) return "DELETE " + T.name + "?";
    if (c->wave == sp(kFxDelInst) && s) return "DELETE INST EFFECT?";
    if (c->wave == sp(kAutoSample) && !as_.phase && s) return "REPLACE " + T.name + "?";
    if (c->wave == sp(kLoadLayer) && s && twMode_) return "REPLACE LAYER " + std::to_string(editor_.layer + 1) + "?";
    if (c->wave == sp(kPtCopy) && s && toTrack_ != sel_ && tracks_[toTrack_].sampler) {
        const Instrument &d = tracks_[toTrack_].sampler->instrument();
        for (int l = 0; l < int(d.layers.size()); ++l)
            if (layerPitchTable(d, l) >= 0) return "REPLACE TABLE TRACK " + std::to_string(toTrack_ + 1) + "?";
    }
    return "";
}

// Called without the lock: the command runs on a copy (seconds for some), only the swap of the
// samplers takes the lock.
void Host::cmdRun() {
    std::unique_lock<std::mutex> g(mu_);
    const CmdDef *c = static_cast<const CmdDef *>(cmdDef());
    Sampler *s = tracks_[sel_].sampler.get();
    if (!c || cmdOld_) return;
    if (c->wave == -1) { pop(c->name, "NOT YET"); return; }
    {   // deleting or replacing: asked first, the second Play runs it
        const std::string q = cmdQuestion();
        if (!q.empty() && !(cmdAsk_ == cmdPick_ && cmdAskMenu_ == cmdMenu_)) {
            cmdAsk_ = cmdPick_;
            cmdAskMenu_ = cmdMenu_;
            show(std::string("CMD ") + c->group, q, "PLAY = YES");
            return;
        }
        cmdAsk_ = -1;
    }
    if (c->wave <= -2 && c->wave != sp(kChop) && c->wave != sp(kLoadLayer)) { cmdSpecial(-2 - c->wave, c->name); return; }
    if (!s) { pop(c->name, "NO INSTRUMENT"); return; }
    show(std::string("CMD ") + c->group, c->name, "DATA BEING PROCESSED");
    // on a copy: the instrument as it plays stays until KEEP
    Instrument base = s->instrument();
    int sel = editor_.ws, selLayer = editor_.layer;
    const int layer = editor_.layer, engine = s->engine(), patch = s->patch();
    const WaveArgs args = wargs_;
    const int k = sel_, chopSens = rec_.chopSens, chopLimit = rec_.chopLimit;
    const int oldPos = editor_.wsPosition(base), oldLayer = editor_.layer;
    const WaveCmd wc = WaveCmd(c->wave);
    // made, copied, trimmed, appended, deleted: done at once (the sound of what was there stays)
    const std::string twPath = twFiles_.empty() ? "" : twFiles_[size_t(std::clamp(twFilePick_, 0, int(twFiles_.size()) - 1))].second;
    const std::string twName = twFiles_.empty() ? "" : twFiles_[size_t(std::clamp(twFilePick_, 0, int(twFiles_.size()) - 1))].first;
    const int twAt = twMode_ ? layer : -1;
    const bool direct = c->wave == sp(kChop) || c->wave == sp(kLoadLayer) || wc == WaveCmd::NewWs || wc == WaveCmd::CopyWs || wc == WaveCmd::DeleteWs ||
                        wc == WaveCmd::CopyParams || wc == WaveCmd::Truncate || wc == WaveCmd::Splice ||
                        wc == WaveCmd::NewLayer || wc == WaveCmd::CopyLayer || wc == WaveCmd::DeleteLayer;
    int chopCount = 0;
    g.unlock();
    std::string err;
    std::vector<uint8_t> file;
    Instrument out;
    bool ok;
    if (c->wave == sp(kChop)) {                      // CHOP: the wavesample's data cut into a new layer
        ok = false;
        auto it = base.waveSamples.find(sel);
        if (it == base.waveSamples.end()) err = "NO WS";
        else {
            const WaveSample &w = it->second;
            const WaveSample *o = base.pcmOwner(w);
            std::vector<int16_t> pcm;
            if (o) pcm.assign(o->pcm.begin() + std::min<size_t>(w.sampleStart, o->pcm.size()),
                              o->pcm.begin() + std::min<size_t>(size_t(w.sampleEnd) + 1, o->pcm.size()));
            int count = 0;
            const int first = pcm.size() < 64 ? 0 : placeChop(base, -1, false, pcm, w.sampleRateIndex, w.rootNote, chopSens, chopLimit, count, err);
            chopCount = count;
            if (first > 0) {
                sel = first;
                for (size_t l = 0; l < base.layers.size(); ++l)
                    for (uint8_t key : base.layers[l].keyMap) if (key == first) selLayer = int(l);
                ok = true;
            } else if (err.empty()) err = "NOTHING TO CHOP";
        }
    } else if (c->wave == sp(kLoadLayer)) ok = twLoadLayer(twPath, base, twAt, selLayer, sel, err);
    else ok = waveCommand(base, layer, sel, WaveCmd(c->wave), args, sel, err, &selLayer);
    ok = ok && buildInstrument(base, file, err) && parseInstrument(file.data(), file.size(), base.name, out, err);
    std::unique_ptr<Sampler> made;
    if (ok) {
        Sampler::Settings set;
        set.sampleRate = cfg_.sampleRate;
        set.maxVoices = Sampler::maxVoicesOf(engine);
        made.reset(new Sampler(set));
        ok = made->load(out, err);
        if (ok) { made->setEngine(engine); made->setPatch(patch); }
    }
    g.lock();
    if (!ok || k != sel_ || cmdOld_) {
        show(std::string("CMD ") + c->group, c->name, up20(err.empty() ? "FAILED" : err));
        return;
    }
    if (direct) {                                    // done: a confirmation, no OLD / NEW
        trash_.push_back(std::move(tracks_[sel_].sampler));
        tracks_[sel_].sampler = std::move(made);
        editor_.layer = wc == WaveCmd::CopyWs ? wargs_.toLayer : selLayer;
        editor_.ws = sel;
        const Instrument &now = tracks_[sel_].sampler->instrument();
        editor_.fit(now);
        fit();
        changed();
        const std::string ws = "WS " + std::to_string(editor_.wsPosition(now));
        std::string done;
        char b[32];
        if (c->wave == sp(kChop)) done = "LAYER " + std::to_string(editor_.layer + 1) + ": " + std::to_string(chopCount) + " SLICES";
        else if (c->wave == sp(kLoadLayer)) done = "LAYER " + std::to_string(editor_.layer + 1) + ": " + twName;
        else switch (wc) {
            case WaveCmd::NewWs: done = ws + " CREATED"; break;
            case WaveCmd::CopyWs: done = "COPIED TO LAYER " + std::to_string(wargs_.toLayer + 1); break;
            case WaveCmd::DeleteWs: done = "WS " + std::to_string(oldPos) + " DELETED"; break;
            case WaveCmd::CopyParams: done = "COPIED TO WS " + std::to_string(args.toWs); break;
            case WaveCmd::Truncate:
                std::snprintf(b, sizeof b, "TRUNCATED, FREE %.0f%%", 100.0 * double(freeWords(now)) / double(kSampleMemoryWords));
                done = b;
                break;
            case WaveCmd::Splice: done = "SPLICED TO WS " + std::to_string(args.toWs); break;
            case WaveCmd::NewLayer: done = "LAYER " + std::to_string(editor_.layer + 1) + " CREATED"; break;
            case WaveCmd::CopyLayer: done = "COPIED TO LAYER " + std::to_string(editor_.layer + 1); break;
            case WaveCmd::DeleteLayer: done = "LAYER " + std::to_string(oldLayer + 1) + " DELETED"; break;
            default: done = "DONE"; break;
        }
        show(std::string("CMD ") + c->group, c->name, done);
        return;
    }
    // NEW plays; the old one waits for OLD / KEEP / CANCEL
    cmdOld_ = std::move(tracks_[sel_].sampler);
    tracks_[sel_].sampler = std::move(made);
    cmdShowingOld_ = false;
    cmdSel_[0] = editor_.layer; cmdSel_[1] = editor_.ws;
    editor_.layer = c->wave == int(WaveCmd::CopyWs) ? wargs_.toLayer : selLayer;
    editor_.ws = sel;
    editor_.fit(tracks_[sel_].sampler->instrument());
    lcx_.status.cmd = 2;
    cmdShow();
}

void Host::cmdEnd(bool keep) {
    if (!cmdOld_) return;
    if (keep == cmdShowingOld_) std::swap(tracks_[sel_].sampler, cmdOld_);   // keep: NEW, cancel: OLD
    if (!keep) { editor_.layer = cmdSel_[0]; editor_.ws = cmdSel_[1]; }
    trash_.push_back(std::move(cmdOld_));            // freed outside the lock (tick)
    cmdOld_.reset();
    cmdShowingOld_ = false;
    lcx_.status.cmd = 0;
    if (Sampler *s = tracks_[sel_].sampler.get()) editor_.fit(s->instrument());
    fit();
    changed();
    if (keep) { cmdShow(); pop("COMMAND", "NEW KEPT"); }
}

// The envelope templates: the ROM's (when the ROM is there), then eps~'s own.
const std::vector<EnvTemplate> &Host::envTemplates() {
    if (envTpls_.empty()) {
        envTpls_ = romEnvTemplates(rom_);
        for (const EnvTemplate &t : ownEnvTemplates()) envTpls_.push_back(t);
    }
    return envTpls_;
}

// The commands the host does itself (called with the lock held, as cmdRun takes it).
void Host::cmdSpecial(int id, const char *name) {
    if (id >= kFxLoad && id <= kFxDelInst) fxSync();   // the effect: its worker idle
    Track &T = tracks_[sel_];
    Sampler *s = T.sampler.get();
    auto envOf = [&](Instrument &in, int e) -> Envelope * {
        auto it = in.waveSamples.find(editor_.ws);
        if (it == in.waveSamples.end()) return nullptr;
        return e == 0 ? &it->second.pitchEnv : e == 1 ? &it->second.filterEnv : &it->second.ampEnv;
    };
    const std::string env = "ENV" + std::to_string(editor_.env + 1);
    switch (Special(id)) {
        case kWsInfo: {
            if (!s) { pop(name, "NO INSTRUMENT"); return; }
            const Instrument &in = s->instrument();
            auto it = in.waveSamples.find(editor_.ws);
            if (it == in.waveSamples.end()) { pop(name, "NO WS"); return; }
            const WaveSample &w = it->second;
            char a[24], b[24];
            std::snprintf(a, sizeof a, "%u SMP %.1fKHZ", w.sampleEnd - w.sampleStart, w.sampleRate / 1000.0);
            std::snprintf(b, sizeof b, "FREE %.0f%%", 100.0 * double(freeWords(in)) / double(kSampleMemoryWords));
            show(std::string("WS ") + std::to_string(editor_.wsPosition(in)) + " " + w.name, a, b);
            return;
        }
        case kEnvTemplate: case kEnvPaste: case kEnvRestore: {
            Instrument *in = editInstrument();
            Envelope *e = in ? envOf(*in, id == kEnvPaste ? toEnv_ : editor_.env) : nullptr;
            if (!e) { pop(name, "NO WS"); return; }
            if (id == kEnvPaste && !envBufSet_) { pop(name, "NOTHING COPIED"); return; }
            const auto &t = envTemplates();
            if (id == kEnvTemplate && t.empty()) { pop(name, "NO TEMPLATES"); return; }
            const Envelope before = *e;
            if (id == kEnvTemplate) *e = envFromTemplate(t[size_t(std::clamp(envTpl_, 0, int(t.size()) - 1))], ++envSeed_);
            else if (id == kEnvPaste) *e = envBuf_;
            else if (envPrevSet_) *e = envPrev_;
            else { pop(name, "NOTHING TO RESTORE"); return; }
            envPrev_ = before;                       // RESTORE swaps back
            envPrevSet_ = true;
            changed();
            pop(name, id == kEnvPaste ? "PASTED TO ENV" + std::to_string(toEnv_ + 1) : id == kEnvRestore ? "RESTORED" : cmdArgText(0));
            return;
        }
        case kEnvCopy: {
            Instrument *in = editInstrument();
            Envelope *e = in ? envOf(*in, editor_.env) : nullptr;
            if (!e) { pop(name, "NO WS"); return; }
            envBuf_ = *e;
            envBufSet_ = true;
            pop(name, env + " COPIED");
            return;
        }
        case kInstNew: case kInstCopy: {
            Instrument in;
            if (id == kInstNew) {                    // as the EPS: one layer with a small square wave
                Instrument blank;
                newInstrument(blank);
                int sel = 0, sl = 0;
                std::string e;
                std::vector<uint8_t> file;
                if (!waveCommand(blank, 0, 0, WaveCmd::NewLayer, wargs_, sel, e, &sl) ||
                    !buildInstrument(blank, file, e) || !parseInstrument(file.data(), file.size(), blank.name, in, e))
                    newInstrument(in);
            }
            else if (s) in = s->instrument();
            else { pop(name, "TRACK EMPTY"); return; }
            const int k = id == kInstNew ? sel_ : toTrack_;
            std::string err;
            Sampler::Settings set;
            set.sampleRate = cfg_.sampleRate;
            std::unique_ptr<Sampler> made(new Sampler(set));
            if (!made->load(in, err)) { pop(name, up20(err)); return; }
            if (tracks_[k].sampler) trash_.push_back(std::move(tracks_[k].sampler));
            tracks_[k].sampler = std::move(made);
            tracks_[k].name = in.name;
            if (id == kInstNew) tracks_[k].file.clear();
            else tracks_[k].file = T.file, tracks_[k].index = T.index;
            if (k == sel_) { editor_.fit(tracks_[k].sampler->instrument()); fit(); }
            changed();
            if (id == kInstNew) show(name, in.name, "LAYER 1 CREATED");
            else show(name, in.name, "COPIED TO TRACK " + std::to_string(k + 1));
            return;
        }
        case kInstDelete:
            if (!s) { pop(name, "TRACK EMPTY"); return; }
            trash_.push_back(std::move(T.sampler));
            T.name.clear();
            T.file.clear();
            changed();
            show(name, "TRACK " + std::to_string(sel_ + 1), "DELETED");
            return;
        case kInstSave:
            saveAsk(nowMs_, true);
            return;
        case kFxLoad: {
            std::string err;
            if (!fxLoadFile(fxFilePick_, err)) { pop(name, err); return; }
            fxAfter_ = true;
            show(name, fxBankName_, "FX = BANK");
            return;
        }
        case kFxToBank: case kFxToInst: {
            fxPark();
            if (!fx_.m.loaded()) { pop(name, "NO EFFECT"); return; }
            if (id == kFxToBank) { fxBank_ = fx_.m.block(); fxBankName_ = fx_.m.name(); fxBankFile_.clear(); changed(); pop(name, "COPIED TO BANK"); return; }
            if (!s) { pop(name, "TRACK EMPTY"); return; }
            Instrument &in = s->editInstrument();
            in.effect = fx_.m.block();
            in.effectSet = true;
            changed();
            pop(name, "COPIED TO INST");
            return;
        }
        case kFxSaveBank: {
            std::string err, path;
            if (!fxSaveBank(err, path)) { pop(name, up20(err)); return; }
            show(name, "SAVED", path.substr(path.find_last_of('/') + 1));
            say("saved " + path);
            return;
        }
        case kChop: case kLoadLayer: return;
        case kAutoSample: asStart(); return;          // (Play again: stops)                         // runs through cmdRun (OLD / NEW)
        case kResample: {                            // played and recorded in real time (eps_host_rec)
            if (!s) { pop(name, "NO INSTRUMENT"); return; }
            const Instrument &in = s->instrument();
            auto it = in.waveSamples.find(editor_.ws);
            if (it == in.waveSamples.end()) { pop(name, "NO WS"); return; }
            rsStart(wargs_.rsKey <= 20 ? it->second.rootNote : wargs_.rsKey, wargs_.rsTime, wargs_.rsOut);
            show(name, "RECORDING", cmdArgText(1));
            return;
        }
        case kSnapZero: {
            Instrument *in = editInstrument();
            if (!in || !in->waveSamples.count(editor_.ws)) { pop(name, "NO WS"); return; }
            auto it = in->waveSamples.find(editor_.ws);
            WaveSample &w = it->second;
            const WaveSample *o = in->pcmOwner(w);
            if (!o || o->pcm.size() < 4) { pop(name, "NO DATA"); return; }
            const auto &p = o->pcm;
            const int64_t last = int64_t(p.size()) - 1;
            auto snap = [&](int64_t pos) {
                auto rising = [&](int64_t q) { return q > 0 && q <= last && p[size_t(q - 1)] < 0 && p[size_t(q)] >= 0; };
                for (int64_t d = 0; d < 4096; ++d) {
                    if (rising(pos - d)) return pos - d;
                    if (rising(pos + d)) return pos + d;
                }
                return pos;
            };
            if (snapWhich_ != 1) w.sampleStart = uint32_t(std::min<int64_t>(snap(w.sampleStart), w.loopStart));
            if (snapWhich_ != 0) w.sampleEnd = uint32_t(std::max<int64_t>(snap(w.sampleEnd), w.loopEnd));
            changed();
            pop(name, snapWhich_ == 0 ? "START SNAPPED" : snapWhich_ == 1 ? "END SNAPPED" : "START/END SNAPPED");
            return;
        }
        case kCopyLayerParams: {
            Instrument *in = editInstrument();
            if (!in || editor_.layer >= int(in->layers.size()) || wargs_.toLayer >= int(in->layers.size())) { pop(name, "NO LAYER"); return; }
            if (wargs_.toLayer == editor_.layer) { pop(name, "SAME LAYER"); return; }
            const Layer &f = in->layers[size_t(editor_.layer)];
            Layer &t = in->layers[size_t(wargs_.toLayer)];
            t.glideMode = f.glideMode; t.delayModByVelocity = f.delayModByVelocity; t.glideTime = f.glideTime;
            t.restrikeDecay = f.restrikeDecay; t.legatoLayer = f.legatoLayer; t.stereoLink = f.stereoLink;
            t.velocityLow = f.velocityLow; t.velocityHigh = f.velocityHigh; t.pitchTable = f.pitchTable; t.delayTime = f.delayTime;
            changed();
            pop(name, "PARAMS TO LAYER " + std::to_string(wargs_.toLayer + 1));
            return;
        }
        case kPtEdit: case kPtCopy: case kPtDelete: case kPtExtrapolate: case kPtEqual: case kPtScala: case kPtRestore: case kPtScale:
            ptRun(id, name);
            return;
        case kFxDelInst: {
            if (!s) { pop(name, "TRACK EMPTY"); return; }
            Instrument &in = s->editInstrument();
            in.effect.clear();
            in.effectSet = true;
            fxEdited_ = false;
            fxAfter_ = true;
            changed();
            pop(name, "INST EFFECT DELETED");
            return;
        }
    }
}

// ---- pitch tables ------------------------------------------------------------------------

std::string Host::ptNoteName(int n) {
    static const char *const k[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return std::string(k[((n % 12) + 12) % 12]) + std::to_string(n / 12 - 2);
}

// The table the selected layer plays (made, STANDARD, if `make` and it has none).
PitchTable *Host::ptTable(bool make) {
    Instrument *in = editInstrument();
    if (!in) return nullptr;
    int t = layerPitchTable(*in, editor_.layer);
    if (t < 0 && make) {
        std::string err;
        ptBackup();
        if (!createPitchTable(*in, editor_.layer, t, err)) { pop("PITCH TABLE", up20(err)); return nullptr; }
    }
    return t >= 0 ? &in->pitchTables[t] : nullptr;
}

void Host::ptDegrees() {
    if (pt_.deg.empty()) {                           // just intonation over the root, as in eps~
        static const int kJust[12][2] = {{16, 15}, {9, 8}, {6, 5}, {5, 4}, {4, 3}, {45, 32}, {3, 2}, {8, 5}, {5, 3}, {9, 5}, {15, 8}, {2, 1}};
        for (const auto &j : kJust) pt_.deg.push_back(std::max(0, intervalIndex(j[0], j[1])));
    }
    pt_.degPick = std::clamp(pt_.degPick, 0, int(pt_.deg.size()) - 1);
}

void Host::ptBackup() {
    if (Instrument *in = editInstrument()) {
        for (int i = 0; i < 8; ++i) ptPrev_[i] = in->pitchTables[i];
        ptPrevLayer_ = in->layers.empty() ? 0 : in->layers[size_t(std::clamp(editor_.layer, 0, int(in->layers.size()) - 1))].pitchTable;
        ptPrevSet_ = true;
    }
}

void Host::ptTouched() {
    if (Instrument *in = editInstrument()) in->pitchTablesSet = true;
    changed();
}

void Host::ptScanFiles() {
    ptFiles_.clear();
    const std::string dir = cfg_.library + "/SCALES";
    if (DIR *d = opendir(dir.c_str())) {
        while (dirent *e = readdir(d)) {
            const std::string n = e->d_name;
            if (n.size() > 4 && (n.compare(n.size() - 4, 4, ".scl") == 0 || n.compare(n.size() - 4, 4, ".SCL") == 0))
                ptFiles_.push_back({n.substr(0, n.size() - 4), dir + "/" + n});
        }
        closedir(d);
    }
    std::sort(ptFiles_.begin(), ptFiles_.end());
}

void Host::ptRun(int id, const char *name) {
    Instrument *in = editInstrument();
    if (!in) { pop(name, "NO INSTRUMENT"); return; }
    std::string err;
    switch (Special(id)) {
        case kPtEdit:
            if (ptTable(true)) { ptTouched(); show(name, "TABLE OF LAYER " + std::to_string(editor_.layer + 1), "KEY: PLAY OR E2"); }
            return;
        case kPtCopy: {
            Track &D = tracks_[toTrack_];
            if (!D.sampler || toTrack_ == sel_) { pop(name, toTrack_ == sel_ ? "SAME TRACK" : "TRACK EMPTY"); return; }
            int t = -1;
            if (!copyPitchTable(*in, editor_.layer, D.sampler->editInstrument(), t, err)) { pop(name, up20(err)); return; }
            D.sampler->editInstrument().pitchTablesSet = true;
            changed();
            pop(name, "COPIED TO TRACK " + std::to_string(toTrack_ + 1));
            return;
        }
        case kPtDelete:
            ptBackup();
            if (!deletePitchTable(*in, editor_.layer, err)) { pop(name, up20(err)); return; }
            ptTouched();
            pop(name, "DELETED, NOW STANDARD");
            return;
        case kPtExtrapolate: {
            PitchTable *t = ptTable(true);
            if (!t) return;
            ptBackup();
            if (!extrapolatePitchTable(*t, pt_.lo, pt_.hi, err)) { pop(name, up20(err)); return; }
            ptTouched();
            pop(name, "EXTRAPOLATED " + ptNoteName(pt_.lo) + "-" + ptNoteName(pt_.hi));
            return;
        }
        case kPtEqual: {
            PitchTable *t = ptTable(true);
            if (!t) return;
            ptBackup();
            equalPitchTable(*t, pt_.steps, intervalList()[size_t(pt_.interval)].cents(), pt_.root);
            ptTouched();
            pop(name, std::to_string(pt_.steps) + " STEPS");
            return;
        }
        case kPtScale: {                             // MAKE SCALE: degree k at its interval over the root
            PitchTable *t = ptTable(true);
            if (!t) return;
            ptDegrees();
            ptBackup();
            std::vector<double> dg;
            for (int i : pt_.deg) dg.push_back(intervalList()[size_t(std::clamp(i, 0, int(intervalList().size()) - 1))].cents());
            scalePitchTable(*t, dg, pt_.root);
            t->name = "SCALE " + std::to_string(pt_.deg.size());
            ptTouched();
            pop(name, std::to_string(pt_.deg.size()) + " DEGREES");
            return;
        }
        case kPtScala: {
            if (ptFiles_.empty()) { pop(name, "NO .SCL IN SCALES"); return; }
            const auto &f = ptFiles_[size_t(std::clamp(pt_.file, 0, int(ptFiles_.size()) - 1))];
            std::ifstream sf(f.second);
            std::stringstream scl;
            scl << sf.rdbuf();
            std::string kbm;
            std::ifstream kf(f.second.substr(0, f.second.size() - 4) + ".kbm");
            if (kf) { std::stringstream k; k << kf.rdbuf(); kbm = k.str(); }
            PitchTable *t = ptTable(true);
            if (!t) return;
            ptBackup();
            if (!scalaPitchTable(*t, scl.str(), kbm, pt_.root, err)) { pop(name, up20(err)); return; }
            ptTouched();
            pop(name, f.first);
            return;
        }
        case kPtRestore:
            if (!ptPrevSet_) { pop(name, "NOTHING TO RESTORE"); return; }
            for (int i = 0; i < 8; ++i) std::swap(in->pitchTables[i], ptPrev_[i]);
            if (!in->layers.empty()) std::swap(in->layers[size_t(std::clamp(editor_.layer, 0, int(in->layers.size()) - 1))].pitchTable, ptPrevLayer_);
            ptTouched();
            pop(name, "RESTORED");
            return;
        default: return;
    }
}

std::string Host::up20(const std::string &s) {
    std::string r = s;
    for (char &c : r) c = char(std::toupper(static_cast<unsigned char>(c)));
    return r.size() > 20 ? r.substr(0, 20) : r;
}

}  // namespace eps
