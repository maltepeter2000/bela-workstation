// The Launch Control XL 3 surface of eps~ (engine/eps_lcxl3.h, menus from
// tools/eps_lcxl3_pages.py): part of eps~.cpp, included after eps_lk.inc.
//
//   lcx 0/1               the surface off / on (on: DAW mode, relative rows, LEDs, display)
//   lcx in <st> <d1> <d2> a MIDI message from the device (CCs; SysEx answers are ignored)
//   lcx faderedit 0/1     EDIT: faders = the R1 parameters (only if pickup works in DAW Control)
//   lcx status            -> lcx <track|edit> <menu id> <on>
// Out: lcxmidi <bytes>    MIDI for the device (to its DAW port)
// The cells of kind m (macros: ENV TYPE / SCALE, KEY LEVEL, FILTER MOD SOURCE ...) come in the
// next step; until then they show NOT YET. The command lists are the Launchkey's (WAVE: its
// WAVE, AMP and LFO lists as groups, Page Up / Down).

void lcx_bytes(t_eps* x, const eps::Lcx3::Bytes& b) {
    if (b.empty()) return;
    std::vector<t_atom> a(b.size());
    for (size_t i = 0; i < b.size(); ++i) SETFLOAT(&a[i], b[i]);
    outlet_anything(x->info, gensym("lcxmidi"), int(a.size()), a.data());
}
void lcx_bytes(t_eps* x, const std::vector<eps::Lcx3::Bytes>& v) {
    for (const auto& b : v) lcx_bytes(x, b);
}

std::string lcx_up(const std::string& s, size_t n) { return lk_up(s, n); }

// The display: stationary 53 (title, name, value) and overlay 54 (name, value).
void lcx_show(t_eps* x, const std::string& title, const std::string& name, const std::string& value) {
    using L = eps::Lcx3;
    lcx_bytes(x, L::layout(L::kStationary, 2));
    lcx_bytes(x, L::text(L::kStationary, 0, lcx_up(title, 20)));
    lcx_bytes(x, L::text(L::kStationary, 1, lcx_up(name, 20)));
    lcx_bytes(x, L::text(L::kStationary, 2, lcx_up(value, 20)));
    lcx_bytes(x, L::layout(L::kStationary, 31));
}
void lcx_pop(t_eps* x, const std::string& name, const std::string& value) {
    using L = eps::Lcx3;
    lcx_bytes(x, L::layout(L::kOverlay, 1));
    lcx_bytes(x, L::text(L::kOverlay, 0, lcx_up(name, 20)));
    lcx_bytes(x, L::text(L::kOverlay, 1, lcx_up(value, 20)));
    lcx_bytes(x, L::layout(L::kOverlay, 31));
}

eps::PageCell lcx_page_cell(const eps::LcxCell& c) { return {c.name, c.name, c.kind, c.target}; }

std::string lcx_context(t_eps* x) {
    std::string s = "T" + std::to_string(x->sel + 1);
    if (x->sampler) {
        s += " L" + std::to_string(x->editor->layer + 1);
        s += " WS" + std::to_string(x->editor->wsPosition(x->sampler->instrument()));
    }
    return s;
}

std::string lcx_menu_title(t_eps* x) {
    const eps::Lcx3& L = *x->lcx;
    std::string t = L.current().title;
    if (!std::strcmp(L.current().id, "ENV")) t = "ENV" + std::to_string(L.env + 1);
    return t;
}

void lcx_show_menu(t_eps* x) {
    eps::Lcx3& L = *x->lcx;
    if (L.mode == eps::Lcx3::Track) {
        std::string a, b;
        lk_home_name(x, a, b);
        const char* const kPage[4] = {"SENDS", "INSERTS", "PAN MIDI", "OUTPUT FX"};
        lcx_show(x, "TRACK " + std::to_string(x->sel + 1) + (L.group() ? "  9-16" : "  1-8"),
                 a + (b.empty() ? "" : " " + b), kPage[std::clamp(L.mixPage, 0, 3)]);
        return;
    }
    std::string a, b;
    lk_home_name(x, a, b);
    lcx_show(x, lcx_context(x), lcx_menu_title(x), a + (b.empty() ? "" : " " + b));
}

