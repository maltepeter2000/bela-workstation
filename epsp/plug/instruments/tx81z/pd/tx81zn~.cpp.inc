// tx81zn~ : Yamaha TX81Z sound engine without the CPU emulation (native engine, single mode).
//
// The voice, note, modulation and controller handling of the v1.6 firmware are ported routine by
// routine (src/native, docs/native-engine.md) and drive the YM2414 directly; the register values are
// the firmware's. Needs the same user supplied ROM as tx81z~ (it reads its tables and the preset
// banks A-D from it). The battery RAM file of tx81z~ provides the internal bank I, the master tune and
// the receive channel; tx81zn~ never writes it.
//
// Same messages as tx81z~ where they make sense, so txedit / txcc work with both:
//   rom <file>, nvram <file>                 load (the internal bank comes from the nvram file)
//   <float> / list / midi <bytes...>        raw MIDI (notes, CC, bend, program change, SysEx
//                                           parameter changes and ACED + VCED voice dumps)
//   note <pitch> <vel> [ch], cc <num> <val> [ch], pgm <n> [ch], bend <-8192..8191> [ch]
//   bank <I|A|B|C|D> <1-32>                 select a voice of a bank directly
//   <name> <value>, n <name> <0-127>, ninfo <name>, vced <p> <d>, aced <p> <d>
//   getvoice, voicedata <name> <93 VCED> <23 ACED>, random <kind> [seed], init (the Init Voice)
//   channel <0 omni | 1-16>, txchannel <0-16> (feedback channel), gain <f>, dumpreq (report every parameter again)
//   tune <0-127>                            master tune (64 = centre)
//   factoryinit                             all notes off, voice A01 (nothing is written)
//   fm <control> <0-127>, fminfo <control>  FM view (txfm.h): roles C / A / B from the algorithm
//   presetstep [n], userstep [n]            the ROM preset (A01-D32) / user slot n after the one
//                                           played last (wrapping), as in every instrument
//   user <0-63>, store [0-63], save         recall / store a user slot (save = the slot played or
//                                           stored last); storing writes the user bank file
//   userread [file], userwrite [file]       the user bank: 64 voices as two TX81Z voice bulk dumps
//                                           (VMEM, 32 voices each), default txuser-bank.syx beside
//                                           the patch; missing slots are the Init Voice
// Program change: 0-31 internal I01-I32, 32-127 presets A01-C32 (the TX81Z's initial table).
// Outlets: left / right audio, messages: info <name> <0-127> <text>, voice <name>, voicedata ...,
//   fm <control> <0-127> <text>, channel <n>, status <text>, lcd <line1> <line2> (the splash screen, once on load),
//   display <title> <value> (for the Launchkey display: a setting turned, Preset A01 / User 11 /
//   Init / Stored and the voice name)

#include "../../../../pdshim/m_pd.h"
#include "../src/native/txnative.h"
#include "../src/native/txvoice.h"
#include "txshared.h"
#include "txfm.h"
#include "txbank.h"
#include "../../../common/gfx/lkgfx_pd.h"
#include "txgfx.h"
#include "../../../common/gfx/cvmod.h"

// the CV modulation targets (eps~'s MOD matrix, cvmod) and their units at 100 %: PITCH in
// octaves, VCA a gain offset (1 + x), BRIGHT in dB (the modulator operators louder)
static const char *const CVM_NAME[] = {"PITCH", "VCA", "BRIGHT"};
static const float CVM_SCALE[] = {4.0f, 1.0f, 48.0f};
enum { CVM_PITCH, CVM_VCA, CVM_BRIGHT, CVM_N };

#ifndef _WIN32
#include <dirent.h>
#include <strings.h>
#endif

#include <climits>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

static t_class *txn_class;

struct t_txn
{
	t_object x_obj;
	txn::Engine *eng;
	t_outlet *out_msg;
	t_symbol *dir;
	std::vector<uint8_t> *rom;
	std::vector<uint8_t> *internal;   // 32 voice records
	std::vector<uint8_t> *user;       // 64 voice records: the user bank (txuser-bank.syx)
	int last_preset;                  // ROM preset 0-127 (A01-D32) played last
	int last_user;                    // user slot 0-63 played or stored last
	int store_to;                     // savearm .. save: the user slot chosen, -1 none
	t_symbol *bank_file;              // the user bank file read or written last by name (store writes there)
	lkg_pd_t *gfx;                    // Launchkey pictures (common/gfx), see gfx_draw
	bool ready;
	float gain;
	int vol;                          // fm vol 0-127 (page 1): 100 = 0 dB, square law; not in a voice
	int channel;                      // 0 = omni, 1-16
	int txchannel;                    // feedback to the controller, 0 = the receive channel
	int reported[NTXPARAMS];
	int fm_reported[64];
	char fm_text[64][16];
	t_clock *rep_clock;
	t_clock *stat_clock;
	t_clock *ch_clock;      // reports the channel once the outlets are connected
	std::string *stat_text;
	// MIDI parser
	uint8_t status, d[2];
	int nd;
	std::vector<uint8_t> *sx;
	bool in_sx;
	// resampler
	double phase, step;
	float hl[4], hr[4];
	cvmod_t *cvm;                     // CV modulation: inlets 2-9 (CV 1-8), the routes
	t_sample *cvin[CVMOD_INS];
	std::vector<float> *cvbuf;
	bool cv_was;                      // PITCH / BRIGHT moved last block
};

// ---------------------------------------------------------------------------

static std::string resolve(t_txn *x, t_symbol *s)
{
	std::string p = s->s_name;
	if (!p.empty() && p[0] != '/' && p[0] != '~' && !(p.size() > 1 && p[1] == ':'))
		p = std::string(x->dir->s_name) + "/" + p;
	return p;
}

