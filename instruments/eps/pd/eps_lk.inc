void eps_command(t_eps* x, t_symbol* s, int argc, t_atom* argv);

// The Launchkey surface of eps~ (engine/eps_surface.h, pages from tools/eps_pages.py): part of
// eps~.cpp, included after the recorder and the wavesample commands.
//
//   lk 0/1             the surface off / on (eps.i~ switches it on; off: CCs, pads as before)
//   lk edit [0/1]      EDIT (or PLAY); lk mode: switch; lk page <id> (P1 .. E19); lk legend
//   lk sync            send the pad colours and the encoder values again
//   lk pad <note> <velocity>, lk cc <cc> <value>: as from the Launchkey (tests, other controllers)
//   padchannel n       the channel of the pads (eps.i~: argument 2, 10 if none)
// The encoders send CCs of the controller layer's pages on the instrument's channel; the
// values of the page shown go back as CC on the page the Launchkey is on (it takes them,
// so the encoder starts there). The display: one small line, then two big lines of 10
// (the chosen option underlined) or a picture; drawn with lkgfx.

void eps_command_core(t_eps* x, t_symbol* s, int argc, t_atom* argv);

// ---- values of a cell ------------------------------------------------------------------

struct LkRange { int lo, hi; };

LkRange lk_rec_range(const std::string& n) {
    if (n == "rate") return {0, 6};
    if (n == "thresh") return {0, 19};
    if (n == "pre") return {0, 127};
    if (n == "input") return {0, 12};
    if (n == "dest") return {0, 5};
    if (n == "chopsens") return {1, 10};
    if (n == "choplimit") return {2, 32};
    return {0, 1};                                   // monitor
}

// cmd opt: what the option of the command is (volume_smooth: smoothing, copy_ws: the layer)
const char* lk_opt_key(const t_eps* x) {
    const auto c = static_cast<eps::WaveCmd>(x->wave->cmd);
    if (c == eps::WaveCmd::Smooth) return "smooth";
    if (c == eps::WaveCmd::CopyWs) return "layer";
    if (c == eps::WaveCmd::CopyLayer) return "data";
    if (c == eps::WaveCmd::CopyParams || c == eps::WaveCmd::CopyData || c == eps::WaveCmd::AddData ||
        c == eps::WaveCmd::ResampleFx || c == eps::WaveCmd::Mix || c == eps::WaveCmd::Merge || c == eps::WaveCmd::Splice) return "ws";
    return "";
}

// cmd rate: for mix, merge and splice the balance (they keep the rate)
bool lk_balance(const t_eps* x) {
    const auto c = static_cast<eps::WaveCmd>(x->wave->cmd);
    return c == eps::WaveCmd::Mix || c == eps::WaveCmd::Merge || c == eps::WaveCmd::Splice;
}

// The argument a COMMAND cell sets for the command chosen: opt by command, rate as the balance
// of mix / merge / splice, and for MAKE TRANSWAVE range = mode, depth = waves, zone = wave length.
int lk_as_page(const t_eps* x);
std::string lk_xkey(const t_eps* x, std::string n) {
    if (x->lk->cmdArea == 7) return n == "range" ? "envtpl" : n;   // ENV: encoder 2 the template
    if (x->lk->cmdArea == 0) {                                       // INST: AUTO SAMPLE has settings
        const int pg = lk_as_page(x);
        if (n == "cmd" || !pg) return n == "cmd" ? n : "";
        static const std::map<std::string, std::string> kAs = {{"range", "assrc"}, {"depth", "aslo"}, {"zone", "ashi"},
            {"sstart", "ascount"}, {"send", "asvel"}, {"rate", "ashold"}, {"opt", "asrel"}};
        static const std::map<std::string, std::string> kAs2 = {{"range", "asch"}, {"depth", "asin"}, {"zone", "asloop"},
            {"sstart", "asroot"}, {"send", "assize"}, {"rate", "asrate"}};
        const auto& m = pg == 1 ? kAs : kAs2;
        const auto it = m.find(n);
        return it == m.end() ? "" : it->second;
    }
    if (x->lk->cmdArea == 3)                                         // PITCH: by command
        return n == "cmd" || n.rfind("pt", 0) == 0 ? n : std::string(pt_arg(x->lk->cmdPick, n));
    if (n == "opt") n = lk_opt_key(x);
    if (n == "rate" && lk_balance(x)) n = "balance";
    if (static_cast<eps::WaveCmd>(x->wave->cmd) == eps::WaveCmd::Transwave) {
        if (n == "range") return "twmode";
        if (n == "depth") return "frames";
        if (n == "zone") return "cycle";
    }
    if (static_cast<eps::WaveCmd>(x->wave->cmd) == eps::WaveCmd::ResampleFx) {   // RESAMPLE WITH EFFECT
        if (n == "range") return "rskey";
        if (n == "depth") return "rstime";
        if (n == "zone") return "rsout";
    }
    return n;
}
const char* lk_xlabel(const t_eps* x, const eps::PageCell& c) {
    if (c.kind != 'x') return c.longName;
    const std::string k = lk_xkey(x, c.target);
    if (k == "envtpl") return "TEMPLATE";
    if (k == "pttrack") return "TO TRACK";
    if (k == "ptlo") return "SOURCE LO";
    if (k == "pthi") return "SOURCE HI";
    if (k == "ptsteps") return "STEPS";
    if (k == "ptint") return "INTERVAL";
    if (k == "ptroot") return "ROOT KEY";
    if (k == "ptdegs") return "DEGREES";
    if (k == "ptdeg") return "DEGREE";
    if (k == "ptdegint") return "DEG INTERV";
    if (k == "ptfile") return "SCALA FILE";
    if (k == "twmode") return "TW MODE";
    if (k == "frames") return "TW WAVES";
    if (k == "cycle") return "WAVE LEN";
    if (k == "balance") return "BALANCE";
    if (k == "rskey") return "KEY";
    if (k == "assrc") return "SOURCE";
    if (k == "aslo") return "LOW KEY";
    if (k == "ashi") return "HIGH KEY";
    if (k == "ascount") return "SAMPLES";
    if (k == "asvel") return "VEL LAYERS";
    if (k == "ashold") return "HOLD";
    if (k == "asrel") return "RELEASE";
    if (k == "asch") return "EXT MIDI CH";
    if (k == "asin") return "EXT INPUT";
    if (k == "asloop") return "LOOP";
    if (k == "asroot") return "KEY ZONE";
    if (k == "assize") return "MAX SIZE";
    if (k == "asrate") return "RATE";
    if (k == "rstime") return "REC TIME";
    if (k == "rsout") return "OUTPUT";
    if (k == "ws" && static_cast<eps::WaveCmd>(x->wave->cmd) == eps::WaveCmd::ResampleFx) return "TO WS";
    return c.longName;
}

LkRange lk_cmd_range(const t_eps* x, std::string n) {
    n = lk_xkey(x, n);
    if (n == "envtpl") return {0, std::max(0, int(g_envTemplates.size()) - 1)};
    if (n.rfind("pt", 0) == 0) { const PtRange r = pt_range(n); return {r.lo, r.hi}; }
    if (n == "twmode") return {0, 2};
    if (n == "frames") return {8, 64};
    if (n == "cycle") return {0, 2};
    if (n == "balance") return {-127, 127};
    if (n == "rskey") return {20, 108};
    if (n == "assrc") return {8, 16};
    if (n == "asch") return {1, 16};
    if (n == "asin") return {0, 3};
    if (n == "asloop" || n == "asroot") return {0, 1};
    if (n == "assize") return {1, 20};
    if (n == "asrate") return {0, 6};
    if (n == "aslo" || n == "ashi") return {21, 108};
    if (n == "ascount") return {1, 88};
    if (n == "asvel") return {1, 8};
    if (n == "ashold" || n == "asrel") return {1, 100};
    if (n == "rstime") return {1, 300};
    if (n == "rsout") return {0, 2};
    if (n == "ws" && static_cast<eps::WaveCmd>(x->wave->cmd) == eps::WaveCmd::ResampleFx) return {0, 127};
    if (n == "cmd") return {0, static_cast<int>(eps::WaveCmd::Count) - 1};
    if (n == "range") return {0, 3};
    if (n == "depth") return {0, 5};
    if (n == "zone") return {1, 99};
    if (n == "sstart" || n == "send") return {0, 200};
    if (n == "rate") return {0, 6};
    if (n == "smooth") return {0, 4};
    if (n == "layer") return {1, 8};
    if (n == "data") return {0, 1};
    if (n == "ws") return {1, 127};
    return {0, 0};
}

int lk_rec_value(const t_eps* x, const std::string& n) {
    const Recorder& R = *x->rec;
    if (n == "rate") return R.rate;
    if (n == "thresh") return R.thresh;
    if (n == "pre") return R.pre;
    if (n == "input") return R.input;
    if (n == "dest") return R.dest;
    if (n == "chopsens") return R.chopSens;
    if (n == "choplimit") return R.chopLimit;
    if (n == "filter") return R.filter ? 1 : 0;
    return R.monitor ? 1 : 0;
}

int lk_cmd_value(const t_eps* x, std::string n) {
    const eps::WaveArgs& A = x->wave->args;
    n = lk_xkey(x, n);
    if (n == "envtpl") return x->envTpl;
    if (n.rfind("pt", 0) == 0) return pt_value(const_cast<t_eps*>(x), n);
    if (n == "twmode") return A.twMode;
    if (n == "frames") return A.twFrames;
    if (n == "cycle") return A.twCycle;
    if (n == "balance") return A.balance;
    if (n == "rskey") return A.rsKey;
    if (n.rfind("as", 0) == 0) {
        const AutoS& S = *x->autos;
        if (n == "assrc") return S.src;
        if (n == "aslo") return S.lo;
        if (n == "ashi") return S.hi;
        if (n == "ascount") return S.count;
        if (n == "asvel") return S.vel;
        if (n == "ashold") return S.hold;
        if (n == "asrel") return S.rel;
        if (n == "asch") return S.ch;
        if (n == "asin") return S.in;
        if (n == "asloop") return S.loop;
        if (n == "asroot") return S.root;
        if (n == "assize") return S.size;
        if (n == "asrate") return x->rec->rate;
    }
    if (n == "rstime") return A.rsTime;
    if (n == "rsout") return A.rsOut;
    if (n == "cmd") return x->wave->cmd;
    if (n == "range") return static_cast<int>(A.range);
    if (n == "depth") return A.depth;
    if (n == "zone") return A.zone;
    if (n == "sstart") return A.scaleStart;
    if (n == "send") return A.scaleEnd;
    if (n == "rate") return A.rate;
    if (n == "smooth") return A.smooth;
    if (n == "layer") return A.toLayer + 1;
    if (n == "data") return A.withData ? 1 : 0;
    if (n == "ws") return A.toWs;
    return 0;
}

int lk_to127(LkRange r, int v) {
    Control c{"", 'S', r.lo, r.hi, r.lo, "", ""};
    return to127(c, v);
}
int lk_from127(LkRange r, int v) {
    Control c{"", 'S', r.lo, r.hi, r.lo, "", ""};
    return from127(c, v);
}

std::string lk_up(std::string s, size_t n);

// f: parameter <k> of the effect page shown: its index in the effect's parameters, or -1
int lk_fx_param(const t_eps* x, const eps::PageCell& c) {
    if (c.kind != 'f' || !x->fx->m.loaded()) return -1;
    const std::vector<int> cells = fx_cells(x->fx->m);
    const size_t i = size_t(x->fx->page * 8 + std::atoi(c.target));
    return i < cells.size() ? cells[i] : -1;
}

// The name of an effect parameter in four letters: CH WET LEV 2 -> CWL2, REVERB MIX -> REVM
std::string lk_fx_short(const std::string& name) {
    std::vector<std::string> w;
    std::string cur;
    for (char ch : lk_up(name, 32)) {
        if (ch == ' ') { if (!cur.empty()) w.push_back(cur); cur.clear(); }
        else cur += ch;
    }
    if (!cur.empty()) w.push_back(cur);
    if (w.empty()) return "--";
    if (w.size() > 4) w.resize(4);
    std::string s = w[0].substr(0, 5 - w.size());
    for (size_t k = 1; k < w.size(); ++k) s += w[k][0];
    return s;
}

