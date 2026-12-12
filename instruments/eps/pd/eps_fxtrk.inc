// The FX track of epsp: part of eps~.cpp, included by eps_lk.inc (it uses the surface's display).
//
// After track 16 (Track > / TRK>, before track 1 with Track <) comes the FX track with three
// slots, one per effect bus (the tracks choose the bus with OUTPUT, no sends, as on the EPS):
//   EPS  FX1: the EPS-16 PLUS effect (the ESP). It is chosen by what its buses do: encoder 1 the
//        function of bus 1 (CHO>REV, HALL, DDL ...), encoder 2 the function of bus 2 (only those
//        that go with bus 1 in an effect; bus 2 gets what the wavesamples put on it), encoder 3
//        the program, if several fit (HALL REVERB, 44KHZ REVERB ...): it loads when the turning
//        stops. Encoder 4 INST FX FOLLOW / IGNORE, 5 / 6 the level of bus 1 / 2 into the
//        effect, 8 bypass (FX=OFF).
//   SEND 1, SEND 2 (fx2 / fx3) an effect of epsp.i~ each (epsp-fx 2 / 3, kFx3Defs: sverb~, vrs23~,
//             vrsm-echo~, vrsm-hall~; wet only, the tracks' sends 1 / 2 go in): encoder 1 the
//        effect (NONE, SVERB, VRS23), 2 its preset, 5 its level, 8 bypass.
// TRACK MODE: pad 1 EPS, pad 2 FX2, pad 3 FX3, pad 10 <TRK, pad 16 MODE. EDIT: the pads the pages
// of the slot (EPS: MIX, then by part, eps_fxpages.h), the encoders their parameters, pad 15 CMD
// (EPS: SAVE EFFECT, COPY TO INST, INIT; FX2 / FX3: INIT), pressed again: run, pad 16 MODE.
// Messages: fxtrk 0|1 (show it), fxtrk slot 0-2, fxlevel 1|2 <0-127>, fxfollow 0|1, fx2 | fx3
// <name>|none, fx2ctl | fx3ctl <name> <0-127>, fx2preset <k>, fx2level <0-127>, fx2bypass 0|1
// (fx3 ... the same); fxpmsg 2|3 ... from epsp-fx; to it: fxp 2|3 load|ctl|level ...

namespace {
constexpr int kFxtOff = 16, kFxtWhite = 1, kFxtOrange = 3, kFxtGreen = 5, kFxtCyan = 6, kFxtBlue = 7,
              kFxtPurple = 8, kFxtDim = 16, kFxtFlash = 32, kFxtPulse = 64;
}

// ---- the EPS effect: chosen by what the buses do -------------------------------------------
void fxt_buses(int k, std::string& b1, std::string& b2) {
    if (k < 0 || k >= fx_file_count()) { b1 = b2 = "?"; return; }
    eps::fxBusSplit(g_fxFileList[size_t(k)].buses, b1, b2);
}
std::vector<std::string> fxt_b1_list() {
    std::vector<std::string> v;
    for (int k = 0; k < fx_file_count(); ++k) {
        std::string a, b;
        fxt_buses(k, a, b);
        if (std::find(v.begin(), v.end(), a) == v.end()) v.push_back(a);
    }
    return v;
}
std::vector<std::string> fxt_b2_list(const std::string& b1) {
    std::vector<std::string> v;
    for (int k = 0; k < fx_file_count(); ++k) {
        std::string a, b;
        fxt_buses(k, a, b);
        if (a == b1 && std::find(v.begin(), v.end(), b) == v.end()) v.push_back(b);
    }
    return v;
}
std::vector<int> fxt_progs(const std::string& b1, const std::string& b2) {
    std::vector<int> v;
    for (int k = 0; k < fx_file_count(); ++k) {
        std::string a, b;
        fxt_buses(k, a, b);
        if (a == b1 && b == b2) v.push_back(k);
    }
    return v;
}
// the program chosen (index into g_fxFileList, -1 none)
int fxt_prog(const t_eps* x) {
    const FxTrk& T = *x->fxt;
    const std::vector<std::string> l1 = fxt_b1_list();
    if (l1.empty()) return -1;
    const std::string b1 = l1[size_t(std::clamp(T.b1, 0, int(l1.size()) - 1))];
    const std::vector<std::string> l2 = fxt_b2_list(b1);
    if (l2.empty()) return -1;
    const std::vector<int> p = fxt_progs(b1, l2[size_t(std::clamp(T.b2, 0, int(l2.size()) - 1))]);
    return p.empty() ? -1 : p[size_t(std::clamp(T.prog, 0, int(p.size()) - 1))];
}
// the picker at the effect that plays (ROM n or the bank effect by its name)
void fxt_sync_picker(t_eps* x) {
    const t_eps::Fx& F = *x->fx;
    FxTrk& T = *x->fxt;
    int at = -1;
    for (int k = 0; k < fx_file_count() && at < 0; ++k) {
        const FxSource& s = g_fxFileList[size_t(k)];
        if (F.mode >= 3 ? s.rom == F.mode - 3 : (F.mode == 2 && s.rom < 0 && fx_file_name(k) == F.bankName)) at = k;
    }
    if (at < 0) return;
    std::string a, b;
    fxt_buses(at, a, b);
    const std::vector<std::string> l1 = fxt_b1_list();
    T.b1 = int(std::find(l1.begin(), l1.end(), a) - l1.begin());
    const std::vector<std::string> l2 = fxt_b2_list(a);
    T.b2 = int(std::find(l2.begin(), l2.end(), b) - l2.begin());
    const std::vector<int> p = fxt_progs(a, b);
    T.prog = int(std::find(p.begin(), p.end(), at) - p.begin());
}