static std::string find_nocase(const std::string &p)
{
#ifndef _WIN32
	FILE *f = fopen(p.c_str(), "rb");
	if (f) { fclose(f); return p; }
	size_t sl = p.rfind('/');
	std::string dir = sl == std::string::npos ? "." : p.substr(0, sl);
	std::string name = sl == std::string::npos ? p : p.substr(sl + 1);
	DIR *d = opendir(dir.c_str());
	if (!d) return p;
	std::string found = p;
	while (struct dirent *e = readdir(d))
		if (strcasecmp(e->d_name, name.c_str()) == 0) { found = dir + "/" + e->d_name; break; }
	closedir(d);
	return found;
#else
	return p;
#endif
}

static bool read_file(const std::string &path, std::vector<uint8_t> &out)
{
	std::ifstream f(path, std::ios::binary);
	if (!f) return false;
	out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
	return true;
}

static void stat_tick(t_txn *x)
{
	t_atom a;
	SETSYMBOL(&a, gensym(x->stat_text->c_str()));
	outlet_anything(x->out_msg, gensym("status"), 1, &a);
}

static void status(t_txn *x, const char *text)
{
	*x->stat_text = text;
	clock_delay(x->stat_clock, 0);
}

static uint8_t b7(float f) { int v = int(f); return uint8_t(v < 0 ? 0 : v > 127 ? 127 : v); }

// ---------------------------------------------------------------------------
// parameters and reports

static int param_value(t_txn *x, const t_txparam *p) { return x->eng->get_param(p->group, p->num); }

static void emit_info(t_txn *x, int i)
{
	const t_txparam *p = &TXPARAMS[i];
	int v = param_value(x, p);
	v = v < p->lo ? p->lo : v > p->hi ? p->hi : v;
	char buf[32];
	value_text(p, v, buf, sizeof buf);
	t_atom a[3];
	SETSYMBOL(&a[0], gensym(p->name));
	SETFLOAT(&a[1], to127(p, v));
	SETSYMBOL(&a[2], gensym(buf));
	outlet_anything(x->out_msg, gensym("info"), 3, a);
}

// FM view (txfm.h): fm <name> <0-127> <text>; an empty role reports - as its text
static void emit_fm(t_txn *x, int i, int v, const char *text)
{
	t_atom a[3];
	SETSYMBOL(&a[0], gensym(txfm::MACROS[i].name));
	SETFLOAT(&a[1], v);
	SETSYMBOL(&a[2], gensym(text));
	outlet_anything(x->out_msg, gensym("fm"), 3, a);
}

static_assert(sizeof txfm::MACROS / sizeof txfm::MACROS[0] <= 64, "fm cache");

static int fm_value(t_txn *x, int i, char *text, size_t nb)
{
	int v;
	bool on = txfm::fm_get(i, [x](char g, int n) { return g == 'G' ? x->vol : x->eng->get_param(g, n); }, v, text, nb);
	return on ? v : -1 - v;   // the cache tells an empty role apart
}

// every change is reported once as info (and as fm for the FM view)
static void rep_tick(t_txn *x)
{
	if (!x->ready) return;
	for (int i = 0; i < NTXPARAMS; i++)
	{
		int v = param_value(x, &TXPARAMS[i]);
		if (v == x->reported[i]) continue;
		x->reported[i] = v;
		emit_info(x, i);
	}
	for (int i = 0; i < txfm::fm_count(); i++)
	{
		char text[32];
		int c = fm_value(x, i, text, sizeof text);
		text[15] = 0;   // the ratio text also depends on fine and fixed: compare it too
		if (c == x->fm_reported[i] && !std::strcmp(text, x->fm_text[i])) continue;
		x->fm_reported[i] = c;
		std::strcpy(x->fm_text[i], text);
		emit_fm(x, i, c < 0 ? -1 - c : c, text);
	}
}

// voice name as one symbol, spaces as '_' (as tx81z~)
static t_symbol *voice_name(t_txn *x)
{
	char name[11];
	for (int i = 0; i < 10; i++)
	{
		int c = x->eng->get_param('V', 77 + i);
		name[i] = (c > 32 && c < 127) ? char(c) : '_';
	}
	name[10] = 0;
	return gensym(name);
}

static void emit_voice_name(t_txn *x)
{
	t_atom a;
	SETSYMBOL(&a, voice_name(x));
	outlet_anything(x->out_msg, gensym("voice"), 1, &a);
}

// display <title> <value>: two lines for the Launchkey display (through [lkdisplay]) (a setting turned,
// a voice recalled or stored), as juno~, d50~, cz4~ and poly800~ send them
static void out_display(t_txn *x, const char *title, const char *value)
{
	t_atom a[2];
	SETSYMBOL(&a[0], gensym(title));
	// a whole number goes out as a float, as the other instruments send it (a symbol that looks
	// like a number does not survive every Pd version on the way to [lkdisplay])
	const char *c = value;
	if (*c == '-') c++;
	bool whole = *c != 0;
	for (; *c; c++) if (*c < '0' || *c > '9') { whole = false; break; }
	if (whole) SETFLOAT(&a[1], float(std::atoi(value)));
	else SETSYMBOL(&a[1], gensym(value));
	outlet_anything(x->out_msg, gensym("display"), 2, a);
}

// the voice name for the display: spaces kept, trailing ones dropped
static std::string display_name(t_txn *x)
{
	std::string n;
	for (int i = 0; i < 10; i++)
	{
		int c = x->eng->get_param('V', 77 + i);
		n += (c >= 32 && c < 127) ? char(c) : ' ';
	}
	while (!n.empty() && n.back() == ' ') n.pop_back();
	return n.empty() ? "-" : n;
}

static void set_param(t_txn *x, char g, int num, int v)
{
	if (!x->ready) return;
	x->eng->set_param(g, num, v, false);
	clock_delay(x->rep_clock, 0);
}

static void load_voice(t_txn *x, const uint8_t *vc, const uint8_t *ac)
{
	if (!x->ready) return;
	x->eng->load_voice(vc, ac);
	clock_delay(x->rep_clock, 0);
	emit_voice_name(x);
}