bool lk_cell_valid(const t_eps* x, const eps::PageCell& c) {
    if (c.kind == 'f') return lk_fx_param(x, c) >= 0;
    if (c.kind == 'e') return x->sampler && eps::Editor::find(c.target) >= 0;
    if (c.kind == 'q') return x->sampler != nullptr;
    if (c.kind == 'x' && x->lk->cmdArea == 3)        // PITCH: the command and its arguments
        return !std::strcmp(c.target, "cmd") || *pt_arg(x->lk->cmdPick, c.target);
    if (c.kind == 'x' && x->lk->cmdArea == 7)        // ENV: only the command and the template
        return !std::strcmp(c.target, "cmd") || (!std::strcmp(c.target, "range") && !g_envTemplates.empty());
    if (c.kind == 'x' && x->lk->cmdArea == 0) return !lk_xkey(x, c.target).empty();   // INST
    if (c.kind == 'x' && !std::strcmp(c.target, "opt")) return *lk_opt_key(x) != 0;
    if (c.kind == 's') return x->sampler && !x->editor->layerWaveSamples(x->sampler->instrument()).empty();
    if (c.kind == 't') return true;
    if (c.kind == 'y') {
        const int m = x->fx->mode;
        if (!std::strcmp(c.target, "sel")) return (m >= 3 && !g_fxRomList.empty()) || (m == 2 && fx_file_count() > 0);
        if (!std::strcmp(c.target, "file")) return m == 2 && fx_file_count() > 0;
        return true;                             // cmd
    }
    return c.kind == 'c' || c.kind == 'r' || c.kind == 'x';
}

// FX CMD: the commands, in the order of Surface::fxCmd
const char* const kFxCmdNames[eps::Surface::kFxCmds] = {"LOAD EFFECT", "COPY TO BANK", "COPY TO INST",
                                                       "SAVE BANK EFFECT", "DELETE INST EFFECT"};

const char* const kTrkCmdNames[eps::Surface::kTrkCmds] = {"DELETE TRACK", "SAVE BANK"};

// CMD: the commands of each area, as the EPS's COMMAND pages (wave >= 0: a wavesample command
// of eps_wave, else msg: a message, INST's)
struct LkCmd { const char* name; int wave; const char* msg; };
const std::vector<LkCmd>& lk_cmds(int area) {
    using W = eps::WaveCmd;
    auto w = [](W c) { return LkCmd{eps::waveCmdName(c), int(c), nullptr}; };
    static const std::vector<LkCmd> kInst = {{"SAVE INST", -1, "save"}, {"DELETE INST", -1, "instdelete"},
                                             {"SAVE BANK", -1, "banksave"}, {"DEL INST FX", -1, "fxdelete"},
                                             {"AUTO SAMPLE", -1, "autosample start"},
                                             {"AUTO SMPL SETUP", -1, "autosample start"}};
    static const std::vector<LkCmd> kLayer = {w(W::NewLayer), w(W::CopyLayer), w(W::DeleteLayer)};
    static const std::vector<LkCmd> kWave = {w(W::NewWs), w(W::CopyWs), w(W::DeleteWs), w(W::Truncate),
        w(W::CrossFade), w(W::ReverseXFade), w(W::EnsembleXFade), w(W::BowtieXFade), w(W::BidirXFade),
        w(W::LoopLonger), w(W::SynthLoop), w(W::ConvertRate), w(W::CopyParams), w(W::Transwave), w(W::ResampleFx)};
    static const std::vector<LkCmd> kLfo = {w(W::Clear), w(W::CopyData), w(W::Replicate), w(W::Reverse),
        w(W::Invert), w(W::AddData), w(W::Scale)};
    static const std::vector<LkCmd> kAmp = {w(W::Normalize), w(W::Smooth), w(W::Mix), w(W::Merge),
        w(W::Splice), w(W::FadeIn), w(W::FadeOut)};
    // in the order of kPtEdit ... kPtRestore (eps~.cpp)
    static const std::vector<LkCmd> kPitch = {{"EDIT PITCH TABLE", -1, "ptable edit"}, {"COPY PITCH TABLE", -1, "ptable copy"},
                                              {"DELETE PITCH TABLE", -1, "ptable delete"}, {"EXTRAPOLATE TABLE", -1, "ptable extrapolate"},
                                              {"MAKE EQUAL", -1, "ptable equal"}, {"MAKE SCALE", -1, "ptable scale"},
                                              {"LOAD SCALA", -1, "ptable scala"}, {"RESTORE TABLE", -1, "ptable restore"}};
    static const std::vector<LkCmd> kEnv = {{"TEMPLATE", -1, "env template"}, {"RESTORE ENV", -1, "env restore"},
                                            {"COPY ENV", -1, "env copy"}, {"PASTE ENV", -1, "env paste"}};
    static const std::vector<LkCmd> kNone;
    switch (area) {
        case 0: return kInst;
        case 1: return kLayer;
        case 2: return kWave;
        case 3: return kPitch;
        case 5: return kAmp;
        case 6: return kLfo;
        case 7: return kEnv;
        default: return kNone;
    }
}
const LkCmd* lk_cmd_now(const t_eps* x) {
    const auto& l = lk_cmds(x->lk->cmdArea);
    return l.empty() ? nullptr : &l[size_t(std::clamp(x->lk->cmdPick, 0, int(l.size()) - 1))];
}
// INST: AUTO SAMPLE (1: source, keys, layers, times) or AUTO SMPL SETUP (2: EXT channel and
// input, loop, key zone, size, rate); both run it. 0: another command.
int lk_as_page(const t_eps* x) {
    if (x->lk->cmdArea != 0) return 0;
    const LkCmd* k = lk_cmd_now(x);
    if (!k || !k->msg || std::strcmp(k->msg, "autosample start")) return 0;
    return std::strcmp(k->name, "AUTO SAMPLE") ? 2 : 1;
}
const char* const kAreaCmdNames[8] = {"INST", "LAYER", "WAVE", "PITCH", "FILTER", "AMP", "LFO", "ENV"};

int lk_n127(int k, int n) { return n <= 1 ? 0 : std::clamp(k * 127 / (n - 1), 0, 127); }
int lk_k127(int v, int n) { return n <= 0 ? 0 : std::clamp(v * n / 128, 0, n - 1); }

int lk_cell_get(t_eps* x, const eps::PageCell& c) {
    if (!lk_cell_valid(x, c)) return 0;
    switch (c.kind) {
        case 'c': {
            const Control* k = find_control(c.target);
            return k ? to127(*k, x->value[control_index(k)]) : 0;
        }
        case 'e': return x->editor->get127(x->sampler->editInstrument(), eps::Editor::find(c.target));
        case 'r': return lk_to127(lk_rec_range(c.target), lk_rec_value(x, c.target));
        case 'x':
            if (!std::strcmp(c.target, "cmd")) return lk_n127(x->lk->cmdPick, int(lk_cmds(x->lk->cmdArea).size()));
            return lk_to127(lk_cmd_range(x, c.target), lk_cmd_value(x, c.target));
        case 'f': return fx_to127(x->fx->m.params()[size_t(lk_fx_param(x, c))]);
        case 't': {
            const Part& P = x->parts[x->sel];
            const std::string n = c.target;
            if (n == "sel") return lk_n127(x->sel, kParts);
            if (n == "ch") return lk_n127(P.channel, 17);
            if (n == "pan") return std::clamp(P.pan + 64, 0, 127);
            if (n == "out") return lk_n127(P.out, trk_out_count());
            if (n == "fx") return P.fx ? 127 : 0;
            if (n == "vol") return P.vol;
            if (n == "mout") return lk_n127(P.mout, 17);
            if (n.compare(0, 4, "send") == 0) return P.send[std::clamp(n[4] - '1', 0, 2)];
            return lk_n127(x->lk->trkCmd, eps::Surface::kTrkCmds);
        }
        case 's': {
            const eps::Instrument& in = x->sampler->instrument();
            return lk_n127(x->editor->wsPosition(in) - 1, int(x->editor->layerWaveSamples(in).size()));
        }
        case 'y': {
            const t_eps::Fx& F = *x->fx;
            if (!std::strcmp(c.target, "cmd")) return lk_n127(x->lk->fxCmd, eps::Surface::kFxCmds);
            if (F.mode >= 3) return lk_n127(F.mode - 3, int(g_fxRomList.size()));
            const int cnt = fx_file_count(), pick = std::clamp(F.pick, 0, cnt - 1);
            if (!std::strcmp(c.target, "sel")) return lk_n127(fx_folder_of(pick), int(fx_folders().size()));
            int first = 0, num = 0;
            fx_folder_span(pick, first, num);
            return lk_n127(pick - first, num);
        }
        case 'q': { const PtRange r = pt_range(c.target); return lk_to127({r.lo, r.hi}, pt_value(x, c.target)); }
        default: return 0;
    }
}