// ---- FX3 ---------------------------------------------------------------------------------
// effects marked heavy (vrs23~) overload the Bela: offered on the Mac only
bool fx3_avail(int k) {
#if defined(__linux__) && (defined(__aarch64__) || defined(__arm__))
    return k <= 0 || k > kFx3DefCount || !kFx3Defs[k - 1].heavy;
#else
    (void)k; return true;
#endif
}
const Fx3Def* fx3_def(const t_eps* x, int cp) {
    const int k = x->fxt->fx[cp] - 1;
    return k >= 0 && k < kFx3DefCount ? &kFx3Defs[k] : nullptr;
}
// fxp <2|3> <words ...> to epsp-fx 2 / 3 (outlet 3; numbers as floats)
void fx3_out(t_eps* x, int cp, const std::string& msg) {
    std::vector<t_atom> a(1);
    SETFLOAT(&a[0], static_cast<t_float>(cp + 2));   // fxp 2|3 ...: to epsp-fx 2 / 3
    size_t i = 0;
    while (i < msg.size()) {
        while (i < msg.size() && msg[i] == ' ') ++i;
        size_t j = i;
        while (j < msg.size() && msg[j] != ' ') ++j;
        if (j > i) {
            const std::string w = msg.substr(i, j - i);
            t_atom t;
            char* end = nullptr;
            const double d = std::strtod(w.c_str(), &end);
            if (end && *end == 0) SETFLOAT(&t, static_cast<t_float>(d));
            else SETSYMBOL(&t, gensym(w.c_str()));
            a.push_back(t);
        }
        i = j;
    }
    outlet_anything(x->info, gensym("fxp"), int(a.size()), a.data());
}
// control i: the encoder's place 0-127 <-> the value the effect takes (lo..hi)
int fx3_raw(const Fx3Def* d, int i, int pos) {
    return d->hi[i] > d->lo[i] ? d->lo[i] + (std::clamp(pos, 0, 127) * (d->hi[i] - d->lo[i]) + 63) / 127 : d->lo[i];
}
int fx3_pos(const Fx3Def* d, int i, int raw) {
    return d->hi[i] > d->lo[i] ? std::clamp(((raw - d->lo[i]) * 127 + (d->hi[i] - d->lo[i]) / 2) / (d->hi[i] - d->lo[i]), 0, 127) : 0;
}
void fx3_level_out(t_eps* x, int cp) {
    const FxTrk& T = *x->fxt;
    char b[48];
    // bypassed: its tracks play dry (eps~ puts them on the dry bus), the effect gets nothing
    std::snprintf(b, sizeof b, "level %g", T.fxByp[cp] ? 0.0 : T.fxLvl[cp] / 127.0);
    fx3_out(x, cp, b);
}
void fx3_values_out(t_eps* x, int cp) {
    const Fx3Def* d = fx3_def(x, cp);
    if (!d) return;
    for (int i = 0; i < d->n; ++i) fx3_out(x, cp, std::string("ctl ") + d->ctl[i] + " " + std::to_string(fx3_raw(d, i, x->fxt->fxVal[cp][i])));
}
// FX3 = effect k (1 .. kFx3DefCount, 0 none): made in epsp-fx3, its defaults, the level
void fx3_preset(t_eps* x, int cp, int p);
void fx3_set(t_eps* x, int cp, int k, bool defaults = true) {
    FxTrk& T = *x->fxt;
    T.fx[cp] = fx3_avail(k) ? std::clamp(k, 0, kFx3DefCount) : 0;
    const Fx3Def* d = fx3_def(x, cp);
    fx3_out(x, cp, std::string("load ") + (d ? d->name : "-"));
    if (!d) return;
    fx3_out(x, cp, "ctl defaults");                      // all its controls, also those not on a page
    if (defaults) {
        T.fxPreset[cp] = 0;
        for (int i = 0; i < d->n; ++i) { T.fxVal[cp][i] = d->def[i]; }
    }
    fx3_values_out(x, cp);
    fx3_level_out(x, cp);
    if (defaults) fx3_preset(x, cp, 0);                 // its first preset (dep5: factory memory 1)
}
void fx3_preset(t_eps* x, int cp, int p) {
    const Fx3Def* d = fx3_def(x, cp);
    if (!d) return;
    FxTrk& T = *x->fxt;
    T.fxPreset[cp] = std::clamp(p, 0, d->presets - 1);
    std::string m = d->presetMsg[T.fxPreset[cp]];
    for (size_t a = 0; a <= m.size();) {             // its messages, ',' between two
        size_t b = m.find(',', a);
        if (b == std::string::npos) b = m.size();
        if (b > a) {
            const std::string w = m.substr(a, b - a);
            fx3_out(x, cp, "ctl " + w);
            const size_t sp = w.rfind(' ');             // "<ctl name> <value>": the local value too
            for (int i = 0; sp != std::string::npos && i < d->n; ++i)
                if (w.compare(0, sp, d->ctl[i]) == 0 && std::strlen(d->ctl[i]) == sp)
                    T.fxVal[cp][i] = fx3_pos(d, i, std::atoi(w.c_str() + sp + 1));
        }
        a = b + 1;
    }
    fx3_out(x, cp, "ctl dump");                          // its values back (fxpmsg 2|3 dump ...)
}