void lcx_show_legend(t_eps* x, int row) {
    using L = eps::Lcx3;
    lcx_bytes(x, L::layout(L::kStationary, 3));
    lcx_bytes(x, L::text(L::kStationary, 0, lcx_up(lcx_menu_title(x) + " R" + std::to_string(row), 20)));
    for (int e = 0; e < 8; ++e) {
        const eps::LcxCell& c = x->lcx->cell(row - 1, e);
        lcx_bytes(x, L::text(L::kStationary, 1 + e, c.kind ? lcx_up(c.name, 12) : "-"));
    }
    lcx_bytes(x, L::layout(L::kStationary, 31));
}

void lcx_leds(t_eps* x, bool force) {
    eps::Lcx3& L = *x->lcx;
    L.status.cmd = !x->wave->other ? (x->wave->rs.phase ? 1 : 0) : (x->wave->showingOld ? 3 : 2);
    const auto v = L.ledBytes(L.status);
    for (size_t i = 0; i < v.size(); ++i) {
        if (!force && i < x->lcxLeds.size() && x->lcxLeds[i] == v[i]) continue;
        lcx_bytes(x, v[i]);
    }
    x->lcxLeds = v;
}

// Instrument type: TRANSWAVE if a wavesample of it uses transwave, else STANDARD.
void lcx_fit(t_eps* x) {
    eps::Lcx3& L = *x->lcx;
    eps::Lcx3::InstType t = eps::Lcx3::Standard;
    if (x->sampler)
        for (const auto& w : x->sampler->instrument().waveSamples)
            if (w.second.waveModType() == 6) t = eps::Lcx3::Transwave;
    if (t == L.instType) return;
    L.instType = t;
    const char* id = L.current().id;
    if (!std::strcmp(id, "PS") || !std::strcmp(id, "PT"))
        L.menu = eps::Lcx3::findMenu(t == eps::Lcx3::Transwave ? "PT" : "PS");
}

// A step of an edit parameter in its own units: faster when turned fast.
void lcx_estep(t_eps* x, const char* name, int d) {
    if (!x->sampler) return;
    const int id = eps::Editor::find(name);
    if (id < 0) return;
    const eps::EditParam& p = eps::kEditParams[id];
    eps::Instrument& in = x->sampler->editInstrument();
    x->editor->step(in, id, d, std::abs(d) >= 3);
    // as "e": the loop snaps, the points limit each other, instrument changes apply
    wave_settle(x);
    const std::string pn = p.name;
    if (x->value[kC_alf] && (pn == "w_lend" || pn == "w_lendf" || pn == "w_lst" || pn == "w_lstf"))
        eps::autoLoopSnap(in, x->editor->ws, pn == "w_lend" || pn == "w_lendf");
    if (p.scope == 'p' || p.scope == 'f') out_edump(x, "pf");
    else out_einfo(x, id);
    out_shown(x, p.name, p.label, x->editor->text(in, id));
    if (p.scope == 'i' || p.scope == 'm') apply(x);
}

// A control of eps_params.py, stepped in its own units.
void lcx_cstep(t_eps* x, const char* name, int d) {
    const Control* k = find_control(name);
    if (!k) return;
    const int i = control_index(k);
    const int v = std::clamp(int(x->value[i]) + d, int(k->lo), int(k->hi));
    lk_send(x, "n " + std::string(name) + " " + std::to_string(to127(*k, v)));
}

// The other kinds: through the Launchkey's 0..127 path, one step per detent.
void lcx_step127(t_eps* x, const eps::PageCell& c, int d) {
    const int v = std::clamp(lk_cell_get(x, c) + d, 0, 127);
    if (c.kind == 'y') {                             // FX SELECT / FX FILE, as lk_encoder
        t_eps::Fx& F = *x->fx;
        const int cnt = fx_file_count();
        if (F.mode >= 3) {
            const int k = lk_k127(v, int(g_fxRomList.size())) + 1;
            if (k != F.mode - 2) lk_send(x, "fxmode rom " + std::to_string(k));
        } else if (!std::strcmp(c.target, "sel")) {
            lk_send(x, "fxfolder set " + std::to_string(lk_k127(v, int(fx_folders().size()))));
        } else if (cnt > 0) {
            int first = 0, num = 0;
            fx_folder_span(std::clamp(F.pick, 0, cnt - 1), first, num);
            lk_send(x, "fxsel set " + std::to_string(lk_k127(v, num)));
        }
        return;
    }
    lk_cell_set(x, c, v);
}

