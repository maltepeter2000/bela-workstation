// eps_pdshim — the part of Pd's API the plugin externals use, without Pd (see eps_pdshim.h).
// Written for juno~, tx81zn~ and poly800~: methods with up to 6 pointer / 5 float arguments
// (called as Pd calls them: the pointers, then the floats, which on aarch64 and x86-64 go in
// separate registers), float / list / anything / gimme methods, proxy and float inlets, signal
// inlets and outlets, clocks, the canvas's folder and post / pd_error.
#include "eps_pdshim.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <map>
#include <mutex>
#include <sstream>
#include <unistd.h>

#include "pdshim/m_pd.h"
#include "pdshim/g_canvas.h"

// ---- Pd's types the header leaves opaque ---------------------------------------------------

struct _symbol_holder;
struct ShimMethod {
    t_symbol *sel;
    t_method fn;
    std::vector<t_atomtype> args;
};
struct _class {
    t_symbol *name;
    t_newmethod newm;
    t_method freem;
    size_t size;
    std::vector<t_atomtype> newargs;
    std::vector<ShimMethod> methods;
    t_method floatm = nullptr, listm = nullptr, anym = nullptr, bangm = nullptr, symm = nullptr;
    int sigOnset = -1;                               // CLASS_MAINSIGNALIN: its float field
    bool isPd = false;
};
struct _outlet {
    t_object *owner;
    t_symbol *type;                                  // &s_signal: audio
    struct _outlet *next;
};
struct _inlet {
    t_pd *dest;                                      // a proxy / the owner
    t_symbol *from, *to;                             // selector change (from -> to)
    t_float *fp;                                     // floatinlet_new
    bool signal;
    struct _inlet *next;
};
struct _clock {
    t_method fn;
    void *owner;
    double at;                                       // ms, < 0: not set
};
struct _glist { int dummy; };

extern "C" {
t_symbol s_pointer, s_float, s_symbol, s_bang, s_list, s_anything, s_signal, s__N, s__X, s_x, s_y, s_;
}

namespace {

std::map<std::string, t_symbol *> &symtab() {
    static std::map<std::string, t_symbol *> *m = new std::map<std::string, t_symbol *>();   // (never destroyed: lives as long as the program)
    return *m;
}
std::map<std::string, t_class *> &classes() {
    static std::map<std::string, t_class *> *m = new std::map<std::string, t_class *>();   // (never destroyed: lives as long as the program)
    return *m;
}
std::vector<t_clock *> &clocks() {
    static std::vector<t_clock *> *m = new std::vector<t_clock *>();   // (never destroyed: lives as long as the program)
    return *m;
}
double g_now = 0;                                    // ms, the host's control clock
float g_sr = 44100.f;
std::string g_dir = ".";                             // the folder of the object being made
std::function<void(const std::string &)> g_log;
_glist g_canvas;

// what an object sends on its message outlets
std::map<const t_object *, std::vector<std::string>> &inbox() {
    static std::map<const t_object *, std::vector<std::string>> *m = new std::map<const t_object *, std::vector<std::string>>();   // (never destroyed: lives as long as the program)
    return *m;
}

void logLine(const char *prefix, const char *fmt, va_list ap) {
    char b[1024];
    std::vsnprintf(b, sizeof b, fmt, ap);
    if (g_log) g_log(std::string(prefix) + b);
}

std::string atomText(const t_atom &a) {
    char b[64];
    switch (a.a_type) {
        case A_FLOAT: {
            const float f = a.a_w.w_float;
            if (f == float(int(f))) std::snprintf(b, sizeof b, "%d", int(f));
            else std::snprintf(b, sizeof b, "%g", double(f));
            return b;
        }
        case A_SYMBOL: return a.a_w.w_symbol ? a.a_w.w_symbol->s_name : "";
        default: return "?";
    }
}

// Pd's calling convention for typed methods: up to 6 pointer-size and 5 float arguments
typedef void *(*Gen)(t_int, t_int, t_int, t_int, t_int, t_int, t_floatarg, t_floatarg, t_floatarg, t_floatarg, t_floatarg);

void *callTyped(t_method fn, void *self, const std::vector<t_atomtype> &spec, int argc, t_atom *argv, t_symbol *sel) {
    if (!spec.empty() && spec[0] == A_GIMME) {
        if (self) ((void (*)(void *, t_symbol *, int, t_atom *))fn)(self, sel, argc, argv);
        else return ((void *(*)(t_symbol *, int, t_atom *))fn)(sel, argc, argv);
        return nullptr;
    }
    t_int ia[6] = {0, 0, 0, 0, 0, 0};
    t_floatarg fa[5] = {0, 0, 0, 0, 0};
    int ni = 0, nf = 0, k = 0;
    if (self) ia[ni++] = t_int(self);
    for (t_atomtype t : spec) {
        if (t == A_NULL) break;
        const t_atom *a = k < argc ? argv + k : nullptr;
        ++k;
        switch (t) {
            case A_FLOAT: case A_DEFFLOAT:
                if (nf < 5) fa[nf++] = a && a->a_type == A_FLOAT ? a->a_w.w_float : 0;
                break;
            case A_SYMBOL: case A_DEFSYMBOL:
                if (ni < 6) ia[ni++] = t_int(a && a->a_type == A_SYMBOL ? a->a_w.w_symbol : &s_);
                break;
            default: break;
        }
    }
    return ((Gen)fn)(ia[0], ia[1], ia[2], ia[3], ia[4], ia[5], fa[0], fa[1], fa[2], fa[3], fa[4]);
}

std::vector<t_atomtype> argSpec(t_atomtype first, va_list ap) {
    std::vector<t_atomtype> v;
    t_atomtype t = first;
    while (t != A_NULL && v.size() < 12) {
        v.push_back(t);
        if (t == A_GIMME || t == A_CANT) break;
        t = t_atomtype(va_arg(ap, int));
    }
    return v;
}

}  // namespace