// ---- moving onto and off the FX track ------------------------------------------------------
void fxt_show(t_eps* x);
void lk_refresh(t_eps* x, bool force);
void fxt_enter(t_eps* x, bool on) {
    FxTrk& T = *x->fxt;
    T.on = on;
    T.cmdArm = -1e9;
    for (int& v : x->fbSent) v = -1;
    if (on) {
        fxt_sync_picker(x);
        out_value(x, "fxtrk", 1);
        fxt_show(x);
    } else {
        out_value(x, "fxtrk", 0);
        lk_show_home(x);
    }
    lk_refresh(x, true);
}
// Track > / Track <, TRK> / <TRK: 1 .. 16, FX, 1 ...
void fxt_step(t_eps* x, int dir) {
    FxTrk& T = *x->fxt;
    if (T.on) {
        fxt_enter(x, false);
        select_part(x, dir > 0 ? 0 : kParts - 1);
        lk_show_home(x);
        return;
    }
    if ((dir > 0 && x->sel == kParts - 1) || (dir < 0 && x->sel == 0)) { fxt_enter(x, true); return; }
    select_part(x, ((x->sel + (dir > 0 ? 1 : -1)) % kParts + kParts) % kParts);
}

// ---- the display -------------------------------------------------------------------------
std::string fxt_ctx(const t_eps* x) {
    const FxTrk& T = *x->fxt;
    const int cp = std::max(0, T.slot - 1);       // the effect slot: 0 FX2, 1 FX3
    if (T.slot == 0) return "FX EPS";
    const Fx3Def* d = fx3_def(x, cp);
    return std::string(cp ? "SEND2 " : "SEND1 ") + (d ? d->name : "NONE");
}
void fxt_show(t_eps* x) {
    if (!x->lkOn) return;
    const FxTrk& T = *x->fxt;
    const int cp = std::max(0, T.slot - 1);       // the effect slot: 0 FX2, 1 FX3
    const t_eps::Fx& F = *x->fx;
    std::string small, a, b;
    if (T.slot == 0) {
        const int k = fxt_prog(x);
        std::string b1 = "?", b2 = "?";
        fxt_buses(k, b1, b2);
        if (x->lk->mode == eps::Surface::Edit) {
            const std::vector<eps::FxPage> pg = fx_pages(F.m);
            small = "FX EPS " + (F.m.loaded() && !pg.empty()
                                 ? pg[size_t(std::clamp(T.page, 0, int(pg.size()) - 1))].title + " " +
                                   std::to_string(T.page + 1) + "/" + std::to_string(pg.size())
                                 : std::string("NO EFFECT"));
            lk_split(F.m.loaded() ? fx_mode_name(x, F.mode) : "NO EFFECT", a, b);
        } else {                                     // what plays and what its buses do
            const std::string nm = F.mode == 0 ? fx_mode_name(x, std::max(1, F.lastMode)) : fx_mode_name(x, F.mode);
            std::string legend;
            if (!F.m.loaded()) b1 = b2 = "-";
            g_fxCats.category(nm, &legend);
            if (legend.empty() && F.m.loaded()) g_fxCats.category(F.m.name(), &legend);
            if (!legend.empty()) eps::fxBusSplit(legend, b1, b2);
            small = std::string("FX EPS ") + (F.mode == 0 ? "BYPASS " : F.mode == 1 ? "INST " : "") + nm;
            if (fx_x_external(F)) small += " X-IN";   // bus 1: the sends 3 only
            a = "1 " + b1;
            b = "2 " + b2;
        }
    } else {
        const Fx3Def* d = fx3_def(x, cp);
        small = fxt_ctx(x);
        if (x->lk->mode == eps::Surface::Edit && d)
            small += std::string(" ") + d->pageTitle[std::clamp(T.page, 0, d->pages - 1)];
        if (T.fxByp[cp]) small += " BYPASS";
        a = d ? d->name : "NONE";
        b = d ? d->preset[std::clamp(T.fxPreset[cp], 0, d->presets - 1)] : "";
    }
    if (lk_drawing(x)) lk_screen(x, 10, small, a, b);
    else out_display_text(x, small, a + " " + b);
}
void fxt_value(t_eps* x, const std::string& label, const std::string& value) {
    if (lk_drawing(x)) lk_screen(x, 10, fxt_ctx(x), lk_up(label, 10), lk_up(value, 10));
    else out_display_text(x, label, value);
}