// The value as the display shows it; names: true if it is one of a list (underlined).
std::string lk_cell_text(t_eps* x, const eps::PageCell& c, bool& names) {
    names = false;
    if (c.kind == '-') return "NOT YET";
    if (c.kind == 'k' || c.kind == 'a') return c.target;
    if (!lk_cell_valid(x, c)) return "--";
    if (c.kind == 's') return "WS " + std::to_string(x->editor->wsPosition(x->sampler->instrument()));
    if (c.kind == 't') {
        const Part& P = x->parts[x->sel];
        const std::string n = c.target;
        names = n != "pan" && n != "vol" && n.compare(0, 4, "send") != 0;
        if (n.compare(0, 4, "send") == 0) return std::to_string(P.send[std::clamp(n[4] - '1', 0, 2)]);
        if (n == "sel") return std::to_string(x->sel + 1) + " " + part_name(x, x->sel);
        if (n == "ch") return P.channel ? std::to_string(P.channel) : "KEYS ONLY";
        if (n == "vol") return std::to_string(P.vol);
        if (n == "mout") return P.mout ? "CH " + std::to_string(P.mout) : "OFF";
        if (n == "pan") return trk_pan_name(P.pan);
        if (n == "out") {                            // FX1 / FX2: what the bus does in the effect playing
            std::string o = trk_out_name(P.out);
            if (P.out == kOutFX1 && x->fx->m.loaded() && x->fx->mode != 0) {   // what bus 1 does
                std::string legend, b1, b2;
                g_fxCats.category(fx_mode_name(x, x->fx->mode), &legend);
                if (legend.empty()) g_fxCats.category(x->fx->m.name(), &legend);
                if (!legend.empty()) {
                    eps::fxBusSplit(legend, b1, b2);
                    o += " " + b1;
                }
            }
            return o;
        }
        if (n == "fx") return P.fx ? "ON" : "OFF";
        return kTrkCmdNames[std::clamp(x->lk->trkCmd, 0, eps::Surface::kTrkCmds - 1)];
    }
    if (c.kind == 'y') {
        names = true;
        if (!std::strcmp(c.target, "cmd")) return kFxCmdNames[std::clamp(x->lk->fxCmd, 0, eps::Surface::kFxCmds - 1)];
        if (x->fx->mode >= 3) return fx_mode_name(x, x->fx->mode);
        const int pick = std::clamp(x->fx->pick, 0, fx_file_count() - 1);
        if (!std::strcmp(c.target, "sel")) return rel_name(fx_folder_text(g_fxFileList[size_t(pick)].folder));
        return fx_file_name(pick);
    }
    if (c.kind == 'f') {
        const auto& p = x->fx->m.params()[size_t(lk_fx_param(x, c))];
        names = !p.items.empty();
        return fx_value_text(p);
    }
    switch (c.kind) {
        case 'c': {
            const Control* k = find_control(c.target);
            names = k->names[0] != 0;
            return value_text(*k, x->value[control_index(k)]);
        }
        case 'e': {
            const int id = eps::Editor::find(c.target);
            const char* kind = eps::kEditParams[id].kind;
            names = std::strchr(kind, '|') != nullptr || !std::strcmp(kind, "src");
            return x->editor->text(x->sampler->editInstrument(), id);
        }
        case 'r': {
            const std::string n = c.target;
            const int v = lk_rec_value(x, n);
            static const char* const kIn[13] = {"INLET", "IN 1", "IN 2", "IN 1+2", "RESAMPLE", "TRACK 9", "TRACK 10",
                                                "TRACK 11", "TRACK 12", "TRACK 13", "TRACK 14", "TRACK 15", "TRACK 16"};
            names = n != "thresh" && n != "pre" && n != "chopsens" && n != "choplimit";
            if (n == "chopsens" || n == "choplimit") return std::to_string(v);
            if (n == "rate") return rate_text(rec_rate_hz(*x->rec));
            if (n == "input") return kIn[v];
            if (n == "dest") return kDestNames[v];
            if (n == "monitor" || n == "filter") return v ? "ON" : "OFF";
            if (n == "pre") return std::to_string(v) + "MS";
            return v ? std::to_string(v) : "OFF";
        }
        case 'x': {
            const std::string n = lk_xkey(x, c.target);
            const int v = lk_cmd_value(x, n);
            if (n.rfind("pt", 0) == 0) return pt_text(x, n, names);
            if (n == "envtpl") {
                names = true;
                return v >= 0 && v < int(g_envTemplates.size()) ? g_envTemplates[size_t(v)].name : "--";
            }
            if (n == "twmode") { names = true; return v == 2 ? "MORPH" : v ? "SPECTRAL" : "RAW"; }
            if (n == "cycle") return std::to_string(128 << v);
            if (n == "frames") return std::to_string(v);
            if (n == "balance") return v == 0 ? "EQUAL" : (v < 0 ? "SRC " : "DEST ") + std::to_string(std::abs(v));
            if (n == "rskey") { names = v <= 20; return v <= 20 ? "ROOT KEY" : pt_note_name(v); }
            if (n == "assrc") {
                names = true;
                if (v <= 8) return "EXT MIDI";
                const std::string p = x->parts[std::clamp(v, 9, 16) - 1].plugin;
                return "TRK " + std::to_string(v) + " " + (p.empty() ? "--" : lk_up(p, 8));
            }
            if (n == "asin") { names = true; static const char* const kI[4] = {"INLET", "IN 1", "IN 2", "IN 1+2"}; return kI[std::clamp(v, 0, 3)]; }
            if (n == "asloop") { names = true; return v ? "ON" : "OFF"; }
            if (n == "asroot") { names = true; return v ? "FROM ROOT" : "AROUND"; }
            if (n == "assize") { char b[16]; std::snprintf(b, sizeof b, "%.1fMB", v / 10.0); return b; }
            if (n == "asrate") { names = true; return rate_text(eps::sampleRateOfIndex(eps::kRecordRateIndex[v])); }
            if (n == "aslo" || n == "ashi") return pt_note_name(v);
            if (n == "ashold" || n == "asrel") { char b[16]; std::snprintf(b, sizeof b, "%.1fS", v / 10.0); return b; }
            if (n == "rstime") { char b[16]; std::snprintf(b, sizeof b, "%.1fS", v / 10.0); return b; }
            if (n == "rsout") { names = true; return v == 1 ? "LEFT" : v == 2 ? "RIGHT" : "L+R"; }
            if (n == "ws" && v == 0 && static_cast<eps::WaveCmd>(x->wave->cmd) == eps::WaveCmd::ResampleFx) {
                names = true;
                return "THIS WS";
            }
            names = n == "cmd" || n == "range" || n == "smooth" || n == "data";
            if (n == "data") return v ? "WITH DATA" : "PARAMS";
            if (n == "ws") {                         // the wavesample with its layer: L2 WS3
                if (!x->sampler || !x->sampler->instrument().waveSamples.count(v)) return v ? "WS " + std::to_string(v) + " --" : "--";
                const eps::Instrument& in = x->sampler->instrument();
                for (size_t l = 0; l < in.layers.size(); ++l)
                    for (uint8_t k : in.layers[l].keyMap)
                        if (k == v) return "L" + std::to_string(l + 1) + " WS" + std::to_string(v);
                return "WS " + std::to_string(v);
            }
            if (n == "cmd") {
                const LkCmd* k = lk_cmd_now(x);
                return k ? k->name : eps::waveCmdName(static_cast<eps::WaveCmd>(v));
            }
            if (n == "range") return eps::waveRangeName(static_cast<eps::WaveRange>(v));
            if (n == "smooth") return kSmoothNames[v];
            if (n == "rate") return rate_text(eps::sampleRateOfIndex(eps::kRecordRateIndex[v]));
            if (n == "depth") {
                char b[16];
                std::snprintf(b, sizeof b, "%.1fDB", eps::scaleDepthDb(v));
                return b;
            }
            if (n == "zone" || n == "sstart" || n == "send") return std::to_string(v) + "%";
            return std::to_string(v);
        }
        case 'q': return pt_text(x, c.target, names);
        default: return "";
    }
}

void lk_smpl_show(t_eps* x);
std::vector<int> lk_all_ws(const t_eps* x);
void lk_morph_show(t_eps* x);
void lk_morph_run(t_eps* x);

void lk_send(t_eps* x, const std::string& msg) {
    t_binbuf* b = binbuf_new();
    binbuf_text(b, msg.c_str(), msg.size());
    const int n = binbuf_getnatom(b);
    t_atom* v = binbuf_getvec(b);
    if (n > 0 && v[0].a_type == A_SYMBOL) eps_command_core(x, atom_getsymbol(v), n - 1, v + 1);
    binbuf_free(b);
}

void lk_cell_set(t_eps* x, const eps::PageCell& c, int v) {
    char b[96];
    switch (c.kind) {
        case 'c': std::snprintf(b, sizeof b, "n %s %d", c.target, v); break;
        case 'e': std::snprintf(b, sizeof b, "e %s %d", c.target, v); break;
        case 'r': std::snprintf(b, sizeof b, "rec %s %d", c.target, lk_from127(lk_rec_range(c.target), v)); break;
        case 'f': std::snprintf(b, sizeof b, "fxcell %s %d", c.target, v); break;
        case 'x': {
            const std::string n = lk_xkey(x, c.target);
            if (n.empty()) return;
            if (n == "cmd") {                        // the area's list
                const auto& l = lk_cmds(x->lk->cmdArea);
                if (l.empty()) return;
                x->lk->cmdPick = lk_k127(v, int(l.size()));
                if (l[size_t(x->lk->cmdPick)].wave < 0) return;
                std::snprintf(b, sizeof b, "cmd %d", l[size_t(x->lk->cmdPick)].wave);
            }
            else if (n == "envtpl") std::snprintf(b, sizeof b, "env pick %d", lk_from127(lk_cmd_range(x, n), v));
            else if (n.rfind("as", 0) == 0)
                std::snprintf(b, sizeof b, "autosample %s %d", n.c_str() + 2, lk_from127(lk_cmd_range(x, n), v));
            else if (n.rfind("pt", 0) == 0) {          // ptable <setting> v (a degree: its interval)
                static const std::map<std::string, std::string> kMsg = {
                    {"pttrack", "track"}, {"ptlo", "lo"}, {"pthi", "hi"}, {"ptsteps", "steps"}, {"ptint", "interval"},
                    {"ptroot", "root"}, {"ptdegs", "degrees"}, {"ptdeg", "degree"}, {"ptfile", "file"}};
                const int val = lk_from127(lk_cmd_range(x, n), v);
                if (n == "ptdegint") std::snprintf(b, sizeof b, "ptable degree %d %d", x->ptab->degPick + 1, val);
                else std::snprintf(b, sizeof b, "ptable %s %d", kMsg.at(n).c_str(), val);
            }
            else std::snprintf(b, sizeof b, "cmd %s %d", n.c_str(), lk_from127(lk_cmd_range(x, n), v));
            break;
        }
        case 'q': {
            const PtRange r = pt_range(c.target);
            std::snprintf(b, sizeof b, "ptable %s %d", c.target, lk_from127({r.lo, r.hi}, v));
            break;
        }
        default: return;
    }
    lk_send(x, b);
}

// ---- the display ------------------------------------------------------------------------

std::string lk_up(std::string s, size_t n) {
    for (char& ch : s) {
        if (ch == '_') ch = ' ';
        else if (ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - 32);
    }
    if (s.size() > n) s.resize(n);
    return s;
}

// The small line: where the encoders are and what is selected.
std::string lk_context(t_eps* x) {
    const eps::Surface& S = *x->lk;
    const eps::Page& p = S.current();
    char b[64];
    if (S.mode == eps::Surface::Play) {
        static const char* const kPat[4] = {"00", "0*", "*0", "**"};
        if (!std::strcmp(p.id, "T1"))                // TRACK MODE: the track and what it holds
            std::snprintf(b, sizeof b, "TRK %d %s", x->sel + 1, lk_up(part_name(x, x->sel), 12).c_str());
        else
            std::snprintf(b, sizeof b, "%s %s %s", p.id, p.title, kPat[x->value[kC_patch] & 3]);
    } else if (x->sampler) {
        const int pos = x->editor->wsPosition(x->sampler->instrument());
        if (p.area == eps::kAreaCommand && x->lk->cmdArea <= 7)
            std::snprintf(b, sizeof b, "CMD/%s L%d WS%d", kAreaCmdNames[x->lk->cmdArea], x->editor->layer + 1, pos);
        else if (p.area == 0 && x->lk->page == eps::kAreas[0].first + 1)
            std::snprintf(b, sizeof b, "%s TRACK %d", p.id, x->sel + 1);
        else if (p.area == eps::kAreaHome)
            std::snprintf(b, sizeof b, "L%d WS%d", x->editor->layer + 1, pos);
        else if (p.area == eps::kAreaFxType)
            std::snprintf(b, sizeof b, "%s FX=%s", p.id, x->fx->mode == 2 ? "DISK" : fx_mode_text(x->fx->mode).c_str());
        else if (p.area == eps::kAreaEffect) {
            const int pages = std::max(1, int((fx_cells(x->fx->m).size() + 7) / 8));
            std::snprintf(b, sizeof b, "%s %s %d/%d", p.id, x->fx->m.loaded() ? x->fx->m.name().c_str() : "NO EFFECT",
                          x->fx->page + 1, pages);
        } else if (p.area == 7)
            std::snprintf(b, sizeof b, "%s ENV%d L%d WS%d", p.id, x->editor->env + 1, x->editor->layer + 1, pos);
        else
            std::snprintf(b, sizeof b, "%s %s L%d WS%d", p.id, p.title, x->editor->layer + 1, pos);
    } else {
        std::snprintf(b, sizeof b, "%s %s", p.id, p.title);
    }
    return lk_up(b, 21);
}

// Two lines of 10 from a longer text, broken at a space if there is one.
void lk_split(const std::string& t, std::string& a, std::string& b) {
    const std::string s = lk_up(t, 64);
    if (s.size() <= 10) { a = s; b.clear(); return; }
    size_t cut = s.rfind(' ', 10);
    if (cut == std::string::npos || cut == 0) cut = 10;
    a = s.substr(0, cut);
    b = s.substr(cut + (s[cut] == ' ' ? 1 : 0));
    if (b.size() > 10) b.resize(10);
}

void lk_screen(t_eps* x, int kind, const std::string& small, const std::string& b1, const std::string& b2,
               int ulFrom = -1, int ulLen = 0) {
    LkScreen& s = *x->scr;
    if (kind != 12) x->legendUntil = 0;           // another screen ends the pad legend
    s.b1 = lk_up(b1, 10);
    s.b2 = lk_up(b2, 10);
    s.ulFrom = ulFrom;
    s.ulLen = ulLen;
    lkg_pd_show(x->gfx, kind, lk_up(small, 21).c_str(), "");
    t_atom a[3];
    SETSYMBOL(&a[0], gensym(spaces_to_underscore(lk_up(small, 21)).c_str()));
    SETSYMBOL(&a[1], gensym(s.b1.empty() ? "-" : spaces_to_underscore(s.b1).c_str()));
    SETSYMBOL(&a[2], gensym(s.b2.empty() ? "-" : spaces_to_underscore(s.b2).c_str()));
    outlet_anything(x->info, gensym("lkscreen"), 3, a);
}