void lcx_cell(t_eps* x, int row, int enc, int d) {
    const eps::LcxCell& c = x->lcx->cell(row, enc);
    const eps::PageCell pc = lcx_page_cell(c);
    if (c.kind == 'm' || c.kind == '-') { lcx_pop(x, c.name, "NOT YET"); return; }
    if (c.kind == 'e') lcx_estep(x, c.target, d);
    else if (c.kind == 'c') lcx_cstep(x, c.target, d);
    else lcx_step127(x, pc, d);
    bool names = false;
    lcx_pop(x, c.name, lk_cell_text(x, pc, names));
}

// TRACK MODE: row r of the mixer page, track k (0-15)
void lcx_mix(t_eps* x, int r, int k, int d) {
    const eps::LcxCell& c = eps::kLcxMixer[x->lcx->mixPage].row[r];
    if (!c.kind) return;
    if (c.kind == '-') { lcx_pop(x, c.name, "NOT YET"); return; }
    Part& P = x->parts[k];
    const std::string n = c.target, tk = " " + std::to_string(k + 1);
    std::string val;
    if (n.compare(0, 4, "send") == 0) {
        const int v = std::clamp(P.send[n[4] - '1'] + d, 0, 127);
        lk_send(x, "trk " + n + " " + std::to_string(v) + tk);
        val = std::to_string(v);
    } else if (n == "pan") {
        lk_send(x, "trk pan " + std::to_string(std::clamp(P.pan + d, -64, 63)) + tk);
        val = std::to_string(P.pan);
    } else if (n == "mout") {
        lk_send(x, "trk mout " + std::to_string(std::clamp(P.mout + d, 0, 16)) + tk);
        val = P.mout ? std::to_string(P.mout) : "OFF";
    } else if (n == "out") {
        lk_send(x, "trk out " + std::to_string(std::clamp(P.out + d, 0, trk_out_count() - 1)) + tk);
        val = std::to_string(P.out);
    } else if (n == "fx") {
        lk_send(x, std::string("trk fx ") + (d > 0 ? "1" : "0") + tk);
        val = P.fx ? "ON" : "OFF";
    } else if (n == "ch") {                          // MIDI IN: the selected track only
        if (k != x->sel) { lcx_pop(x, c.name, "SELECT TRACK"); return; }
        lk_send(x, "instch " + std::to_string(std::clamp(P.channel + d, 0, 16)));
        val = P.channel ? std::to_string(P.channel) : "OMNI";
    }
    lcx_pop(x, "T" + std::to_string(k + 1) + " " + c.name, val);
}

// The command page: the Launchkey's lists; WAVE has the groups WAVE, AMP, LFO.
const std::vector<int>& lcx_cmd_groups(const char* menu) {
    static const std::vector<int> kWave = {2, 5, 6}, kInst = {0}, kLayer = {1}, kPitch = {3}, kEnv = {7}, kNone;
    if (!std::strcmp(menu, "WAVE")) return kWave;
    if (!std::strcmp(menu, "INST")) return kInst;
    if (!std::strcmp(menu, "LAYER")) return kLayer;
    if (!std::strcmp(menu, "PITCH")) return kPitch;
    if (!std::strcmp(menu, "ENV")) return kEnv;
    return kNone;
}

void lcx_cmd_show(t_eps* x) {
    const LkCmd* k = lk_cmd_now(x);
    lcx_show(x, std::string("CMD ") + x->lcx->current().title, k ? k->name : "NO COMMANDS",
             "PLAY=RUN");
}