// ---- the API ----------------------------------------------------------------------------------

extern "C" {

t_symbol *gensym(const char *s) {
    auto &m = symtab();
    auto it = m.find(s);
    if (it != m.end()) return it->second;
    t_symbol *y = new t_symbol();
    y->s_name = strdup(s);
    y->s_thing = nullptr;
    y->s_next = nullptr;
    m[s] = y;
    return y;
}

void post(const char *fmt, ...) { va_list ap; va_start(ap, fmt); logLine("", fmt, ap); va_end(ap); }
void pd_error(const void *, const char *fmt, ...) { va_list ap; va_start(ap, fmt); logLine("error: ", fmt, ap); va_end(ap); }
void verbose(int, const char *fmt, ...) { (void)fmt; }
void bug(const char *fmt, ...) { va_list ap; va_start(ap, fmt); logLine("bug: ", fmt, ap); va_end(ap); }

void *getbytes(size_t n) { return std::calloc(1, n ? n : 1); }
void freebytes(void *p, size_t) { std::free(p); }
void *resizebytes(void *p, size_t, size_t n) { return std::realloc(p, n); }

t_float atom_getfloat(const t_atom *a) { return a && a->a_type == A_FLOAT ? a->a_w.w_float : 0; }
t_float atom_getfloatarg(int which, int argc, const t_atom *argv) { return which < argc ? atom_getfloat(argv + which) : 0; }
t_int atom_getint(const t_atom *a) { return t_int(atom_getfloat(a)); }
t_symbol *atom_getsymbol(const t_atom *a) { return a && a->a_type == A_SYMBOL ? a->a_w.w_symbol : &s_; }
t_symbol *atom_getsymbolarg(int which, int argc, const t_atom *argv) { return which < argc ? atom_getsymbol(argv + which) : &s_; }
void atom_string(const t_atom *a, char *buf, unsigned int size) {
    const std::string t = atomText(*a);
    std::snprintf(buf, size, "%s", t.c_str());
}

// The signatures are Pd's (m_pd.h): the last named parameter is a t_atomtype, an enum that
// va_start is handed as Pd's own m_class.c does. Its promoted type is int on every target Pd
// runs on, so the arguments are read right; clang's -Wvarargs only warns about the standard's
// letter, and is quiet here.
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wvarargs"
#endif
t_class *class_new(t_symbol *name, t_newmethod newm, t_method freem, size_t size, int flags, t_atomtype arg1, ...) {
    t_class *c = new t_class();
    c->name = name;
    c->newm = newm;
    c->freem = freem;
    c->size = size;
    c->isPd = (flags & CLASS_PD) != 0;
    va_list ap;
    va_start(ap, arg1);
    c->newargs = argSpec(arg1, ap);
    va_end(ap);
    if (name) classes()[name->s_name] = c;
    return c;
}
t_class *class_new64(t_symbol *name, t_newmethod newm, t_method freem, size_t size, int flags, t_atomtype arg1, ...) {
    va_list ap;
    va_start(ap, arg1);
    t_class *c = class_new(name, newm, freem, size, flags, A_NULL);
    c->newargs = argSpec(arg1, ap);
    va_end(ap);
    return c;
}
void class_addmethod(t_class *c, t_method fn, t_symbol *sel, t_atomtype arg1, ...) {
    va_list ap;
    va_start(ap, arg1);
    c->methods.push_back({sel, fn, argSpec(arg1, ap)});
    va_end(ap);
}
#if defined(__clang__)
#pragma clang diagnostic pop
#endif
void class_doaddfloat(t_class *c, t_method fn) { c->floatm = fn; }
#undef class_addlist
#undef class_addanything
#undef class_addbang
#undef class_addsymbol
void class_addlist(t_class *c, t_method fn) { c->listm = fn; }
void class_addanything(t_class *c, t_method fn) { c->anym = fn; }
void class_addbang(t_class *c, t_method fn) { c->bangm = fn; }
void class_addsymbol(t_class *c, t_method fn) { c->symm = fn; }
void class_domainsignalin(t_class *c, int onset) { c->sigOnset = onset; }
void class_sethelpsymbol(t_class *, t_symbol *) {}
const char *class_gethelpdir(const t_class *) { return g_dir.c_str(); }
const char *class_getname(const t_class *c) { return c->name ? c->name->s_name : ""; }

t_pd *pd_new(t_class *c) {
    t_pd *x = (t_pd *)std::calloc(1, c->size);
    *x = c;
    return x;
}

t_outlet *outlet_new(t_object *owner, t_symbol *type) {
    _outlet *o = new _outlet;
    o->owner = owner;
    o->type = type;
    o->next = nullptr;
    t_outlet **pp = &owner->te_outlet;
    while (*pp) pp = &(*pp)->next;
    *pp = o;
    return o;
}
void outlet_anything(t_outlet *o, t_symbol *s, int argc, t_atom *argv) {
    std::string t = s ? s->s_name : "";
    for (int i = 0; i < argc; ++i) t += " " + atomText(argv[i]);
    inbox()[o->owner].push_back(t);
}
void outlet_float(t_outlet *o, t_float f) {
    t_atom a;
    SETFLOAT(&a, f);
    outlet_anything(o, &s_float, 1, &a);
}
void outlet_list(t_outlet *o, t_symbol *, int argc, t_atom *argv) { outlet_anything(o, &s_list, argc, argv); }
void outlet_symbol(t_outlet *o, t_symbol *s) { t_atom a; SETSYMBOL(&a, s); outlet_anything(o, &s_symbol, 1, &a); }
void outlet_bang(t_outlet *o) { outlet_anything(o, &s_bang, 0, nullptr); }

t_inlet *inlet_new(t_object *owner, t_pd *dest, t_symbol *s1, t_symbol *s2) {
    _inlet *in = new _inlet;
    in->dest = dest;
    in->from = s1;
    in->to = s2;
    in->fp = nullptr;
    in->signal = s1 == &s_signal;
    in->next = nullptr;
    t_inlet **pp = &owner->te_inlet;
    while (*pp) pp = &(*pp)->next;
    *pp = in;
    return in;
}
t_inlet *floatinlet_new(t_object *owner, t_float *fp) {
    t_inlet *in = inlet_new(owner, nullptr, &s_float, &s_float);
    in->fp = fp;
    return in;
}
t_inlet *symbolinlet_new(t_object *owner, t_symbol **) { return inlet_new(owner, nullptr, &s_symbol, &s_symbol); }

t_clock *clock_new(void *owner, t_method fn) {
    _clock *c = new _clock;
    c->fn = fn;
    c->owner = owner;
    c->at = -1;
    clocks().push_back(c);
    return c;
}
void clock_delay(t_clock *c, double ms) { c->at = g_now + (ms < 0 ? 0 : ms); }
void clock_set(t_clock *c, double settime) { c->at = settime / 1000.0; }
void clock_unset(t_clock *c) { c->at = -1; }
void clock_free(t_clock *c) {
    auto &v = clocks();
    for (size_t i = 0; i < v.size(); ++i) if (v[i] == c) { v.erase(v.begin() + long(i)); break; }
    delete c;
}
double clock_getlogicaltime(void) { return g_now * 1000.0; }    // logical time: microseconds
double clock_gettimesince(double prev) { return g_now - prev / 1000.0; }
double clock_getsystime(void) { return g_now * 1000.0; }
double clock_gettimesincewithunits(double prev, double, int) { return g_now - prev / 1000.0; }

t_float sys_getsr(void) { return g_sr; }
int sys_getblksize(void) { return 64; }
t_canvas *canvas_getcurrent(void) { return &g_canvas; }
t_symbol *canvas_getdir(const t_canvas *) { return gensym(g_dir.c_str()); }
void canvas_makefilename(const t_canvas *, const char *file, char *result, int resultsize) {
    if (file[0] == '/') std::snprintf(result, size_t(resultsize), "%s", file);
    else std::snprintf(result, size_t(resultsize), "%s/%s", g_dir.c_str(), file);
}
int canvas_open(const t_canvas *, const char *name, const char *ext, char *dirresult, char **nameresult,
                unsigned int size, int) {
    std::string path = name[0] == '/' ? std::string(name) + ext : g_dir + "/" + name + ext;
    const int fd = ::open(path.c_str(), O_RDONLY);
    if (fd < 0) return -1;
    const size_t slash = path.find_last_of('/');
    std::snprintf(dirresult, size, "%s", path.substr(0, slash).c_str());
    *nameresult = dirresult + std::strlen(dirresult) + 1;
    std::snprintf(*nameresult, size - std::strlen(dirresult) - 1, "%s", path.substr(slash + 1).c_str());
    return fd;
}
FILE *sys_fopen(const char *filename, const char *mode) { return std::fopen(filename, mode); }
int sys_fclose(FILE *f) { return std::fclose(f); }
int sys_close(int fd) { return ::close(fd); }
int sys_open(const char *path, int oflag, ...) { return ::open(path, oflag, 0644); }

// canvas_update_dsp: an object changed its signal setup (sverb~ mono / stereo); the objects
// prepare again after the message that asked for it (PdObject::send)
static int g_dspGen = 0;
void canvas_update_dsp(void) { ++g_dspGen; }
// the object whose dsp method runs: every signal inlet of it counts as connected (the host
// feeds them all), the traverser shows one line into each
static t_object *g_dspObj = nullptr;
void linetraverser_start(t_linetraverser *t, t_canvas *) { std::memset(t, 0, sizeof *t); t->tr_inno = -1; }
void *linetraverser_next(t_linetraverser *t) {
    if (!g_dspObj || t->tr_inno >= 7) return nullptr;
    ++t->tr_inno;
    t->tr_ob2 = g_dspObj;
    return t;
}

// dsp_add: the object being prepared collects its perform routines
static std::vector<std::vector<t_int>> *g_chain = nullptr;
void dsp_add(t_perfroutine f, int n, ...) {
    if (!g_chain) return;
    std::vector<t_int> w(size_t(n) + 1);
    w[0] = t_int(f);
    va_list ap;
    va_start(ap, n);
    for (int i = 0; i < n; ++i) w[size_t(i) + 1] = va_arg(ap, t_int);
    va_end(ap);
    g_chain->push_back(std::move(w));
}

}  // extern "C"