bool lk_drawing(const t_eps* x) { return x->lkOn && x->gfx->on; }

// The big lines of HOME: the instrument's name, a plugin's name, or TRK n EMPTY.
void lk_home_name(const t_eps* x, std::string& a, std::string& b) {
    if (x->sampler) { lk_split(x->sampler->instrument().name, a, b); return; }
    a = "TRK " + std::to_string(x->sel + 1);
    const std::string& pl = x->parts[x->sel].plugin;
    b = pl.empty() ? "EMPTY" : lk_up(pl, 10);
}

// the MOD view's slot on the display: MOD 3 (the field turned), CV2>T16 XCTRL +40% BI
void mod_show(t_eps* x, const char* field) {
    const std::string t = "MOD " + std::to_string(x->modSlot + 1) + (field ? std::string("  ") + field : "");
    const std::string v = mod_text(x, x->modSlot);
    if (!lk_text(x, t, v)) out_display_text(x, t, v);
}

void lk_show_page(t_eps* x) {
    if (!lk_drawing(x)) {
        out_display_text(x, x->lk->current().id, x->lk->current().title);
        return;
    }
    const int ar = x->lk->area();
    if (ar == eps::kAreaHome) {                     // the patch name, L and WS above
        std::string a, b;
        lk_home_name(x, a, b);
        lk_screen(x, 10, lk_context(x), a, b);
        return;
    }
    if (ar == eps::kAreaPTable) {                   // EDIT PITCH TABLE: KEY C4 = C4 0 CENTS
        bool nm;
        lk_screen(x, 10, "E23 PLAY A KEY", "KEY " + pt_note_name(x->ptab->src),
                  "= " + pt_text(x, "note", nm) + " " + std::to_string(int(std::lround(pt_value(x, "frac") * 100.0 / 64.0))) + "C");
        return;
    }
    if (ar == eps::kAreaFxCmd) {                    // the effect command chosen
        std::string a, b;
        lk_split(kFxCmdNames[std::clamp(x->lk->fxCmd, 0, eps::Surface::kFxCmds - 1)], a, b);
        lk_screen(x, 10, "E22 FX CMD  CMD TWICE", a, b);
        return;
    }
    lk_screen(x, 11, lk_context(x), "", "");
}

// FX TYPE: the type and the effect it plays (or, DISK, the file chosen to load).
void lk_fx_type_show(t_eps* x) {
    const t_eps::Fx& F = *x->fx;
    std::string head = lk_context(x), a, b;
    if (x->lk->area() != eps::kAreaFxType) head = "FX=" + fx_mode_text(F.mode);
    if (F.mode == 2 && F.bank.empty() && fx_file_count() > 0) {
        lk_split("> " + fx_file_name(std::clamp(F.pick, 0, fx_file_count() - 1)), a, b);
        head = "FX=DISK  LOAD: FX CMD";
    } else {
        lk_split(fx_mode_name(x, F.mode), a, b);
    }
    if (!lk_drawing(x)) out_display_text(x, head, a + (b.empty() ? "" : " " + b));
    else lk_screen(x, 10, head, a, b);
}

void fxt_show(t_eps* x);
bool name_on(const t_eps* x);
void name_show(t_eps* x);
void lk_show_home(t_eps* x) {
    if (name_on(x)) { name_show(x); return; }        // SAVE: NAME? stays
    if (x->fxt->on) { fxt_show(x); return; }
    if (x->lk->mode == eps::Surface::Edit) { lk_show_page(x); return; }
    if (!lk_drawing(x)) return;
    std::string a, b;
    lk_home_name(x, a, b);
    const std::string folder = folder_text(*x->bfile, *x->bdir);
    static const char* const kPat[4] = {"00", "0*", "*0", "**"};
    lk_screen(x, 10, lk_up(folder, 17) + " " + kPat[x->value[kC_patch] & 3], a, b);
}

// A value changed (an encoder, the editor, a message): the long name and the value, or the
// picture. Returns false when the surface does not draw (then the text line as before).
bool lk_shown(t_eps* x, const char* name, const std::string& label, const std::string& value, int pic) {
    if (!lk_drawing(x)) return false;
    std::string lng = lk_up(label, 10);
    bool names = false;
    const eps::Page& p = x->lk->current();
    for (const eps::PageCell& c : p.cell)
        if (c.kind && !std::strcmp(c.target, name)) {
            lng = lk_xlabel(x, c);
            lk_cell_text(x, c, names);
        }
    if (pic > 0) {
        x->legendUntil = 0;
        lkg_pd_show(x->gfx, pic, lk_up(std::string(p.id) + " " + lng + " " + value, 21).c_str(), "");
        return true;
    }
    const std::string v = lk_up(value, 10);
    lk_screen(x, 10, lk_context(x), lng, v, names ? 0 : -1, names ? static_cast<int>(v.size()) : 0);
    return true;
}

// The text line of eps~ (loading, saved, KEEP=OLD NEW ...) as a screen of the surface.
bool lk_text(t_eps* x, const std::string& title, const std::string& value) {
    if (!lk_drawing(x)) return false;
    if (value == "KEEP=OLD NEW" || value == "KEEP=OLD_NEW") {
        const bool old = x->wave->showingOld;
        lk_screen(x, 10, title, "KEEP?", "OLD NEW", old ? 0 : 4, 3);
        return true;
    }
    std::string a, b;
    if (value.size() > 10 || value.empty() || value == "-") {
        lk_split(value == "-" ? title : value, a, b);
        lk_screen(x, 10, value.empty() || value == "-" ? std::string() : title, a, b);
    } else {
        lk_screen(x, 10, std::string(), title, value);
    }
    return true;
}

// The level display of the SAMPLE page as a picture: the bar, the threshold dotted, the state.
void lk_meter(t_eps* x, float db) {
    if (!lk_drawing(x) || x->lk->area() != eps::kAreaSample) return;
    if (x->lk->smplAsk == 1 || x->lk->smplAsk == 2 || x->lk->meterHold) return;   // a question, a setting shown
    x->scr->db = db;
    const Recorder& R = *x->rec;
    char b[48];
    std::snprintf(b, sizeof b, "E18 %s THRS %d", rate_text(rec_rate_hz(R)).c_str(), R.thresh);
    x->legendUntil = 0;
    lkg_pd_show(x->gfx, 13, lk_up(b, 21).c_str(), "");
}

void lk_draw(t_eps* x, lkg_t* g, int kind) {
    const LkScreen& s = *x->scr;
    if (kind == 10) {                    // two big lines, the chosen option underlined
        lkg_text2(g, 2, 11, s.b1.c_str());
        lkg_text2(g, 2, 29, s.b2.c_str());
        if (s.ulFrom >= 0 && s.ulLen > 0) {
            const int x0 = 2 + 12 * s.ulFrom, x1 = std::min(LKG_W - 1, x0 + 12 * s.ulLen - 3);
            lkg_hdots(g, x0, x1, 45, 2);
            lkg_hdots(g, x0 + 1, x1, 46, 2);
        }
    } else if (kind == 15) {             // NAME?: two big lines (10 + 2 characters), the cursor underlined
        lkg_text2(g, 2, 11, s.b1.c_str());
        lkg_text2(g, 2, 29, s.b2.c_str());
        if (s.ulFrom >= 0) {
            const int x0 = 2 + 12 * (s.ulFrom % 10), y = s.ulFrom < 10 ? 26 : 44;
            lkg_fill(g, x0, y, 10, 2);
        }
    } else if (kind == 11) {             // the encoders of the page: 2 x 4 boxes
        const eps::Page& p = x->lk->current();
        for (int i = 0; i < 8; ++i) {
            const int bx = (i % 4) * 32, by = 10 + (i / 4) * 19;
            const eps::PageCell& c = p.cell[i];
            if (!c.kind) continue;
            std::string fxs;
            if (c.kind == 'f') {                 // the effect: named by the effect loaded
                const int k = lk_fx_param(x, c);
                if (k < 0) continue;
                fxs = lk_fx_short(x->fx->m.params()[size_t(k)].name);
            }
            lkg_rect(g, bx, by, 31, 18);
            const char* t = c.kind == 'f' ? fxs.c_str() : (c.kind == '-' ? "--" : c.shortName);
            const int w = 6 * static_cast<int>(std::strlen(t)) - 1;
            lkg_text(g, bx + (31 - w) / 2, by + 6, t);
        }
    } else if (kind == 14) {             // nothing: an encoder without a setting
    } else if (kind == 13) {             // the level: -57 .. 0 dB over the width
        const Recorder& R = *x->rec;
        const int w = std::clamp(static_cast<int>((s.db + 57.f) / 57.f * LKG_W), 0, LKG_W);
        lkg_rect(g, 0, 12, LKG_W, 16);
        if (w > 0) lkg_fill(g, 0, 12, w, 16);
        if (R.thresh > 0) {
            const int tx = std::clamp(R.thresh * LKG_W / 20, 1, LKG_W - 2);
            lkg_vdots(g, tx, 9, 31, 2);
        }
        char b[32];
        if (R.state == Recorder::Recording) std::snprintf(b, sizeof b, "REC %.1fS", R.len / R.recSr);
        else std::snprintf(b, sizeof b, "%s", R.state == Recorder::Armed ? "ARMED" : "LEVEL");
        lkg_text2(g, 2, 33, b);
    } else if (kind == 12) {             // the pads: top row, then bottom row, 4 a line
        const char* const* t = x->lk->mode == eps::Surface::Play ? eps::kPadsPlay : eps::kPadsEdit;
        for (int i = 0; i < 16; ++i) {
            const int line = i / 4, y = 9 + 9 * line + (line >= 2 ? 3 : 0);
            lkg_text(g, (i % 4) * 32, y, lk_up(t[i][0] ? t[i] : "-", 5).c_str());
        }
        lkg_hdots(g, 0, LKG_W - 1, 27, 2);
    }
}

// ---- encoders, pads, feedback ---------------------------------------------------------------

// What the folder browser shows: a folder ("> NAME"), an instrument, or EMPTY.
void lk_show_nav(t_eps* x) {
    const std::vector<BItem> v = folder_items(*x->bfile, *x->bdir);
    std::string where = x->bfile->empty() && x->bdir->empty() ? std::string("LIBRARY") : folder_text(*x->bfile, *x->bdir);
    if (x->lk->saveTo) where = (x->lk->saveBank ? "SAVE BANK TO " : "SAVE TO ") + where;
    where = lk_up(where, 21);
    std::string a, b;
    if (v.empty()) a = "EMPTY";
    else if (v[size_t(x->bsel)].kind == 'D') lk_split("> " + v[size_t(x->bsel)].name, a, b);
    else if (v[size_t(x->bsel)].kind == 'B') lk_split("BANK " + v[size_t(x->bsel)].name, a, b);
    else lk_split(v[size_t(x->bsel)].name, a, b);
    if (!lk_drawing(x)) out_display_text(x, where, a + (b.empty() ? "" : " " + b));
    else lk_screen(x, 10, where, a, b);
}

eps::Surface::Status lk_status(const t_eps* x) {
    eps::Surface::Status st;
    {
        const std::vector<BItem> v = folder_items(*x->bfile, *x->bdir);
        st.navDir = x->bsel >= 0 && x->bsel < static_cast<int>(v.size()) && v[size_t(x->bsel)].kind == 'D';
        st.navTop = x->bfile->empty() && x->bdir->empty();
    }
    st.rec = x->rec->state;
    const t_eps::Wave& W = *x->wave;
    st.cmd = W.other ? (W.showingOld ? 3 : 2) : (x->jobkind == 2 && x->rec->waiting ? 1 : 0);
    if (x->jobkind == 2 && x->loader->state.load() != 0) st.cmd = 1;
    st.env = x->editor->env;
    if (x->fx->m.loaded()) {
        st.fxPages = std::max(1, int((fx_cells(x->fx->m).size() + 7) / 8));
        st.fxPage = x->fx->page;
    }
    st.fxSystem = x->fx->m.hasSystem() || (!g_fxRom.empty() && !g_fxOs.empty());
    st.fxSources = st.fxSystem ? fx_file_count() : 0;
    return st;
}