static void load_record(t_txn *x, const uint8_t *rec)
{
	uint8_t vc[93], ac[23];
	txn::unpack_voice(rec, vc, ac);
	load_voice(x, vc, ac);
}

// bank 0 = I, 1-4 = A-D; slot 0-31
static void select_voice(t_txn *x, int bank, int slot)
{
	if (!x->ready || slot < 0 || slot > 31) return;
	char title[16];
	if (bank == 0)
	{
		if (x->internal->size() < 32 * txn::VOICE_RECORD) { status(x, "no internal bank (nvram)"); return; }
		load_record(x, x->internal->data() + slot * txn::VOICE_RECORD);
		snprintf(title, sizeof title, "Internal I%02d", slot + 1);
	}
	else
	{
		load_record(x, x->rom->data() + txn::ROM_PRESETS + ((bank - 1) * 32 + slot) * txn::VOICE_RECORD);
		x->last_preset = (bank - 1) * 32 + slot;
		snprintf(title, sizeof title, "Preset %c%02d", "ABCD"[bank - 1], slot + 1);
	}
	out_display(x, title, display_name(x).c_str());
}

static void program(t_txn *x, int pc)
{
	pc &= 127;
	if (pc < 32) select_voice(x, 0, pc);
	else select_voice(x, 1 + (pc - 32) / 32, (pc - 32) % 32);
}

// ---------------------------------------------------------------------------
// MIDI in

static bool my_channel(t_txn *x, int ch) { return x->channel == 0 || ch == x->channel - 1; }

static void sysex(t_txn *x, const std::vector<uint8_t> &m)
{
	if (m.size() < 4 || m[1] != 0x43) return;
	int ch = m[2] & 15;
	if (!my_channel(x, ch)) return;
	// parameter change F0 43 1n 12|13 pp dd F7
	if ((m[2] & 0xF0) == 0x10 && m.size() >= 7 && (m[3] == 0x12 || m[3] == 0x13))
	{
		set_param(x, m[3] == 0x12 ? 'V' : 'A', m[4], m[5]);
		return;
	}
	// ACED dump F0 43 0n 7E 00 21 "LM  8976AE" <23> sum F7, VCED dump F0 43 0n 03 00 5D <93> sum F7
	static uint8_t aced[23];
	static bool have_aced = false;
	if ((m[2] & 0xF0) == 0x00 && m[3] == 0x7E && m.size() >= 16 + 23 && std::memcmp(&m[6], "LM  8976AE", 10) == 0)
	{
		std::memcpy(aced, &m[16], 23);
		have_aced = true;
	}
	else if ((m[2] & 0xF0) == 0x00 && m[3] == 0x03 && m.size() >= 6 + 93)
	{
		uint8_t ac[23] = { 0 };
		if (have_aced) std::memcpy(ac, aced, 23);
		have_aced = false;
		load_voice(x, &m[6], ac);
	}
}

static void channel_msg(t_txn *x, uint8_t st, const uint8_t *d)
{
	if (!x->ready || !my_channel(x, st & 15)) return;   // without the ROM there is no engine to play
	switch (st & 0xF0)
	{
	case 0x80: x->eng->note_off(d[0]); break;
	case 0x90: x->eng->note_on(d[0], d[1]); break;
	case 0xB0: x->eng->control_change(d[0], d[1]); break;
	case 0xC0: program(x, d[0]); break;
	case 0xE0: x->eng->pitch_bend(d[0] | d[1] << 7); break;
	default: break;
	}
}

static void midi_byte(t_txn *x, uint8_t b)
{
	if (b >= 0xF8) return;   // realtime
	if (b == 0xF0) { x->sx->assign(1, b); x->in_sx = true; return; }
	if (x->in_sx)
	{
		if (b == 0xF7) { x->sx->push_back(b); x->in_sx = false; sysex(x, *x->sx); }
		else if (b < 0x80) x->sx->push_back(b);
		else x->in_sx = false;
		if (b < 0x80) return;
		if (b == 0xF7) return;
	}
	if (b >= 0x80) { x->status = b < 0xF0 ? b : 0; x->nd = 0; return; }
	if (!x->status) return;
	x->d[x->nd++] = b;
	int need = ((x->status & 0xF0) == 0xC0 || (x->status & 0xF0) == 0xD0) ? 1 : 2;
	if (x->nd < need) return;
	x->nd = 0;
	channel_msg(x, x->status, x->d);
}

[[maybe_unused]] static void txn_bytes(t_txn *x, int argc, t_atom *argv)
{
	for (int i = 0; i < argc; i++) midi_byte(x, b7(atom_getfloat(&argv[i])) | (atom_getfloat(&argv[i]) >= 128 ? 0x80 : 0));
}

static void txn_float(t_txn *x, t_floatarg f)
{
	int v = int(f);
	if (v >= 0 && v < 256) midi_byte(x, uint8_t(v));
}

static void txn_list(t_txn *x, t_symbol *, int argc, t_atom *argv)
{
	for (int i = 0; i < argc; i++) txn_float(x, atom_getfloat(&argv[i]));
}

static int chan_arg(t_txn *x, int argc, t_atom *argv, int idx)
{
	if (argc > idx) { int c = int(atom_getfloat(&argv[idx])); return (c < 1 || c > 16) ? 0 : c - 1; }
	return x->channel == 0 ? 0 : x->channel - 1;
}

static void txn_note(t_txn *x, t_symbol *, int argc, t_atom *argv)
{
	if (argc < 2) return;
	uint8_t d[2] = { b7(atom_getfloat(&argv[0])), b7(atom_getfloat(&argv[1])) };
	channel_msg(x, uint8_t(0x90 | chan_arg(x, argc, argv, 2)), d);
}