// ---- PdObject ---------------------------------------------------------------------------------

namespace eps {

struct PdObject::Impl {
    t_object *obj = nullptr;
    t_class *cls = nullptr;
    int block = 64;
    std::vector<std::vector<t_int>> chain;
    std::vector<std::vector<t_sample>> sig;          // the signal vectors: inlets, then outlets
    std::vector<t_signal> sigs;
    int nIn = 0, nOut = 0;
    int dspGen = 0;
    float sr = 44100.f;

    void message(t_pd *dest, t_symbol *s, int argc, t_atom *argv) {
        t_class *c = *dest;
        for (const ShimMethod &m : c->methods)
            if (m.sel == s) { callTyped(m.fn, dest, m.args, argc, argv, s); return; }
        if (s == &s_float && argc >= 1 && c->floatm) { ((void (*)(void *, t_float))c->floatm)(dest, atom_getfloat(argv)); return; }
        if (s == &s_bang && c->bangm) { ((void (*)(void *))c->bangm)(dest); return; }
        if ((s == &s_list || s == &s_float) && c->listm) { ((void (*)(void *, t_symbol *, int, t_atom *))c->listm)(dest, &s_list, argc, argv); return; }
        if (s == &s_list && argc == 1 && argv[0].a_type == A_FLOAT && c->floatm) { ((void (*)(void *, t_float))c->floatm)(dest, atom_getfloat(argv)); return; }
        if (c->anym) { ((void (*)(void *, t_symbol *, int, t_atom *))c->anym)(dest, s, argc, argv); return; }
        if (g_log) g_log(std::string(class_getname(c)) + ": no method for " + s->s_name);
    }