void lcx_cmd(t_eps* x, const std::vector<std::string>& w) {
    eps::Surface& S = *x->lk;
    if (w.size() < 2) return;
    const std::string& a = w[1];
    if (a == "open") {
        const auto& g = lcx_cmd_groups(w.size() > 2 ? w[2].c_str() : "");
        if (g.empty()) { x->lcx->cmdOpen = false; lcx_pop(x, x->lcx->current().title, "NO COMMANDS"); return; }
        x->lcxGroup = 0;
        S.cmdArea = g[0];
        S.cmdPick = 0;
        if (const LkCmd* k = lk_cmd_now(x)) if (k->wave >= 0) lk_send(x, "cmd " + std::to_string(k->wave));
        lcx_cmd_show(x);
    } else if (a == "group" && w.size() > 2) {
        const auto& g = lcx_cmd_groups(x->lcx->current().id);
        if (g.empty()) return;
        x->lcxGroup = std::clamp(x->lcxGroup + std::atoi(w[2].c_str()), 0, int(g.size()) - 1);
        S.cmdArea = g[size_t(x->lcxGroup)];
        S.cmdPick = 0;
        if (const LkCmd* k = lk_cmd_now(x)) if (k->wave >= 0) lk_send(x, "cmd " + std::to_string(k->wave));
        lcx_cmd_show(x);
    } else if (a == "pick" && w.size() > 2) {
        const auto& l = lk_cmds(S.cmdArea);
        if (l.empty()) return;
        S.cmdPick = std::clamp(S.cmdPick + (std::atoi(w[2].c_str()) > 0 ? 1 : -1), 0, int(l.size()) - 1);
        if (l[size_t(S.cmdPick)].wave >= 0) lk_send(x, "cmd " + std::to_string(l[size_t(S.cmdPick)].wave));
        lcx_cmd_show(x);
    } else if (a == "arg" && w.size() > 4) {
        // the arguments: R1 E2-E8 = the Launchkey COMMAND page's cells 2-8
        const int r = std::atoi(w[2].c_str()), e = std::atoi(w[3].c_str()), d = std::atoi(w[4].c_str());
        if (r != 0 || e < 1) return;
        const int pg = eps::kAreas[eps::kAreaCommand].first;
        const eps::PageCell& c = eps::kPages[pg].cell[e];
        if (!lk_cell_valid(x, c)) return;
        lk_cell_set(x, c, std::clamp(lk_cell_get(x, c) + d, 0, 127));
        bool names = false;
        lcx_pop(x, lk_xlabel(x, c), lk_cell_text(x, c, names));
    } else if (a == "run") {
        const LkCmd* k = lk_cmd_now(x);
        if (!k) return;
        if (k->wave < 0) lk_send(x, k->msg);
        else lk_send(x, "cmd do");
    } else if (a == "old" || a == "new" || a == "keep" || a == "cancel") {
        lk_send(x, "cmd " + a);
        if (a == "cancel") lcx_show_menu(x);
    }
}