// ---- encoders ----------------------------------------------------------------------------
// The value of encoder i (0-127) as it is now, -1 = nothing on it.
int fxt_enc_value(t_eps* x, int i) {
    const FxTrk& T = *x->fxt;
    const int cp = std::max(0, T.slot - 1);       // the effect slot: 0 FX2, 1 FX3
    const t_eps::Fx& F = *x->fx;
    if (x->lk->mode == eps::Surface::Edit) {
        if (T.slot == 0) {
            const std::vector<eps::FxPage> pg = fx_pages(F.m);
            if (!F.m.loaded() || pg.empty()) return -1;
            const int c = pg[size_t(std::clamp(T.page, 0, int(pg.size()) - 1))].cell[i];
            return c < 0 ? -1 : fx_to127(F.m.params()[size_t(c)]);
        }
        const Fx3Def* d = fx3_def(x, cp);
        if (!d) return -1;
        const int c = d->page[std::clamp(T.page, 0, d->pages - 1)][i];
        return c < 0 ? -1 : T.fxVal[cp][c];
    }
    if (T.slot == 0) {
        const std::vector<std::string> l1 = fxt_b1_list();
        const int b1 = std::clamp(T.b1, 0, std::max(0, int(l1.size()) - 1));
        switch (i) {
            case 0: return lk_n127(b1, int(l1.size()));
            case 1: return l1.empty() ? 0 : lk_n127(T.b2, int(fxt_b2_list(l1[size_t(b1)]).size()));
            case 2: {
                if (l1.empty()) return 0;
                const std::vector<std::string> l2 = fxt_b2_list(l1[size_t(b1)]);
                if (l2.empty()) return 0;
                return lk_n127(T.prog, int(fxt_progs(l1[size_t(b1)], l2[size_t(std::clamp(T.b2, 0, int(l2.size()) - 1))]).size()));
            }
            case 3: return T.follow ? 127 : 0;
            case 4: return T.lvl1;
            case 5: return T.lvl2;
            case 7: return F.mode == 0 ? 127 : 0;
            default: return -1;
        }
    }
    const Fx3Def* d = fx3_def(x, cp);
    switch (i) {
        case 0: return lk_n127(T.fx[cp], kFx3DefCount + 1);
        case 1: return d ? lk_n127(T.fxPreset[cp], d->presets) : -1;
        case 4: return T.fxLvl[cp];
        case 7: return T.fxByp[cp] ? 127 : 0;
        default: return -1;
    }
}

void fxt_tick(t_eps* x) {                            // the turning stopped: load the program chosen
    FxTrk& T = *x->fxt;
    if (T.pendingLoad < 0) {                         // the effect's values came back: the encoders
        if (T.refreshPending) { T.refreshPending = false; lk_refresh(x, false); }
        return;
    }
    T.refreshPending = false;
    const int k = T.pendingLoad;
    T.pendingLoad = -1;
    T.follow = false;
    if (fx_load_file(x, k)) fx_page_out(x);
    fxt_show(x);
    lk_refresh(x, false);
}