static void txn_cc(t_txn *x, t_symbol *, int argc, t_atom *argv)
{
	if (argc < 2) return;
	uint8_t d[2] = { b7(atom_getfloat(&argv[0])), b7(atom_getfloat(&argv[1])) };
	channel_msg(x, uint8_t(0xB0 | chan_arg(x, argc, argv, 2)), d);
}

static void txn_pgm(t_txn *x, t_symbol *, int argc, t_atom *argv)
{
	if (argc < 1) return;
	uint8_t d[2] = { b7(atom_getfloat(&argv[0])), 0 };
	channel_msg(x, uint8_t(0xC0 | chan_arg(x, argc, argv, 1)), d);
}

static void txn_bend(t_txn *x, t_symbol *, int argc, t_atom *argv)
{
	if (argc < 1) return;
	int v = int(atom_getfloat(&argv[0])) + 8192;
	v = v < 0 ? 0 : v > 16383 ? 16383 : v;
	uint8_t d[2] = { uint8_t(v & 127), uint8_t(v >> 7) };
	channel_msg(x, uint8_t(0xE0 | chan_arg(x, argc, argv, 1)), d);
}

static void txn_bank(t_txn *x, t_symbol *b, t_floatarg n)
{
	static const char *NAMES = "IABCD";
	const char *p = b->s_name[0] ? std::strchr(NAMES, std::toupper((unsigned char)b->s_name[0])) : nullptr;
	if (!p || n < 1 || n > 32) { pd_error(x, "tx81zn~: bank <I|A|B|C|D> <1-32>"); return; }
	select_voice(x, int(p - NAMES), int(n) - 1);
}

// ---------------------------------------------------------------------------
// parameters (as tx81z~)

// ---------------------------------------------------------------------------
// Launchkey pictures (custom firmware branch display-gfx): the algorithm (alg, fb, algo,
// fdbk), an operator's envelope (ar d1r d1l d2r rr) or its wave (osw). "lkgfx 0" = text.
// kind 1 the algorithm, 2..5 the envelope of OP1..OP4, 6..9 the wave of OP1..OP4.

static void gfx_draw(void *owner, lkg_t *g, int kind)
{
	t_txn *x = (t_txn *)owner;
	txgfx_draw(*x->eng, g, kind);
}

// the picture of a VCED / ACED parameter (group, number); 0 = none
static int gfx_kind_of(char group, int num)
{
	if (group == 'V' && (num == 52 || num == 53)) return 1;
	for (int op = 0; op < 4; op++) {
		if (group == 'V' && num >= OPBLOCK[op] * 13 && num <= OPBLOCK[op] * 13 + 4) return 2 + op;
		if (group == 'A' && num == OPBLOCK[op] * 5 + 3) return 6 + op;
	}
	return 0;
}

// a picture for the parameter just turned (title "OP<n> label value"); false: the text line
static bool gfx_show(t_txn *x, int kind, const char *label, const char *value)
{
	char t[48];
	if (kind >= 2) std::snprintf(t, sizeof t, "OP%d %s", (kind - 2) % 4 + 1, label);
	else std::snprintf(t, sizeof t, "%s", label);
	return lkg_pd_show(x->gfx, kind, t, value) != 0;
}

static void txn_lkgfx(t_txn *x, t_floatarg f) { lkg_pd_on(x->gfx, f != 0); }

static void txn_fm(t_txn *x, t_symbol *name, t_floatarg v);

static void txn_n(t_txn *x, t_symbol *name, t_floatarg c)
{
	if (name == gensym("none")) return;
	const t_txparam *p = find_param(name);
	if (!p && txfm::fm_find(name->s_name) >= 0) { txn_fm(x, name, c); return; }   // a macro (moda ...)
	if (!p) { pd_error(x, "tx81zn~: n: unknown parameter '%s'", name->s_name); return; }
	set_param(x, p->group, p->num, from127(p, c));
	if (!x->ready) return;
	int v = param_value(x, p);
	v = v < p->lo ? p->lo : v > p->hi ? p->hi : v;
	char buf[32];
	value_text(p, v, buf, sizeof buf);
	if (!gfx_show(x, gfx_kind_of(p->group, p->num), p->label, buf)) out_display(x, p->label, buf);
}

static void txn_ninfo(t_txn *x, t_symbol *name)
{
	const t_txparam *p = find_param(name);
	if (p && x->ready) emit_info(x, int(p - TXPARAMS));
}

static void txn_vced(t_txn *x, t_floatarg p, t_floatarg d) { set_param(x, 'V', int(p), int(d)); }
static void txn_aced(t_txn *x, t_floatarg p, t_floatarg d) { set_param(x, 'A', int(p), int(d)); }

static void txn_fm(t_txn *x, t_symbol *name, t_floatarg v)
{
	int i = txfm::fm_find(name->s_name);
	if (i < 0) { pd_error(x, "tx81zn~: fm: unknown control '%s'", name->s_name); return; }
	if (!x->ready) return;
	txfm::fm_set(i, int(v), [x](char g, int n) { return g == 'G' ? x->vol : x->eng->get_param(g, n); },
		[x](char g, int n, int val) { if (g == 'G') x->vol = val; else x->eng->set_param(g, n, val, false); });
	clock_delay(x->rep_clock, 0);
	char text[32];
	const txfm::t_macro &m = txfm::MACROS[i];
	const bool known = fm_value(x, i, text, sizeof text) >= 0;
	int kind = 0;
	if (m.kind == txfm::PARAM) kind = gfx_kind_of(m.group, m.num);
	else if (m.kind == txfm::ROLE && known) {   // the role's first operator
		const txfm::t_roles r = txfm::roles(x->eng->get_param('V', 52));
		if (r.n[m.role] > 0) {
			const int blk = r.op[m.role][0];
			int op = 0;
			while (op < 3 && OPBLOCK[op] != blk) op++;
			if (m.group == 'V' && m.num <= 4) kind = 2 + op;
			else if (m.group == 'A' && m.num == 3) kind = 6 + op;
		}
	}
	if (!gfx_show(x, kind, m.label, known ? text : "-")) out_display(x, m.label, known ? text : "-");
}