int lk_channel(const t_eps* x) { return x->channel ? x->channel : 1; }


void lk_do(t_eps* x, const eps::Surface::Actions& acts);

// ---- EDIT on a plugin track (epsp) -------------------------------------------------
// Pads 1-n the plugin's rows (its controller layer), pad 15 CMD (INIT, pressed twice),
// pad 16 MODE back to TRACK MODE; encoders 1-8 the row's parameters (n <name> <0-127>);
// the display: plugin and row, then the parameter and its value as the plugin reports it.
const PlugDef* lk_plug_def(t_eps* x) {
    if (x->sel < kPlugFirst || x->parts[x->sel].plugin.empty()) return nullptr;
    for (const PlugDef& d : kPlugDefs) if (x->parts[x->sel].plugin == d.name) return &d;
    return nullptr;
}
bool lk_plug_edit(t_eps* x) { return x->lk->mode == eps::Surface::Edit && lk_plug_def(x); }

void lk_plug_show(t_eps* x) {
    const PlugDef* d = lk_plug_def(x);
    if (!d) return;
    Part& P = x->parts[x->sel];
    P.prow = std::clamp(P.prow, 0, d->rows - 1);
    std::string up = P.plugin;
    for (char& c : up) c = char(std::toupper(static_cast<unsigned char>(c)));
    // the plugin reports the row's values (they come back at once as plugmsg info): the
    // encoders get them with the next refresh. juno dump, tx81z dumpreq, poly800 ninfo <name>
    {
        t_atom a[3];
        SETFLOAT(&a[0], x->sel + 1);
        if (P.plugin == "poly800") {
            SETSYMBOL(&a[1], gensym("ninfo"));
            for (const char* nm : d->row[P.prow].names)
                if (*nm) { SETSYMBOL(&a[2], gensym(nm)); outlet_anything(x->info, gensym("plugctl"), 3, a); }
        } else {
            SETSYMBOL(&a[1], gensym(P.plugin == "juno" ? "dump" : "dumpreq"));
            outlet_anything(x->info, gensym("plugctl"), 2, a);
        }
    }
    const std::string ctx = "TRK " + std::to_string(x->sel + 1) + " " + up;
    if (lk_drawing(x)) lk_screen(x, 10, ctx, lk_up(d->row[P.prow].title, 21), "");
    else out_display_text(x, ctx, d->row[P.prow].title);
    for (int& v : x->fbSent) v = -1;
}

void lk_plug_param(t_eps* x, const std::string& name) {
    Part& P = x->parts[x->sel];
    std::string label = name;
    for (char& c : label) c = char(std::toupper(static_cast<unsigned char>(c)));
    auto it = P.ptext.find(name);
    const std::string val = it != P.ptext.end() && !it->second.empty() ? it->second
                          : std::to_string(P.pval.count(name) ? P.pval[name] : 0);
    if (lk_drawing(x)) lk_screen(x, 10, lk_up(lk_plug_def(x)->row[P.prow].title, 21), lk_up(label, 10), lk_up(val, 10));
    else out_display_text(x, label, val);
}

// a value reported by the plugin: shown if it is on the row and was turned last
void lk_plug_info(t_eps* x, const std::string& name) {
    if (!x->lkOn || !lk_plug_edit(x) || *x->plugLast != name) return;
    lk_plug_param(x, name);
}

bool lk_plug_encoder(t_eps* x, int cc, int v) {
    const PlugDef* d = lk_plug_def(x);
    int pg = 0, enc = 0;
    if (!d || !eps::Surface::ccPage(cc, pg, enc)) return true;
    Part& P = x->parts[x->sel];
    const char* nm = d->row[std::clamp(P.prow, 0, d->rows - 1)].names[enc];
    if (!*nm) { if (lk_drawing(x)) lk_screen(x, 14, "", "", ""); return true; }
    x->lk->fwPage = pg;
    P.pval[nm] = v;
    *x->plugLast = nm;
    x->plugLastT = clock_getlogicaltime();
    t_atom a[4];
    SETFLOAT(&a[0], x->sel + 1);
    SETSYMBOL(&a[1], gensym("n"));
    SETSYMBOL(&a[2], gensym(nm));
    SETFLOAT(&a[3], v);
    outlet_anything(x->info, gensym("plugctl"), 4, a);
    lk_plug_param(x, nm);
    x->fbSent[enc] = v;
    return true;
}

void lk_plug_pad(t_eps* x, int i) {
    const PlugDef* d = lk_plug_def(x);
    Part& P = x->parts[x->sel];
    if (i == 15) { x->plugCmdArm = -1e9; lk_do(x, x->lk->setMode(eps::Surface::Play)); return; }
    if (i == 14) {                                   // CMD: INIT, pressed twice
        const double now = clock_gettimesince(0);
        if (P.plugin == "poly800") { if (lk_drawing(x)) lk_screen(x, 10, "CMD", "NO COMMANDS", ""); return; }
        if (now - x->plugCmdArm < eps::Surface::kTwiceMs) {
            x->plugCmdArm = -1e9;
            t_atom a[2];
            SETFLOAT(&a[0], x->sel + 1);
            SETSYMBOL(&a[1], gensym("init"));
            outlet_anything(x->info, gensym("plugctl"), 2, a);
            P.name = "INIT";
            out_part(x, x->sel);
            if (lk_drawing(x)) lk_screen(x, 10, "CMD", "INIT", "DONE");
        } else {
            x->plugCmdArm = now;
            if (lk_drawing(x)) lk_screen(x, 10, "PRESS AGAIN TO INIT", "INIT?", "");
            else out_display_text(x, "INIT?", "press again");
        }
        return;
    }
    if (d && i < d->rows) {
        P.prow = i;
        lk_plug_show(x);
        lk_refresh(x, true);
    }
}

void lk_plug_colours(t_eps* x, int col[16]) {
    const PlugDef* d = lk_plug_def(x);
    int base[16];
    eps::Surface S = *x->lk;                         // the EDIT colours of eps~ for the same jobs
    S.padColours(lk_status(x), clock_gettimesince(0), base);
    for (int i = 0; i < 16; ++i) col[i] = 0;
    if (!d) return;
    const int row = std::clamp(x->parts[x->sel].prow, 0, d->rows - 1);
    for (int i = 0; i < d->rows && i < 14; ++i)    // the area colour of each row, dimmed
        col[i] = d->colour[i] ? 16 + d->colour[i] : 16 + 1;
    col[row] = (col[row] & 15) ? (col[row] & 15) : 1;   // the row shown: bright
    col[14] = x->parts[x->sel].plugin == "poly800" ? 0 : base[13];
    col[15] = base[15];
}

#include "eps_fxtrk.inc"

// ---- SAVE: the name ---------------------------------------------------------------------------
// PLAY: SAVE, SAVE TO? (navigate), SAVE again: NAME?, as on the old devices. Encoder 1 the
// character at the cursor, encoder 2 the cursor; pads > and < the cursor, INS (a space), DEL, CLR;
// SAVE saves, EXIT cancels. A name taken: REPLACE? (SAVE yes, another pad back to the name).
// What is saved: in PERFS a performance; a plugin track its sound into a user slot (the slot chosen
// in the browser, else the one playing, else the first without a name); SEL + SAVE the bank; else
// the instrument into the folder shown.
// The EPS's own name characters, in its order: the table at $C023ED in the ROM (1.00F), which the
// name entry steps through (index 0-39, code at $C09E56).
const char kNameChars[] = " *-+0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
constexpr int kNameCharN = int(sizeof kNameChars) - 1;
enum { kNameRight = 0, kNameIns = 2, kNameDel = 3, kNameClr = 4, kNameLeft = 8, kNameSave = 10, kNameExit = 14 };

bool name_on(const t_eps* x) { return x->naming->kind != 0; }

std::string name_trimmed(const LkName& N) {
    std::string t = N.text;
    while (!t.empty() && t.back() == ' ') t.pop_back();
    size_t a = 0;
    while (a < t.size() && t[a] == ' ') ++a;
    return t.substr(a);
}

int name_char_index(char c) {
    for (int i = 0; i < kNameCharN; ++i) if (kNameChars[i] == c) return i;
    return 0;
}

// The user slot a plugin track saves into.
int plug_save_slot(t_eps* x) {
    const Part& P = x->parts[x->sel];
    if (x->bfile->empty() && plug_dir(*x->bdir) && plug_of_dir(*x->bdir) == P.plugin) {
        const std::vector<BItem> v = folder_items(*x->bfile, *x->bdir);
        if (x->bsel >= 0 && x->bsel < int(v.size()) && v[size_t(x->bsel)].kind == 'Q' && v[size_t(x->bsel)].lib >= 1000)
            return v[size_t(x->bsel)].lib - 1000;
    }
    if (P.pidx >= 1000) return P.pidx - 1000;
    const int slots = P.plugin == "juno" ? 56 : 64;
    const std::map<int, std::string>& m = plug_names(P.plugin);
    for (int u = 0; u < slots; ++u) if (!m.count(u)) return u;
    return 0;
}

void name_show(t_eps* x) {
    const LkName& N = *x->naming;
    std::string what;
    if (N.kind == 1) what = "INST";
    else if (N.kind == 2) what = "BANK";
    else if (N.kind == 3) what = "PERF";
    else what = lk_up(x->parts[x->sel].plugin, 6) + " " + plug_slot_num(x->parts[x->sel].plugin, N.slot);
    if (N.ask) {
        std::string a, b;
        lk_split(name_trimmed(N), a, b);
        if (lk_drawing(x)) lk_screen(x, 10, "REPLACE?  SAVE: YES", a, b);
        else out_display_text(x, "Replace? SAVE: yes", name_trimmed(N));
        return;
    }
    if (lk_drawing(x)) {
        lk_screen(x, 15, what + " NAME?", N.text.substr(0, 10), N.text.size() > 10 ? N.text.substr(10) : "", N.cur, 1);
    } else {
        std::string t = N.text;
        t.insert(size_t(N.cur) + 1, "]");
        t.insert(size_t(N.cur), "[");
        out_display_text(x, what + " name?", t);
    }
}

void name_begin(t_eps* x, bool bank) {
    LkName& N = *x->naming;
    const Part& P = x->parts[x->sel];
    std::string start;
    N.ask = false;
    N.max = 12;
    N.slot = -1;
    if (x->bfile->empty() && *x->bdir == kPerfDir) {
        N.kind = 3;
        start = N.perf;
        if (start.empty()) {
            const std::vector<std::string> have = perf_files();
            for (int i = 1; i < 100 && start.empty(); ++i) {
                char b[16];
                std::snprintf(b, sizeof b, "PERF%02d", i);
                if (std::find(have.begin(), have.end(), b) == have.end()) start = b;
            }
        }
    } else if (!P.plugin.empty()) {
        N.kind = 4;
        N.max = P.plugin == "tx81z" ? 10 : 12;      // the TX81Z's voice name: 10
        N.slot = plug_save_slot(x);
        start = P.name;
    } else if (plug_dir(*x->bdir)) {                 // not into PLUGINS: the message says so
        lk_send(x, "save");
        return;
    } else if (bank) {
        N.kind = 2;
        start = x->bank->name.empty() ? "BANK" : x->bank->name;
    } else {
        if (!x->sampler) { if (!lk_text(x, "SAVE", "NOTHING LOADED")) out_display_text(x, "Save", "nothing loaded"); return; }
        N.kind = 1;
        start = x->sampler->instrument().name;
    }
    start = eps::ensoniqName(start);
    if (start.size() > size_t(N.max)) start.resize(size_t(N.max));
    N.text = start + std::string(size_t(N.max) - start.size(), ' ');
    N.cur = std::min(int(start.size()), N.max - 1);
    for (int& f : x->fbSent) f = -1;
    name_show(x);
    lk_refresh(x, true);
}