bool fxt_encoder(t_eps* x, int cc, int v) {
    int pg = 0, i = 0;
    if (!eps::Surface::ccPage(cc, pg, i)) return true;
    x->lk->fwPage = pg;
    FxTrk& T = *x->fxt;
    const int cp = std::max(0, T.slot - 1);       // the effect slot: 0 FX2, 1 FX3
    t_eps::Fx& F = *x->fx;
    const int prev = x->fbSent[i];
    x->fbSent[i] = v;
    // a list (bus 1, bus 2, program, FX3 effect and preset): one entry per step of the encoder,
    // not the 0-127 range spread over the list (that took many steps per entry); the value
    // sent back is the entry's place, so the next step goes on from there
    auto pick = [&](int cur, int n) {
        if (n <= 1) return 0;
        if (prev < 0) return lk_k127(v, n);
        const int d = v > prev ? 1 : v < prev ? -1 : 0;
        x->fbSent[i] = -1;                           // sent again: where the entry is
        return std::clamp(cur + d, 0, n - 1);
    };
    if (x->lk->mode == eps::Surface::Edit) {
        if (T.cmdArm > 0 && i == 0) {                // CMD shown: encoder 1 the command
            const int n = T.slot == 0 ? 3 : 1;
            T.cmd = lk_k127(v, n);
            static const char* const kCmd[3] = {"SAVE EFFECT", "COPY TO INST", "INIT"};
            T.cmdArm = clock_gettimesince(0);
            if (lk_drawing(x)) lk_screen(x, 10, "CMD  PRESS AGAIN", "", kCmd[T.slot == 0 ? T.cmd : 2]);
            return true;
        }
        if (T.slot == 0) {
            const std::vector<eps::FxPage> p = fx_pages(F.m);
            if (!F.m.loaded() || p.empty()) return true;
            T.page = std::clamp(T.page, 0, int(p.size()) - 1);
            const int c = p[size_t(T.page)].cell[i];
            if (c < 0) { if (lk_drawing(x)) lk_screen(x, 14, "", "", ""); return true; }
            fx_edit_prepare(x);
            F.m.setParam(c, fx_from127(F.m.params()[size_t(c)], v));
            const auto& q = F.m.params()[size_t(c)];
            fxt_value(x, q.name, fx_value_text(q));
            fx_page_out(x);
            return true;
        }
        const Fx3Def* d = fx3_def(x, cp);
        if (!d) return true;
        const int c = d->page[std::clamp(T.page, 0, d->pages - 1)][i];
        if (c < 0) { if (lk_drawing(x)) lk_screen(x, 14, "", "", ""); return true; }
        T.fxVal[cp][c] = v;
        T.last = d->ctl[c];
        T.said = false;
        fx3_out(x, cp, std::string("ctl ") + d->ctl[c] + " " + std::to_string(fx3_raw(d, c, v)));
        // one screen only: the value as the effect says it (fx3msg display, at once), else its value
        if (!T.said) fxt_value(x, d->label[c], std::to_string(fx3_raw(d, c, v)));
        return true;
    }
    if (T.slot == 0) {
        const std::vector<std::string> l1 = fxt_b1_list();
        if (l1.empty() && i <= 2) { fxt_value(x, "EFFECTS", "NONE"); return true; }
        switch (i) {
            case 0: case 1: case 2: {
                if (i == 0) { const int b = pick(std::clamp(T.b1, 0, int(l1.size()) - 1), int(l1.size())); if (b != T.b1) { T.b1 = b; T.b2 = 0; T.prog = 0; } }
                const std::string b1 = l1[size_t(std::clamp(T.b1, 0, int(l1.size()) - 1))];
                const std::vector<std::string> l2 = fxt_b2_list(b1);
                if (i == 1) { const int b = pick(std::clamp(T.b2, 0, int(l2.size()) - 1), int(l2.size())); if (b != T.b2) { T.b2 = b; T.prog = 0; } }
                const std::vector<int> pr = fxt_progs(b1, l2[size_t(std::clamp(T.b2, 0, int(l2.size()) - 1))]);
                if (i == 2) T.prog = pick(std::clamp(T.prog, 0, int(pr.size()) - 1), int(pr.size()));
                const int k = fxt_prog(x);
                if (k >= 0) {
                    T.pendingLoad = k;               // loads when the turning stops
                    clock_delay(x->fxtclock, 300);
                    std::string a, b;
                    fxt_buses(k, a, b);
                    if (lk_drawing(x)) lk_screen(x, 10, "FX EPS " + fx_file_name(k), "1 " + a, "2 " + b);
                    else out_display_text(x, "FX " + fx_file_name(k), "1 " + a + " 2 " + b);
                }
                for (int e = 0; e < 3; ++e) if (e != i) x->fbSent[e] = -1;   // the others follow
                lk_refresh(x, false);
                return true;
            }
            case 3:
                T.follow = v >= 64;
                if (T.follow && !F.inst.empty()) fx_set_mode(x, 1);
                else if (!T.follow && F.mode == 1) { const int k = fxt_prog(x); if (k >= 0) fx_load_file(x, k); }
                fx_page_out(x);
                fxt_value(x, "INST FX", T.follow ? (F.inst.empty() ? "FOLLOW NONE" : "FOLLOW") : "IGNORE");
                return true;
            case 4: case 5:
                (i == 4 ? T.lvl1 : T.lvl2) = v;
                fxt_value(x, i == 4 ? "BUS1 LEVEL" : "BUS2 LEVEL", std::to_string(v));
                return true;
            case 7:
                if ((v >= 64) != (F.mode == 0)) lk_send(x, v >= 64 ? "fx 0" : "fx 1");
                fxt_value(x, "BYPASS", F.mode == 0 ? "ON" : "OFF");
                return true;
            default:
                if (lk_drawing(x)) lk_screen(x, 14, "", "", "");
                return true;
        }
    }
    const Fx3Def* d = fx3_def(x, cp);
    switch (i) {
        case 0: {
            int k = pick(T.fx[cp], kFx3DefCount + 1);
            const int dir = k > T.fx[cp] ? 1 : -1;
            // past the effects this machine does not offer (the Bela: vrs23, dep5, re3); at the end of the list
            // with none left: stay (this loop ran forever there: the audio thread stuck, CPU time limit exceeded)
            while (k != T.fx[cp] && !fx3_avail(k)) {
                const int next = k + dir;
                k = next < 0 || next > kFx3DefCount ? T.fx[cp] : next;
            }
            if (k != T.fx[cp]) fx3_set(x, cp, k);
            fxt_show(x);
            for (int& f : x->fbSent) f = -1;
            lk_refresh(x, false);
            return true;
        }
        case 1:
            if (!d) return true;
            {
                const int p = pick(T.fxPreset[cp], d->presets);
                if (p != T.fxPreset[cp]) fx3_preset(x, cp, p);
            }
            fxt_show(x);
            lk_refresh(x, false);
            return true;
        case 4:
            T.fxLvl[cp] = v;
            fx3_level_out(x, cp);
            fxt_value(x, cp ? "SEND2 LEVEL" : "SEND1 LEVEL", std::to_string(v));
            return true;
        case 7:
            T.fxByp[cp] = v >= 64;
            fx3_level_out(x, cp);
            fxt_value(x, "BYPASS", T.fxByp[cp] ? "ON" : "OFF");
            return true;
        default:
            if (lk_drawing(x)) lk_screen(x, 14, "", "", "");
            return true;
    }
}