static void report_channel(t_txn *x);

// fminfo <control>: report it now (controller layer txfmcc)
static void txn_fminfo(t_txn *x, t_symbol *name)
{
	int i = txfm::fm_find(name->s_name);
	if (i < 0 || !x->ready) return;
	char text[32];
	int c = fm_value(x, i, text, sizeof text);
	emit_fm(x, i, c < 0 ? -1 - c : c, text);
}

static void txn_dumpreq(t_txn *x)
{
	for (int i = 0; i < NTXPARAMS; i++) x->reported[i] = -1;
	for (int i = 0; i < 64; i++) x->fm_reported[i] = INT32_MIN;
	clock_delay(x->rep_clock, 0);
	if (x->ready) emit_voice_name(x);
	report_channel(x);
}

static void txn_anything(t_txn *x, t_symbol *s, int argc, t_atom *argv)
{
	if (s == gensym("cvmod"))   // cvmod clear | cvmod <target> <cv 1-8> <amount -100..100> <bi 0|1>
	{
		if (argc >= 1 && argv[0].a_type == A_SYMBOL && atom_getsymbol(argv) == gensym("clear")) { cvmod_clear(x->cvm); return; }
		if (argc < 3 || argv[0].a_type != A_SYMBOL) return;
		if (cvmod_add(x->cvm, atom_getsymbol(argv)->s_name, (int)atom_getfloat(argv + 1), atom_getfloat(argv + 2),
		              argc > 3 && atom_getfloat(argv + 3) != 0, CVM_NAME, CVM_N) < 0)
			pd_error(x, "tx81zn~: cvmod: no target '%s'", atom_getsymbol(argv)->s_name);
		return;
	}
	const t_txparam *p = find_param(s);
	if (!p || argc < 1 || argv[0].a_type != A_FLOAT) { pd_error(x, "tx81zn~: no method for '%s'", s->s_name); return; }
	int v = int(std::lround(atom_getfloat(&argv[0])));
	v = v < p->lo ? p->lo : v > p->hi ? p->hi : v;
	set_param(x, p->group, p->num, v);
}

static void txn_getvoice(t_txn *x)
{
	if (!x->ready) return;
	t_atom a[117];
	SETSYMBOL(&a[0], voice_name(x));
	for (int i = 0; i < 93; i++) SETFLOAT(&a[1 + i], x->eng->get_param('V', i));
	for (int i = 0; i < 23; i++) SETFLOAT(&a[94 + i], x->eng->get_param('A', i));
	outlet_anything(x->out_msg, gensym("voicedata"), 117, a);
}

static void txn_voicedata(t_txn *x, t_symbol *, int argc, t_atom *argv)
{
	if (argc == 117 || (argc > 0 && argv[0].a_type == A_SYMBOL)) { argc--; argv++; }
	if (argc < 116) { pd_error(x, "tx81zn~: voicedata needs 93 VCED + 23 ACED values"); return; }
	uint8_t vc[93], ac[23];
	for (int i = 0; i < 93; i++) vc[i] = b7(atom_getfloat(&argv[i]));
	for (int i = 0; i < 23; i++) ac[i] = b7(atom_getfloat(&argv[93 + i]));
	load_voice(x, vc, ac);
}

// init: the TX81Z's Init Voice (txbank.h). The same message as init in the other instruments.
static void txn_init(t_txn *x)
{
	uint8_t vc[93], ac[23];
	txbank::init_voice(vc, ac);
	load_voice(x, vc, ac);
	if (x->ready) out_display(x, "Init", "");
}

static void txn_random(t_txn *x, t_symbol *s, t_floatarg seed)
{
	uint8_t vc[93], ac[23];
	if (!random_voice(s->s_name, unsigned(seed), vc, ac))
	{
		pd_error(x, "tx81zn~: random pluck / bass / lead / brass / pad / strings / total / evolving / stab");
		return;
	}
	load_voice(x, vc, ac);
}

// ---------------------------------------------------------------------------
// user bank (64 voices, txuser-bank.syx) and the pad messages

static void recall_user(t_txn *x, int slot)
{
	if (!x->ready) return;
	x->last_user = slot;
	load_record(x, x->user->data() + slot * txn::VOICE_RECORD);
	out_display(x, ("User " + txbank::slot_label(slot)).c_str(), display_name(x).c_str());
}

static int wrap(int v, int n) { return ((v % n) + n) % n; }

static void txn_presetstep(t_txn *x, t_floatarg f)
{
	int n = f == 0 ? 1 : int(f);
	int i = wrap(x->last_preset + n, 128);
	select_voice(x, 1 + i / 32, i % 32);
}

static void txn_userstep(t_txn *x, t_floatarg f)
{
	int n = f == 0 ? 1 : int(f);
	recall_user(x, wrap(x->last_user + n, txbank::SLOTS));
}

static void txn_user(t_txn *x, t_floatarg f)
{
	int slot = int(f);
	if (slot < 0 || slot >= txbank::SLOTS) { pd_error(x, "tx81zn~: user 0-63"); return; }
	recall_user(x, slot);
}

static void txn_store(t_txn *x, t_symbol *, int argc, t_atom *argv)
{
	if (!x->ready) return;
	int slot = argc > 0 ? int(atom_getfloat(argv)) : x->last_user;
	if (slot < 0 || slot >= txbank::SLOTS) { pd_error(x, "tx81zn~: store 0-63"); return; }
	uint8_t vc[93], ac[23];
	for (int i = 0; i < 93; i++) vc[i] = uint8_t(x->eng->get_param('V', i));
	for (int i = 0; i < 23; i++) ac[i] = uint8_t(x->eng->get_param('A', i));
	txn::pack_voice(vc, ac, x->user->data() + slot * txn::VOICE_RECORD);
	x->last_user = slot;
	if (txbank::write(x, "tx81zn~", resolve(x, x->bank_file), *x->user, x->channel))
		out_display(x, "Stored", ("User " + txbank::slot_label(slot)).c_str());
}