void lcx_do(t_eps* x, const eps::Lcx3::Out& o) {
    eps::Lcx3& L = *x->lcx;
    lcx_bytes(x, o.midi);
    for (const std::string& act : o.acts) {
        std::vector<std::string> w;
        {
            std::string cur;
            for (char ch : act) { if (ch == ' ') { w.push_back(cur); cur.clear(); } else cur += ch; }
            w.push_back(cur);
        }
        const std::string& a = w[0];
        const int n1 = w.size() > 1 ? std::atoi(w[1].c_str()) : 0;
        const int n2 = w.size() > 2 ? std::atoi(w[2].c_str()) : 0;
        const int n3 = w.size() > 3 ? std::atoi(w[3].c_str()) : 0;
        if (a == "@cell") lcx_cell(x, n1, n2, n3);
        else if (a == "@mix") lcx_mix(x, n1, n2, n3);
        else if (a == "@vol") {
            lk_send(x, "trk vol " + std::to_string(n2) + " " + std::to_string(n1 + 1));
            lcx_pop(x, "T" + std::to_string(n1 + 1) + " VOLUME", std::to_string(n2));
        } else if (a == "@fader") {
            const eps::LcxCell& c = L.cell(0, n1);
            if (c.kind == 'e' && x->sampler) {
                lk_cell_set(x, lcx_page_cell(c), n2);
                bool names = false;
                lcx_pop(x, c.name, lk_cell_text(x, lcx_page_cell(c), names));
            }
        } else if (a == "@track") {
            if (n1 != x->sel) lk_send(x, "inst " + std::to_string(n1 + 1));
            lcx_fit(x);
            lcx_show_menu(x);
        } else if (a == "@trackstep") {
            const int k = std::clamp(x->sel + n1, 0, kParts - 1);
            if (k != x->sel) lk_send(x, "inst " + std::to_string(k + 1));
            L.track = x->sel;
            lcx_fit(x);
            lcx_show_menu(x);
        } else if (a == "@tracksettings" || a == "@trkcmd") {
            lcx_pop(x, a == "@trkcmd" ? "TRACK CMD" : "TRACK SETUP", "NOT YET");
        } else if (a == "@ws" || a == "@layer") {
            lk_send(x, std::string("sel ") + (a == "@ws" ? "wsstep " : "layerstep ") + std::to_string(n1));
            lcx_show_menu(x);
        } else if (a == "@env") {
            lk_send(x, "sel env " + std::to_string(n1 + 1));
        } else if (a == "@patchsel") {
            lcx_cstep(x, "patch", n1);
            const char* const kP[4] = {"00", "0*", "*0", "**"};
            lcx_pop(x, "PATCH SELECT", kP[std::clamp(int(x->value[kC_patch]), 0, 3)]);
        } else if (a == "@browse") {
            lk_send(x, "nav step " + std::to_string(n1));
            lk_show_nav(x);
            std::vector<BItem> v = folder_items(*x->bfile, *x->bdir);
            if (x->bsel >= 0 && x->bsel < int(v.size())) lcx_show(x, "TRACK " + std::to_string(x->sel + 1), "BROWSE", v[size_t(x->bsel)].name);
        } else if (a == "@open" || a == "@up") {
            lk_send(x, a == "@open" ? "nav open" : "nav up");
            lcx_fit(x);
            lcx_show_menu(x);
        } else if (a == "@save") {
            lcx_pop(x, "SAVE", "NOT YET");
        } else if (a == "@sample" || a == "@recopt") {
            L.menu = eps::Lcx3::findMenu(a == "@sample" ? "SAMPLE" : "SAMPLEOPT");
            L.legend = 0;
            lcx_show_menu(x);
        } else if (a == "@trigger") {
            eps_note(x, 60, n1 ? 100 : 0);
        } else if (a == "@cmd") {
            lcx_cmd(x, w);
        } else if (a == "@menu" || a == "@mode" || a == "@mixpage") {
            lcx_fit(x);
            lcx_show_menu(x);
        } else if (a == "@legend") {
            lcx_show_legend(x, n1);
        } else if (a == "@dawlost") {
            lcx_show(x, "", "DAW MODE?", "MIXER OR CONTROL");
        }
    }
    lcx_leds(x, false);
}

void eps_lcx_tick(t_eps* x) {
    if (!x->lcxOn) return;
    lcx_bytes(x, x->lcx->poll(clock_gettimesince(0)));
    clock_delay(x->lcxclock, 25);
}

void lcx_message(t_eps* x, int argc, t_atom* argv) {
    eps::Lcx3& L = *x->lcx;
    if (argc >= 1 && argv[0].a_type == A_FLOAT) {
        x->lcxOn = atom_getfloat(argv) != 0;
        if (x->lcxOn) {
            lcx_bytes(x, L.start());
            lcx_fit(x);
            lcx_leds(x, true);
            lcx_show_menu(x);
            clock_delay(x->lcxclock, 25);
        } else clock_unset(x->lcxclock);
        return;
    }
    if (argc < 1) return;
    const std::string w = atom_getsymbol(argv)->s_name;
    if (w == "in" && argc >= 4) {
        if (!x->lcxOn) return;
        lcx_do(x, L.input(int(atom_getfloat(argv + 1)), int(atom_getfloat(argv + 2)),
                          int(atom_getfloat(argv + 3)), clock_gettimesince(0)));
    } else if (w == "faderedit" && argc >= 2) {
        L.faderEdit = atom_getfloat(argv + 1) != 0;
    } else if (w == "status") {
        t_atom a[3];
        SETSYMBOL(&a[0], gensym(L.mode == eps::Lcx3::Track ? "track" : "edit"));
        SETSYMBOL(&a[1], gensym(L.current().id));
        SETFLOAT(&a[2], x->lcxOn);
        outlet_anything(x->info, gensym("lcx"), 3, a);
    } else {
        pd_error(x, "eps~: lcx: no method '%s'", w.c_str());
    }
}