// a value said by effect slot fp (fxpmsg 2|3 display <title> <value>): shown when it was turned last
void fxt_fx3_display(t_eps* x, int fp, const std::string& title, const std::string& value) {
    const FxTrk& T = *x->fxt;
    const int cp = std::max(0, T.slot - 1);       // the effect slot: 0 FX2, 1 FX3
    if (fp != cp) return;
    const Fx3Def* d = fx3_def(x, cp);
    if (!x->lkOn || !T.on || T.slot < 1 || !d || x->lk->mode != eps::Surface::Edit) return;
    std::string t = title;
    for (char& c : t) c = char(std::tolower(static_cast<unsigned char>(c)));
    t.erase(std::remove(t.begin(), t.end(), ' '), t.end());
    auto norm = [](std::string v) {
        for (char& c : v) c = char(std::tolower(static_cast<unsigned char>(c)));
        v.erase(std::remove(v.begin(), v.end(), ' '), v.end());
        return v;
    };
    for (int i = 0; i < d->n; ++i)
        if (T.last == d->ctl[i] && (t == norm(d->ctl[i]) || (*d->say[i] && t == norm(d->say[i])))) {
            x->fxt->said = true;
            fxt_value(x, d->label[i], value);
        }
}

// ---- pads --------------------------------------------------------------------------------
void fxt_pad(t_eps* x, int i) {
    FxTrk& T = *x->fxt;
    const int cp = std::max(0, T.slot - 1);       // the effect slot: 0 FX2, 1 FX3
    t_eps::Fx& F = *x->fx;
    if (i == 15) {                                   // MODE
        T.cmdArm = -1e9;
        x->lk->setMode(x->lk->mode == eps::Surface::Play ? eps::Surface::Edit : eps::Surface::Play);
        T.page = 0;
        for (int& v : x->fbSent) v = -1;
        fxt_show(x);
        lk_refresh(x, true);
        return;
    }
    if (x->lk->mode == eps::Surface::Play) {
        if (i >= 0 && i <= 2) {                      // EPS (FX1), FX2, FX3
            T.slot = i;
            T.page = 0;
            if (i == 0) fxt_sync_picker(x);
            for (int& v : x->fbSent) v = -1;
            fxt_show(x);
            lk_refresh(x, true);
        } else if (i == 9) {
            fxt_step(x, -1);                         // <TRK: track 16
        }
        return;
    }
    if (i == 14) {                                   // CMD: shows the command, again: runs it
        const double now = clock_gettimesince(0);
        static const char* const kCmd[3] = {"SAVE EFFECT", "COPY TO INST", "INIT"};
        const int c = T.slot == 0 ? std::clamp(T.cmd, 0, 2) : 2;
        if (T.cmdArm > 0 && now - T.cmdArm < 3 * eps::Surface::kTwiceMs) {
            T.cmdArm = -1e9;
            if (T.slot >= 1) { fx3_preset(x, cp, 0); fxt_value(x, "INIT", "DONE"); }
            else if (c == 0) lk_send(x, "fxsave");
            else if (c == 1) lk_send(x, "fxcopy inst");
            else if (F.mode >= 3) { fx_set_mode(x, F.mode); fx_page_out(x); fxt_value(x, "INIT", "DONE"); }   // ROM: its defaults
            else if (F.mode == 2) {                  // a file: loaded again
                int k = -1;
                for (int j = 0; j < fx_file_count() && k < 0; ++j)
                    if (g_fxFileList[size_t(j)].rom < 0 && fx_file_name(j) == F.bankName) k = j;
                if (k >= 0 && fx_load_file(x, k)) { fx_page_out(x); fxt_value(x, "INIT", "DONE"); }
                else fxt_value(x, "INIT", "NO FILE");
            } else fxt_value(x, "INIT", "NOT FOR INST");
            lk_refresh(x, true);
            return;
        }
        T.cmdArm = now;
        x->fbSent[0] = -1;
        if (lk_drawing(x)) lk_screen(x, 10, "CMD  PRESS AGAIN", "", kCmd[c]);
        else out_display_text(x, "CMD", kCmd[c]);
        lk_refresh(x, true);
        return;
    }
    T.cmdArm = -1e9;
    const int pages = T.slot == 0 ? (F.m.loaded() ? int(fx_pages(F.m).size()) : 0) : (fx3_def(x, cp) ? fx3_def(x, cp)->pages : 0);
    if (i < std::min(pages, 14)) {
        T.page = i;
        F.page = i;
        for (int& v : x->fbSent) v = -1;
        fxt_show(x);
        lk_refresh(x, true);
    }
}

void fxt_colours(t_eps* x, int col[16]) {
    const FxTrk& T = *x->fxt;
    const int cp = std::max(0, T.slot - 1);       // the effect slot: 0 FX2, 1 FX3
    const t_eps::Fx& F = *x->fx;
    for (int i = 0; i < 16; ++i) col[i] = kFxtOff;
    if (x->lk->mode == eps::Surface::Play) {
        col[0] = kFxtCyan + (T.slot == 0 ? kFxtPulse : 0);   // effects: cyan
        for (int q = 0; q < 2; ++q)
            col[1 + q] = (fx3_def(x, q) ? kFxtCyan : kFxtDim + kFxtCyan) + (T.slot == 1 + q ? kFxtPulse : 0);
        col[9] = kFxtDim + kFxtOrange;
        col[15] = kFxtPurple;                        // MODE
        return;
    }
    const int pages = T.slot == 0 ? (F.m.loaded() ? int(fx_pages(F.m).size()) : 0) : (fx3_def(x, cp) ? fx3_def(x, cp)->pages : 0);
    const int c = kFxtCyan;                          // effects: cyan (EPS, SEND 1, SEND 2 by their pads)
    for (int i = 0; i < std::min(pages, 14); ++i) col[i] = i == T.page ? c + kFxtPulse : kFxtDim + c;
    col[14] = T.cmdArm > 0 && clock_gettimesince(0) - T.cmdArm < 3 * eps::Surface::kTwiceMs ? kFxtWhite + kFxtFlash : kFxtDim + kFxtWhite;
    col[15] = kFxtPurple;
}