static void txn_save(t_txn *x)
{
	t_atom a;                                         /* the slot chosen (savearm), else the last one */
	SETFLOAT(&a, x->store_to >= 0 ? x->store_to : x->last_user);
	x->store_to = -1;
	txn_store(x, nullptr, 1, &a);
}

/* the pads' store with a question: savearm shows the slot, saveslot moves it, save stores there */
static void show_store(t_txn *x)
{
	out_display(x, "Store to?", ("User " + txbank::slot_label(x->store_to)).c_str());
}
static void txn_savearm(t_txn *x) { x->store_to = x->last_user; show_store(x); }
static void txn_saveslot(t_txn *x, t_floatarg f)
{
	if (x->store_to < 0) return;
	x->store_to = wrap(x->store_to + (f != 0 ? int(f) : 1), txbank::SLOTS);
	show_store(x);
}
static void txn_savecancel(t_txn *x)
{
	if (x->store_to >= 0) out_display(x, "Store", "cancelled");
	x->store_to = -1;
}

static void txn_userread(t_txn *x, t_symbol *s, int argc, t_atom *argv)
{
	t_symbol *f = argc > 0 ? atom_getsymbol(argv) : gensym(txbank::FILE_NAME);
	x->bank_file = f;                                 /* store writes this file from now on */
	txbank::read(x, "tx81zn~", find_nocase(resolve(x, f)), *x->user, false);
}

static void txn_userwrite(t_txn *x, t_symbol *s, int argc, t_atom *argv)
{
	t_symbol *f = argc > 0 ? atom_getsymbol(argv) : gensym(txbank::FILE_NAME);
	x->bank_file = f;
	std::string p = resolve(x, f);
	if (txbank::write(x, "tx81zn~", p, *x->user, x->channel)) post("tx81zn~: wrote %s", p.c_str());
}

static void report_channel(t_txn *x)
{
	t_atom a;
	SETFLOAT(&a, x->channel);
	outlet_anything(x->out_msg, gensym("channel"), 1, &a);
}

// txchannel <0-16>: the channel the controller layer sends its feedback on (0 = the receive
// channel). Reported, so the layer follows it; the same message in every instrument.
static void txn_txchannel(t_txn *x, t_floatarg f)
{
	int c = (int)f;
	if (c < 0 || c > 16) { pd_error(x, "tx81zn~: txchannel 0 (= receive channel) / 1-16"); return; }
	x->txchannel = c;
	t_atom a;
	SETFLOAT(&a, x->txchannel);
	outlet_anything(x->out_msg, gensym("txchannel"), 1, &a);
}

static void txn_channel(t_txn *x, t_floatarg f)
{
	int c = int(f);
	if (c < 0 || c > 16) { pd_error(x, "tx81zn~: channel 0 (omni) / 1-16"); return; }
	x->channel = c;
	report_channel(x);
}

// the native engine keeps no battery RAM of its own: reload voice A01 and reset the controllers
static void txn_factoryinit(t_txn *x)
{
	if (!x->ready) return;
	x->eng->control_change(123, 0);
	select_voice(x, 1, 0);
	status(x, "factory voice A01 (tx81zn~ never writes the battery RAM)");
}

static void txn_gain(t_txn *x, t_floatarg f) { x->gain = f; }

static void txn_tune(t_txn *x, t_floatarg f)
{
	if (x->ready) x->eng->master_tune(b7(f));
}

// ---------------------------------------------------------------------------
// files

static void splash(t_txn *x)
{
	t_atom a[2];
	SETSYMBOL(&a[0], gensym("* YAMAHA TX81Z *"));
	SETSYMBOL(&a[1], gensym("<Good morning!!>"));
	outlet_anything(x->out_msg, gensym("lcd"), 2, a);
}

static void txn_nvram(t_txn *x, t_symbol *s)
{
	std::string path = find_nocase(resolve(x, s));
	std::vector<uint8_t> nv;
	if (!read_file(path, nv) || nv.size() < 0x1567)
	{
		pd_error(x, "tx81zn~: cannot read battery RAM file %s", path.c_str());
		return;
	}
	x->internal->assign(nv.begin() + txn::NVRAM_INTERNAL, nv.begin() + txn::NVRAM_INTERNAL + 32 * txn::VOICE_RECORD);
	// system setup (see tx81z~): 0x1565 master tune, 0x1566 receive channel (16 = omni)
	if (x->ready) x->eng->master_tune(nv[0x1565]);
	int rx = nv[0x1566];
	x->channel = rx >= 16 ? 0 : rx + 1;
	clock_delay(x->ch_clock, 0);
}

static void txn_rom(t_txn *x, t_symbol *s)
{
	std::string path = find_nocase(resolve(x, s));
	if (!read_file(path, *x->rom))
	{
		pd_error(x, "tx81zn~: cannot read ROM %s", path.c_str());
		status(x, "ROM not found");
		return;
	}
	std::string err;
	delete x->eng;
	x->eng = new txn::Engine();
	if (!x->eng->init(x->rom->data(), x->rom->size(), err))
	{
		x->ready = false;
		pd_error(x, "tx81zn~: %s", err.c_str());
		status(x, err.c_str());
		return;
	}
	x->ready = true;
	x->step = double(x->eng->sample_rate()) / (sys_getsr() > 0 ? sys_getsr() : 44100);
	post("tx81zn~: loaded %s", path.c_str());
	splash(x);
	status(x, "native engine ready");
	select_voice(x, 1, 0);   // A01 until a program change
}

// ---------------------------------------------------------------------------
// DSP