void name_end(t_eps* x) {
    x->naming->kind = 0;
    x->naming->ask = false;
    x->lk->saveTo = false;
    x->lk->saveBank = false;
    for (int& f : x->fbSent) f = -1;
    lk_refresh(x, true);
}

// SAVE in NAME? (over: REPLACE? answered yes)
void name_commit(t_eps* x, bool over) {
    LkName& N = *x->naming;
    const std::string name = eps::ensoniqName(name_trimmed(N));
    if (name.empty()) { if (!lk_text(x, "NAME?", "EMPTY")) out_display_text(x, "Name?", "empty"); return; }
    auto ask = [&] { N.ask = true; name_show(x); lk_refresh(x, true); };
    std::string err;
    if (N.kind == 1) {
        wave_settle(x);
        if (!save_instrument(x, name, false, err, over)) {
            if (!over && err.find("already") != std::string::npos) { ask(); return; }
            pd_error(x, "eps~: save: %s", err.c_str());
            out_display(x, "Not saved", err);
        } else {
            out_display(x, "Saved", *x->name);
            outlet_anything(x->info, gensym("saved"), 0, nullptr);
        }
        report(x);
    } else if (N.kind == 2) {
        std::string saved;
        if (!save_bank(x, name, saved, err, over ? 2 : 1)) {
            if (!over && err.find("already") != std::string::npos) { ask(); return; }
            pd_error(x, "eps~: banksave: %s", err.c_str());
            out_display(x, "Bank not saved", err);
        } else {
            out_display(x, "Bank saved", saved + (err.empty() ? "" : " - " + err));
            follow_entry(x);
        }
    } else if (N.kind == 3) {
        const std::vector<std::string> have = perf_files();
        if (!over && std::find(have.begin(), have.end(), name) != have.end()) { ask(); return; }
        if (perf_save(x, name, err)) out_display(x, "PERF SAVED", name);
        else { pd_error(x, "eps~: perfsave: %s", err.c_str()); out_display(x, "PERF NOT SAVED", err); }
        out_folder(x);
    } else if (N.kind == 4) {
        const std::string pl = x->parts[x->sel].plugin;
        std::map<int, std::string>& m = plug_names(pl);
        const auto it = m.find(N.slot);
        if (!over && it != m.end()) { ask(); return; }   // the slot holds a named sound
        if (pl == "tx81z")                           // the name into the voice too (VCED 77-86)
            for (int i = 0; i < 10; ++i) {
                t_atom a[4];
                SETFLOAT(&a[0], x->sel + 1);
                SETSYMBOL(&a[1], gensym("vced"));
                SETFLOAT(&a[2], 77 + i);
                SETFLOAT(&a[3], i < int(name.size()) ? static_cast<unsigned char>(name[size_t(i)]) : ' ');
                outlet_anything(x->info, gensym("plugctl"), 4, a);
            }
        m[N.slot] = name;
        if (!plug_names_write(pl, err)) pd_error(x, "eps~: %s", err.c_str());
        plug_store(x, N.slot);
        out_display(x, "SAVED", lk_up(pl, 6) + " " + plug_slot_num(pl, N.slot) + " " + name);
        out_folder(x);
    }
    name_end(x);
}

// a pad in NAME? (i 0-15)
void name_pad(t_eps* x, int i) {
    LkName& N = *x->naming;
    if (N.ask) {                                     // REPLACE?: SAVE yes, EXIT cancels, else back
        if (i == kNameSave) { name_commit(x, true); return; }
        N.ask = false;
        if (i == kNameExit) {
            name_end(x);
            if (!lk_text(x, "SAVE", "CANCELLED")) out_display_text(x, "Save", "cancelled");
            return;
        }
        name_show(x);
        lk_refresh(x, true);
        return;
    }
    switch (i) {
        case kNameRight: N.cur = std::min(N.cur + 1, N.max - 1); break;
        case kNameLeft: N.cur = std::max(N.cur - 1, 0); break;
        case kNameIns:
            N.text.insert(size_t(N.cur), " ");
            N.text.resize(size_t(N.max));
            break;
        case kNameDel:
            N.text.erase(size_t(N.cur), 1);
            N.text += ' ';
            break;
        case kNameClr:
            N.text.assign(size_t(N.max), ' ');
            N.cur = 0;
            break;
        case kNameSave: name_commit(x, false); return;
        case kNameExit:
            name_end(x);
            if (!lk_text(x, "SAVE", "CANCELLED")) out_display_text(x, "Save", "cancelled");
            return;
        default: return;
    }
    name_show(x);
    lk_refresh(x, false);
}

// encoder 1 the character, encoder 2 the cursor
void name_encoder(t_eps* x, int enc, int v) {
    LkName& N = *x->naming;
    if (N.ask) return;
    if (enc == 0) {
        N.text[size_t(N.cur)] = kNameChars[lk_k127(v, kNameCharN)];
        x->fbSent[0] = v;
    } else if (enc == 1) {
        N.cur = lk_k127(v, N.max);
        x->fbSent[1] = v;
        x->fbSent[0] = -1;                           // encoder 1: the character there
    } else {
        return;
    }
    name_show(x);
    lk_refresh(x, false);
}

void name_refresh(t_eps* x, bool force) {
    const LkName& N = *x->naming;
    eps::Surface& S = *x->lk;
    const int fv[2] = {lk_n127(name_char_index(N.text[size_t(N.cur)]), kNameCharN), lk_n127(N.cur, N.max)};
    for (int i = 0; i < 2; ++i) {
        if (N.ask || (!force && fv[i] == x->fbSent[i])) continue;
        x->fbSent[i] = fv[i];
        const int cc = eps::Surface::ccOf(S.fwPage, i);
        if (cc < 0) continue;
        outlet_float(x->info, 0xB0 | ((lk_channel(x) - 1) & 15));
        outlet_float(x->info, cc);
        outlet_float(x->info, fv[i]);
    }
    int col[16] = {};
    if (N.ask) {
        col[kNameSave] = 1 + 32;                     // SAVE: yes (white, flashing), EXIT: cyan
        col[kNameExit] = 6;
    } else {
        col[kNameRight] = col[kNameLeft] = 1;        // the cursor: white
        col[kNameIns] = 5;                           // INS green, DEL orange, CLR red
        col[kNameDel] = 3;
        col[kNameClr] = 2;
        col[kNameSave] = 1 + 32;
        col[kNameExit] = 16 + 6;
    }
    for (int i = 0; i < 16; ++i) {
        if (!force && col[i] == x->ledSent[i]) continue;
        x->ledSent[i] = col[i];
        outlet_float(x->info, 0x90 | ((x->padch - 1) & 15));
        outlet_float(x->info, 36 + i);
        outlet_float(x->info, col[i] ? col[i] : 16);
    }
}

void lk_refresh(t_eps* x, bool force) {
    if (!x->lkOn) return;
    if (name_on(x)) { name_refresh(x, force); return; }   // SAVE: NAME?
    if (x->fxt->on) { fxt_refresh(x, force); return; }   // the FX track
    eps::Surface& S = *x->lk;
    if (x->modView) {                                // the MOD view: its slot on the encoders, the slots on the pads
        const ModSlot& m = x->mod[x->modSlot];
        const char* const* nm;
        const int nt = std::max(1, mod_targets(x, mod_track(x, m), &nm));
        const int fv[5] = {lk_n127(m.in + 1, kCvIns + 1), lk_n127(m.trk, kParts + 1), lk_n127(std::min(m.tgt, nt - 1), nt),
                           std::clamp(int(std::lround((m.amt + 100) * 127.0 / 200.0)), 0, 127), m.bi ? 127 : 0};
        for (int i = 0; i < 5; ++i) {
            if (!force && fv[i] == x->fbSent[i]) continue;
            x->fbSent[i] = fv[i];
            const int cc = eps::Surface::ccOf(S.fwPage, i);
            if (cc < 0) continue;
            outlet_float(x->info, 0xB0 | ((lk_channel(x) - 1) & 15));
            outlet_float(x->info, cc);
            outlet_float(x->info, fv[i]);
        }
        for (int i = 0; i < 16; ++i) {
            // the slot shown: white; a slot in use: sky (modulation); empty: off; pad 16 back: purple
            const int c = i == 15 ? 8 : i == x->modSlot ? 1 : x->mod[i].in >= 0 ? 14 : 0;
            if (!force && c == x->ledSent[i]) continue;
            x->ledSent[i] = c;
            outlet_float(x->info, 0x90 | ((x->padch - 1) & 15));
            outlet_float(x->info, 36 + i);
            outlet_float(x->info, c ? c : 16);
        }
        return;
    }
    const eps::Page& p = S.current();
    if (lk_plug_edit(x)) {                           // a plugin's row: its values and pads
        const PlugDef* d = lk_plug_def(x);
        Part& P = x->parts[x->sel];
        for (int i = 0; i < 8; ++i) {
            const char* nm = d->row[std::clamp(P.prow, 0, d->rows - 1)].names[i];
            if (!*nm || !P.pval.count(nm)) continue;
            const int v = P.pval[nm];
            if (!force && v == x->fbSent[i]) continue;
            x->fbSent[i] = v;
            const int cc = eps::Surface::ccOf(S.fwPage, i);
            if (cc < 0) continue;
            outlet_float(x->info, 0xB0 | ((lk_channel(x) - 1) & 15));
            outlet_float(x->info, cc);
            outlet_float(x->info, v);
        }
        int col[16];
        lk_plug_colours(x, col);
        for (int i = 0; i < 16; ++i) {
            if (!force && col[i] == x->ledSent[i]) continue;
            x->ledSent[i] = col[i];
            outlet_float(x->info, 0x90 | ((x->padch - 1) & 15));
            outlet_float(x->info, 36 + i);
            outlet_float(x->info, col[i] ? col[i] : 16);
        }
        return;
    }
    for (int i = 0; i < 8; ++i) {
        const eps::PageCell& c = p.cell[i];
        if (!c.kind || c.kind == '-' || c.kind == 'k' || c.kind == 'a') continue;
        const int v = lk_cell_get(x, c);
        if (!force && v == x->fbSent[i]) continue;
        x->fbSent[i] = v;
        const int cc = eps::Surface::ccOf(S.fwPage, i);
        if (cc < 0) continue;
        outlet_float(x->info, 0xB0 | ((lk_channel(x) - 1) & 15));
        outlet_float(x->info, cc);
        outlet_float(x->info, v);
    }
    int col[16];
    S.padColours(lk_status(x), clock_gettimesince(0), col);
    if (S.mode == eps::Surface::Play) {
        col[7] = x->local ? 17 : 2;                  // pad 8 LOCAL: dim white on, red off
        bool any = false;
        for (const ModSlot& m : x->mod) any = any || m.in >= 0;
        col[4] = any ? 14 + 64 : 14;                 // pad 5 MOD: sky (modulation), pulsing while a slot is in use
    }
    for (int i = 0; i < 16; ++i) {
        if (!force && col[i] == x->ledSent[i]) continue;
        x->ledSent[i] = col[i];
        outlet_float(x->info, 0x90 | ((x->padch - 1) & 15));
        outlet_float(x->info, 36 + i);
        outlet_float(x->info, col[i] ? col[i] : 16);   // 16 = black: the pad stays dark (0 = stock)
    }
    if (S.armed(clock_gettimesince(0)) || x->legendUntil > clock_gettimesince(0)) clock_delay(x->lkclock, 100);
}

void lk_new_page(t_eps* x) {
    for (int& v : x->fbSent) v = -1;
    lk_show_page(x);
}