// the encoder values and the pads (from lk_refresh)
void fxt_refresh(t_eps* x, bool force) {
    for (int i = 0; i < 8; ++i) {
        const int v = fxt_enc_value(x, i);
        if (v < 0 || (!force && v == x->fbSent[i])) continue;
        x->fbSent[i] = v;
        const int cc = eps::Surface::ccOf(x->lk->fwPage, i);
        if (cc < 0) continue;
        outlet_float(x->info, 0xB0 | ((lk_channel(x) - 1) & 15));
        outlet_float(x->info, cc);
        outlet_float(x->info, v);
    }
    int col[16];
    fxt_colours(x, col);
    for (int i = 0; i < 16; ++i) {
        if (!force && col[i] == x->ledSent[i]) continue;
        x->ledSent[i] = col[i];
        outlet_float(x->info, 0x90 | ((x->padch - 1) & 15));
        outlet_float(x->info, 36 + i);
        outlet_float(x->info, col[i] ? col[i] : 16);
    }
}

// ---- SAVE PERF / LOAD PERF -----------------------------------------------------------------
void fxt_perf_save(t_eps* x, FILE* f) {
    const FxTrk& T = *x->fxt;
    std::fprintf(f, "fxtrk %d %d %d %d\n", T.follow ? 1 : 0, T.lvl1, T.lvl2, x->fx->mode != 0 ? 1 : 0);
    const t_eps::Fx& F = *x->fx;                     // the EPS effect: ROM n, a file, the instrument's
    const int m = F.mode == 0 ? F.lastMode : F.mode;
    if (m >= 3) std::fprintf(f, "fxprog rom %d\n", m - 2);
    else if (m == 2 && !F.bankName.empty()) std::fprintf(f, "fxprog file %s\n", spaces_to_underscore(F.bankName).c_str());
    else if (m == 1) std::fprintf(f, "fxprog inst\n");
    for (int cp = 0; cp < 2; ++cp) {                // FX2, FX3
        const Fx3Def* d = fx3_def(x, cp);
        std::fprintf(f, "fx%d %s %d %d %d", cp + 2, d ? d->name : "-", T.fxPreset[cp], T.fxLvl[cp], T.fxByp[cp] ? 1 : 0);
        for (int i = 0; d && i < d->n; ++i) std::fprintf(f, " %d", T.fxVal[cp][i]);
        std::fprintf(f, "\n");
    }
}
void fxt_perf_load(t_eps* x, const std::vector<std::string>& lines) {
    FxTrk& T = *x->fxt;
    for (const std::string& l : lines) {
        int a = 0, b = 127, c = 127, d = 1;
        char nm[64] = {0};
        char what[16] = {0}, rest[200] = {0};
        if (std::sscanf(l.c_str(), "fxtrk %d %d %d %d", &a, &b, &c, &d) >= 3) {
            T.follow = a != 0;
            T.lvl1 = std::clamp(b, 0, 127);
            T.lvl2 = std::clamp(c, 0, 127);
            if (d == 0) fx_set_mode(x, 0);
        } else if (std::sscanf(l.c_str(), "fxprog %15s %199[^\n]", what, rest) >= 1) {
            const std::string w = what;
            const bool off = x->fx->mode == 0;
            if (w == "rom") fx_set_mode(x, 2 + std::atoi(rest));
            else if (w == "inst") fx_set_mode(x, 1);
            else if (w == "file") {
                std::string want = rest;
                for (char& ch : want) if (ch == '_') ch = ' ';
                for (int k = 0; k < fx_file_count(); ++k)
                    if (g_fxFileList[size_t(k)].rom < 0 && fx_file_name(k) == want) { fx_load_file(x, k); break; }
            }
            if (off) { x->fx->lastMode = x->fx->mode; fx_set_mode(x, 0); }
        } else if ((l.compare(0, 4, "fx2 ") == 0 || l.compare(0, 4, "fx3 ") == 0) &&
                   std::sscanf(l.c_str() + 4, "%63s %d %d %d", nm, &a, &b, &c) == 4) {
            const int cp = l[2] - '2';               // fx2: FX2, fx3: FX3
            int k = 0;
            for (int i = 0; i < kFx3DefCount; ++i) if (!std::strcmp(nm, kFx3Defs[i].name)) k = i + 1;
            T.fxPreset[cp] = a;
            T.fxLvl[cp] = std::clamp(b, 0, 127);
            T.fxByp[cp] = c != 0;
            fx3_set(x, cp, k, false);                // its values follow (no first preset)
            if (const Fx3Def* df = fx3_def(x, cp)) {
                T.fxPreset[cp] = std::clamp(a, 0, df->presets - 1);
                std::istringstream s(l);
                std::string w;
                for (int i = 0; i < 5 && (s >> w); ++i) {}
                for (int i = 0; i < df->n && (s >> w); ++i) T.fxVal[cp][i] = std::clamp(std::atoi(w.c_str()), 0, 127);
                fx3_values_out(x, cp);
            }
        }
    }
}