static t_int *txn_perform(t_int *w)
{
	t_txn *x = (t_txn *)(w[1]);
	t_sample *outl = (t_sample *)(w[2]);
	t_sample *outr = (t_sample *)(w[3]);
	int n = (int)(w[4]);
	// CV modulation: the targets' buffers (the inlets read before an output is written)
	float *ob[CVM_N];
	int use[CVM_N] = {0, 0, 0};
	if ((int)x->cvbuf->size() >= CVM_N * n)
	{
		const float *ci[CVMOD_INS];
		for (int c = 0; c < CVMOD_INS; c++) ci[c] = x->cvin[c];
		for (int t = 0; t < CVM_N; t++) ob[t] = x->cvbuf->data() + t * n;
		cvmod_block(x->cvm, ci, n, ob, use, CVM_SCALE, CVM_N);
	}
	if (!x->ready)
	{
		std::memset(outl, 0, n * sizeof(t_sample));
		std::memset(outr, 0, n * sizeof(t_sample));
		return w + 5;
	}
	const float g = x->gain * (x->vol / 100.0f) * (x->vol / 100.0f);
	const bool cvp = use[CVM_PITCH] || use[CVM_BRIGHT] || x->cv_was;
	x->cv_was = use[CVM_PITCH] || use[CVM_BRIGHT];
	for (int i = 0; i < n; i++)
	{
		if (cvp)   // PITCH and BRIGHT in the chip, per sample (neutral again when no route is left)
		{
			const float o = use[CVM_PITCH] ? std::clamp(ob[CVM_PITCH][i], -8.0f, 8.0f) : 0.0f;
			const float db = use[CVM_BRIGHT] ? ob[CVM_BRIGHT][i] : 0.0f;
			x->eng->set_cv(o != 0.0f ? exp2f(o) : 1.0f, int32_t(std::lround(-db / 0.09375f)));
		}
		x->phase += x->step;
		while (x->phase >= 1.0)
		{
			x->phase -= 1.0;
			float l, r;
			x->eng->render(&l, &r, 1);
			x->hl[0] = x->hl[1]; x->hl[1] = x->hl[2]; x->hl[2] = x->hl[3]; x->hl[3] = l;
			x->hr[0] = x->hr[1]; x->hr[1] = x->hr[2]; x->hr[2] = x->hr[3]; x->hr[3] = r;
		}
		float t = (float)x->phase;
		auto herm = [t](const float *y) {
			float c0 = y[1];
			float c1 = 0.5f * (y[2] - y[0]);
			float c2 = y[0] - 2.5f * y[1] + 2.0f * y[2] - 0.5f * y[3];
			float c3 = 0.5f * (y[3] - y[0]) + 1.5f * (y[1] - y[2]);
			return ((c3 * t + c2) * t + c1) * t + c0;
		};
		const float gv = use[CVM_VCA] ? std::clamp(1.0f + ob[CVM_VCA][i], 0.0f, 2.0f) : 1.0f;   // CV: VCA
		outl[i] = herm(x->hl) * g * gv;
		outr[i] = herm(x->hr) * g * gv;
	}
	return w + 5;
}

static void txn_dsp(t_txn *x, t_signal **sp)
{
	if (x->eng) x->step = double(x->eng->sample_rate()) / sp[0]->s_sr;
	cvmod_set_fs(x->cvm, sp[0]->s_sr);
	x->cvbuf->assign((size_t)(CVM_N * sp[0]->s_n), 0.f);
	// sp[0 .. 7]: CV 1-8, sp[8], sp[9]: left, right
	for (int c = 0; c < CVMOD_INS; c++) x->cvin[c] = sp[c]->s_vec;
	dsp_add(txn_perform, 4, x, sp[CVMOD_INS]->s_vec, sp[CVMOD_INS + 1]->s_vec, (t_int)sp[0]->s_n);
}

// ---------------------------------------------------------------------------

static void *txn_new(t_symbol *, int argc, t_atom *argv)
{
	t_txn *x = (t_txn *)pd_new(txn_class);
	x->eng = nullptr;
	x->rom = new std::vector<uint8_t>();
	x->internal = new std::vector<uint8_t>();
	x->user = new std::vector<uint8_t>();
	x->last_preset = 0;
	x->last_user = 0;
	x->store_to = -1;
	x->bank_file = gensym(txbank::FILE_NAME);
	x->dir = canvas_getdir(canvas_getcurrent());
	txbank::clear(*x->user);
	txbank::read(x, "tx81zn~", find_nocase(resolve(x, gensym(txbank::FILE_NAME))), *x->user, true);
	x->ready = false;
	x->gain = 1.0f;
	x->vol = 100;
	x->channel = 0;          // omni until the battery RAM says otherwise
	x->txchannel = 0;
	for (int i = 0; i < NTXPARAMS; i++) x->reported[i] = -1;
	for (int i = 0; i < 64; i++) x->fm_reported[i] = INT32_MIN;
	x->status = 0;
	x->nd = 0;
	x->sx = new std::vector<uint8_t>();
	x->in_sx = false;
	x->phase = 0;
	x->step = 1;
	std::memset(x->hl, 0, sizeof x->hl);
	std::memset(x->hr, 0, sizeof x->hr);
	for (int c = 0; c < CVMOD_INS; c++)       // inlets 2-9: CV 1-8 (cvmod, eps~'s MOD matrix)
		inlet_new(&x->x_obj, &x->x_obj.ob_pd, &s_signal, &s_signal);
	x->cvm = new cvmod_t;
	cvmod_init(x->cvm, sys_getsr());
	x->cvbuf = new std::vector<float>((size_t)(CVM_N * 64), 0.f);
	for (auto &c : x->cvin) c = nullptr;
	x->cv_was = false;
	outlet_new(&x->x_obj, &s_signal);
	outlet_new(&x->x_obj, &s_signal);
	x->out_msg = outlet_new(&x->x_obj, 0);
	x->gfx = new lkg_pd_t();
	lkg_pd_init(x->gfx, x->out_msg, gfx_draw, x);
	x->rep_clock = clock_new(x, (t_method)rep_tick);
	x->stat_clock = clock_new(x, (t_method)stat_tick);
	x->ch_clock = clock_new(x, (t_method)report_channel);
	x->stat_text = new std::string();
	// [tx81zn~ <rom> <nvram>]
	if (argc >= 1 && argv[0].a_type == A_SYMBOL) txn_rom(x, atom_getsymbol(&argv[0]));
	if (argc >= 2 && argv[1].a_type == A_SYMBOL) txn_nvram(x, atom_getsymbol(&argv[1]));
	return x;
}