    // a message into inlet k (0 = the object itself)
    void toInlet(int k, t_symbol *s, int argc, t_atom *argv) {
        if (k == 0) { message(&obj->te_g.g_pd, s, argc, argv); return; }
        int i = 1;
        for (t_inlet *in = obj->te_inlet; in; in = in->next) {
            if (in->signal) { ++i; continue; }         // (signal inlets take no messages here)
            if (i++ != k) continue;
            if (in->fp) { if (argc >= 1) *in->fp = atom_getfloat(argv); return; }
            t_pd *dest = in->dest ? in->dest : &obj->te_g.g_pd;
            t_symbol *sel = s;
            if (in->from && in->to && in->from == s && in->to != in->from) sel = in->to;
            else if (in->from == &s_float && in->to && in->to != &s_float && s == &s_float) sel = in->to;
            message(dest, sel, argc, argv);
            return;
        }
    }

    void prepare(float rate) {
        sr = rate;
        dspGen = g_dspGen;
        nIn = (cls->sigOnset >= 0 ? 1 : 0);
        for (t_inlet *in = obj->te_inlet; in; in = in->next) if (in->signal) ++nIn;
        nOut = 0;
        for (t_outlet *o = obj->te_outlet; o; o = o->next) if (o->type == &s_signal) ++nOut;
        const int n = nIn + nOut;
        sig.assign(size_t(n), std::vector<t_sample>(size_t(block), 0.f));
        sigs.assign(size_t(n), t_signal());
        std::vector<t_signal *> sp(static_cast<size_t>(n));
        for (int i = 0; i < n; ++i) {
            sigs[size_t(i)].s_n = block;
            sigs[size_t(i)].s_vec = sig[size_t(i)].data();
            sigs[size_t(i)].s_sr = sr;
            sigs[size_t(i)].s_nchans = 1;
            sp[size_t(i)] = &sigs[size_t(i)];
        }
        chain.clear();
        g_chain = &chain;
        g_dspObj = obj;
        for (const ShimMethod &m : cls->methods)
            if (m.sel == gensym("dsp")) ((void (*)(void *, t_signal **))m.fn)(obj, sp.data());
        g_dspObj = nullptr;
        g_chain = nullptr;
    }
};

}  // namespace eps
// the setup functions of the externals linked into the host (weak: a test links only some)
extern "C" __attribute__((weak)) void juno_tilde_setup(void);
extern "C" __attribute__((weak)) void d50rev_tilde_setup(void);
extern "C" __attribute__((weak)) void sverb_tilde_setup(void);
extern "C" __attribute__((weak)) void tx81zn_tilde_setup(void);
extern "C" __attribute__((weak)) void poly800_tilde_setup(void);
extern "C" __attribute__((weak)) void syncussion_tilde_setup(void);
extern "C" __attribute__((weak)) void sophie_tilde_setup(void);
extern "C" __attribute__((weak)) void chords_tilde_setup(void);
extern "C" __attribute__((weak)) void lofichords_tilde_setup(void);
namespace eps {
namespace {
void setupAll() {
    static bool done = false;
    if (done) return;
    done = true;
    const char *names[] = {"pointer", "float", "symbol", "bang", "list", "anything", "signal", "#N", "#X", "x", "y", ""};
    t_symbol *syms[] = {&s_pointer, &s_float, &s_symbol, &s_bang, &s_list, &s_anything, &s_signal, &s__N, &s__X, &s_x, &s_y, &s_};
    for (size_t i = 0; i < sizeof syms / sizeof *syms; ++i) {
        syms[i]->s_name = strdup(names[i]);
        syms[i]->s_thing = nullptr;
        syms[i]->s_next = nullptr;
        symtab()[names[i]] = syms[i];
    }
    if (juno_tilde_setup) juno_tilde_setup();
    if (tx81zn_tilde_setup) tx81zn_tilde_setup();
    if (poly800_tilde_setup) poly800_tilde_setup();
    if (syncussion_tilde_setup) syncussion_tilde_setup();
    if (sophie_tilde_setup) sophie_tilde_setup();
    if (chords_tilde_setup) chords_tilde_setup();
    if (lofichords_tilde_setup) lofichords_tilde_setup();
    if (d50rev_tilde_setup) d50rev_tilde_setup();
    if (sverb_tilde_setup) sverb_tilde_setup();
}
std::vector<t_atom> words(const std::string &msg, t_symbol *&sel) {
    std::istringstream is(msg);
    std::string w;
    std::vector<t_atom> v;
    sel = nullptr;
    while (is >> w) {
        char *end = nullptr;
        const float f = std::strtof(w.c_str(), &end);
        t_atom a;
        if (end && *end == 0 && !w.empty()) SETFLOAT(&a, f);
        else SETSYMBOL(&a, gensym(w.c_str()));
        if (!sel) {
            if (a.a_type == A_FLOAT) sel = v.empty() ? &s_list : sel;
            else { sel = a.a_w.w_symbol; continue; }
        }
        v.push_back(a);
    }
    if (!sel) sel = &s_bang;
    return v;
}
}  // namespace

void pdShimLog(std::function<void(const std::string &)> fn) { g_log = std::move(fn); }

std::unique_ptr<PdObject> PdObject::create(const std::string &cls, const std::vector<std::string> &args,
                                           const std::string &dir, float sampleRate, int block, std::string &err) {
    setupAll();
    auto it = classes().find(cls);
    if (it == classes().end() || !it->second->newm) { err = "no such plugin: " + cls; return nullptr; }
    g_sr = sampleRate;
    g_dir = dir.empty() ? "." : dir;
    std::vector<t_atom> av;
    for (const std::string &a : args) {
        t_symbol *s = nullptr;
        auto w = words(a, s);
        if (!w.empty()) av.push_back(w[0]);
        else { t_atom t; SETSYMBOL(&t, s); av.push_back(t); }
    }
    t_object *o = (t_object *)callTyped((t_method)it->second->newm, nullptr, it->second->newargs, int(av.size()), av.data(), gensym(cls.c_str()));
    if (!o) { err = cls + " could not be made"; return nullptr; }
    std::unique_ptr<PdObject> p(new PdObject());
    p->p_.reset(new Impl());
    p->p_->obj = o;
    p->p_->cls = it->second;
    p->p_->block = block;
    p->p_->prepare(sampleRate);
    return p;
}

PdObject::~PdObject() {
    if (!p_ || !p_->obj) return;
    if (p_->cls->freem) ((void (*)(void *))p_->cls->freem)(p_->obj);
    inbox().erase(p_->obj);
    for (t_inlet *in = p_->obj->te_inlet; in;) { t_inlet *n = in->next; delete in; in = n; }
    for (t_outlet *o = p_->obj->te_outlet; o;) { t_outlet *n = o->next; delete o; o = n; }
    std::free(p_->obj);
}

void PdObject::send(const std::string &msg) {
    t_symbol *sel = nullptr;
    auto v = words(msg, sel);
    p_->toInlet(0, sel, int(v.size()), v.data());
    if (p_->dspGen != g_dspGen) p_->prepare(p_->sr);   // it asked for canvas_update_dsp
}
void PdObject::sendFloat(int inlet, float f) {
    t_atom a;
    SETFLOAT(&a, f);
    p_->toInlet(inlet, &s_float, 1, &a);
}
void PdObject::sendList(int inlet, const std::vector<float> &v) {
    std::vector<t_atom> av(v.size());
    for (size_t i = 0; i < v.size(); ++i) SETFLOAT(&av[i], v[i]);
    p_->toInlet(inlet, &s_list, int(av.size()), av.data());
}

void PdObject::process(float *l, float *r, int n) {
    Impl &m = *p_;
    const int b = m.block;
    if (m.nOut < 2 || n % b) { std::memset(l, 0, sizeof(float) * size_t(n)); std::memset(r, 0, sizeof(float) * size_t(n)); return; }
    for (int o = 0; o < n; o += b) {                 // in blocks of the object's size
        for (int i = 0; i < m.nIn; ++i) std::memset(m.sig[size_t(i)].data(), 0, sizeof(t_sample) * size_t(b));
        for (auto &w : m.chain) ((t_perfroutine)w[0])(w.data());
        std::memcpy(l + o, m.sig[size_t(m.nIn)].data(), sizeof(float) * size_t(b));
        std::memcpy(r + o, m.sig[size_t(m.nIn) + 1].data(), sizeof(float) * size_t(b));
    }
}

void PdObject::processIO(const float *inL, const float *inR, float *l, float *r, int n) {
    Impl &m = *p_;
    const int b = m.block;
    if (m.nOut < 2 || n % b) { std::memset(l, 0, sizeof(float) * size_t(n)); std::memset(r, 0, sizeof(float) * size_t(n)); return; }
    for (int o = 0; o < n; o += b) {
        for (int i = 0; i < m.nIn; ++i) {
            const float *src = i == 0 ? inL : i == 1 ? inR : nullptr;
            if (src) std::memcpy(m.sig[size_t(i)].data(), src + o, sizeof(t_sample) * size_t(b));
            else std::memset(m.sig[size_t(i)].data(), 0, sizeof(t_sample) * size_t(b));
        }
        for (auto &w : m.chain) ((t_perfroutine)w[0])(w.data());
        std::memcpy(l + o, m.sig[size_t(m.nIn)].data(), sizeof(float) * size_t(b));
        std::memcpy(r + o, m.sig[size_t(m.nIn) + 1].data(), sizeof(float) * size_t(b));
    }
}

std::vector<std::string> PdObject::take() {
    std::vector<std::string> v;
    v.swap(inbox()[p_->obj]);
    return v;
}

void PdObject::tick(double nowMs) {
    g_now = nowMs;
    auto v = clocks();                               // a callback may set or free clocks
    for (t_clock *c : v) {
        bool alive = false;
        for (t_clock *d : clocks()) alive = alive || d == c;
        if (!alive || c->at < 0 || c->at > nowMs) continue;
        c->at = -1;
        ((void (*)(void *))c->fn)(c->owner);
    }
}

int PdObject::block() const { return p_->block; }

}  // namespace eps