// ---- messages (eps_command) ------------------------------------------------------------------
bool fxt_command(t_eps* x, const std::string& w, int argc, t_atom* argv) {
    FxTrk& T = *x->fxt;
    auto num = [&](int i, int def) { return argc > i ? static_cast<int>(atom_getfloat(argv + i)) : def; };
    auto sym = [&](int i) { return argc > i && argv[i].a_type == A_SYMBOL ? std::string(atom_getsymbol(argv + i)->s_name) : std::string(); };
    if (w == "fxtrk") {
        if (sym(0) == "slot") { T.slot = std::clamp(num(1, 0), 0, 2); if (T.on) { fxt_show(x); lk_refresh(x, true); } }
        else fxt_enter(x, num(0, 1) != 0);
        return true;
    }
    if (w == "fxlevel") {                            // fxlevel 1|2 <0-127>
        (num(0, 1) == 2 ? T.lvl2 : T.lvl1) = std::clamp(num(1, 127), 0, 127);
        return true;
    }
    if (w == "fxfollow") {
        T.follow = num(0, 1) != 0;
        if (T.follow && !x->fx->inst.empty()) fx_set_mode(x, 1);
        fx_page_out(x);
        return true;
    }
    // fx2 | fx3 ...: the effect of FX2 / FX3; fxpmsg 2|3 ...: what epsp-fx 2 / 3 reports
    const bool fxw = w.size() >= 3 && w[0] == 'f' && w[1] == 'x' && (w[2] == '2' || w[2] == '3');
    if (fxw || w == "fxpmsg") {
        const int cp = fxw ? w[2] - '2' : std::clamp(num(0, 2), 2, 3) - 2;
        const std::string rest = fxw ? w.substr(3) : std::string("msg");
        if (!fxw) { --argc; ++argv; }               // fxpmsg: after the slot
        if (rest.empty()) {                          // fx2 <name>|none
            const std::string n = sym(0);
            int k = 0;
            for (int i = 0; i < kFx3DefCount; ++i) if (n == kFx3Defs[i].name) k = i + 1;
            fx3_set(x, cp, k);
            return true;
        }
        if (rest == "ctl") {                         // fx2ctl <name> <0-127> (a name of words: val time)
            const Fx3Def* d = fx3_def(x, cp);
            std::string nm;
            for (int a = 0; a + 1 < argc; ++a) {
                if (argv[a].a_type == A_SYMBOL) nm += (nm.empty() ? "" : " ") + sym(a);
                else nm += (nm.empty() ? "" : " ") + std::to_string(num(a, 0));
            }
            for (int i = 0; d && i < d->n; ++i)
                if (nm == d->ctl[i]) {
                    T.fxVal[cp][i] = std::clamp(num(argc - 1, 0), 0, 127);
                    fx3_out(x, cp, "ctl " + nm + " " + std::to_string(fx3_raw(d, i, T.fxVal[cp][i])));
                }
            return true;
        }
        if (rest == "preset") { fx3_preset(x, cp, num(0, 0)); return true; }
        if (rest == "level") { T.fxLvl[cp] = std::clamp(num(0, 100), 0, 127); fx3_level_out(x, cp); return true; }
        if (rest == "bypass") { T.fxByp[cp] = num(0, 1) != 0; fx3_level_out(x, cp); return true; }
        if (rest == "msg") {                         // dump <name> v0 .., display <t> <v>
            const std::string what = sym(0);
            const Fx3Def* d = fx3_def(x, cp);
            if (what == "value" && d && argc >= 4) {   // value <control> <0-127> <raw> <text> (dep5~)
                for (int i = 0; i < d->n; ++i)
                    if (sym(1) == d->ctl[i] || "val " + sym(1) == d->ctl[i])
                        T.fxVal[cp][i] = fx3_pos(d, i, num(3, 0));
                // the encoders a little later, once for all (a recall reports every control: one
                // update per value took the MIDI out from the display)
                if (T.on && T.pendingLoad < 0 && !T.refreshPending) { T.refreshPending = true; clock_delay(x->fxtclock, 50); }
            } else if (what == "dump" && d) {
                for (int i = 0; i < d->n; ++i)       // each control from its place in the dump
                    if (d->dump[i] + 2 < argc) T.fxVal[cp][i] = fx3_pos(d, i, num(d->dump[i] + 2, 0));
                if (T.on) lk_refresh(x, false);
            } else if (what == "display" && argc >= 3) {
                std::string v;
                for (int i = 2; i < argc; ++i) {
                    char b[64];
                    if (argv[i].a_type == A_SYMBOL) std::snprintf(b, sizeof b, "%s", atom_getsymbol(argv + i)->s_name);
                    else std::snprintf(b, sizeof b, "%g", atom_getfloat(argv + i));
                    v += (v.empty() ? "" : " ") + std::string(b);
                }
                fxt_fx3_display(x, cp, sym(1), v);
            }
            return true;
        }
    }
    return false;
}