static void txn_free(t_txn *x)
{
	delete x->cvm;
	delete x->cvbuf;
	lkg_pd_free(x->gfx);
	delete x->gfx;
	clock_free(x->rep_clock);
	clock_free(x->stat_clock);
	clock_free(x->ch_clock);
	delete x->stat_text;
	delete x->eng;
	delete x->rom;
	delete x->internal;
	delete x->user;
	delete x->sx;
}

extern "C" {
#ifdef _WIN32
__declspec(dllexport)
#else
__attribute__((visibility("default")))
#endif
void tx81zn_tilde_setup(void)
{
	txn_class = class_new(gensym("tx81zn~"), (t_newmethod)txn_new, (t_method)txn_free,
		sizeof(t_txn), CLASS_DEFAULT, A_GIMME, A_NULL);
	class_addmethod(txn_class, (t_method)txn_dsp, gensym("dsp"), A_CANT, A_NULL);
	class_addmethod(txn_class, (t_method)txn_rom, gensym("rom"), A_SYMBOL, A_NULL);
	class_addmethod(txn_class, (t_method)txn_nvram, gensym("nvram"), A_SYMBOL, A_NULL);
	class_addmethod(txn_class, (t_method)txn_list, gensym("midi"), A_GIMME, A_NULL);
	class_addmethod(txn_class, (t_method)txn_note, gensym("note"), A_GIMME, A_NULL);
	class_addmethod(txn_class, (t_method)txn_cc, gensym("cc"), A_GIMME, A_NULL);
	class_addmethod(txn_class, (t_method)txn_pgm, gensym("pgm"), A_GIMME, A_NULL);
	class_addmethod(txn_class, (t_method)txn_bend, gensym("bend"), A_GIMME, A_NULL);
	class_addmethod(txn_class, (t_method)txn_bank, gensym("bank"), A_SYMBOL, A_FLOAT, A_NULL);
	class_addmethod(txn_class, (t_method)txn_n, gensym("n"), A_SYMBOL, A_FLOAT, A_NULL);
	class_addmethod(txn_class, (t_method)txn_lkgfx, gensym("lkgfx"), A_FLOAT, A_NULL);
	class_addmethod(txn_class, (t_method)txn_ninfo, gensym("ninfo"), A_SYMBOL, A_NULL);
	class_addmethod(txn_class, (t_method)txn_vced, gensym("vced"), A_FLOAT, A_FLOAT, A_NULL);
	class_addmethod(txn_class, (t_method)txn_aced, gensym("aced"), A_FLOAT, A_FLOAT, A_NULL);
	class_addmethod(txn_class, (t_method)txn_fm, gensym("fm"), A_SYMBOL, A_FLOAT, A_NULL);
	class_addmethod(txn_class, (t_method)txn_fminfo, gensym("fminfo"), A_SYMBOL, A_NULL);
	class_addmethod(txn_class, (t_method)txn_dumpreq, gensym("dumpreq"), A_NULL);
	class_addmethod(txn_class, (t_method)txn_getvoice, gensym("getvoice"), A_NULL);
	class_addmethod(txn_class, (t_method)txn_init, gensym("init"), A_NULL);
	class_addmethod(txn_class, (t_method)txn_voicedata, gensym("voicedata"), A_GIMME, A_NULL);
	class_addmethod(txn_class, (t_method)txn_random, gensym("random"), A_SYMBOL, A_DEFFLOAT, A_NULL);
	class_addmethod(txn_class, (t_method)txn_channel, gensym("channel"), A_FLOAT, A_NULL);
	class_addmethod(txn_class, (t_method)txn_txchannel, gensym("txchannel"), A_FLOAT, A_NULL);
	class_addmethod(txn_class, (t_method)txn_factoryinit, gensym("factoryinit"), A_NULL);
	class_addmethod(txn_class, (t_method)txn_gain, gensym("gain"), A_FLOAT, A_NULL);
	class_addmethod(txn_class, (t_method)txn_presetstep, gensym("presetstep"), A_DEFFLOAT, A_NULL);
	class_addmethod(txn_class, (t_method)txn_userstep, gensym("userstep"), A_DEFFLOAT, A_NULL);
	class_addmethod(txn_class, (t_method)txn_user, gensym("user"), A_FLOAT, A_NULL);
	class_addmethod(txn_class, (t_method)txn_store, gensym("store"), A_GIMME, A_NULL);
	class_addmethod(txn_class, (t_method)txn_save, gensym("save"), A_NULL);
	class_addmethod(txn_class, (t_method)txn_savearm, gensym("savearm"), A_NULL);
	class_addmethod(txn_class, (t_method)txn_saveslot, gensym("saveslot"), A_DEFFLOAT, A_NULL);
	class_addmethod(txn_class, (t_method)txn_savecancel, gensym("savecancel"), A_NULL);
	class_addmethod(txn_class, (t_method)txn_userread, gensym("userread"), A_GIMME, A_NULL);
	class_addmethod(txn_class, (t_method)txn_userwrite, gensym("userwrite"), A_GIMME, A_NULL);
	class_addmethod(txn_class, (t_method)txn_tune, gensym("tune"), A_FLOAT, A_NULL);
	class_addfloat(txn_class, (t_method)txn_float);
	class_addlist(txn_class, (t_method)txn_list);
	class_addanything(txn_class, (t_method)txn_anything);
}
}