void lk_do(t_eps* x, const eps::Surface::Actions& acts) {
    for (const std::string& a : acts) {
        if (a == "@page") {
            lk_new_page(x);
        } else if (a == "@mode" && lk_plug_edit(x)) {    // into EDIT on a plugin track
            lk_plug_show(x);
            lk_refresh(x, true);
        } else if (a == "@mode") {
            for (int& v : x->fbSent) v = -1;
            if (lk_drawing(x)) {
                lk_screen(x, 12, x->lk->mode == eps::Surface::Play ? "PADS  PLAY" : "PADS  EDIT", "", "");
                x->legendUntil = clock_gettimesince(0) + 1500.0;
            } else {
                out_display_text(x, x->lk->mode == eps::Surface::Play ? "PLAY" : "EDIT", x->lk->current().id);
            }
        } else if (a.rfind("@ask ", 0) == 0) {
            const std::string w = a.substr(5);
            if (lk_drawing(x)) lk_screen(x, 10, "PRESS AGAIN TO " + w, w + "?", "");
            else out_display_text(x, w + "?", "press again");
        } else if (a == "@saveto") {
            lk_show_nav(x);
        } else if (a == "@cancel") {
            lk_show_nav(x);
        } else if (a == "@delask") {
            const std::vector<BItem> v = folder_items(*x->bfile, *x->bdir);
            const bool any = x->bsel >= 0 && x->bsel < static_cast<int>(v.size());
            std::string a1, b1;
            lk_split(any ? (v[size_t(x->bsel)].kind == 'D' ? "> " : "") + v[size_t(x->bsel)].name : "NOTHING", a1, b1);
            if (!lk_drawing(x)) out_display_text(x, "Delete? SEL: yes", a1 + " " + b1);
            else lk_screen(x, 10, "DELETE?  SEL: YES", a1, b1);
        } else if (a == "@fxcmd") {
            lk_show_page(x);
        } else if (a == "@smplask") {                 // SMPL: the next question
            eps::Surface& S = *x->lk;
            if (!x->sampler || x->sampler->instrument().layers.empty()) {   // nothing loaded: a new instrument
                S.smplAsk = 3;                          // the level display, SMPL records
                lk_send(x, "rec dest 3");
            } else if (S.smplAsk == 1) {
                S.smplLayer = x->editor->layer;
                S.smplNewLayer = false;
                S.smplWs = 0;
                lk_smpl_show(x);
            } else {
                if (!S.smplNewLayer) lk_send(x, "sel layer " + std::to_string(S.smplLayer + 1));   // its wavesamples
                S.smplWs = 0;
                lk_smpl_show(x);
            }
        } else if (a == "@smplset") {                 // the answers; then the level display
            eps::Surface& S = *x->lk;
            const bool chop = S.smplWs == 1 || S.smplWs == 2;
            if (S.smplNewLayer) {
                if (chop) lk_send(x, "rec chopnewlayer 1");
                lk_send(x, chop ? "rec dest 4" : "rec dest 2");
            } else {
                lk_send(x, "sel layer " + std::to_string(S.smplLayer + 1));
                if (S.smplWs == 0) lk_send(x, "rec dest 0");
                else if (S.smplWs == 1) lk_send(x, "rec dest 4");
                else if (S.smplWs == 2) lk_send(x, "rec dest 5");
                else {
                    lk_send(x, "sel ws " + std::to_string(S.smplWs - 2));
                    lk_send(x, "rec dest 1");
                }
            }
        } else if (a == "@smplcancel") {
            if (!lk_text(x, "SAMPLE", "CANCELLED")) out_display_text(x, "Sample", "cancelled");
        } else if (a == "@trkask") {
            const char* q = kTrkCmdNames[std::clamp(x->lk->trkCmd, 0, eps::Surface::kTrkCmds - 1)];
            const std::string t = q + std::string(" ") + std::to_string(x->sel + 1);
            if (!lk_drawing(x)) out_display_text(x, t, "press CMD again");
            else {
                std::string a1, b1;
                lk_split(t, a1, b1);
                lk_screen(x, 10, "PRESS CMD AGAIN", a1, b1.empty() ? "RUN?" : b1);
            }
        } else if (a == "@fxask") {
            const char* q = kFxCmdNames[std::clamp(x->lk->fxCmd, 0, eps::Surface::kFxCmds - 1)];
            if (!lk_drawing(x)) out_display_text(x, q, "press CMD again");
            else {
                std::string a1, b1;
                lk_split(q, a1, b1);
                lk_screen(x, 10, "PRESS CMD AGAIN", a1, b1.empty() ? "RUN?" : b1);
            }
        } else if (a.rfind("@cmdarea ", 0) == 0) {    // CMD: that area's commands, the first chosen
            x->lk->cmdArea = std::atoi(a.c_str() + 9);
            x->lk->cmdPick = 0;
            if (const LkCmd* k = lk_cmd_now(x))
                if (k->wave >= 0) lk_send(x, "cmd " + std::to_string(k->wave));
        } else if (a == "cmd do" && lk_cmd_now(x) && lk_cmd_now(x)->wave < 0 &&
                   x->lk->current().area == eps::kAreaCommand) {
            lk_send(x, lk_cmd_now(x)->msg);             // INST: a message (save, delete ...)
        } else if ((a == "@cmdask" || a == "cmd do") && x->lk->morphSel) {   // SELECT WS: CMD adds,
            eps::Surface& S = *x->lk;                                          // twice (or the 5th) runs
            const std::vector<int> all = lk_all_ws(x);
            if (a == "@cmdask" && !all.empty()) {
                S.morphList.push_back(all[size_t(std::clamp(S.morphPick, 0, int(all.size()) - 1))]);
                if (S.morphList.size() >= 5) lk_morph_run(x);
                else lk_morph_show(x);
            } else {
                lk_morph_run(x);
            }
        } else if (a == "@cmdask" && static_cast<eps::WaveCmd>(x->wave->cmd) == eps::WaveCmd::Transwave &&
                   x->wave->args.twMode == 2) {                                 // MORPH: SELECT WS first
            eps::Surface& S = *x->lk;
            S.morphSel = true;
            S.morphPick = 0;
            S.morphList.clear();
            lk_morph_show(x);
        } else if (a == "@cmdask") {
            const LkCmd* k = lk_cmd_now(x);
            const std::string c = k ? k->name : eps::waveCmdName(static_cast<eps::WaveCmd>(x->wave->cmd));
            if (!lk_drawing(x)) out_display_text(x, c, "press CMD again");
            else {
                std::string a1, b1;
                lk_split(c, a1, b1);
                lk_screen(x, 10, "PRESS CMD AGAIN", a1, b1.empty() ? "RUN?" : b1);
            }
        } else {
            lk_send(x, a);
        }
    }
}

void eps_lk_tick(t_eps* x) {
    const double now = clock_gettimesince(0);
    if (x->legendUntil > 0 && now >= x->legendUntil) {
        x->legendUntil = 0;
        lk_show_home(x);
    }
    if (x->lkResyncN > 0 && x->lkOn && now >= x->lkResync) {
        lk_refresh(x, true);
        lk_show_home(x);
        x->lkResync = now + 2500.0;
        --x->lkResyncN;
    }
    lk_refresh(x, false);
    if (x->lkResyncN > 0 && x->lkOn) clock_delay(x->lkclock, 100);
}

// An encoder of the Launchkey: true if the surface took it.
// MAKE TRANSWAVE MORPH: SELECT WS 1..5 from the instrument's wavesamples
std::vector<int> lk_all_ws(const t_eps* x) {
    std::vector<int> v;
    if (x->sampler) for (const auto& kv : x->sampler->instrument().waveSamples) v.push_back(kv.first);
    return v;
}
void lk_morph_show(t_eps* x) {
    eps::Surface& S = *x->lk;
    const std::vector<int> all = lk_all_ws(x);
    std::string a = "-";
    if (!all.empty()) {
        const int ws = all[size_t(std::clamp(S.morphPick, 0, int(all.size()) - 1))];
        const eps::Instrument& in = x->sampler->instrument();
        int layer = 0;
        for (size_t l = 0; l < in.layers.size(); ++l)
            for (uint8_t k : in.layers[l].keyMap) if (k == ws) layer = int(l) + 1;
        a = "L" + std::to_string(layer) + " WS" + std::to_string(ws);
    }
    const std::string q = "SELECT WS " + std::to_string(S.morphList.size() + 1) + "/5 CMD:ADD";
    if (!lk_drawing(x)) { out_display_text(x, q, a); return; }
    std::string a1, b1;
    lk_split(a, a1, b1);
    lk_screen(x, 10, q, a1, S.morphList.size() >= 2 ? "2X: RUN" : b1);
}
void lk_morph_run(t_eps* x) {
    eps::Surface& S = *x->lk;
    S.morphSel = false;
    if (S.morphList.size() < 2) {
        if (!lk_text(x, "TRANSWAVE", "2 WS NEEDED")) out_display_text(x, "Transwave", "2 WS needed");
        S.morphList.clear();
        return;
    }
    std::string m = "cmd morphws";
    for (int w : S.morphList) m += " " + std::to_string(w);
    S.morphList.clear();
    lk_send(x, m);
    lk_send(x, "cmd do");
}

// SMPL's questions before recording: INTO LAYER? (the layers, NEW LAYER), NEW SAMPLE? (NEW
// SAMPLE, REPLACE WS k of that layer)
void lk_smpl_show(t_eps* x) {
    eps::Surface& S = *x->lk;
    const eps::Instrument& in = x->sampler->instrument();
    const int layers = int(in.layers.size());
    std::string q, a;
    if (S.smplAsk == 1) {
        q = "INTO LAYER?";
        a = S.smplNewLayer ? "NEW LAYER" : "LAYER " + std::to_string(S.smplLayer + 1);
        if (!S.smplNewLayer && S.smplLayer < layers) {
            std::string nm = in.layers[size_t(S.smplLayer)].name;
            while (!nm.empty() && nm.back() == ' ') nm.pop_back();
            a = "L" + std::to_string(S.smplLayer + 1) + " " + nm;
        }
    } else {
        q = "NEW SAMPLE?";
        static const char* const kFirst[3] = {"NEW SAMPLE", "NEW CHOP", "REPLACE CHOP"};
        a = S.smplWs < 3 ? kFirst[S.smplWs] : "REPLACE WS" + std::to_string(S.smplWs - 2);
    }
    if (!lk_drawing(x)) { out_display_text(x, q, a); return; }
    std::string a1, b1;
    lk_split(a, a1, b1);
    lk_screen(x, 10, q + " SMPL: NEXT", a1, b1);
}

bool lk_encoder(t_eps* x, int cc, int v) {
    if (name_on(x)) {                                // SAVE: NAME?
        int pg = 0, enc = 0;
        if (eps::Surface::ccPage(cc, pg, enc)) name_encoder(x, enc, v);
        return true;
    }
    if (x->fxt->on) return fxt_encoder(x, cc, v);
    if (x->modView) {                                // MOD: E1 CV IN, E2 TRACK, E3 TARGET, E4 AMOUNT, E5 UNI/BI
        int pg = 0, enc = 0;
        if (!eps::Surface::ccPage(cc, pg, enc)) return true;
        ModSlot& m = x->mod[x->modSlot];
        const char* const* nm;
        if (enc == 0) m.in = lk_k127(v, kCvIns + 1) - 1;
        else if (enc == 1) m.trk = lk_k127(v, kParts + 1);
        else if (enc == 2) m.tgt = lk_k127(v, std::max(1, mod_targets(x, mod_track(x, m), &nm)));
        else if (enc == 3) m.amt = std::clamp(int(std::lround(v * 200.0 / 127.0)) - 100, -100, 100);
        else if (enc == 4) m.bi = v >= 64;
        else return true;
        x->modDirty = true;
        static const char* const kField[5] = {"CV IN", "TRACK", "TARGET", "AMOUNT", "RANGE"};
        mod_show(x, kField[enc]);
        return true;
    }
    if (lk_plug_edit(x)) return lk_plug_encoder(x, cc, v);
    if (x->lk->morphSel) {                         // SELECT WS: encoder 1 the wavesample
        int pg = 0, enc = 0;
        if (eps::Surface::ccPage(cc, pg, enc) && enc == 0) {
            x->lk->morphPick = lk_k127(v, std::max(1, int(lk_all_ws(x).size())));
            lk_morph_show(x);
        }
        return true;
    }
    if ((x->lk->smplAsk == 1 || x->lk->smplAsk == 2) && x->sampler) {   // SMPL's questions: encoder 1
        int pg = 0, enc = 0;
        if (eps::Surface::ccPage(cc, pg, enc) && enc == 0) {
            eps::Surface& S = *x->lk;
            const eps::Instrument& in = x->sampler->instrument();
            const int layers = int(in.layers.size());
            if (S.smplAsk == 1) {
                const int k = lk_k127(v, layers + (layers < 8 ? 1 : 0));
                S.smplNewLayer = k >= layers;
                S.smplLayer = std::min(k, layers - 1);
            } else {
                // NEW SAMPLE, NEW CHOP, REPLACE CHOP, REPLACE WS 1..n (a new layer: the first two)
                const int n = S.smplNewLayer ? 0 : int(x->editor->layerWaveSamples(in).size());
                S.smplWs = lk_k127(v, S.smplNewLayer ? 2 : 3 + n);
            }
            lk_smpl_show(x);
        }
        return true;
    }
    if (x->wave->other) {                           // a result to keep: encoder 1 OLD / NEW
        int pg = 0, enc = 0;
        if (eps::Surface::ccPage(cc, pg, enc) && enc == 0 && x->lk->mode == eps::Surface::Edit) {
            const bool old = v < 64;
            if (old != x->wave->showingOld) lk_send(x, old ? "cmd old" : "cmd new");
            return true;
        }
    }
    bool changed = false;
    const int cell = x->lk->encoder(cc, changed);
    if (changed) for (int& f : x->fbSent) f = -1;
    if (cell < 0) {                                  // an encoder with nothing on it: a black screen
        int pg = 0, enc = 0;
        if (!eps::Surface::ccPage(cc, pg, enc)) return false;
        if (x->lk->mode == eps::Surface::Play && pg > 1) return false;
        if (lk_drawing(x)) lk_screen(x, 14, "", "", "");
        return true;
    }
    const eps::PageCell& c = x->lk->current().cell[cell];
    if (c.kind == 'f' && !lk_cell_valid(x, c)) {    // no effect parameter there: black
        if (lk_drawing(x)) lk_screen(x, 14, "", "", "");
        return true;
    }
    if (c.kind == '-') {
        if (!lk_text(x, c.longName, "NOT YET")) out_display_text(x, c.longName, "not yet");
        return true;
    }
    if (c.kind == 'a') {                             // a message (copy / paste the envelope)
        lk_send(x, c.target);
        return true;
    }
    if (c.kind == 'k') {                             // a command: chosen on the COMMAND page
        lk_do(x, x->lk->setPage(eps::kAreas[eps::kAreaCommand].first));
        lk_send(x, std::string("cmd ") + c.target);
        if (lk_drawing(x)) {
            std::string a1, b1;
            lk_split(c.target, a1, b1);
            lk_screen(x, 10, "CMD TWICE: RUN IT", a1, b1);
        }
        return true;
    }
    if (c.kind == 's') {                             // HOME: the wavesample of the layer
        const int n = int(x->editor->layerWaveSamples(x->sampler->instrument()).size());
        const int k = lk_k127(v, n) + 1;
        if (k != x->editor->wsPosition(x->sampler->instrument())) lk_send(x, "sel ws " + std::to_string(k));
        lk_show_page(x);
        x->fbSent[cell] = lk_cell_get(x, c);
        return true;
    }
    if (c.kind == 't') {                             // TRACK
        const std::string n = c.target;
        Part& P = x->parts[x->sel];
        if (n == "sel") {
            const int k = lk_k127(v, kParts);
            if (k != x->sel) lk_send(x, "inst " + std::to_string(k + 1));
        } else if (n == "ch") {
            const int ch = lk_k127(v, 17);
            if (ch != P.channel) lk_send(x, "instch " + std::to_string(ch));
        } else if (n == "pan") {
            lk_send(x, "trk pan " + std::to_string(v - 64));
        } else if (n == "out") {
            lk_send(x, "trk out " + std::to_string(lk_k127(v, trk_out_count())));
        } else if (n == "fx") {
            lk_send(x, std::string("trk fx ") + (v >= 64 ? "1" : "0"));
        } else if (n == "vol" || n.compare(0, 4, "send") == 0) {
            lk_send(x, "trk " + n + " " + std::to_string(v));
        } else if (n == "mout") {
            lk_send(x, "trk mout " + std::to_string(lk_k127(v, 17)));
        } else {
            x->lk->trkCmd = lk_k127(v, eps::Surface::kTrkCmds);
        }
        bool names = false;
        const std::string t = lk_up(lk_cell_text(x, c, names), 10);
        if (!lk_drawing(x)) out_display_text(x, lk_xlabel(x, c), t);
        else lk_screen(x, 10, lk_context(x), lk_xlabel(x, c), t, names ? 0 : -1, names ? int(t.size()) : 0);
        x->fbSent[cell] = lk_cell_get(x, c);
        return true;
    }
    if (c.kind == 'y' && !lk_cell_valid(x, c)) {    // OFF / INST: nothing to choose
        if (lk_drawing(x)) lk_screen(x, 14, "", "", "");
        return true;
    }
    if (c.kind == 'y') {                             // FX TYPE, FX CMD
        t_eps::Fx& F = *x->fx;
        const int cnt = fx_file_count();
        if (!std::strcmp(c.target, "cmd")) {
            x->lk->fxCmd = lk_k127(v, eps::Surface::kFxCmds);
            lk_show_page(x);
        } else if (F.mode >= 3) {
            const int k = lk_k127(v, int(g_fxRomList.size())) + 1;
            if (k != F.mode - 2) lk_send(x, "fxmode rom " + std::to_string(k));
            else lk_fx_type_show(x);             // at the end: the screen stays (no stock popup)
        } else if (!std::strcmp(c.target, "sel")) {
            lk_send(x, "fxfolder set " + std::to_string(lk_k127(v, int(fx_folders().size()))));
        } else {
            int first = 0, num = 0;
            fx_folder_span(std::clamp(F.pick, 0, cnt - 1), first, num);
            lk_send(x, "fxsel set " + std::to_string(lk_k127(v, num)));
        }
        x->fbSent[cell] = lk_cell_get(x, c);
        return true;
    }
    if (c.kind == 'r') x->lk->meterHold = true;     // the setting stays shown until SMPL
    lk_cell_set(x, c, v);
    if (c.kind == 'r' || c.kind == 'x') {          // their commands draw no screen of their own
        bool names = false;
        const std::string t = lk_up(lk_cell_text(x, c, names), 10);
        if (!lk_drawing(x)) out_display_text(x, lk_xlabel(x, c), t);
        else lk_screen(x, 10, lk_context(x), lk_xlabel(x, c), t, names ? 0 : -1, names ? int(t.size()) : 0);
    }
    x->fbSent[cell] = lk_cell_get(x, c);           // not echoed: the encoder is there already
    return true;
}

void lk_pad(t_eps* x, int note, bool down) {
    if (x->autos->phase) {                           // AUTO SAMPLE: any pad stops it
        if (down) lk_send(x, "autosample cancel");
        return;
    }
    if (down && x->rec->learn) {                     // a pad ends PLAY LOW / HIGH KEY: the keys stay
        x->rec->learn = 0;
        x->rec->asking = false;
        out_display(x, "Keys", "kept");
        return;
    }
    if (down && x->lk->morphSel && note != 49) {     // SELECT WS: another pad cancels
        x->lk->morphSel = false;
        x->lk->morphList.clear();
        if (!lk_text(x, "TRANSWAVE", "CANCELLED")) out_display_text(x, "Transwave", "cancelled");
        return;
    }
    if (name_on(x)) {                                // SAVE: NAME?
        if (down && note >= 36 && note <= 51) name_pad(x, note - 36);
        return;
    }
    if (x->fxt->on) {                                // the FX track
        if (down && note >= 36 && note <= 51) fxt_pad(x, note - 36);
        return;
    }
    if (lk_plug_edit(x)) {                           // EDIT on a plugin track
        if (down && note >= 36 && note <= 51) lk_plug_pad(x, note - 36);
        return;
    }
    if (x->modView) {                                // the MOD view: pads 1-15 the slots, 16 back
        if (down && note >= 36 && note <= 50) { x->modSlot = note - 36; for (int& f : x->fbSent) f = -1; mod_show(x); }
        else if (down && note == 51) { x->modView = false; for (int& f : x->fbSent) f = -1; lk_show_page(x); }
        lk_refresh(x, true);
        return;
    }
    if (x->lk->mode == eps::Surface::Play && note == 40) {   // pad 5 in PLAY: the MOD matrix (CV)
        if (down) { x->modView = true; for (int& f : x->fbSent) f = -1; mod_show(x); lk_refresh(x, true); }
        return;
    }
    if (x->lk->mode == eps::Surface::Play && note == 43) {   // pad 8 in PLAY: LOCAL on / off
        if (down) {
            t_atom a;
            eps_command(x, gensym("local"), 0, &a);
        }
        return;
    }
    int col[16];
    x->lk->padColours(lk_status(x), clock_gettimesince(0), col);
    const int i = note - 36;
    const bool dark = i >= 0 && i < 16 && col[i] == 0;
    const eps::Surface::Actions acts = x->lk->pad(note, down, clock_gettimesince(0), lk_status(x));
    if (acts.size() == 1 && (acts[0] == "save" || acts[0] == "banksave")) {   // SAVE TO? answered: NAME?
        name_begin(x, acts[0] == "banksave");
        return;
    }
    if (acts.empty() && dark) {                      // a pad without a function: nothing to see
        if (down && lk_drawing(x)) lk_screen(x, 14, "", "", "");
        return;
    }
    lk_do(x, acts);
}

void lk_message(t_eps* x, int argc, t_atom* argv) {
    eps::Surface& S = *x->lk;
    if (argc >= 1 && argv[0].a_type == A_FLOAT) {
        x->lkOn = atom_getfloat(argv) != 0;
        if (x->lkOn) {
            lk_refresh(x, true);
            lk_show_home(x);
            // and again after 1.5 and 4 s: at the start (Bela: loadbang) MIDI out may not run yet
            x->lkResync = clock_gettimesince(0) + 1500.0;
            x->lkResyncN = 2;
            clock_delay(x->lkclock, 100);
        }
        return;
    }
    if (argc < 1) return;
    const std::string w = atom_getsymbol(argv)->s_name;
    const int n = argc > 1 ? static_cast<int>(atom_getfloat(argv + 1)) : -1;
    if (w == "edit") {
        lk_do(x, S.setMode(n == 0 ? eps::Surface::Play : eps::Surface::Edit));
    } else if (w == "mode") {
        lk_do(x, S.setMode(S.mode == eps::Surface::Play ? eps::Surface::Edit : eps::Surface::Play));
    } else if (w == "page" && argc > 1 && argv[1].a_type == A_SYMBOL) {
        const char* id = atom_getsymbol(argv + 1)->s_name;
        for (int i = 0; i < eps::kPageCount; ++i)
            if (!strcasecmp(eps::kPages[i].id, id)) lk_do(x, S.setPage(i));
    } else if (w == "legend") {
        lk_do(x, {"@mode"});
    } else if (w == "sync") {
        lk_refresh(x, true);
        lk_show_home(x);
        return;
    } else if (w == "cc" && argc > 2) {          // lk cc <cc> <value>: as from an encoder
        lk_encoder(x, n, static_cast<int>(atom_getfloat(argv + 2)));
    } else if (w == "pad" && argc > 2) {
        lk_pad(x, n, atom_getfloat(argv + 2) > 0);
    } else if (w == "status") {
        t_atom a[3];
        SETSYMBOL(&a[0], gensym(S.mode == eps::Surface::Play ? "play" : "edit"));
        SETSYMBOL(&a[1], gensym(S.current().id));
        SETFLOAT(&a[2], x->lkOn);
        outlet_anything(x->info, gensym("lk"), 3, a);
        return;
    } else {
        pd_error(x, "eps~: lk: no method '%s'", w.c_str());
        return;
    }
    lk_refresh(x, false);
}
