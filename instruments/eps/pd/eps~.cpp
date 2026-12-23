// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Peter
//
// eps~ -- Ensoniq EPS / EPS-16 PLUS / ASR-10 instruments for Pure Data: the
// instruments are read from their own disk images and files (EFE, IMG, EDE,
// EDA, GKH) and played on a model of the ES5505 voice chip.
//
//   inlet 1   float: note (velocity from inlet 2; velocity 0 = note off)
//             list:  note velocity [channel]
//             any:   a message, see below
//   inlet 2   float: velocity for the next note, 0..127 (default 100)
//   inlet 3   float or list: raw MIDI bytes, as [midiin] gives them: notes,
//             bend, program change, channel and poly pressure, CC 1 (wheel),
//             XCTRL (control xcc, 2 by default), 4 (pedal), 7 (volume), 64 (sustain)
//             any:   a message (the same set as inlet 1)
//   inlet 4   signal: the audio to sample (the wave recorder, see rec below)
//   outlet 1  signal, left
//   outlet 2  signal, right
//   outlet 3  messages: info <name> <0-127> <text> for every change, the
//             instrument that plays, library and user names, channel ...
//             display <title> <value>: two lines for a display
//             floats: MIDI bytes (thru) for [midiout]
//
// Instruments ("presets"): every instrument in every file of the library
// folder, in the order of the file names and of the instruments in a disk image.
// The library is the folder eps/ beside the patch (eps.i~ sends library <dir>
// at load), else eps/ beside the external.
//   library <dir>       use this folder, read its list
//   rescan              read the list again
//   preset n            load library instrument n (0-based), offsets to default
//   presetstep [n]      the next (n = -1: the previous) library instrument
//   open <file> [k]     load instrument k (or the first) of any file
//   presets             list the library
// Folders, as on the EPS: the library's images are folders, with the Ensoniq
// directories inside; EFE files at the top level are single instruments.
//   browse              show the current folder (folder, bsel)
//   bstep [n], bselect k   move the selection in the folder
//   benter              enter the selected directory or load the selected instrument
//   bup                 the folder above
//   userstep [n]        the next (previous) instrument in the folder of the one playing
// Saving (always in the Ensoniq format, readable on the EPS): the offsets of the
// controls are written into the instrument, then set back to 0.
//   saveas <name>       a new file in the current folder: into the image, or an
//                       EFE at the top level; refused if the name is there
//   replace             overwrite the file the instrument was loaded from
//   save                saveas with a free name made from the instrument's (pads)
//   mkdir <name>        a new directory in the current folder of an image
// Names: 12 characters of A-Z 0-9 space * - + ('_' = space). Changes to an image
// are journaled: <image>.undo keeps the old blocks (eps_fs_tool undo restores).
//   init, reload
// The wave recorder (SAMPLE on the EPS): the audio of inlet 4 becomes a wavesample.
//   rec rate n (0-6: 44.6 .. 11.2 kHz), rec ratestep d, rec thresh n (0-19, 0 = at once),
//   rec pre ms (0-127), rec dest n (0 new WS in the selected layer, 1 replace the selected
//   WS, 2 new layer, 3 new instrument), rec level 0/1 (level display), rec start, rec stop
//   (then the next key is the root key; stop again cancels), rec root n,
//   rec learn root|lo|hi (the next key sets it for the selected WS), rec input n (eps.i~:
//   Pd's audio input 0 none, 1 in 1 (default), 2 in 2, 3 both; inlet 2 always; 4 RESAMPLE;
//   5-12 the plugin of track 9-16, dry, (L+R)/2: while the level display, armed or
//   recording, the keys play that plugin), rec status.
// fxthread 0/1: the effect (ES5510) on a core of its own, one block late (off by default: it
//   only pays when the effect costs less than the voices); fxthread: reports fxthread <on>
//   <blocks it was late> <cores>. fxidle 0/1: the chip sleeps when its input has been silent
//   longer than its delay memory holds and its output stands still or stays within -72 dB (on
//   by default); fxidle: reports fxidle <on> <asleep> <s of silent input> <s of still output>.
// engine eps|classic: the track's playback engine. eps = the ES5505 of the EPS-16 PLUS;
//   classic = an approximation of the EPS Classic (ES5504): 13-bit samples, the voices at
//   625 kHz / voices (20 voices 31.25 kHz, 12 voices 52.1 kHz), at most 20 voices,
//   resampled to Pd's rate. Stays with the track when another instrument is loaded.
//   mirage = an approximation of the Mirage (ES5503 + analog CEM3328): 8-bit samples, no
//   interpolation, voices at 29.4 kHz, at most 16 voices, one 4-pole low-pass with
//   resonance in place of the EPS filters.
// resonance -127..127: added to the wavesamples' Resonance (filter mode LP RES, engine mirage).
//   engine: reports engine <eps|classic|mirage> <voice rate in Hz>.
// fxcompile 0/1: the effect's ESP program as native code (on by default): compiled in the
//   background by the machine's C++ compiler (clang++ / g++, on the Mac Xcode's) into
//   <library>/esp-cache, the first time a few seconds, then from there; the same samples as the
//   interpreter, about a third of its time; until it is ready the interpreter runs.
//   fxcompile: reports fxcompile <on> <native now> <state 0 - 1 compiling 2 ready 3 failed>.
// AUTO SAMPLE (epsp): a plugin track or an external instrument sampled key by key into a new
//   instrument on the selected EPS track. autosample src 9-16 (a plugin track) or 8 / ext (an
//   instrument on MIDI: autosample ch 1-16 its channel, the notes go out of outlet 3 as bytes,
//   autosample in 0-3 the audio: inlet only, IN 1, IN 2, IN 1+2), lo / hi <key>, count n
//   (samples per layer, spread from lo to hi), vel n (velocity layers 1-8, each played with
//   the top of its range), hold / rel n (1/10 s: key down, then the tail), root center|bottom
//   (the keys of a sample around its root key or from it upwards), loop 0/1 (a loop in the
//   held part, LOOP UNTIL RELEASE), size 1-20 (the most memory, 0.1 MB steps, 2.0 MB = all of
//   it: longer takes are cut), rate 0-6 (= rec rate), autosample start, autosample cancel.
//   The takes are trimmed and normalized together (velocity steps stay).
//   Outlet 3: recstate, recinfo, recmeter, recset ..., sampled <ws> <layer>.
// The wavesample commands (COMMAND/Wave, LFO, Amp of the EPS) on the selected wavesample:
//   cmd <name>|<n>, cmd step d, cmd range|depth|zone|sstart|send|rate|smooth|layer|data n,
//   cmd do, then cmd old / cmd new (KEEP=OLD NEW), cmd keep / cmd cancel, cmd status.
//   Outlet 3: cmdstate, cmdinfo, cmdset <key> <value> <text>.
// Controls (tools/eps_params.py): <name> <value>, <name>, n <name> <0-127>,
//   ninfo <name>, cycle <name> [n], dump
// Playing: bend f (-1..1), mod f (wheel 0..1), pressure f, polypressure note f,
//   pedal f, xctrl f (all 0..1, the EPS mod sources), sustain 0/1, stop, reset,
//   channel n (0 = all), txchannel n, thru 0/1, status
//
// Loading runs in a thread of its own; the finished instrument is swapped in on
// Pd's scheduler (a clock), so the audio does not stop while a file is read.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic ignored "-Winline"
#pragma GCC diagnostic ignored "-Wcast-function-type"
#endif
#include <algorithm>
#include <fstream>
#include <map>
#include "epsp_plugins.h"
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#ifndef _WIN32
#include <pthread.h>
#include <time.h>
#endif
#include <vector>

#ifndef _WIN32
#include <dirent.h>
#endif
#ifdef __linux__
#include <dlfcn.h>
#include <execinfo.h>
#include <signal.h>
#include <sys/syscall.h>
#include <poll.h>
#include <fcntl.h>
#include <ucontext.h>
#include <unistd.h>
#endif

extern "C" {
#include "m_pd.h"
#include <sys/stat.h>
}

#include "eps_sampler.h"
#include "eps_edit.h"
#include "eps_fs.h"
#include "eps_sysex.h"
#include "eps_record.h"
#include "eps_wave.h"
#include "eps_envtpl.h"
#include "eps_ptable.h"
#include "es5510_compile.h"
#include "eps_surface.h"
#include "eps_lcxl3.h"
#include "eps_fxcat.h"
#include "eps_fxpages.h"
#include "eps_fx.h"
#include "eps_bank.h"
#include "../../../common/gfx/lkgfx_pd.h"

#include <strings.h>

namespace {

struct Control {
    const char* name;
    char kind;
    int lo, hi, def;
    const char* label;
    const char* names;
};
#include "eps_params.h"

t_class* eps_class = nullptr;
t_class* eps_proxy_class = nullptr;

constexpr float kOutputGain = 1.0f;   // a voice at full level is -12 dB (0xE0), as on the EPS

// ---- controls ----------------------------------------------------------------

const Control* find_control(const char* n) {
    for (const Control& c : kControls)
        if (!std::strcmp(c.name, n)) return &c;
    return nullptr;
}
int control_index(const Control* c) { return static_cast<int>(c - kControls); }

// The same mapping as juno~: up to 16 values in zones of equal width, else linear.
int to127(const Control& c, int v) {
    const int n = c.hi - c.lo + 1;
    v = std::clamp(v, c.lo, c.hi);
    if (n <= 16) return std::min(((v - c.lo) * 2 + 1) * 64 / n, 127);
    return static_cast<int>(std::lround(double(v - c.lo) * 127.0 / double(c.hi - c.lo)));
}
int from127(const Control& c, double x) {
    x = std::clamp(x, 0.0, 127.0);
    const int n = c.hi - c.lo + 1;
    if (n <= 16) return c.lo + std::min(static_cast<int>(x * n / 128.0), n - 1);
    return c.lo + static_cast<int>(std::lround(x * (c.hi - c.lo) / 127.0));
}

std::string value_text(const Control& c, int v) {
    if (c.names[0]) {
        const char* p = c.names;
        for (int i = c.lo; i < v && p; ++i) {
            p = std::strchr(p, '|');
            if (p) ++p;
        }
        if (p) {
            const char* e = std::strchr(p, '|');
            return std::string(p, e ? static_cast<size_t>(e - p) : std::strlen(p));
        }
    }
    char b[32];
    if (!std::strcmp(c.name, "vibrate")) {
        std::snprintf(b, sizeof b, "%.1fHz", 0.1 * std::pow(120.0, v / 127.0));
    } else if (!std::strcmp(c.name, "tune")) {
        std::snprintf(b, sizeof b, "%+dct", v);
    } else if (c.lo < 0) {
        std::snprintf(b, sizeof b, "%+d", v);
    } else {
        std::snprintf(b, sizeof b, "%d", v);
    }
    return b;
}

// ---- library and user bank (one per Pd, as the user banks of the others) -------

struct LibEntry {
    std::string file;     // path as given (relative to the library or absolute)
    int index = 0;        // which instrument of the file (0-based, in directory order)
    std::string name;     // shown name
    std::string path;     // slot numbers in the image ("03 07"), "" for EFE files
};

// The files of the library with their directory entries (read once per scan).
struct LibFile {
    std::string file;
    bool image = false;                  // a disk image (folders), else a single file
    std::vector<eps::DirEntry> entries;
};

std::string g_ext_dir;                 // the external's folder
std::string g_lib_dir;                 // the library folder in use
std::vector<LibEntry> g_lib;
std::vector<LibFile> g_files;
bool g_data_tried = false;

std::string join(const std::string& dir, const std::string& f) {
    if (f.empty() || f[0] == '/' || (f.size() > 1 && f[1] == ':')) return f;
    return dir + "/" + f;
}

std::string lower(std::string s) {
    for (char& ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return s;
}

bool is_image_name(const std::string& n) {
    const std::string l = lower(n);
    for (const char* e : {".efe", ".efa", ".img", ".ede", ".eda", ".gkh", ".hda", ".iso", ".hfe"})
        if (l.size() > std::strlen(e) && l.compare(l.size() - std::strlen(e), std::string::npos, e) == 0)
            return true;
    return false;
}

std::string spaces_to_underscore(std::string s) {
    while (!s.empty() && s.back() == ' ') s.pop_back();
    for (char& ch : s) if (ch == ' ') ch = '_';
    return s;
}

// ---- the effect: ROM and OS of the EPS-16 PLUS in the library (the user's files) ----------
const char* const kFxRomName = "eps16plus-rom.bin";
const char* const kFxOsName = "eps16plus-os.efe";
std::vector<uint8_t> g_fxRom, g_fxOs;
std::string g_fxDir;
int g_fxGeneration = 0;                  // grows when the files are read again

std::vector<uint8_t> read_whole(const std::string& path) {
    std::vector<uint8_t> v;
    if (FILE* f = std::fopen(path.c_str(), "rb")) {
        uint8_t b[65536];
        size_t n;
        while ((n = std::fread(b, 1, sizeof b, f)) > 0) v.insert(v.end(), b, b + n);
        std::fclose(f);
    }
    return v;
}

std::string join(const std::string& a, const std::string& b);

// The ROM effects 1-13 (from the user's ROM) and the effect files to load into the bank
// effect (EFE of type 24 in the library or a folder in it, type 24 files in the images).
// The list to load from (g_fxFileList) holds the ROM effects and the files, each effect once,
// grouped by how it uses the buses (eps_fxcat.h): "folder" is that group, "where" the place.
struct FxSource {
    std::string name;
    char kind = 'R';                     // R the ROM, F an EFE file, I a file in an image
    std::string file, path;              // F: the full path; I: the image (library) and its path
    std::string folder;                  // the group in the list: the category (see above)
    std::string where;                   // where it is: ROM, its folder in the library, or the image
    std::string buses;                   // FX1 / FX2 in short, for the display ("1 CHO>REV 2 REV")
    int cat = eps::kFxOther;
    int rom = -1;                        // in the list: ROM effect k (0 ..)
    uint32_t offset = 0, size = 0;       // R
};
std::vector<FxSource> g_fxRomList, g_fxFileList;
eps::FxCategories g_fxCats;
// the envelope templates: the ROM's (if the ROM is in the library), then eps~'s own
std::vector<eps::EnvTemplate> g_envTemplates = eps::ownEnvTemplates();
std::vector<std::string> g_bankFiles;  // bank EFEs (type 23) in the library (paths in it)
std::vector<std::string> g_dirs;       // the folders in the library ("WAVEBOY/SONIQDEM")

// A path in the library: its folder ("" at the top) and its name.
std::string rel_dir(const std::string& rel) {
    const size_t k = rel.rfind('/');
    return k == std::string::npos ? "" : rel.substr(0, k);
}
std::string rel_name(const std::string& rel) {
    const size_t k = rel.rfind('/');
    return k == std::string::npos ? rel : rel.substr(k + 1);
}
std::string rel_join(const std::string& dir, const std::string& name) { return dir.empty() ? name : dir + "/" + name; }

// An EFE's file type (header byte $32), -1 if it is no EFE
int efe_type(const std::string& path) {
    uint8_t h[0x40] = {};
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return -1;
    const size_t n = std::fread(h, 1, sizeof h, f);
    std::fclose(f);
    return n == sizeof h && h[0] == 0x0d ? h[0x32] : -1;
}

std::string efe_title(std::string n) {   // "CMP+DST+RV+X.[24].EFE" -> "CMP+DST+RV+X"
    const size_t k = n.find(".[");
    if (k != std::string::npos) n.resize(k);
    else if (n.size() > 4 && lower(n.substr(n.size() - 4)) == ".efe") n.resize(n.size() - 4);
    return n;
}

void fx_read_system(const std::string& dir) {
    if (dir == g_fxDir) return;
    g_fxDir = dir;
    g_fxRom = read_whole(join(dir, kFxRomName));
    if (g_fxRom.empty()) {
        // the two chip dumps as they come off the EPS: U28 (upper) has the even bytes, U27
        // (lower) the odd ones; any file names ending in .u28 / .u27 (or "upper" / "lower")
        std::vector<uint8_t> hi, lo;
#ifndef _WIN32
        if (DIR* d = opendir(dir.c_str())) {
            while (dirent* e = readdir(d)) {
                const std::string n = lower(e->d_name);
                auto ends = [&](const char* s) { return n.size() > std::strlen(s) && n.compare(n.size() - std::strlen(s), std::string::npos, s) == 0; };
                if (ends(".u28") || (n.find("upper") != std::string::npos && n.find("eps") != std::string::npos)) hi = read_whole(join(dir, e->d_name));
                else if (ends(".u27") || (n.find("lower") != std::string::npos && n.find("eps") != std::string::npos)) lo = read_whole(join(dir, e->d_name));
            }
            closedir(d);
        }
#endif
        if (hi.size() == 0x10000 && lo.size() == 0x10000) {
            g_fxRom.resize(0x20000);
            for (size_t i = 0; i < 0x10000; ++i) { g_fxRom[2 * i] = hi[i]; g_fxRom[2 * i + 1] = lo[i]; }
        }
    }
    g_fxOs = read_whole(join(dir, kFxOsName));
#ifndef _WIN32
    if (g_fxOs.empty()) {   // else any EFE of the OS (file type 27) in the library
        if (DIR* d = opendir(dir.c_str())) {
            while (dirent* e = readdir(d)) {
                const std::string n = lower(e->d_name);
                if (n.size() < 5 || n.compare(n.size() - 4, 4, ".efe") != 0) continue;
                std::vector<uint8_t> v = read_whole(join(dir, e->d_name));
                if (v.size() > 0x10000 && v[0] == 0x0d && v[0x32] == 27) { g_fxOs = std::move(v); break; }
            }
            closedir(d);
        }
    }
#endif
    g_fxRomList.clear();
    for (const eps::RomEffect& e : eps::findRomEffects(g_fxRom)) {
        FxSource f;
        f.name = e.name;
        f.kind = 'R';
        f.offset = e.offset;
        f.size = e.size;
        g_fxRomList.push_back(f);
    }
    g_envTemplates = eps::romEnvTemplates(g_fxRom);
    for (const eps::EnvTemplate& t : eps::ownEnvTemplates()) g_envTemplates.push_back(t);
    ++g_fxGeneration;
}

bool fx_file_block(int k, std::vector<uint8_t>& out, std::string& err);

// The list to load from: the ROM effects first, then the files; an effect that is there twice
// (the same block) once; then by category (eps_fxcat.h, FXCAT.TXT in the library) and name.
void fx_order_list(const std::string& dir) {
    std::vector<FxSource> v;
    for (size_t k = 0; k < g_fxRomList.size(); ++k) {
        FxSource f = g_fxRomList[k];
        f.rom = int(k);
        f.where = "ROM";
        v.push_back(f);
    }
    for (const FxSource& f : g_fxFileList) v.push_back(f);
    g_fxFileList = v;
    const int users = g_fxCats.readUser(join(dir, "FXCAT.TXT"));
    if (users) post("eps~: FXCAT.TXT: %d effects", users);
    std::vector<FxSource> keep;
    std::vector<uint64_t> seen;
    for (size_t k = 0; k < g_fxFileList.size(); ++k) {
        std::vector<uint8_t> b;
        std::string err;
        uint64_t h = 1469598103934665603ull;
        if (fx_file_block(int(k), b, err))
            for (uint8_t c : b) h = (h ^ c) * 1099511628211ull;
        else
            h ^= k + 1;                          // unreadable: keep it (loading tells why)
        if (std::find(seen.begin(), seen.end(), h) != seen.end()) continue;
        seen.push_back(h);
        FxSource f = g_fxFileList[k];
        f.cat = g_fxCats.category(f.name, &f.buses);
        f.folder = eps::fxCategoryName(f.cat);
        keep.push_back(f);
    }
    std::stable_sort(keep.begin(), keep.end(), [](const FxSource& p, const FxSource& q) {
        if (p.cat != q.cat) return p.cat < q.cat;
        return eps::fxKey(p.name) < eps::fxKey(q.name);
    });
    g_fxFileList = keep;
}

int scan_library(const std::string& dir) {
    fx_read_system(dir);
    g_lib.clear();
    g_files.clear();
    g_fxFileList.clear();
    g_bankFiles.clear();
    g_dirs.clear();
    g_lib_dir = dir;
    std::vector<std::string> files;
#ifndef _WIN32
    // the library and its folders (4 deep): disk images and EFE files, effects, banks
    std::function<void(const std::string&, int)> walk = [&](const std::string& rel, int depth) {
        DIR* d = opendir((rel.empty() ? dir : join(dir, rel)).c_str());
        if (!d) return;
        std::vector<std::string> names;
        while (dirent* e = readdir(d)) names.push_back(e->d_name);
        closedir(d);
        std::sort(names.begin(), names.end());
        for (const std::string& n : names) {
            if (n.empty() || n[0] == '.' || n == kFxOsName) continue;
            const std::string r = rel_join(rel, n), full = join(dir, r);
            const int t = lower(n).size() > 4 && lower(n).compare(n.size() - 4, 4, ".efe") == 0 ? efe_type(full) : -1;
            if (t == 24) {                       // an effect file: to choose, not to play
                FxSource f;
                f.name = efe_title(n);
                f.kind = 'F';
                f.file = full;
                f.where = rel.empty() ? "LIBRARY" : rel;
                g_fxFileList.push_back(f);
            } else if (t == 23) {                // a bank: in the browser, OPEN loads it
                g_bankFiles.push_back(r);
            } else if (t == 27) {                // the OS
            } else if (is_image_name(n)) {
                files.push_back(r);
            } else if (depth < 4) {              // a folder
                if (DIR* sd = opendir(full.c_str())) {
                    closedir(sd);
                    g_dirs.push_back(r);
                    walk(r, depth + 1);
                }
            }
        }
    };
    walk("", 0);
#endif
    std::sort(files.begin(), files.end());
    for (const std::string& f : files) {
        eps::Disk disk;
        std::string err;
        if (!disk.open(join(dir, f), err)) {
            post("eps~: %s: %s", f.c_str(), err.c_str());
            continue;
        }
        for (const std::string& w : disk.warnings())
            post("eps~: %s: folder %s left out", f.c_str(), w.c_str());
        const auto list = disk.instruments();
        const bool image = disk.format() == eps::ImageFormat::Raw || disk.format() == eps::ImageFormat::Hfe;
        LibFile lf;
        lf.file = f;
        lf.image = image;
        lf.entries = disk.files();
        g_files.push_back(lf);
        for (const eps::DirEntry& de : disk.files())
            if (de.type == 24) {                 // effect files in the image
                FxSource fs;
                fs.name = de.name;
                fs.kind = 'I';
                fs.file = f;
                fs.path = de.path;
                fs.where = f;                    // and its folders in the image: IMAGE/FOLDER
                for (size_t c = 3; c <= de.path.size(); c += 3)
                    for (const eps::DirEntry& d : disk.files())
                        if (d.path == de.path.substr(0, c - 1) && d.path.size() < de.path.size()) {
                            std::string nm = d.name;
                            while (!nm.empty() && nm.back() == ' ') nm.pop_back();
                            fs.where += "/" + nm;
                        }
                g_fxFileList.push_back(fs);
            }
        for (size_t k = 0; k < list.size(); ++k) {
            LibEntry le;
            le.file = f;
            le.index = static_cast<int>(k);
            le.name = spaces_to_underscore(list[k]->name);
            le.path = image ? list[k]->path : "";
            g_lib.push_back(le);
        }
    }
    fx_order_list(dir);
    return static_cast<int>(g_lib.size());
}

void load_data() {
    if (g_data_tried) return;
    g_data_tried = true;
    const char* h = class_gethelpdir(eps_class);
    g_ext_dir = h ? h : ".";
    const int n = scan_library(g_ext_dir + "/eps");
    if (n) post("eps~: library %s/eps: %d instruments", g_ext_dir.c_str(), n);
}

// ---- folders ----------------------------------------------------------------------

std::string parent_path(const std::string& p) {
    const size_t k = p.rfind(' ');
    return k == std::string::npos ? "" : p.substr(0, k);
}

const LibFile* lib_file(const std::string& f) {
    for (const LibFile& lf : g_files) if (lf.file == f) return &lf;
    return nullptr;
}

int lib_index(const std::string& file, const std::string& path, int index) {
    for (size_t i = 0; i < g_lib.size(); ++i)
        if (g_lib[i].file == file && (path.empty() ? g_lib[i].index == index : g_lib[i].path == path))
            return static_cast<int>(i);
    return -1;
}

// The browser's folder PLUGINS (epsp): not on disk. Its entries are the plugins (folders), in
// each the presets of that plugin ('Q', lib = the preset's number). juno reports its names
// (plugmsg), tx81z (ROM A01-D32, internal I01-I32) and poly800 (programs 11-88) are numbered.
const std::string kPlugDir = "<PLUGINS>";
// The folder PERFS of the browser: the performances (epsp, SAVE PERF), text files <NAME>.PRF in
// the library's folder PERFS. OPEN loads one; SAVE TO? -> PERFS, SAVE: a new one.
const std::string kPerfDir = "<PERFS>";
std::vector<std::string> perf_files() {
    std::vector<std::string> v;
    if (DIR* d = opendir((g_lib_dir + "/PERFS").c_str())) {
        while (dirent* e = readdir(d)) {
            const std::string n = e->d_name;
            if (n.size() > 4 && n.compare(n.size() - 4, 4, ".PRF") == 0) v.push_back(n.substr(0, n.size() - 4));
        }
        closedir(d);
    }
    std::sort(v.begin(), v.end());
    return v;
}
const char* const kPlugNames[] = {"juno", "tx81z", "poly800"};
std::map<std::string, std::vector<std::string>> g_plugPresets;
// The names of the plugins' user slots (SAVE: NAME?): <plugin>user-names.txt beside its user bank
// (the folder of the patch), a line "<slot> <NAME>" each. tx81z also has the name in the voice.
std::string g_plugHome;                          // that folder (libhome's parent; "" = not saved)
std::map<std::string, std::map<int, std::string>> g_plugNames;
std::map<std::string, bool> g_plugNamesRead;
std::string plug_names_path(const std::string& p) {
    if (g_plugHome.empty()) return "";
    if (p == "juno") return g_plugHome + "/junouser-names.txt";
    if (p == "tx81z") return g_plugHome + "/txuser-names.txt";
    if (p == "poly800") return g_plugHome + "/p8user-names.txt";
    return "";
}
std::map<int, std::string>& plug_names(const std::string& p) {
    std::map<int, std::string>& m = g_plugNames[p];
    if (g_plugNamesRead[p]) return m;
    g_plugNamesRead[p] = true;
    const std::string path = plug_names_path(p);
    if (FILE* f = path.empty() ? nullptr : std::fopen(path.c_str(), "r")) {
        char line[256];
        while (std::fgets(line, sizeof line, f)) {
            int u = -1, at = 0;
            if (std::sscanf(line, "%d %n", &u, &at) < 1 || at <= 0 || u < 0) continue;
            std::string t = line + at;           // the line end would become '-': cut it first
            while (!t.empty() && (t.back() == '\n' || t.back() == '\r')) t.pop_back();
            if (!eps::ensoniqName(t).empty()) m[u] = eps::ensoniqName(t);
        }
        std::fclose(f);
    }
    return m;
}
bool plug_names_write(const std::string& p, std::string& err) {
    const std::string path = plug_names_path(p);
    if (path.empty()) return true;               // the bare eps~: kept until Pd quits
    FILE* f = std::fopen(path.c_str(), "w");
    if (!f) { err = "cannot write " + path; return false; }
    for (const auto& kv : plug_names(p)) std::fprintf(f, "%d %s\n", kv.first, kv.second.c_str());
    std::fclose(f);
    return true;
}
// A user slot's number as shown: juno 11-78 (8 x 7 as the Juno-60), tx81z and poly800 01-64.
std::string plug_slot_num(const std::string& p, int u) {
    if (p == "juno") return std::to_string((u / 8 + 1) * 10 + u % 8 + 1);
    return std::string(u < 9 ? "0" : "") + std::to_string(u + 1);
}
std::string plug_slot_name(const std::string& p, int u) {          // the sound's name: NAME or USER 11
    const std::map<int, std::string>& m = plug_names(p);
    const auto it = m.find(u);
    return it != m.end() ? it->second : "USER " + plug_slot_num(p, u);
}
std::string plug_slot_label(const std::string& p, int u) {         // in the browser: 11 NAME or USER 11
    const std::map<int, std::string>& m = plug_names(p);
    const auto it = m.find(u);
    return it != m.end() ? plug_slot_num(p, u) + " " + it->second : "USER " + plug_slot_num(p, u);
}
bool plug_dir(const std::string& d) { return d.compare(0, kPlugDir.size(), kPlugDir) == 0; }
std::string plug_of_dir(const std::string& d) {   // "<PLUGINS>/juno" -> "juno"
    return d.size() > kPlugDir.size() + 1 ? d.substr(kPlugDir.size() + 1) : "";
}
const std::vector<std::string>& plug_presets(const std::string& p) {
    std::vector<std::string>& v = g_plugPresets[p];
    if (v.empty() && p == "tx81z") {
        for (int i = 0; i < 160; ++i) {
            char b[8];
            std::snprintf(b, sizeof b, "%c%02d", i < 128 ? "ABCD"[i / 32] : 'I', i % 32 + 1);
            v.push_back(b);
        }
    } else if (v.empty() && p == "poly800") {
        for (int i = 0; i < 64; ++i) v.push_back("PROG " + std::to_string((i / 8 + 1) * 10 + i % 8 + 1));
    }
    return v;
}

struct BItem {
    char kind;            // 'D' folder, 'I' instrument, 'B' bank, 'Q' a plugin's preset
    std::string name;
    std::string file, path;
    int lib = -1;         // instrument: index in g_lib
};

// What a folder shows: at the top the images (folders) and EFE files, in an image
// its directories and instruments in directory order.
std::vector<BItem> folder_items(const std::string& file, const std::string& dir) {
    std::vector<BItem> v;
    if (file.empty() && dir == kPerfDir) {   // PERFS: the performances
        for (const std::string& n : perf_files()) v.push_back({'P', n, "", kPerfDir, -1});
        return v;
    }
    if (file.empty() && plug_dir(dir)) {     // PLUGINS: the plugins, in one its presets
        const std::string p = plug_of_dir(dir);
        if (p.empty())
            for (const char* nm : kPlugNames) {
                std::string up = nm;
                for (char& c : up) c = char(std::toupper(static_cast<unsigned char>(c)));
                v.push_back({'D', up, "", kPlugDir + "/" + nm, -1});
            }
        else {
            const std::vector<std::string>& ps = plug_presets(p);
            for (size_t i = 0; i < ps.size(); ++i) v.push_back({'Q', ps[i], "", p, int(i)});
            // then its user bank (where SAVE stores): juno 7 x 8 slots as the Juno-60, tx81z and
            // poly800 64 (poly800: p8user in the slot, p8user-bank.txt)
            // (a named slot: 11 NAME)
            const int slots = p == "juno" ? 56 : (p == "tx81z" || p == "poly800") ? 64 : 0;
            for (int u = 0; u < slots; ++u) v.push_back({'Q', plug_slot_label(p, u), "", p, 1000 + u});
        }
        return v;
    }
    if (file.empty()) {                      // a folder of the library (dir: its path, "" the top)
        if (dir.empty()) {
            v.push_back({'D', "PERFS", "", kPerfDir, -1});
            v.push_back({'D', "PLUGINS", "", kPlugDir, -1});
        }
        for (const std::string& d : g_dirs)
            if (rel_dir(d) == dir) v.push_back({'D', rel_name(d), "", d, -1});
        for (const LibFile& lf : g_files) {
            if (rel_dir(lf.file) != dir) continue;
            if (lf.image) { v.push_back({'D', rel_name(lf.file), lf.file, "", -1}); continue; }
            const int li = lib_index(lf.file, "", 0);
            if (li >= 0) v.push_back({'I', g_lib[size_t(li)].name, lf.file, "", li});
        }
        for (const std::string& b : g_bankFiles)
            if (rel_dir(b) == dir) v.push_back({'B', spaces_to_underscore(efe_title(rel_name(b))), b, "", -1});
        return v;
    }
    const LibFile* lf = lib_file(file);
    if (!lf) return v;
    for (const eps::DirEntry& e : lf->entries) {
        if (parent_path(e.path) != dir) continue;
        if (e.type == eps::kSubdir) v.push_back({'D', spaces_to_underscore(e.name), file, e.path, -1});
        else if (e.type == eps::kInstrument) v.push_back({'I', spaces_to_underscore(e.name), file, e.path, lib_index(file, e.path, 0)});
        else if (e.type == eps::kPlusBank) v.push_back({'B', spaces_to_underscore(e.name), file, e.path, -1});
    }
    return v;
}

// "IMAGE.hda/PIANOS/GRAND" for a folder.
std::string folder_text(const std::string& file, const std::string& dir) {
    if (file.empty() && plug_dir(dir)) return "PLUGINS" + dir.substr(kPlugDir.size());
    if (file.empty() && dir == kPerfDir) return "PERFS";
    if (file.empty()) return dir.empty() ? "library" : dir;
    std::string t = file;
    const LibFile* lf = lib_file(file);
    std::string p;
    size_t pos = 0;
    while (lf && pos < dir.size()) {
        const size_t sp = dir.find(' ', pos);
        p = dir.substr(0, sp == std::string::npos ? dir.size() : sp);
        for (const eps::DirEntry& e : lf->entries) if (e.path == p) t += "/" + spaces_to_underscore(e.name);
        pos = sp == std::string::npos ? dir.size() : sp + 1;
    }
    return t;
}

// ---- the loader thread ------------------------------------------------------------
// The scheduler puts a request (state 1), the thread reads the file and builds a
// complete Sampler (state 3), the scheduler's clock swaps it in and hands the old
// one back for deletion. Nothing in the scheduler thread waits or allocates large.

// midilog 2: the notes coming in, checked - a note-off without its note-on (the on was lost),
// a note-on for a key still held (its off was lost, or the notes overlap), the spread of a
// chord (how late its last note came), keys held for long
struct MidiCheck {
    bool held[16][128] = {};
    double onT[16][128] = {};
    uint32_t ons = 0, offs = 0, offNoOn = 0, onHeld = 0, chords = 0;
    double lastOn = -1e9, chordStart = 0, spreadMax = 0;
    int chordN = 0;
    uint32_t ccs = 0, pcs = 0, bends = 0, others = 0;
    bool ccSeen[128] = {};
    long fxLate0 = -1;                    // the EPS effect's late blocks at the last summary
    // timing: how long each note lasted (on to off) and the time between chords, as eps~
    // sees them (the sequencer sends them evenly: what differs was delayed on the way)
    std::vector<double> durs, gaps;
    double medDur = 0, medGap = 0;        // the medians of the last 10 s (0: not yet known)
};

// midiin hw:C (device 0; in a Pd message no commas) or /dev/snd/midiCcDd: a MIDI port read by eps~ itself (Bela's MIDI input came late under load:
// notes in bursts up to half a second late, so a chord lasted 0 ms, the one before 500 ms).
// A thread of high priority waits on the port, parses the bytes (running status, real time
// and SysEx left out) and puts each message with its time into a ring; eps~ takes them every
// millisecond as if they came in at inlet 3.
struct RawMidiIn {
    struct Msg { uint8_t st, d1, d2; int64_t t; };
    static constexpr int kSize = 1024;
    Msg ring[kSize];
    std::atomic<int> w{0}, r{0};
    std::atomic<bool> quit{false};
    std::thread th;
    int fd = -1;
    std::string dev;
    std::atomic<int> lost{0};             // ring full (never expected)
    static int64_t nowUs() {
        return std::chrono::duration_cast<std::chrono::microseconds>(
                   std::chrono::steady_clock::now().time_since_epoch()).count();
    }
    void push(uint8_t st, uint8_t d1, uint8_t d2) {
        const int wi = w.load(std::memory_order_relaxed), n = (wi + 1) % kSize;
        if (n == r.load(std::memory_order_acquire)) { lost.fetch_add(1); return; }
        ring[wi] = {st, d1, d2, nowUs()};
        w.store(n, std::memory_order_release);
    }
    bool pop(Msg& m) {
        const int ri = r.load(std::memory_order_relaxed);
        if (ri == w.load(std::memory_order_acquire)) return false;
        m = ring[ri];
        r.store((ri + 1) % kSize, std::memory_order_release);
        return true;
    }
    void run() {
#ifdef __linux__
        sched_param sp{};
        sp.sched_priority = 80;                       // above Bela's MIDI tasks (50) and our workers
        pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);
        uint8_t st = 0, d[2] = {0, 0};
        int have = 0;
        bool sx = false;
        uint8_t buf[256];
        while (!quit.load(std::memory_order_acquire)) {
            pollfd pf{fd, POLLIN, 0};
            const int pr = ::poll(&pf, 1, 50);
            if (pr <= 0) continue;
            if (!(pf.revents & POLLIN)) {                 // gone (unplugged): wait, try again
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
                continue;
            }
            const ssize_t n = ::read(fd, buf, sizeof buf);   // what is still there comes first
            for (ssize_t i = 0; i < n; ++i) {
                const uint8_t b = buf[i];
                if (b >= 0xF8) continue;                  // real time: clock, start, stop ... left out
                if (b == 0xF0) { sx = true; continue; }
                if (b >= 0x80) {
                    sx = false;
                    if (b >= 0xF0) { st = 0; continue; }  // system common: no running status after it
                    st = b; have = 0;
                    continue;
                }
                if (sx || !st) continue;
                d[have++] = b;
                const int need = ((st & 0xF0) == 0xC0 || (st & 0xF0) == 0xD0) ? 1 : 2;
                if (have < need) continue;
                have = 0;                                 // running status: the next data bytes reuse st
                push(st, d[0], need == 2 ? d[1] : 0);
            }
        }
#endif
    }
};

// MOD matrix: the 8 CV inputs (Bela Gem Multi analog in, through throw~ epsp-cv1..8 into inlets
// 21-28, 0..1) on the modulation sources of a track. 15 slots (pads 1-15 of the MOD view, PLAY
// pad 5): CV in, track (or the selected one), target, amount -100..100 %, UNI / BI. An EPS track:
// its WHEEL, PEDAL, XCTRL, PRESS (added to what MIDI says, through its instrument's routing);
// tx81z: its mod wheel, breath, foot controller (CC 1, 2, 4, sent when they change, every 5 ms).
// Smoothed (5 ms); kept in the perf, the values never.
constexpr int kCvIns = 8, kModSlots = 15, kModSel = 16;   // trk kModSel (= kParts): the selected track
struct ModSlot { int in = -1, trk = kModSel, tgt = 0, amt = 0; bool bi = false; };
const char* const kModEps[] = {"WHEEL", "PEDAL", "XCTRL", "PRESS"};
// tx81z: the first three as its MIDI controllers (every 5 ms), the others in audio rate (cvmod)
const char* const kModTx[] = {"WHEEL", "BREATH", "FOOT", "PITCH", "VCA", "BRIGHT"};
constexpr int kModTxMidi = 3;
// the plugins with audio-rate CV inputs (cvmod): the routes go to them, they modulate per sample
const char* const kModJuno[] = {"PITCH", "CUTOFF", "RES", "PWM", "VCA"};
const char* const kModP8[] = {"PITCH", "CUTOFF", "RES", "PWM", "VCA", "EXTFM", "XMOD", "RING", "TIMBRE"};
const int kModTxCc[] = {1, 2, 4};

struct Loader {
    std::mutex m;                       // guards the request / result fields (short holds only)
    std::string path, label;
    int index = 0;
    // Instead of a file: build the instrument here (the wave recorder).
    std::function<bool(eps::Instrument&, std::string&)> make;
    bool made = false;                  // the result came from make
    float sr = 44100.f;
    int voices = 20;
    std::atomic<int> state{0};          // 0 idle, 1 requested, 2 loading, 3 done
    std::unique_ptr<eps::Sampler> result;
    std::string error, name;
    std::vector<std::unique_ptr<eps::Sampler>> trash;
    std::atomic<bool> quit{false};
    std::thread thread;

    void run() {
        while (!quit.load()) {
            {
                std::vector<std::unique_ptr<eps::Sampler>> old;
                {
                    std::lock_guard<std::mutex> g(m);
                    old.swap(trash);
                }
            }                           // the old samplers are freed here, outside the lock
            if (state.load() != 1) {
                std::this_thread::sleep_for(std::chrono::milliseconds(3));
                continue;
            }
            state.store(2);
            std::string p, err, nm;
            int k;
            eps::Sampler::Settings set;
            std::function<bool(eps::Instrument&, std::string&)> job;
            {
                std::lock_guard<std::mutex> g(m);
                p = path;
                k = index;
                job.swap(make);
                set.sampleRate = sr;
                set.maxVoices = voices;
                // Several layers per key add up (CLASSIC PAD: a chord of three
                // reaches full scale at 1.0). volume 100 = this level.
                set.masterGain = kOutputGain;
            }
            std::unique_ptr<eps::Sampler> s;
            eps::Disk disk;
            if (job) {
                eps::Instrument inst;
                if (job(inst, err)) {
                    s.reset(new eps::Sampler(set));
                    if (!s->load(inst, err)) s.reset();
                    else nm = inst.name;
                }
            } else if (disk.open(p, err)) {
                const auto list = disk.instruments();
                if (k < 0 || k >= static_cast<int>(list.size())) {
                    err = list.empty() ? "no instrument in the file" : "no instrument " + std::to_string(k);
                } else {
                    eps::Instrument inst;
                    if (disk.loadInstrument(*list[k], inst, err)) {
                        s.reset(new eps::Sampler(set));
                        if (!s->load(inst, err)) s.reset();
                        else nm = inst.name;
                    }
                }
            }
            {
                std::lock_guard<std::mutex> g(m);
                result = std::move(s);
                error = err;
                name = nm;
                made = static_cast<bool>(job);
            }
            state.store(3);
        }
    }
};

// ---- the object -----------------------------------------------------------------

struct t_eps;

struct t_eps_proxy {
    t_pd pd;
    t_eps* owner;
};

struct Midi {
    int status = 0;
    int data[2] = {0, 0};
    int have = 0;
    bool in_sx = false;
};

enum Source { kNone = -1, kInit = 0, kLibrary = 1, kOpen = 3, kSampled = 4 };

// The wave recorder (as SAMPLE on the EPS): level display, threshold, pre-trigger,
// recording at the host rate, then PLAY ROOT KEY; the loader thread converts the
// recording to the EPS rate, puts it into the instrument and builds the new sampler.
struct Recorder {
    enum State { Off, Level, Armed, Recording, RootKey };
    int state = Off;
    int shownState = -1;          // what recstate said last
    int rate = 0;                 // 0..6: eps::kRecordRateIndex, 44.6 .. 11.2 kHz
    int thresh = 0;               // 0..19: the star of the level display, 0 = at once
    int pre = 15;                 // pre-trigger in ms (0..127)
    int dest = 0;                 // eps::RecordDest
    int chopSens = 5;             // CHOP: 1 (only big rises) .. 10 (small ones too)
    int chopLimit = 16;           // CHOP: the most pieces, 2 .. 32
    bool chopNewLayer = false;    // CHOP into a new layer (rec chopnewlayer 1, for the next recording)
    int input = 1;                // eps.i~: Pd's audio input 0 none, 1 in 1, 2 in 2, 3 both;
                                  // 4 RESAMPLE: eps~'s own main out (L+R, with the effect);
                                  // 5-12: the plugin of track 9-16 (dry, (L+R)/2)
    bool monitor = false;         // hear the input (on / off, independent of level and recording)
    bool filter = true;           // the input filter (anti-aliasing at the sample rate); off: aliasing
    int rsOut = 0;                // RESAMPLE (input 4): 0 (L+R)/2, 1 left, 2 right (RESAMPLE WITH EFFECT)
    std::vector<float> mon;       // the input of one block (it may share its buffer with an output)
    int learn = 0;                // the next key sets 1 root, 2 low key, 3 high key
    bool asking = false;          // after a recording: PLAY LOW KEY, then PLAY HIGH KEY
    bool full = false;            // the memory is full (set in the audio thread)
    std::vector<float> buf, ring; // recording and pre-trigger ring (host rate)
    size_t len = 0, ringPos = 0, preN = 0;
    float level = 0;              // threshold as amplitude
    float peak = 0;               // since the last meter
    float hold = 0;               // the meter's peak, falling
    float recSr = 44100.f;        // host rate of the recording
    bool waiting = false;         // a job waits for the loader
    std::function<bool(eps::Instrument&, std::string&)> job;
    // filled by the job (loader thread), read by eps_poll after it finished
    struct Result { int layer = 0, ws = 0; };
    std::shared_ptr<Result> result;
};

// The effect (ES5510) on a core of its own (fxthread 1, the default with more than one core,
// e.g. the Bela Gem's 4). Within one perform: at its start the worker takes the ESP inputs of
// the block before, while eps~ renders its voices; at its end perform waits for it (at most a
// block) and mixes its output in (the effect one block late, the dry signal not). Between two
// performs the worker is idle, so messages, the 77 Hz routine and loading never meet it; only
// a block it did not finish in time makes them wait (fx_sync, bounded). No locks, no system
// calls on the audio side. The worker keeps off the core of the audio thread.
struct FxWork {
    std::thread th;
    std::atomic<int> state{0};                   // 0 idle, 1 a block to do, 2 done
    std::atomic<bool> quit{false};
    std::atomic<int> audioCpu{-1};               // the core perform runs on (the worker avoids it)
    std::vector<float> in[6], out[2];
    bool pending = false;                        // in[] holds a block to do
    int n = 0;
    double sr = 44100;
    long overruns = 0;                           // blocks it was not done in time
};

// AUTO SAMPLE: the settings and the takes being recorded (eps~ plays the plugin key by key)
struct AutoS {
    int src = 9, lo = 36, hi = 84, count = 5, vel = 1, hold = 20, rel = 10, root = 0;   // root 0 center, 1 bottom
    int ch = 1, in = 1, loop = 1, size = 20;     // EXT (src 8): MIDI channel, audio input; loop; MB / 10
    bool ext = false;                            // this run: an external instrument
    int savedInput = 1;                          // the recorder's input before (EXT switches it)
    size_t holdN = 0, capN = 0;                  // host samples: key down, the most per take
    int phase = 0;                // 0 idle, 1 key down, 2 the tail
    int take = 0, track = 0, rateIndex = 0;
    double sr = 44100;
    std::vector<int> notes, velo, layer;        // per take
    std::vector<std::pair<int, int>> ranges;     // per velocity layer
    std::vector<std::vector<float>> bufs;        // the takes recorded
    std::vector<float> cur;                      // the take now (written in perform)
    size_t len = 0;
    bool on = false;                             // perform writes cur
    std::string name;
};

// What the Launchkey surface shows (eps_lk.inc): two big lines, the underlined part of the second.
struct LkScreen {
    std::string b1, b2;
    int ulFrom = -1, ulLen = 0;
    float db = -100.f;                   // the level on the SAMPLE page
};

// SAVE's name entry on the Launchkey (eps_lk.inc, name_*): the name (max characters, padded with
// spaces), the cursor, what is saved; REPLACE? when the name is taken.
struct LkName {
    int kind = 0;            // 0 off, 1 the instrument, 2 the bank, 3 the performance, 4 a plugin's user slot
    std::string text;
    int cur = 0, max = 12;
    bool ask = false;        // REPLACE? (SAVE: yes, another pad: back to the name)
    int slot = -1;           // kind 4: the user slot
    std::string perf;        // the performance loaded or saved last: the next one's name to start with
};

// The tracks 1-16 (epsp): 1-8 the instrument locations of the EPS (the bank), 9-16 more of
// them (saved with the performance, not in the bank). One sampler each, one effect, one
// loader, one surface for all. The selected one lives in t_eps (sampler, entry, value ...);
// the others here.
constexpr int kParts = 16;
static_assert(kModSel == kParts, "the MOD matrix: SEL after the tracks");
constexpr int kBankTracks = 8;           // the EPS bank holds tracks 1-8
// The pitch table commands: their settings and the tables before the last change (RESTORE).
struct PTab {
    int src = 60;                        // EDIT PITCH TABLE: the source key
    int lo = 60, hi = 72;                // EXTRAPOLATE: the pattern (hi plays the period above lo)
    int track = 1;                       // COPY: into the instrument of this track
    int steps = 12;                      // MAKE EQUAL: steps of the interval
    int interval = eps::intervalIndex(2, 1);
    int root = 60;                       // MAKE EQUAL / SCALE / SCALA: the key that keeps its note
    std::vector<int> deg;                // MAKE SCALE: the interval of each degree over the root
    int degPick = 0;                     // the degree shown (0 = degree 1)
    int file = 0;                        // LOAD SCALA: the file in the library folder SCALES
    bool has = false;                    // RESTORE: the tables and the layers' values before
    eps::PitchTable before[8];
    std::vector<int> beforeLayers;
    PTab() {
        static const int kJust[12][2] = {{16, 15}, {9, 8}, {6, 5}, {5, 4}, {4, 3}, {45, 32}, {3, 2}, {8, 5}, {5, 3}, {9, 5}, {15, 8}, {2, 1}};
        for (const auto& j : kJust) deg.push_back(eps::intervalIndex(j[0], j[1]));
    }
};

struct Part {
    eps::Sampler* sampler = nullptr;     // (not the selected one's: that is t_eps::sampler)
    LibEntry entry;
    std::string name;
    int source = kNone, index = -1;
    int value[kCtlCount];
    int channel = 0;                     // its MIDI channel (0: only when selected)
    float wheel = 0, bend = 0, ctl[3] = {0, 0, 0};
    bool sustain = false;
    std::vector<uint8_t> fxInst;         // its instrument effect, as edited
    bool fxInstSet = false;
    eps::BankTrack bank;                 // its track of the bank: output, pan, effect control
    // TRACK: where it plays (kept with the location, not swapped on select)
    int out = 0;                         // 0 the wavesamples' buses, 1-3 FX1 DRY AUX, 4+j DAC pair j
    int pan = 0;                         // -64 (left) .. 63 (right)
    bool fx = true;                      // off: dry (AUX), past the effect
    // TRACK MODE (epsp): the mixer of the track, after the bus routing above
    int vol = 127;                       // track volume 0..127 (127: as the instrument plays)
    // the sends (after volume and pan, the track plays on as well): 1 / 2 into the FX track's
    // effects SEND 1 / SEND 2 (sverb~, vrsm-echo~ ..., wet only), 3 into bus 1 of the EPS effect
    // (where the EPS-16 PLUS takes its X input, Waveboy +X effects)
    int send[3] = {0, 0, 0};
    int mout = 0;                        // MIDI out: the notes the track plays, on this channel (0 off)
    int pidx = -1;                       // the plugin's preset chosen in the browser
    int prow = 0;                        // EDIT: the row of the plugin shown (kPlugDefs)
    std::map<std::string, int> pval;     // its parameters as reported (info name 0-127 text)
    std::map<std::string, std::string> ptext;
    std::string plugin;                  // tracks 9-16: a plugin (juno, tx81z, poly800 ... made by
                                         // epsp.i~), its audio into the plugin inlets; "" = EPS
    // the sequencer's CCs (midiin) on an EPS track: TRACK, PERFORM and PLAY as the encoders of
    // PLAY (CC 20 volume ... CC 42 FX mix). They lie over the values only while playing: neither
    // the perf nor the instrument keeps them; turning that encoder takes it back. -1 / -999: none
    int ov[kCtlCount];
    int ovVol = -1, ovPan = -999, ovSend[3] = {-1, -1, -1};
    Part() { std::fill(std::begin(ov), std::end(ov), -1); }
    int effVol() const { return ovVol >= 0 ? ovVol : vol; }
    int effPan() const { return ovPan > -999 ? ovPan : pan; }
    int effSend(int q) const { return ovSend[q] >= 0 ? ovSend[q] : send[q]; }
};
constexpr int kPlugFirst = 8;            // tracks 9-16 can hold a plugin
constexpr int kPlugTracks = kParts - kPlugFirst;
// track volume 0..127 as gain: 127 = 1, -6 dB at 90, silent at 0 (squared)
inline float trk_gain(int v) { const float g = std::clamp(v, 0, 127) / 127.f; return g * g; }
constexpr int kAuxPairs = 4;             // outlets 4-11: DAC 3-4 .. 9-10 (in Pd's numbering)
// TRACK OUT: WS BUS (as the wavesamples say), FX1 (the EPS effect's bus 1), DRY (through the EPS
// effect's dry bus), AUX (past it), then the DAC pairs Pd has (its numbering: 3-4, 5-6 ...); the
// FX track's effects get the sends
enum { kOutWS = 0, kOutFX1 = 1, kOutDRY = 2, kOutAUX = 3, kOutDac = 4 };
const char* const kOutNames[kOutDac] = {"WS BUS", "FX1", "DRY", "AUX"};
int trk_out_count() {
    const int pairs = std::clamp((sys_get_outchannels() - 2) / 2, 0, kAuxPairs);
    return kOutDac + pairs;
}
std::string trk_out_name(int o) {
    if (o < kOutDac) return kOutNames[std::max(0, o)];
    return "DAC " + std::to_string(2 * (o - kOutDac) + 3) + "-" + std::to_string(2 * (o - kOutDac) + 4);
}
// the bank's output (0 WS, 1-3 BUS1-3 = FX1 FX2 DRY, 4 AUX, 5 ROTATE) <-> TRACK OUT. The EPS
// effect's bus 2 is no TRACK OUT (as on the EPS a wavesample's bus): BUS2 plays as WS.
int out_from_bank(int o) {
    static const int kMap[6] = {kOutWS, kOutFX1, kOutWS, kOutDRY, kOutAUX, kOutWS};
    return o >= 0 && o <= 5 ? kMap[o] : kOutWS;
}
int out_to_bank(int o) {
    return o == kOutFX1 ? 1 : o == kOutDRY ? 3 : o == kOutAUX ? 4 : 0;
}
std::string trk_pan_name(int p) {
    if (p == 0) return "CENTER";
    return (p < 0 ? "L" : "R") + std::to_string(std::abs(p));
}

// A bank being loaded: one location after the other through the loader.
struct BankJob {
    int part = 0, lib = -1, volume = 100;
};

// The FX track of epsp (after track 16): slot 1 the EPS effect (FX1 + FX2), slot 2 FX3 (an
// effect plugin of epsp.i~ on the FX3 send, sverb~). eps_fxtrk.inc.
struct FxTrk {
    bool on = false;                     // the FX track is shown (instead of track sel)
    int slot = 0;                        // 0 EPS, 1 FX3
    int page = 0;                        // EDIT: the page of the slot shown
    int b1 = 0, b2 = 0, prog = 0;        // EPS: bus 1 function, bus 2 function, program (indices)
    int pendingLoad = -1;                // the program to load (g_fxFileList), after the turning stops
    bool follow = false;                 // INST FX FOLLOW: an instrument's own effect plays (FX=INST)
    int lvl1 = 127, lvl2 = 127;          // FX1 / FX2 into the effect
    double cmdArm = -1e9;
    int cmd = 0;                         // EDIT CMD: the command chosen (encoder 1)
    std::string last;                    // FX2 / FX3: the parameter turned last (its value shown)
    bool said = false;                   // FX2 / FX3: the effect has said that value (shown)
    bool refreshPending = false;         // the effect's values came back: the encoders soon (fxtclock)
    // FX2, FX3 (p = 0, 1)
    int fx[2] = {0, 0};                  // index into kFx3Defs + 1, 0 none
    int fxPreset[2] = {0, 0};
    int fxLvl[2] = {100, 100};
    bool fxByp[2] = {false, false};
    int fxVal[2][24] = {};               // the encoders' places 0-127 (the effect gets lo..hi)
};

struct t_eps {
    t_object obj;
    t_float velocity;
    t_eps_proxy proxy;
    t_outlet* info;
    t_clock* poll;
    t_clock* sxclock;                    // SysEx with a real EPS: steps and timeouts
    eps::SysexLink* sysex;
    int epsch;                           // the EPS's MIDI base channel (1-16)
    int sxpct;                           // last progress reported
    eps::Sampler* sampler;               // the playing instrument (null = none yet)
    Loader* loader;
    Midi* midi;
    int value[kCtlCount];                // the controls
    int shown[kCtlCount];                // what outlet 3 said last
    float sr;
    int channel, txchannel, thru;
    ModSlot mod[kModSlots];              // the MOD matrix (CV inputs)
    t_sample* cvin[kCvIns];              // inlets 21-28
    float cvS[kCvIns];                   // smoothed 0..1
    bool modWas[kParts];                 // an EPS track had modulation last block (to give it back)
    int modTxWant[kParts][3], modTxSent[kParts][3];
    t_clock* modclock;
    bool modView;                        // the MOD view on the Launchkey (PLAY pad 5)
    bool modDirty;                       // the routes of the audio-rate plugins: to be sent again
    int modSentSel;                      // the selected track they were sent for (SEL)
    int modSlot;                         // its slot shown
    int local;                           // local 0 ("local off"): the keys (inlet 3) play nothing, notes come
                                         // only from the sequencer (midiin); pads and encoders work as ever
    int midilog;                         // midilog 1: every MIDI message in, and to a plugin, to the Pd window
                                         // midilog 2: only what does not add up, and every 10 s a summary
    struct MidiCheck* mchk;
    t_clock* mchkclock;
    RawMidiIn* rmi;                      // midiin: a port read by eps~ itself (nullptr: none)
    t_clock* rmiclock;
    double rmiLatMax;                    // midilog 2: the longest time from the port to eps~ (ms)
    int source, index;
    std::string* bfile;                  // the folder shown: library file ("" = top level)
    std::string* bdir;                   // and directory in it (slot numbers)
    int bsel;                            // the selected item in the folder
    bool startTop;                       // the browser stays at the top until a pad navigates
    LibEntry* entry;                     // what plays (or loads)
    std::string* name;
    float wheel, bend;
    float ctl[3];                        // pressure, pedal, xctrl
    bool sustain;
    bool pending;                        // a request waits for the loader to be free
    LibEntry* pending_entry;
    eps::Editor* editor;                 // selection and edits of the editor
    Recorder* rec;
    t_clock* recclock;                   // level display while sampling
    // the wavesample commands: what runs, and the instrument before (KEEP=OLD NEW)
    struct Wave {
        int cmd = 1;                     // eps::WaveCmd
        eps::WaveArgs args;
        eps::Sampler* other = nullptr;   // the one not playing: old while NEW plays, or new
        bool showingOld = false;
        // RESAMPLE WITH EFFECT, while it plays and records: phase 1 the key held, 2 the tail
        struct Rs {
            int phase = 0;               // 0 idle
            int key = 60, root = 60, layer = 0, src = 0, target = 0, rateIndex = 0;
            double heldMs = 0, totalMs = 0;
            int input = 1, thresh = 0, pre = 15, dest = 0;   // the recorder's settings before
        } rs;
    }* wave;
    t_clock* rsclock;                    // RESAMPLE WITH EFFECT: key up, then the end
    AutoS* autos;                        // AUTO SAMPLE
    t_clock* asclock;
    int jobkind;                         // what the loader's job is: 1 recording, 2 wave command, 3 AUTO SAMPLE
    lkg_pd_t* gfx;                       // Launchkey pictures: 1 envelope, 2 filter, 3 LFO
    int touchedOffset;                   // the envelope picture: 1 att / dec / rel, 2 fatt ... turned
    // the Launchkey surface (eps_lk.inc)
    eps::Surface* lk;
    bool lkOn;
    // the Launch Control XL 3 surface (eps_lcx.inc)
    eps::Lcx3* lcx;
    bool lcxOn;
    t_clock* lcxclock;
    int lcxGroup;                        // the command group shown
    std::vector<eps::Lcx3::Bytes> lcxLeds;   // the LED messages sent last
    int padch;                           // channel of the pads
    int fbSent[8];                       // encoder values sent back (-1 = send again)
    int ledSent[16];                     // pad colours sent
    t_clock* lkclock;
    double lkResync;                     // lk 1: the pads and values again then (MIDI out may not run yet)
    int lkResyncN;
    LkScreen* scr;
    LkName* naming;                      // SAVE: NAME? on the Launchkey
    double legendUntil;                  // the pad legend shows until then
    double plugCmdArm;                   // EDIT on a plugin track: CMD pressed once (INIT)
    std::string* plugLast;               // the plugin parameter turned last (its value shown)
    double plugLastT;                    // when it was turned (its encoder keeps its own position meanwhile)
    std::string* bankRef;                // the bank loaded last: "<file>|<path>" (SAVE PERF)
    std::string* libhome;                // eps.i~: <patch folder>/eps (libhome)
    std::string* libarg;                 // eps.i~: argument 3 (libarg)
    eps::Envelope* envbuf;               // env copy / paste (null = nothing copied)
    eps::Envelope* envUndo;              // the envelope before the last TEMPLATE (RESTORE ENV)
    int envUndoWs, envUndoEnv;           // whose it was
    int envTpl;                          // the template chosen (g_envTemplates)
    struct PTab* ptab;                   // pitch table commands (CMD after PITCH, page E23)
    struct Fx {                          // the effect of the instrument (eps_fx)
        eps::FxMachine m;
        int generation = -1;             // of the ROM / OS files it has
        bool told = false;               // "no ROM / OS" said once
        bool on = true;                  // fx 0: dry
        int page = 0;                    // the editor / Launchkey page of 8 parameters
        std::vector<float> ch[8];        // the chip's channels, one block
        double clock = 0, next = 0;      // Pd samples: now, the next ESP frame
        double t0 = 0, t1 = 0;           // the times of the last two ESP outputs
        float prev[6] = {};              // the last input sample
        float o0[2] = {}, o1[2] = {};    // the last two ESP outputs
        // As the EFFECT/Select-Bypass page of the EPS: 0 OFF, 1 INST, 2 BANK, 3.. ROM 1-13.
        int mode = 1, lastMode = 1;
        int lastRom = 3;                 // FX TYPE: the ROM effect chosen last
        std::vector<uint8_t> inst;       // the instrument's effect (empty: none), as edited
        bool instSet = false;            // copied into the instrument: written anew on save
        std::vector<uint8_t> bank;       // the bank effect (effect files load here)
        std::string bankName;
        bool picking = false;            // fxsel: browsing the effect files, fxload loads
        int pick = 0;
        FxWork* work = nullptr;          // fxthread 1: the effect on its own core
        // idle (fxidle 1, default): the chip sleeps when its input has been silent longer than
        // its delay memory holds and its output has stood still for half a second
        bool idleOn = true, asleep = false;
        double quietIn = 0, quietOut = 0;    // Pd samples
        int16_t lastL = 0, lastR = 0;        // the last ESP output
        bool compileOn = true;               // fxcompile: the ESP program as native code
        bool compileTold = false;            // a failed compile said once
    }* fx;
    t_clock* fxclock;                    // the effect's real-time routine, 77 Hz
    Part* parts;                         // the instrument locations 1-8
    int sel;                             // the selected one (0-7)
    std::vector<float>* tmp;             // the other locations' audio, one block (12 channels: 8 of a
                                         // track, the effect's output, 10 / 11 the sends 3)
    t_sample* aux[2 * kAuxPairs];        // the AUX outlets (DAC 3-4 ...), this block
    t_sample* fxo[4];                    // the FX2 / FX3 outlets (L R L R), this block
    FxTrk* fxt;                          // the FX track (epsp)
    t_clock* fxtclock;                   // the FX track: load the program chosen when the turning stops
    t_sample* pin[2 * 8];                // the plugin inlets (tracks 9-16, L R), this block
    std::vector<float>* pbuf;            // their copies (Pd may give an outlet the same memory)
    std::vector<BankJob>* bankq;         // a bank loading: the locations still to load
    int bankFirst;                       // then select this one (-1: no bank loading)
    eps::Bank* bank;                     // the bank loaded last (its header is kept on saving)
    int bankDevice;                      // the device written into a bank (-1: as loaded / guessed)
};

void fxt_perf_save(t_eps* x, FILE* f);
void fxt_perf_load(t_eps* x, const std::vector<std::string>& lines);
void fxt_tick(t_eps* x);

void out_value(t_eps* x, const char* key, t_float v) {
    t_atom a;
    SETFLOAT(&a, v);
    outlet_anything(x->info, gensym(key), 1, &a);
}

void out_slot(t_eps* x, const char* key, int index, const std::string& name) {
    t_atom a[2];
    SETFLOAT(&a[0], index);
    SETSYMBOL(&a[1], gensym(name.empty() ? "-" : name.c_str()));
    outlet_anything(x->info, gensym(key), 2, a);
}

// The text line for a display (the Launchkey text popup, the editor).
void out_display_text(t_eps* x, const std::string& title, const std::string& value) {
    t_atom a[2];
    SETSYMBOL(&a[0], gensym(title.c_str()));
    SETSYMBOL(&a[1], gensym(value.empty() ? "-" : value.c_str()));
    outlet_anything(x->info, gensym("display"), 2, a);
}

bool lk_text(t_eps* x, const std::string& title, const std::string& value);
bool lk_shown(t_eps* x, const char* name, const std::string& label, const std::string& value, int pic);
void lk_draw(t_eps* x, lkg_t* g, int kind);
void lk_refresh(t_eps* x, bool force);
void rmi_open(t_eps* x, const std::string& spec);
void rmi_close(t_eps* x);
void eps_command(t_eps* x, t_symbol* s, int argc, t_atom* argv);
int mod_track(const t_eps* x, const ModSlot& m);
int mod_targets(const t_eps* x, int k, const char* const** names);
std::string mod_text(const t_eps* x, int i);
void mod_show(t_eps* x, const char* field = nullptr);
void lk_show_home(t_eps* x);
void lk_meter(t_eps* x, float db);

// A text for the display: drawn by the Launchkey surface when it is on, else the text line.
void out_display(t_eps* x, const std::string& title, const std::string& value) {
    if (!lk_text(x, title, value)) out_display_text(x, title, value);
}

void out_info(t_eps* x, int i) {
    const Control& c = kControls[i];
    x->shown[i] = x->value[i];
    const std::string t = value_text(c, x->value[i]);   // one word, no spaces
    t_atom a[3];
    SETSYMBOL(&a[0], gensym(c.name));
    SETFLOAT(&a[1], to127(c, x->value[i]));
    SETSYMBOL(&a[2], gensym(t.c_str()));
    outlet_anything(x->info, gensym("info"), 3, a);
}

// ---- Launchkey pictures (common/gfx, custom firmware branch display-gfx) ---------
// 1 the envelope selected in the editor (att / dec / rel: the amp envelope with them),
// 2 the filters of the selected wavesample, 3 its LFO. "lkgfx 0" = the text line.

int gfx_kind(const char* n) {
    if (!std::strncmp(n, "e_", 2) || !std::strcmp(n, "att") || !std::strcmp(n, "dec") || !std::strcmp(n, "rel") ||
        !std::strcmp(n, "fatt") || !std::strcmp(n, "fdec") || !std::strcmp(n, "frel")) return 1;
    if (!std::strcmp(n, "w_fmode") || !std::strcmp(n, "w_cut1") || !std::strcmp(n, "w_cut2") ||
        !std::strcmp(n, "cut") || !std::strcmp(n, "cut2")) return 2;
    if (!std::strcmp(n, "w_lwave") || !std::strcmp(n, "w_lspeed") || !std::strcmp(n, "w_ldepth") ||
        !std::strcmp(n, "w_ldelay") || !std::strcmp(n, "w_lmode")) return 3;
    return 0;
}

void gfx_draw(void* owner, lkg_t* g, int kind) {
    t_eps* x = static_cast<t_eps*>(owner);
    if (kind >= 10) { lk_draw(x, g, kind); return; }
    if (!x->sampler) return;
    const eps::Instrument& in = x->sampler->instrument();
    auto it = in.waveSamples.find(x->editor->ws);
    if (it == in.waveSamples.end()) return;
    const eps::WaveSample& w = it->second;
    if (kind == 1) {
        // L0 -T1- L1 -T2- L2 -T3- L3 -T4- L4 (sustain) -T5- L5 -T6- 0; hard levels; times 0..99
        // grow steeply (width 2 + 40 x^1.7); att / dec / rel only on the amp envelope
        // touchedOffset: 1 the amp envelope with att / dec / rel, 2 the filter envelope with
        // fatt / fdec / frel
        const int env = x->touchedOffset == 1 ? 2 : (x->touchedOffset == 2 ? 1 : x->editor->env);
        const eps::Envelope& e = env == 2 ? w.ampEnv : (env == 0 ? w.pitchEnv : w.filterEnv);
        int t[7];
        for (int i = 1; i <= 6; ++i) t[i] = e.time[i];
        if (env >= 1) {
            const bool amp = env == 2;
            t[1] = std::clamp(t[1] + x->value[amp ? kC_att : kC_fatt], 0, 99);
            for (int i = 2; i <= 4; ++i) t[i] = std::clamp(t[i] + x->value[amp ? kC_dec : kC_fdec], 0, 99);
            for (int i = 5; i <= 6; ++i) t[i] = std::clamp(t[i] + x->value[amp ? kC_rel : kC_frel], 0, 99);
        }
        auto wd = [](int v) { return 2.0f + 40.0f * std::pow(v / 99.0f, 1.7f); };
        const float lvl[6] = {e.hardLevel[1] / 127.f, e.hardLevel[2] / 127.f, e.hardLevel[3] / 127.f,
                              e.hardLevel[4] / 127.f, std::max(0, e.level5) / 127.f, 0.f};
        const float ws[6] = {wd(t[1]), wd(t[2]), wd(t[3]), wd(t[4]), wd(t[5]), wd(t[6])};
        lkg_env(g, 6, e.hardLevel[0] / 127.f, lvl, ws, e.mode == 1 ? -1 : 3, 16.0f, nullptr);
    } else if (kind == 2) {
        // F1: 2 or 3 low-pass poles at cutoff 1, F2: 2 or 1 poles, low or high pass, at
        // cutoff 2 (filter mode); cutoff 0..150 along the axis (from ~132 open); no resonance
        // LP RES: 4 poles at cutoff 1 and a resonance peak, filter 2 open
        const bool ladder = w.filterMode == 4 ||
                            (x->sampler && x->sampler->engine() == eps::Sampler::kEngineMirage);
        const int mode = w.filterMode & 3;
        const int n1 = ladder ? 4 : (mode & 1) ? 3 : 2, n2 = ladder ? 0 : (mode & 1) ? 1 : 2;
        const bool hp = !ladder && (mode & 2) == 0;
        const float q = ladder ? std::clamp(w.resonance + (x->sampler ? x->sampler->resonance() : 0), 0, 127) / 127.f : 0.f;
        const float f1 = std::clamp(w.filterCutoff[0] + x->value[kC_cut], 0, 150) / 140.f;
        const float f2 = std::clamp(w.filterCutoff[1] + x->value[kC_cut2], 0, 150) / 140.f;
        float v[LKG_W];
        for (int i = 0; i < LKG_W; ++i) {
            const float t = static_cast<float>(i) / (LKG_W - 1);
            const float r1 = std::pow(1000.f, t - f1), r2 = std::pow(1000.f, t - f2);
            float m = 1.f / std::sqrt(1.f + std::pow(r1, 2.f * n1));
            const float d2 = std::sqrt(1.f + std::pow(r2, 2.f * n2));
            m *= hp ? std::pow(r2, static_cast<float>(n2)) / d2 : 1.f / d2;
            if (ladder) m *= 1.f + 6.f * q * q * std::exp(-30.f * (t - f1) * (t - f1));   // the peak
            v[i] = std::clamp(20.f * std::log10(std::max(m, 1e-6f)), -48.f, 6.f);
        }
        lkg_plot(g, v, LKG_W, -48.f, 6.f);
        lkg_hdots(g, 0, LKG_W - 1, static_cast<int>(lroundf(lkg_ly(48.f / 54.f))), 4);
    } else if (kind == 3) {
        // the LFO over time: speed sets the cycles shown, delay fades it in, depth the size;
        // +tri / +sine stay above the line
        const int wave = std::clamp(w.lfoWaveform, 0, 6);
        const float cycles = 1.f + w.lfoSpeed / 14.f, fade = 0.6f * w.lfoDelay / 99.f;
        const float depth = 0.15f + 0.85f * w.lfoDepth / 127.f;
        float v[LKG_W];
        for (int i = 0; i < LKG_W; ++i) {
            const float t = static_cast<float>(i) / (LKG_W - 1);
            const float ph = std::fmod(t * cycles, 1.f);
            const float tri = ph < 0.5f ? 4.f * ph - 1.f : 3.f - 4.f * ph;
            const float sine = std::sin(2.f * static_cast<float>(M_PI) * ph);
            float s = 0.f;
            switch (wave) {
                case 0: s = tri; break;
                case 1: s = 0.5f * (tri + sine); break;
                case 2: s = sine; break;
                case 3: s = 0.5f * (tri + 1.f); break;
                case 4: s = 0.5f * (sine + 1.f); break;
                case 5: s = 1.f - 2.f * ph; break;
                default: s = ph < 0.5f ? 1.f : -1.f; break;
            }
            const float env = fade > 0.f ? std::clamp(t / fade, 0.f, 1.f) : 1.f;
            v[i] = s * env * depth;
        }
        lkg_plot(g, v, LKG_W, -1.f, 1.f);
        lkg_hdots(g, 0, LKG_W - 1, static_cast<int>(lroundf(lkg_ly(0.5f))), 4);
    }
}

// A change for the display: the picture if it has one, else the text line.
void out_shown(t_eps* x, const char* name, const std::string& label, const std::string& value) {
    const int kind = gfx_kind(name);
    x->touchedOffset = (!std::strcmp(name, "att") || !std::strcmp(name, "dec") || !std::strcmp(name, "rel")) ? 1
                     : (!std::strcmp(name, "fatt") || !std::strcmp(name, "fdec") || !std::strcmp(name, "frel")) ? 2 : 0;
    if (lk_shown(x, name, label, value, kind)) return;
    if (!lkg_pd_show(x->gfx, kind, label.c_str(), value.c_str())) out_display_text(x, label, value);
}

// ---- the instrument editor (eps_edit) -------------------------------------------

void out_einfo(t_eps* x, int id) {
    if (!x->sampler) return;
    eps::Instrument& in = x->sampler->editInstrument();
    const std::string t = x->editor->text(in, id);
    t_atom a[3];
    SETSYMBOL(&a[0], gensym(eps::kEditParams[id].name));
    SETFLOAT(&a[1], x->editor->get127(in, id));
    SETSYMBOL(&a[2], gensym(t.c_str()));
    outlet_anything(x->info, gensym("info"), 3, a);
}

// sel <layer> <wavesample in layer> <env> <layers> <layer name> <wavesample name> <info> <wavesamples in layer>
void out_sel(t_eps* x) {
    if (!x->sampler) return;
    const eps::Instrument& in = x->sampler->instrument();
    const eps::Editor& e = *x->editor;
    const std::string ln = e.layer < int(in.layers.size()) ? spaces_to_underscore(in.layers[size_t(e.layer)].name) : "-";
    auto it = in.waveSamples.find(e.ws);
    const std::string wn = it != in.waveSamples.end() ? spaces_to_underscore(it->second.name) : "-";
    const std::string info = e.selectionInfo(in);
    t_atom a[8];
    SETFLOAT(&a[0], e.layer + 1);
    SETFLOAT(&a[1], e.wsPosition(in));
    SETFLOAT(&a[2], e.env + 1);
    SETFLOAT(&a[3], static_cast<t_float>(in.layers.size()));
    SETSYMBOL(&a[4], gensym(ln.empty() ? "-" : ln.c_str()));
    SETSYMBOL(&a[5], gensym(wn.empty() ? "-" : wn.c_str()));
    SETSYMBOL(&a[6], gensym(info.c_str()));
    SETFLOAT(&a[7], static_cast<t_float>(e.layerWaveSamples(in).size()));
    outlet_anything(x->info, gensym("sel"), 8, a);
    t_atom f[2];
    SETFLOAT(&f[0], e.follow);
    SETFLOAT(&f[1], e.zeroCross);
    outlet_anything(x->info, gensym("editmode"), 2, f);
}

// All parameters of the given scopes ("ilmwepf" = everything).
void out_edump(t_eps* x, const char* scopes) {
    if (!x->sampler) return;
    for (int i = 0; i < eps::kEditParamCount; ++i)
        if (std::strchr(scopes, eps::kEditParams[i].scope)) out_einfo(x, i);
}

// The controls -> the sampler.
void apply_values(eps::Sampler* s, const int* v, float wheel, const float* ctl, float bend, bool sustain);

// the values with the sequencer's CCs over them (Part::ov)
const int* eff_values(const Part& P, const int* v, int* tmp) {
    bool any = false;
    for (int i = 0; i < kCtlCount; ++i) any = any || P.ov[i] >= 0;
    if (!any) return v;
    for (int i = 0; i < kCtlCount; ++i) tmp[i] = P.ov[i] >= 0 ? P.ov[i] : v[i];
    return tmp;
}

void apply(t_eps* x) {
    int tmp[kCtlCount];
    apply_values(x->sampler, eff_values(x->parts[x->sel], x->value, tmp), x->wheel, x->ctl, x->bend, x->sustain);
}

// A location's sampler (the selected one's or one of the others).
eps::Sampler* part_sampler(t_eps* x, int k) { return k == x->sel ? x->sampler : x->parts[k].sampler; }

void apply_part(t_eps* x, int k) {
    if (k == x->sel) { apply(x); return; }
    const Part& p = x->parts[k];
    int tmp[kCtlCount];
    apply_values(p.sampler, eff_values(p, p.value, tmp), p.wheel, p.ctl, p.bend, p.sustain);
}

void apply_values(eps::Sampler* s, const int* v, float wheel, const float* ctl, float bend, bool sustain) {
    if (!s) return;
    eps::Sampler::Offsets o;
    o.cutoff = v[kC_cut];
    o.cutoff2 = v[kC_cut2];
    o.attack = v[kC_att];
    o.release = v[kC_rel];
    o.decay = v[kC_dec];
    o.fAttack = v[kC_fatt];
    o.fDecay = v[kC_fdec];
    o.fRelease = v[kC_frel];
    o.filterEnv = v[kC_fenv];
    o.wave = v[kC_wave];
    o.transpose = v[kC_transpose];
    o.tune = v[kC_tune];
    s->setOffsets(o);
    s->setVibrato(v[kC_vib] / 127.f, 0.1f * std::pow(120.f, v[kC_vibrate] / 127.f));
    s->setBendRange(v[kC_bend]);
    s->setVolume(v[kC_volume] / 100.f);
    if (s->voices() != v[kC_voices]) s->setVoices(v[kC_voices]);
    s->setPatch(v[kC_patch]);
    s->setModWheel(wheel);
    s->setPressure(ctl[0]);
    s->setPedal(ctl[1]);
    s->setXctrl(ctl[2]);
    s->setBend(bend);
    s->setSustain(sustain);
}

void report(t_eps* x) {
    for (int i = 0; i < kCtlCount; ++i)
        if (x->value[i] != x->shown[i]) out_info(x, i);
}

void out_source(t_eps* x) {
    const std::string& nm = *x->name;
    if (x->source == kLibrary) {
        out_display(x, "Preset " + std::to_string(x->index), nm);
        out_slot(x, "preset", x->index, nm);
    } else if (x->source == kOpen) {
        out_display(x, "File", nm);
    } else if (x->source == kSampled) {
        out_display(x, "Sampled", nm);
    } else if (x->source == kInit) {
        out_display(x, "Init", nm);
        outlet_anything(x->info, gensym("init"), 0, nullptr);
    }
    t_atom a;
    SETSYMBOL(&a, gensym(nm.empty() ? "-" : nm.c_str()));
    outlet_anything(x->info, gensym("name"), 1, &a);
}

void eps_poll(t_eps* x);
void follow_entry(t_eps* x);

// Ask the loader for an instrument; if it is busy, the newest request waits.
void wave_settle(t_eps* x);

void request(t_eps* x, const LibEntry& e) {
    wave_settle(x);
    Loader& L = *x->loader;
    *x->entry = e;
    if (L.state.load() != 0) {
        *x->pending_entry = e;
        x->pending = true;
        clock_delay(x->poll, 5);
        return;
    }
    {
        std::lock_guard<std::mutex> g(L.m);
        L.path = join(g_lib_dir.empty() ? g_ext_dir : g_lib_dir, e.file);
        L.index = e.index;
        L.sr = x->sr;
        L.voices = x->value[kC_voices];
    }
    L.state.store(1);
    out_display(x, "Loading", e.name);
    clock_delay(x->poll, 5);
}

// ---- the effect of the instrument --------------------------------------------------------

// The effect block of the instrument file (its offset at byte 644, its length in its first word).
bool fx_block(const eps::Instrument& in, std::vector<uint8_t>& out) {
    out.clear();
    const size_t size = in.image.size() * 2;
    if (size < 648) return false;
    auto byte = [&](size_t i) { return uint8_t(uint16_t(in.image[i / 2]) >> ((i & 1) ? 0 : 8)); };
    const uint32_t off = uint32_t(byte(647) >> 4 & 15) << 20 | uint32_t(byte(644)) << 12 |
                         uint32_t(byte(646)) << 4 | (byte(647) & 15);
    if (off < 648 || off + 8 > size) return false;
    const uint32_t len = (uint32_t(byte(off + 2) << 8 | byte(off + 3)) >> 4) << 12 | (uint32_t(byte(off) << 8 | byte(off + 1)) >> 4);
    if (len < 0x100 || off + len > size) return false;
    out.resize(len);
    for (uint32_t i = 0; i < len; ++i) out[i] = byte(off + i);
    return true;
}

void fx_info(t_eps* x) {
    t_atom a[3];
    const eps::FxMachine& m = x->fx->m;
    SETSYMBOL(&a[0], gensym(m.loaded() ? spaces_to_underscore(m.name()).c_str() : "-"));
    SETFLOAT(&a[1], m.loaded() ? static_cast<t_float>(m.rate()) : 0);
    SETFLOAT(&a[2], m.loaded() ? static_cast<t_float>(m.params().size()) : 0);
    outlet_anything(x->info, gensym("effect"), 3, a);
}

// The parameters on pages of 8, the variation first (as on the EPS): k-th of a page -> index.
// The effect's parameters in pages of eight (eps_fxpages.h: MIX first, then by part, MOD
// last): eight entries per page, -1 = an empty cell.
std::vector<eps::FxPage> fx_pages(const eps::FxMachine& m) {
    std::vector<std::string> names;
    std::vector<bool> var;
    for (const auto& p : m.params()) { names.push_back(p.name); var.push_back(p.variation); }
    return eps::fxPages(names, var);
}
std::vector<int> fx_cells(const eps::FxMachine& m) {
    std::vector<int> v;
    for (const eps::FxPage& p : fx_pages(m))
        for (int c : p.cell) v.push_back(c);
    return v;
}
std::string fx_page_title(const eps::FxMachine& m, int page) {
    const std::vector<eps::FxPage> p = fx_pages(m);
    return page >= 0 && page < int(p.size()) ? p[size_t(page)].title : std::string();
}

// The effect modes: 0 OFF, 1 INST, 2 BANK, 3.. ROM 1-13.
int fx_mode_count() { return 3 + int(g_fxRomList.size()); }
std::string fx_mode_text(int mode) {
    if (mode <= 0) return "OFF";
    if (mode == 1) return "INST";
    if (mode == 2) return "BANK";
    return "ROM " + std::to_string(mode - 2);
}
std::string fx_block_name(const std::vector<uint8_t>& b) {
    if (b.size() < 0x48) return "";
    std::string n(reinterpret_cast<const char*>(b.data()) + 0x3c, 12);
    while (!n.empty() && (n.back() == ' ' || n.back() == 0)) n.pop_back();
    while (!n.empty() && n.front() == ' ') n.erase(0, 1);
    return n;
}
// What the mode plays, by name (ROM: as the manual names them)
std::string fx_mode_name(t_eps* x, int mode) {
    const t_eps::Fx& F = *x->fx;
    if (mode <= 0) return "DRY";
    if (mode == 1) return F.inst.empty() ? "NO EFFECT" : fx_block_name(F.inst);
    if (mode == 2) return F.bank.empty() ? "NO EFFECT" : (F.bankName.empty() ? fx_block_name(F.bank) : F.bankName);
    const size_t k = size_t(mode - 3);
    return k < g_fxRomList.size() ? g_fxRomList[k].name : "-";
}
int fx_variation(const eps::FxMachine& m) {
    for (size_t i = 0; i < m.params().size(); ++i)
        if (m.params()[i].variation) return int(i);
    return -1;
}
std::string fx_value_text(const eps::FxMachine::Param& p) {
    if (!p.items.empty()) return p.items[size_t(std::clamp(p.value, 0, int(p.items.size()) - 1))];
    return std::to_string(p.value);
}
int fx_to127(const eps::FxMachine::Param& p) {
    return p.hi > p.lo ? int(std::lround(127.0 * (p.value - p.lo) / (p.hi - p.lo))) : 0;
}
int fx_from127(const eps::FxMachine::Param& p, int v) {
    return p.lo + int(std::lround(double(std::clamp(v, 0, 127)) * (p.hi - p.lo) / 127.0));
}

// fxpage <effect> <page>/<pages> <variation> <on>, then fxcell k <name> <0-127> <value> (k 0..7)
void fx_page_out(t_eps* x) {
    t_eps::Fx& F = *x->fx;
    {   // fxmode <OFF|INST|BANK|ROM_n> <name>
        t_atom m[2];
        SETSYMBOL(&m[0], gensym(spaces_to_underscore(fx_mode_text(F.mode)).c_str()));
        SETSYMBOL(&m[1], gensym(spaces_to_underscore(fx_mode_name(x, F.mode)).c_str()));
        outlet_anything(x->info, gensym("fxmode"), 2, m);
    }
    const std::vector<int> cells = fx_cells(F.m);
    const int pages = std::max(1, int((cells.size() + 7) / 8));
    F.page = std::clamp(F.page, 0, pages - 1);
    const int var = fx_variation(F.m);
    t_atom a[4];
    SETSYMBOL(&a[0], gensym(F.m.loaded() ? spaces_to_underscore(F.m.name()).c_str() : "-"));
    SETSYMBOL(&a[1], gensym((std::to_string(F.page + 1) + "/" + std::to_string(pages)).c_str()));
    SETSYMBOL(&a[2], gensym(var >= 0 ? spaces_to_underscore(fx_value_text(F.m.params()[size_t(var)])).c_str() : "-"));
    SETFLOAT(&a[3], F.on ? 1 : 0);
    outlet_anything(x->info, gensym("fxpage"), 4, a);
    for (int k = 0; k < 8; ++k) {
        const size_t c = size_t(F.page * 8 + k);
        t_atom b[4];
        SETFLOAT(&b[0], k);
        if (c < cells.size() && cells[c] >= 0) {
            const auto& p = F.m.params()[size_t(cells[c])];
            SETSYMBOL(&b[1], gensym(spaces_to_underscore(p.name.empty() ? "-" : p.name).c_str()));
            SETFLOAT(&b[2], fx_to127(p));
            SETSYMBOL(&b[3], gensym(spaces_to_underscore(fx_value_text(p)).c_str()));
        } else {
            SETSYMBOL(&b[1], gensym("-"));
            SETFLOAT(&b[2], 0);
            SETSYMBOL(&b[3], gensym("-"));
        }
        outlet_anything(x->info, gensym("fxcell"), 4, b);
    }
}

// The effect block, with the parameters as they are now, back into the instrument (for saving).
void fx_sync(t_eps* x);
void fx_store(t_eps* x, eps::Instrument& in) {
    fx_sync(x);
    const t_eps::Fx& F = *x->fx;
    const std::vector<uint8_t> b = F.mode == 1 && F.m.loaded() ? F.m.block() : F.inst;
    if (F.instSet) {                         // another effect copied in: a new block in the file
        in.effectSet = true;
        in.effect = b;
        return;
    }
    if (b.empty()) return;
    const size_t size = in.image.size() * 2;
    if (size < 648) return;
    auto byte = [&](size_t i) { return uint8_t(uint16_t(in.image[i / 2]) >> ((i & 1) ? 0 : 8)); };
    const uint32_t off = uint32_t(byte(647) >> 4 & 15) << 20 | uint32_t(byte(644)) << 12 |
                         uint32_t(byte(646)) << 4 | (byte(647) & 15);
    if (off < 648 || off + b.size() > size) return;
    for (size_t i = 0; i < b.size(); ++i) {
        uint16_t w = uint16_t(in.image[(off + i) / 2]);
        if ((off + i) & 1) w = uint16_t((w & 0xff00) | b[i]);
        else w = uint16_t((w & 0x00ff) | b[i] << 8);
        in.image[(off + i) / 2] = int16_t(w);
    }
}

void fx_reset_audio(t_eps::Fx& F) {
    F.quietIn = F.quietOut = 0;
    F.asleep = false;
    F.clock = F.next = F.t0 = F.t1 = 0;
    std::fill(F.prev, F.prev + 6, 0.f);
    F.o0[0] = F.o0[1] = F.o1[0] = F.o1[1] = 0;
}

// The ESP for one block: six inputs (FX1 L R, FX2 L R, DRY L R) at Pd's rate, resampled to the
// ESP's rate and back (its output one ESP frame late, between the last two outputs) -> el, er.
// A Waveboy +X effect with its parameter BUS 1 on EXTERNAL MIC IN / LINE IN: on the EPS-16 PLUS
// its driver switches bus 1 (FX1) to the audio input; here bus 1 then takes the sends 3 only.
bool fx_x_external(const t_eps::Fx& F) {
    if (!F.m.loaded()) return false;
    for (const auto& p : F.m.params())
        if (p.name == "BUS 1" && p.items.size() >= 3) return p.value == 1 || p.value == 2;
    return false;
}
void fx_esp(t_eps::Fx& F, double sr, const float* const* in, int n, float* el, float* er) {
    // idle: the input of this block silent (below half a 16-bit step: the ESP sees 0)?
    constexpr float kQuiet = 1.0f / 65536.f;
    bool silent = true;
    for (int c = 0; c < 6 && silent; ++c)
        for (int i = 0; i < n; ++i) if (std::fabs(in[c][i]) >= kQuiet) { silent = false; break; }
    if (!silent || !F.idleOn) { F.quietIn = 0; F.asleep = false; }
    else F.quietIn += n;
    if (F.asleep) {                              // the output stays where it was (a reverb leaves a
        std::fill(el, el + n, F.o1[0]);          // few steps of DC): no step when it sleeps or wakes
        std::fill(er, er + n, F.o1[1]);
        return;
    }
    bool outQuiet = true;
    const double step = sr / F.m.rate();         // Pd samples per ESP frame
    auto pcm = [](float v) { v *= 32768.f; return int16_t(v > 32767.f ? 32767 : (v < -32768.f ? -32768 : std::lrint(v))); };
    for (int i = 0; i < n; ++i) {
        float cur[6];
        for (int k = 0; k < 6; ++k) cur[k] = in[k][i];
        while (F.next <= F.clock + 1.0) {        // the ESP frames between the last sample and this one
            const float f = float(F.next - F.clock);
            int16_t s6[6];
            for (int k = 0; k < 6; ++k) s6[k] = pcm(F.prev[k] + (cur[k] - F.prev[k]) * f);
            int16_t ol, orr;
            F.m.frame(s6, ol, orr);
            // still: unchanged, or within 8 steps of zero (-72 dB; a chorus keeps the last
            // steps of a reverb moving)
            if ((ol != F.lastL || orr != F.lastR) && (std::abs(ol) > 8 || std::abs(orr) > 8)) outQuiet = false;
            F.lastL = ol;
            F.lastR = orr;
            F.o0[0] = F.o1[0]; F.o0[1] = F.o1[1];
            F.o1[0] = ol / 32768.f; F.o1[1] = orr / 32768.f;
            F.t0 = F.t1;
            F.t1 = F.next;
            F.next += step;
        }
        std::copy(cur, cur + 6, F.prev);
        F.clock += 1.0;
        const double span = F.t1 - F.t0;
        float g = span > 0 ? float((F.clock - 1.0 - F.t0) / span) : 1.f;
        g = g < 0.f ? 0.f : (g > 1.f ? 1.f : g);
        el[i] = F.o0[0] + (F.o1[0] - F.o0[0]) * g;
        er[i] = F.o0[1] + (F.o1[1] - F.o0[1]) * g;
    }
    if (F.clock > 1e9) { F.clock -= 1e9; F.next -= 1e9; F.t0 -= 1e9; F.t1 -= 1e9; }
    // sleep when nothing can come out any more (an effect that sounds on its own never has a
    // output that moves, so it never sleeps)
    F.quietOut = outQuiet ? F.quietOut + n : 0;
    if (F.idleOn && F.quietIn > 0) {
        const double memory = double(F.m.esp().delayWords()) / F.m.rate() + 0.5;
        if (F.quietIn >= memory * sr && F.quietOut >= 0.5 * sr) F.asleep = true;
    }
}

// Wait for a block the effect's core is doing (before anything changes the machine): only after
// a block it was late with, at most 50 ms (then it goes on: the worker cannot run at all).
void fx_sync(t_eps* x) {
    FxWork* W = x->fx->work;
    if (!W || W->state.load(std::memory_order_acquire) != 1) return;
    const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(50);
    while (W->state.load(std::memory_order_acquire) == 1 && std::chrono::steady_clock::now() < until) {}
}

void fx_worker_loop(t_eps::Fx* F) {
#ifndef _WIN32
    sched_param sp{};
    sp.sched_priority = 50;
    pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);   // if allowed; else a normal thread
#endif
    FxWork& W = *F->work;
    int avoided = -1;
    while (!W.quit.load(std::memory_order_acquire)) {
#ifdef __linux__
        const int ac = W.audioCpu.load(std::memory_order_relaxed);
        if (ac >= 0 && ac != avoided) {          // every core but the audio thread's
            avoided = ac;
            cpu_set_t set;
            CPU_ZERO(&set);
            const int cores = int(std::thread::hardware_concurrency());
            for (int c = 0; c < cores; ++c)
                if (c != ac) CPU_SET(c, &set);
            if (cores > 1) pthread_setaffinity_np(pthread_self(), sizeof set, &set);
        }
#endif
        if (W.state.load(std::memory_order_acquire) == 1) {
            const float* in[6] = {W.in[0].data(), W.in[1].data(), W.in[2].data(), W.in[3].data(), W.in[4].data(), W.in[5].data()};
            fx_esp(*F, W.sr, in, W.n, W.out[0].data(), W.out[1].data());
            W.state.store(2, std::memory_order_release);
            continue;
        }
#ifndef _WIN32
        timespec ts{0, 100000};                  // 0.1 ms: a block of 64 at 44.1 kHz is 1.45 ms
        nanosleep(&ts, nullptr);
#else
        std::this_thread::sleep_for(std::chrono::microseconds(100));
#endif
    }
}

void fx_thread(t_eps* x, bool on) {
    t_eps::Fx& F = *x->fx;
    if (on && !F.work) {
        F.work = new FxWork();
        for (auto& c : F.work->in) c.assign(4096, 0.f);           // blocks up to 4096 (dsp sizes them anew)
        for (auto& c : F.work->out) c.assign(4096, 0.f);
        F.work->th = std::thread(fx_worker_loop, &F);
    } else if (!on && F.work) {
        fx_sync(x);
        F.work->quit.store(true, std::memory_order_release);
        if (F.work->th.joinable()) F.work->th.join();
        delete F.work;
        F.work = nullptr;
    }
}

// The ROM and OS into the machine when they were read again; false (said once) without them.
bool fx_system(t_eps* x) {
    fx_sync(x);
    t_eps::Fx& F = *x->fx;
    if (F.generation != g_fxGeneration) {
        F.generation = g_fxGeneration;
        std::string err;
        if (!g_fxRom.empty() || !g_fxOs.empty()) {
            if (!F.m.setSystem(g_fxRom, g_fxOs, err)) pd_error(x, "eps~: effects: %s", err.c_str());
        }
    }
    if (!F.m.hasSystem()) {
        if (!F.told) post("eps~: the effects need the ROM dumps of your EPS-16 PLUS (U27 / U28: *.u27, "
                          "*.u28) and its OS 1.30 file (%s or the OS EFE) in the library %s", kFxOsName, g_lib_dir.c_str());
        F.told = true;
        return false;
    }
    return true;
}

int fx_file_count() { return int(g_fxFileList.size()); }

// The block of effect file k (0 .. count-1), as the file has it (its length in the first word).
bool fx_file_block(int k, std::vector<uint8_t>& out, std::string& err) {
    out.clear();
    if (k < 0 || k >= fx_file_count()) { err = "no such effect file"; return false; }
    const FxSource& f = g_fxFileList[size_t(k)];
    std::vector<uint8_t> d;
    if (f.kind == 'R') {                         // a ROM effect: its block as in the ROM
        if (f.offset + f.size > g_fxRom.size()) { err = "not in the ROM"; return false; }
        out.assign(g_fxRom.begin() + f.offset, g_fxRom.begin() + f.offset + f.size);
        return true;
    }
    if (f.kind == 'F') {
        d = read_whole(f.file);
        if (d.size() < 512 + 0x100) { err = "cannot read " + f.file; return false; }
        d.erase(d.begin(), d.begin() + 512);
    } else {
        eps::Disk disk;
        if (!disk.open(join(g_lib_dir, f.file), err)) return false;
        const eps::DirEntry* de = nullptr;
        for (const eps::DirEntry& e : disk.files()) if (e.path == f.path && e.type == 24) de = &e;
        if (!de) { err = "not found in " + f.file; return false; }
        if (!disk.readFile(*de, d, err)) return false;
    }
    if (d.size() < 0x100) { err = "too short"; return false; }
    const uint32_t len = (uint32_t(d[2] << 8 | d[3]) >> 4) << 12 | (uint32_t(d[0] << 8 | d[1]) >> 4);
    if (len >= 0x100 && len <= d.size()) d.resize((len + 1) & ~1u);
    out = std::move(d);
    return true;
}

std::string fx_file_name(int k) {
    return k >= 0 && k < fx_file_count() ? g_fxFileList[size_t(k)].name : "-";
}

// The effect files by folder (the list is sorted by folder): the folders, and where one starts.
std::vector<std::string> fx_folders() {
    std::vector<std::string> v;
    for (const FxSource& f : g_fxFileList)
        if (v.empty() || v.back() != f.folder) v.push_back(f.folder);
    return v;
}
int fx_folder_of(int k) {
    const std::vector<std::string> v = fx_folders();
    if (k < 0 || k >= fx_file_count()) return 0;
    for (size_t i = 0; i < v.size(); ++i) if (v[i] == g_fxFileList[size_t(k)].folder) return int(i);
    return 0;
}
// file k's place in its folder: first file of the folder, count
void fx_folder_span(int k, int& first, int& count) {
    first = 0; count = 0;
    if (k < 0 || k >= fx_file_count()) return;
    const std::string& f = g_fxFileList[size_t(k)].folder;
    first = k;
    while (first > 0 && g_fxFileList[size_t(first - 1)].folder == f) --first;
    int e = k;
    while (e + 1 < fx_file_count() && g_fxFileList[size_t(e + 1)].folder == f) ++e;
    count = e - first + 1;
}
std::string fx_folder_text(const std::string& f) { return f.empty() ? "OTHER" : f; }

// What plays goes back to its place: the instrument's or the bank effect, as edited.
void fx_park(t_eps* x) {
    fx_sync(x);
    t_eps::Fx& F = *x->fx;
    if (!F.m.loaded()) return;
    if (F.mode == 1) F.inst = F.m.block();
    else if (F.mode == 2) F.bank = F.m.block();
}

// The effect of the mode into the ESP (a ROM effect with its default values).
void fx_play(t_eps* x) {
    fx_sync(x);
    t_eps::Fx& F = *x->fx;
    F.m.unload();
    fx_reset_audio(F);
    F.on = F.mode != 0;
    F.page = 0;
    std::vector<uint8_t> block;
    if (F.mode == 1) block = F.inst;
    else if (F.mode == 2) block = F.bank;
    else if (F.mode >= 3 && size_t(F.mode - 3) < g_fxRomList.size()) {
        const FxSource& r = g_fxRomList[size_t(F.mode - 3)];
        if (r.offset + r.size <= g_fxRom.size()) block.assign(g_fxRom.begin() + r.offset, g_fxRom.begin() + r.offset + r.size);
    }
    if (!block.empty() && fx_system(x)) {
        std::string err;
        if (!F.m.load(block.data(), block.size(), err))
            pd_error(x, "eps~: effect %s: %s", fx_mode_name(x, F.mode).c_str(), err.c_str());
    }
    fx_info(x);
    fx_page_out(x);
}

void fx_set_mode(t_eps* x, int mode) {
    fx_sync(x);
    t_eps::Fx& F = *x->fx;
    fx_park(x);
    F.mode = std::clamp(mode, 0, fx_mode_count() - 1);
    if (F.mode) F.lastMode = F.mode;
    if (F.mode >= 3) F.lastRom = F.mode;
    F.picking = false;
    fx_play(x);
}

// Editing a ROM effect: as on the EPS it becomes the bank effect first.
void fx_edit_prepare(t_eps* x) {
    fx_sync(x);
    t_eps::Fx& F = *x->fx;
    if (F.mode < 3 || !F.m.loaded()) return;
    F.bank = F.m.block();
    F.bankName = fx_mode_name(x, F.mode);
    F.mode = F.lastMode = 2;
}

// A new instrument: its effect is the INST effect; it plays when FX=INST (BANK and ROM stay).
void fx_load(t_eps* x) {
    fx_sync(x);
    t_eps::Fx& F = *x->fx;
    if (F.mode != 1) fx_park(x);
    F.inst.clear();
    F.instSet = false;
    if (x->sampler) fx_block(x->sampler->instrument(), F.inst);
    if (F.mode == 1) {
        F.m.unload();               // the old instrument's effect is not parked into the new one
        fx_play(x);
    } else {
        fx_info(x);
        fx_page_out(x);
    }
}

// An effect file into the bank effect (as LOAD EFFECT on the EPS), FX=BANK.
bool fx_load_file(t_eps* x, int k) {
    fx_sync(x);
    t_eps::Fx& F = *x->fx;
    F.picking = false;
    if (k >= 0 && k < fx_file_count() && g_fxFileList[size_t(k)].rom >= 0) {   // a ROM effect: FX=ROM n
        fx_set_mode(x, 3 + g_fxFileList[size_t(k)].rom);
        return F.m.loaded();
    }
    std::vector<uint8_t> block;
    std::string err;
    if (!fx_file_block(k, block, err)) {
        pd_error(x, "eps~: effect file %d: %s", k, err.c_str());
        return false;
    }
    fx_park(x);
    F.bank = block;
    F.bankName = fx_file_name(k);
    F.mode = F.lastMode = 2;
    fx_play(x);
    return F.m.loaded();
}

// COPY CURRENT EFFECT: TO BANK (what plays into the bank effect) or TO INST (the bank effect
// into the instrument, saved with it).
bool fx_copy(t_eps* x, bool toBank, std::string& err) {
    fx_sync(x);
    t_eps::Fx& F = *x->fx;
    fx_park(x);
    if (toBank) {
        if (F.mode == 0 || !F.m.loaded()) { err = "no effect plays"; return false; }
        F.bank = F.m.block();
        F.bankName = fx_mode_name(x, F.mode);
        F.mode = F.lastMode = 2;
        fx_page_out(x);
        return true;
    }
    if (F.bank.empty()) { err = "no bank effect"; return false; }
    if (!x->sampler) { err = "no instrument"; return false; }
    F.inst = F.bank;
    F.instSet = true;
    if (F.mode == 1) fx_play(x);
    else fx_page_out(x);
    return true;
}

// The compiled ESP programs: one compiler for the library's cache (es5510_compile), kept to the
// end (the chips may point at code it loaded).
eps::EspCompiler* g_espc = nullptr;
std::string g_espcDir;
eps::EspCompiler* fx_compiler() {
    if (g_fxDir.empty()) return nullptr;
    const std::string dir = join(g_fxDir, "esp-cache");
    if (!g_espc || g_espcDir != dir) {
        g_espc = new eps::EspCompiler(dir);   // the one before stays: its code may still run
        g_espcDir = dir;
    }
    return g_espc;
}

// From the 77 Hz routine (the effect's core idle): the compiled program to the chip once it is
// ready, asked for if not yet. Nothing to do while the chip runs it already.
void fx_compile_poll(t_eps* x) {
    t_eps::Fx& F = *x->fx;
    if (!F.compileOn || !F.m.loaded() || F.m.esp().usingCompiled()) return;
    eps::EspCompiler* c = fx_compiler();
    if (!c || c->install(F.m.esp())) return;
    if (!F.compileTold && c->status(F.m.esp().program().key) == 3) {
        F.compileTold = true;
        pd_error(x, "eps~: effect not compiled (the interpreter runs): %s", c->lastError().c_str());
    }
}

void fx_tick(t_eps* x) {
    fx_sync(x);
    t_eps::Fx& F = *x->fx;
    fx_compile_poll(x);
    if (F.m.loaded()) {
        F.m.setMod(4, int(std::lround(64 + x->bend * 63)));
        F.m.setMod(5, int(std::lround(x->wheel * 127)));
        F.m.setMod(7, int(std::lround(x->ctl[2] * 127)));
        F.m.setMod(8, int(std::lround(x->ctl[1] * 127)));
        F.m.setMod(10, x->sustain ? 127 : 0);
        F.m.setMod(11, int(std::lround(x->ctl[0] * 127)));
        F.m.tick();
    }
    clock_delay(x->fxclock, 1000.0 / 77.0);
}

void out_part(t_eps* x, int k);
void plug_set(t_eps* x, int k, const std::string& nm);
void perf_load(t_eps* x, const std::string& name);
void plug_preset(t_eps* x, int i);
void plug_store(t_eps* x, int slot);
void lk_plug_info(t_eps* x, const std::string& name);
void bank_next(t_eps* x);

void eps_poll(t_eps* x) {
    Loader& L = *x->loader;
    if (L.state.load() == 3) {
        std::unique_ptr<eps::Sampler> s;
        std::string err, nm;
        bool made = false;
        {
            std::lock_guard<std::mutex> g(L.m);
            s = std::move(L.result);
            err = L.error;
            nm = L.name;
            made = L.made;
        }
        L.state.store(0);
        if (!s && made && x->jobkind == 2) {
            pd_error(x, "eps~: %s: %s", eps::waveCmdName(static_cast<eps::WaveCmd>(x->wave->cmd)), err.c_str());
            out_display(x, eps::waveCmdName(static_cast<eps::WaveCmd>(x->wave->cmd)), err);
            t_atom e;
            SETSYMBOL(&e, gensym("idle"));
            outlet_anything(x->info, gensym("cmdstate"), 1, &e);
            SETSYMBOL(&e, gensym(spaces_to_underscore(err).c_str()));
            outlet_anything(x->info, gensym("cmdinfo"), 1, &e);
        } else if (!s && made) {
            pd_error(x, "eps~: sample: %s", err.c_str());
            out_display(x, "Not sampled", err);
        } else if (!s) {
            pd_error(x, "eps~: %s: %s", x->entry->file.c_str(), err.c_str());
            out_display(x, "Load failed", x->entry->name);
        } else {
            eps::Sampler* old = x->sampler;
            x->sampler = s.release();
            if (old) {                                       // the track keeps its engine
                x->sampler->setEngine(old->engine());
                x->sampler->setResonance(old->resonance());
            }
            if (!x->parts[x->sel].plugin.empty()) plug_set(x, x->sel, "");   // an EPS track again
            if (x->sampler->sampleRate() != x->sr) x->sampler->setSampleRate(x->sr);
            apply(x);
            fx_load(x);
            if (old && made && x->jobkind == 2) {
                x->wave->other = old;            // KEEP=OLD NEW: the old one waits
                x->wave->showingOld = false;
            } else if (old) {
                std::lock_guard<std::mutex> g(L.m);
                L.trash.emplace_back(old);
            }
            *x->name = spaces_to_underscore(nm);
            if (!made) {
                // the patch select mode of the instrument: 0* *0 ** start in that patch,
                // LIVE and HELD in 00 (as the OS does after loading)
                const int psel = x->sampler->instrument().patchSelectMode;
                x->value[kC_patch] = psel >= 2 && psel <= 4 ? psel - 1 : 0;
                apply(x);
                report(x);
            }
            out_source(x);
            out_part(x, x->sel);
            const eps::Instrument& in = x->sampler->instrument();
            if (made && x->rec->result && x->jobkind == 2) {
                x->editor->layer = x->rec->result->layer;
                if (x->rec->result->ws) x->editor->ws = x->rec->result->ws;
                t_atom r;
                SETSYMBOL(&r, gensym("new"));
                outlet_anything(x->info, gensym("cmdstate"), 1, &r);
                SETSYMBOL(&r, gensym("KEEP=OLD_NEW"));
                outlet_anything(x->info, gensym("cmdinfo"), 1, &r);
            } else if (made && x->rec->result) {
                // the new wavesample selected in the editor
                x->editor->layer = x->rec->result->layer;
                x->editor->ws = x->rec->result->ws;
                t_atom r[2];
                SETFLOAT(&r[0], x->rec->result->ws);
                SETFLOAT(&r[1], x->rec->result->layer + 1);
                outlet_anything(x->info, gensym("sampled"), 2, r);
                // the range: A0 to C8 as the EPS sets it (a replaced one keeps its own)
            }
            t_atom a[3];
            SETSYMBOL(&a[0], gensym(in.modelName()));
            SETFLOAT(&a[1], static_cast<t_float>(in.layers.size()));
            SETFLOAT(&a[2], static_cast<t_float>(in.waveSamples.size()));
            outlet_anything(x->info, gensym("loaded"), 3, a);
            x->editor->fit(in);
            if (!x->startTop) follow_entry(x);   // at the start the browser shows the top level
            out_sel(x);
            out_edump(x, "ilmwepf");
            if (made && x->jobkind == 2)
                out_display(x, eps::waveCmdName(static_cast<eps::WaveCmd>(x->wave->cmd)), "KEEP=OLD NEW");
            else if (made && x->jobkind == 3)          // AUTO SAMPLE
                out_display(x, "AUTO SAMPLE", "DONE " + std::to_string(in.layers.size()) + " L " +
                                                  std::to_string(in.waveSamples.size()) + " WS");
            else if (x->rec->asking)
                out_display(x, "PLAY LOW KEY", "pad: keep keys");
            else if (x->lkOn)
                lk_show_home(x);
            lk_refresh(x, false);
        }
    }
    if (x->pending && L.state.load() == 0) {
        x->pending = false;
        request(x, *x->pending_entry);
        return;
    }
    if (x->rec->waiting && L.state.load() == 0) {
        x->rec->waiting = false;
        {
            std::lock_guard<std::mutex> g(L.m);
            L.make = std::move(x->rec->job);
            L.sr = x->sr;
            L.voices = x->value[kC_voices];
        }
        L.state.store(1);
    }
    if (x->bankFirst >= 0 && L.state.load() == 0 && !x->pending) { bank_next(x); return; }
    if (L.state.load() != 0 || x->pending || x->rec->waiting) clock_delay(x->poll, 5);
}

void set_defaults(t_eps* x, bool keep_settings) {
    for (int i = 0; i < kCtlCount; ++i)
        if (!keep_settings || kControls[i].kind == 'O') x->value[i] = kControls[i].def;
}

bool select_library(t_eps* x, int n) {
    if (n < 0 || n >= static_cast<int>(g_lib.size())) return false;
    set_defaults(x, true);
    x->source = kLibrary;
    x->index = n;
    request(x, g_lib[static_cast<size_t>(n)]);
    apply(x);
    return true;
}

void out_folder(t_eps* x) {
    const std::vector<BItem> v = folder_items(*x->bfile, *x->bdir);
    if (x->bsel >= static_cast<int>(v.size())) x->bsel = static_cast<int>(v.size()) - 1;
    if (x->bsel < 0) x->bsel = 0;
    t_atom a[4];
    SETSYMBOL(&a[0], gensym(folder_text(*x->bfile, *x->bdir).c_str()));
    SETFLOAT(&a[1], static_cast<t_float>(v.size()));
    outlet_anything(x->info, gensym("folder"), 2, a);
    SETFLOAT(&a[0], x->bsel);
    SETFLOAT(&a[1], static_cast<t_float>(v.size()));
    const bool any = !v.empty();
    SETSYMBOL(&a[2], gensym(any ? (v[size_t(x->bsel)].kind == 'D' ? "dir" : (v[size_t(x->bsel)].kind == 'B' ? "bank" : "inst")) : "-"));
    const std::string shown = any ? v[size_t(x->bsel)].name + (v[size_t(x->bsel)].kind == 'D' ? "/" : "") : "-";
    SETSYMBOL(&a[3], gensym(shown.c_str()));
    outlet_anything(x->info, gensym("bsel"), 4, a);
}

// Show the folder of the instrument that plays, with it selected.
void follow_entry(t_eps* x) {
    const LibEntry& e = *x->entry;
    const LibFile* lf = lib_file(e.file);
    if (!lf) return;
    *x->bfile = lf->image ? e.file : "";
    *x->bdir = lf->image ? parent_path(e.path) : rel_dir(e.file);
    const std::vector<BItem> v = folder_items(*x->bfile, *x->bdir);
    for (size_t i = 0; i < v.size(); ++i)
        if (v[i].kind == 'I' && v[i].file == e.file && v[i].path == e.path) x->bsel = static_cast<int>(i);
    out_folder(x);
}

// The offsets of the controls written into the instrument (as far as the EPS has
// the parameter), then set to 0: what plays stays the same.
void bake_offsets(t_eps* x) {
    eps::Instrument& in = x->sampler->editInstrument();
    fx_store(x, in);
    auto v = [x](int c) { return x->value[c]; };
    in.transpose = std::clamp(in.transpose + v(kC_transpose), -36, 36);
    for (auto& kv : in.waveSamples) {
        eps::WaveSample& w = kv.second;
        w.filterCutoff[0] = std::clamp(w.filterCutoff[0] + v(kC_cut), 0, 150);
        w.filterCutoff[1] = std::clamp(w.filterCutoff[1] + v(kC_cut2), 0, 150);
        w.filterEnvAmount[0] = std::clamp(w.filterEnvAmount[0] + v(kC_fenv), -127, 127);
        w.ampEnv.time[1] = std::clamp(w.ampEnv.time[1] + v(kC_att), 0, 99);
        for (int i = 2; i <= 4; ++i) w.ampEnv.time[i] = std::clamp(w.ampEnv.time[i] + v(kC_dec), 0, 99);
        for (int i = 5; i <= 6; ++i) w.ampEnv.time[i] = std::clamp(w.ampEnv.time[i] + v(kC_rel), 0, 99);
        w.filterEnv.time[1] = std::clamp(w.filterEnv.time[1] + v(kC_fatt), 0, 99);
        for (int i = 2; i <= 4; ++i) w.filterEnv.time[i] = std::clamp(w.filterEnv.time[i] + v(kC_fdec), 0, 99);
        for (int i = 5; i <= 6; ++i) w.filterEnv.time[i] = std::clamp(w.filterEnv.time[i] + v(kC_frel), 0, 99);
        w.fineTune = std::clamp(w.fineTune + static_cast<int>(std::lround(v(kC_tune) * 128.0 / 100.0)), -127, 127);
    }
    for (int c : {kC_transpose, kC_cut, kC_cut2, kC_fenv, kC_att, kC_dec, kC_rel, kC_fatt, kC_fdec, kC_frel, kC_tune})
        x->value[c] = kControls[c].def;
    apply(x);
}

std::string pd_text(int argc, t_atom* argv) {
    std::string t;
    for (int i = 0; i < argc; ++i) {
        char b[256];
        atom_string(argv + i, b, sizeof b);
        if (!t.empty()) t += ' ';
        t += b;
    }
    return t;
}

// Write the instrument that plays. replace: over the file it came from; else a new
// file `name` in the folder shown (over: over the one of that name there, REPLACE? answered).
bool save_instrument(t_eps* x, std::string name, bool replace, std::string& err, bool over = false) {
    if (!x->sampler) { err = "nothing loaded"; return false; }
    eps::Instrument& in = x->sampler->editInstrument();
    const LibEntry src = *x->entry;
    if (replace) name = in.name;
    name = eps::ensoniqName(name);
    if (name.empty()) { err = "no name"; return false; }
    const std::string file = replace ? src.file : *x->bfile;
    const LibFile* lf = file.empty() ? nullptr : lib_file(file);
    if (replace && !lf) { err = "the instrument is not from the library"; return false; }
    LibEntry ne;
    ne.name = spaces_to_underscore(name);
    // Everything that can refuse is checked before the offsets go into the instrument.
    eps::Volume vol;
    uint32_t dir = 3;
    int replaceSlot = -1;
    std::string dirPath, efePath;
    if (lf && lf->image) {
        const std::string img = join(g_lib_dir, file);
        if (!vol.open(img, err)) return false;
        vol.setJournal(img + ".undo");
        dirPath = replace ? parent_path(src.path) : *x->bdir;
        if (!vol.dirOfPath(dirPath, false, dir, err)) return false;
        if (replace) {
            const size_t sp = src.path.rfind(' ');
            replaceSlot = std::atoi(src.path.c_str() + (sp == std::string::npos ? 0 : sp + 1));
        } else {
            std::vector<eps::FsEntry> l;
            if (!vol.list(dir, l, err)) return false;
            for (const eps::FsEntry& e : l)
                if (e.type == eps::kInstrument && e.name == name) {
                    if (!over) { err = name + " is already in this folder"; return false; }
                    replaceSlot = e.slot;
                }
        }
    } else {
        ne.file = replace ? src.file : rel_join(*x->bdir, spaces_to_underscore(name) + ".efe");
        efePath = join(g_lib_dir, ne.file);
        if (!replace && !over)
            if (FILE* f = std::fopen(efePath.c_str(), "rb")) { std::fclose(f); err = ne.file + " is already there"; return false; }
    }
    bake_offsets(x);
    in.name = name;
    std::vector<uint8_t> data;
    if (!eps::encodeInstrument(in, data, err)) return false;
    if (vol.isOpen()) {
        int slot = -1;
        bool exists = false;
        if (!vol.writeFile(dir, name, eps::kInstrument, data, replaceSlot, slot, exists, err)) return false;
        vol.close();
        char num[8];
        std::snprintf(num, sizeof num, "%02d", slot);
        ne.file = file;
        ne.path = dirPath.empty() ? num : dirPath + " " + num;
    } else if (!eps::writeEfe(efePath, name, eps::kInstrument, data, err)) {
        return false;
    }
    scan_library(g_lib_dir);
    const int li = lib_index(ne.file, ne.path, 0);
    ne.index = li >= 0 ? g_lib[size_t(li)].index : 0;
    *x->entry = ne;
    *x->name = ne.name;
    x->source = kLibrary;
    x->index = li;
    follow_entry(x);
    out_source(x);
    out_value(x, "presets", static_cast<t_float>(g_lib.size()));
    return true;
}

// A free name for the pads' save: the instrument's name with a number at the end.
std::string free_name(t_eps* x) {
    const std::string base = eps::ensoniqName(x->sampler ? x->sampler->instrument().name : "NEW");
    const std::vector<BItem> v = folder_items(*x->bfile, *x->bdir);
    for (int k = 1; k < 1000; ++k) {
        const std::string suf = " " + std::to_string(k);
        std::string b = base;
        while (!b.empty() && b.size() + suf.size() > 12) b.pop_back();
        while (!b.empty() && b.back() == ' ') b.pop_back();
        const std::string cand = b + suf;
        bool used = false;
        for (const BItem& it : v) used = used || it.name == spaces_to_underscore(cand);
        if (!used) return cand;
    }
    return base;
}

// A file into the folder shown: into the image (a free name: a number added), or NAME.efe at
// the top of the library (only when efeOk). mode 1: the name as it is, refused when taken
// ("already"); mode 2: over the file of that name (REPLACE? answered).
bool write_shown(t_eps* x, const std::string& base, int type, const std::vector<uint8_t>& data, bool efeOk,
                 std::string& saved, std::string& err, int mode = 0) {
    const LibFile* lf = x->bfile->empty() ? nullptr : lib_file(*x->bfile);
    auto numbered = [&](int k) {
        if (k == 0) return base;
        const std::string suf = " " + std::to_string(k);
        std::string b = base;
        while (!b.empty() && b.size() + suf.size() > 12) b.pop_back();
        while (!b.empty() && b.back() == ' ') b.pop_back();
        return b + suf;
    };
    if (lf && lf->image) {
        eps::Volume vol;
        const std::string img = join(g_lib_dir, *x->bfile);
        if (!vol.open(img, err)) return false;
        vol.setJournal(img + ".undo");
        uint32_t dir = 3;
        if (!vol.dirOfPath(*x->bdir, false, dir, err)) return false;
        std::vector<eps::FsEntry> l;
        if (!vol.list(dir, l, err)) return false;
        std::string nm;
        int over = -1;
        for (int k = 0; k < (mode ? 1 : 100) && nm.empty(); ++k) {
            const std::string c = numbered(k);
            bool used = false;
            for (const eps::FsEntry& e : l)
                if (e.name == eps::ensoniqName(c)) {
                    used = true;
                    if (mode == 2 && e.type == type) over = e.slot;
                }
            if (!used || over >= 0) nm = c;
        }
        if (nm.empty()) { err = mode ? eps::ensoniqName(base) + " is already there" : "no free name"; return false; }
        int slot = -1;
        bool exists = false;
        if (!vol.writeFile(dir, nm, type, data, over, slot, exists, err)) return false;
        vol.close();
        saved = nm;
    } else {
        if (!efeOk) { err = "open a folder in a disk image first"; return false; }
        std::string path;
        for (int k = 0; k < (mode ? 1 : 100) && path.empty(); ++k) {
            const std::string c = join(g_lib_dir, rel_join(*x->bdir, spaces_to_underscore(numbered(k)) + ".efe"));
            if (FILE* f = mode == 2 ? nullptr : std::fopen(c.c_str(), "rb")) {
                std::fclose(f);
                if (mode) { err = numbered(k) + " is already there"; return false; }
                continue;
            }
            path = c;
            saved = numbered(k);
        }
        if (path.empty() || !eps::writeEfe(path, saved, type, data, err)) return false;
    }
    scan_library(g_lib_dir);
    return true;
}

// SAVE BANK EFFECT: the bank effect as an effect file (type 24) into the folder shown.
bool fx_save(t_eps* x, std::string name, std::string& saved, std::string& err) {
    t_eps::Fx& F = *x->fx;
    fx_park(x);
    if (F.bank.empty()) { err = "no bank effect (COPY TO BANK or load an effect first)"; return false; }
    std::vector<uint8_t> data = F.bank;
    data.resize((data.size() + 1) & ~size_t(1), 0);
    {   // the length as the files have it: two words with 12 bits each
        const uint32_t v = uint32_t(data.size());
        const uint32_t lo = (v & 0xFFF) << 4, hi = (v >> 12 & 0xFFF) << 4;
        data[0] = uint8_t(lo >> 8); data[1] = uint8_t(lo); data[2] = uint8_t(hi >> 8); data[3] = uint8_t(hi);
    }
    if (name.empty()) name = F.bankName.empty() ? fx_block_name(F.bank) : F.bankName;
    const std::string base = eps::ensoniqName(name.empty() ? "EFFECT" : name);
    if (!write_shown(x, base, eps::kPlusFx, data, true, saved, err)) return false;
    F.bankName = saved;
    return true;
}

// ---- banks: the 8 instrument locations, their volume, the bank effect ------------------------

// The bank file's data (an EFE at the top of the library, or a file in an image).
bool read_item(const BItem& it, std::vector<uint8_t>& d, std::string& err) {
    const LibFile* lf = lib_file(it.file);
    if (lf && lf->image) {
        eps::Disk disk;
        if (!disk.open(join(g_lib_dir, it.file), err)) return false;
        for (const eps::DirEntry& e : disk.files())
            if (e.path == it.path) return disk.readFile(e, d, err);
        err = "not found";
        return false;
    }
    d = read_whole(join(g_lib_dir, it.file));
    if (d.size() < 512) { err = "cannot read " + it.file; return false; }
    d.erase(d.begin(), d.begin() + 512);
    return true;
}

// A track's file in the image: the directory indices from the root, into folders until a file.
const eps::DirEntry* bank_file(const LibFile& lf, const eps::BankTrack& t) {
    std::string p;
    for (int idx : t.path) {
        if (idx == 0xFF) break;
        char num[8];
        std::snprintf(num, sizeof num, "%02d", idx);
        p = p.empty() ? std::string(num) : p + " " + num;
        const eps::DirEntry* de = nullptr;
        for (const eps::DirEntry& e : lf.entries) if (e.path == p) de = &e;
        if (!de) return nullptr;
        if (de->type == eps::kSubdir) continue;
        return de->type == eps::kInstrument ? de : nullptr;
    }
    return nullptr;
}

void bank_next(t_eps* x);
bool select_part(t_eps* x, int k);
void delete_part(t_eps* x, int k, bool quiet = false);

// LOAD BANK: all locations emptied, the bank's instruments loaded into theirs (one after the
// other), their volumes, the bank effect (FX=BANK).
// The instrument EFE files of a library folder in the order of their first blocks on the
// original disk (EFE header $38; ties by name): a bank in that folder numbers them so (from 1).
std::vector<int> efe_folder_instruments(const std::string& dir) {
    std::vector<std::pair<int, int>> inst;     // (first block, g_lib index)
    for (size_t i = 0; i < g_lib.size(); ++i) {
        const LibEntry& e = g_lib[i];
        const LibFile* f = lib_file(e.file);
        if (!f || f->image || rel_dir(e.file) != dir) continue;
        uint8_t h[0x40] = {};
        if (FILE* fp = std::fopen(join(g_lib_dir, e.file).c_str(), "rb")) {
            const size_t got = std::fread(h, 1, sizeof h, fp);
            std::fclose(fp);
            if (got == sizeof h) inst.push_back({h[0x38] << 8 | h[0x39], int(i)});
        }
    }
    std::stable_sort(inst.begin(), inst.end(), [](const std::pair<int, int>& a, const std::pair<int, int>& b) {
        return a.first != b.first ? a.first < b.first : g_lib[size_t(a.second)].file < g_lib[size_t(b.second)].file;
    });
    std::vector<int> out;
    for (const auto& p : inst) out.push_back(p.second);
    return out;
}

bool load_bank(t_eps* x, const BItem& it, std::string& err) {
    if (x->loader->state.load() != 0 || x->pending || x->rec->state != Recorder::Off) { err = "busy"; return false; }
    *x->bankRef = it.file + "|" + it.path;           // for SAVE PERF
    std::vector<uint8_t> d;
    if (!read_item(it, d, err)) return false;
    eps::Bank b;
    if (!eps::parseBank(d, b, err)) return false;
    const LibFile* lf = lib_file(it.file);
    // An EFE bank in a folder (exported from a disk): its instruments are the EFE files in
    // the same folder. Their order on the disk is that of their first blocks (EFE header
    // $38); matched to the directory indices when there are as many of both.
    std::vector<int> byIndex(256, -1);
    bool byOrder = false;
    if (!(lf && lf->image)) {
        const std::vector<int> inst = efe_folder_instruments(rel_dir(it.file));
        std::vector<int> idx;
        for (int t = 0; t < kBankTracks; ++t) {
            const eps::BankTrack& k = b.track[t];
            if (k.valid && !k.copy && !k.path.empty() && k.path[0] != 0xFF) idx.push_back(k.path[0]);
        }
        std::sort(idx.begin(), idx.end());
        idx.erase(std::unique(idx.begin(), idx.end()), idx.end());
        if (!idx.empty() && idx.size() == inst.size()) {          // from a disk: by order
            for (size_t i = 0; i < idx.size(); ++i) byIndex[size_t(idx[i])] = inst[i];
            byOrder = true;
        } else if (!idx.empty() && idx.back() <= int(inst.size()) && idx.front() >= 1) {
            for (size_t i = 0; i < inst.size(); ++i) byIndex[i + 1] = inst[i];   // saved by eps~: rank + 1
            byOrder = true;
        }
    }
    for (int k = 0; k < kBankTracks; ++k) delete_part(x, k, true);
    x->bankq->clear();
    x->bankFirst = -1;
    std::string missing;
    for (int t = 0; t < kBankTracks; ++t) {
        x->parts[t].bank = b.track[t];
        x->parts[t].pan = std::clamp((b.track[t].pan - 0x80) / 2, -64, 63);
        x->parts[t].out = out_from_bank(b.track[t].output);   // ROTATE: WS
        x->parts[t].fx = true;
        if (!b.track[t].valid) continue;
        int src = t;
        if (b.track[t].copy && b.track[t].copyOf >= 0 && b.track[t].copyOf < kBankTracks) src = b.track[t].copyOf;
        const eps::DirEntry* de = lf && lf->image ? bank_file(*lf, b.track[src]) : nullptr;
        int li = de ? lib_index(it.file, de->path, 0) : -1;
        if (byOrder && !b.track[src].path.empty()) li = byIndex[size_t(b.track[src].path[0] & 0xFF)];
        if (li < 0) { missing += " " + std::to_string(t + 1); continue; }
        BankJob j;
        j.part = t;
        j.lib = li;
        j.volume = std::clamp(int(std::lround(b.track[t].volume * 100.0 / 127.0)), 0, 127);
        x->bankq->push_back(j);
        if (x->bankFirst < 0) x->bankFirst = t;
    }
    *x->bank = b;
    t_eps::Fx& F = *x->fx;
    if (!b.effect.empty()) {
        fx_park(x);
        F.bank = b.effect;
        F.bankName = fx_block_name(b.effect);
        F.mode = F.lastMode = 2;
        fx_play(x);
    }
    if (!missing.empty()) {
        pd_error(x, "eps~: bank %s: instruments not found on this disk for location%s%s", b.name.c_str(),
                 missing.size() > 3 ? "s" : "", missing.c_str());
        out_display(x, "Bank " + b.name, "not found:" + missing);
    } else {
        out_display(x, "Bank " + b.name, byOrder ? "loading (files by disk order)" : "loading");
    }
    t_atom a;
    SETSYMBOL(&a, gensym(spaces_to_underscore(b.name).c_str()));
    outlet_anything(x->info, gensym("bank"), 1, &a);
    bank_next(x);
    return true;
}

// The next location of the bank (when the loader is free); at the end the first one selected.
void bank_next(t_eps* x) {
    if (x->loader->state.load() != 0 || x->pending) { clock_delay(x->poll, 5); return; }
    if (x->bankq->empty()) {
        if (x->bankFirst >= 0) {
            select_part(x, x->bankFirst);
            out_display(x, x->bank->name.empty() ? std::string("Tracks") : "Bank " + x->bank->name, "loaded");
        }
        x->bankFirst = -1;
        return;
    }
    const BankJob j = x->bankq->front();
    x->bankq->erase(x->bankq->begin());
    select_part(x, j.part);
    select_library(x, j.lib);
    x->value[kC_volume] = j.volume;
    apply(x);
    report(x);
    clock_delay(x->poll, 5);
}


// ---- SAVE PERF / LOAD PERF (epsp) ----------------------------------------------------
// PERFS/<NAME>.PRF in the library, text, one line each:
//   eps-perf 1
//   bank <file>|<path>                  the bank loaded last (tracks 1-8, their effect)
//   eps <k> <file>|<path>               an instrument of the library on track k (not from the bank)
//   plugin <k> <name> <preset>          a plugin and its preset (-1: none chosen)
//   outs 3                              TRACK OUT 0 WS 1 FX1 2 DRY 3 AUX 4.. DAC, sends 1-3 (outs 2:
//                                       0 WS 1 FX1 2 FX2 3 FX3 4 DRY 5 AUX 6.. DAC, no sends; none:
//                                       0 WS 1 FX1 2 BUS2 3 DRY 4 AUX 5.. DAC, sends into FX1 / FX2, FX3)
//   mix <k> <vol> <pan> <send1> <send2> <ch> <mout> <out> <fx> <send3>
//   fxtrk <follow> <fx1 level> <fx2 level> <on>   the FX track: the EPS effect (the effect itself is
//                                       the bank effect, saved with the bank)
//   fxprog rom <n> | file <name> | inst  the EPS effect that plays (FX=OFF: the one before)
//   fx2 | fx3 <name|-> <preset> <level> <bypass> <v0 ..>  the FX track's effects FX2 / FX3, their values
//   sel <k>                             the track selected
bool perf_save(t_eps* x, const std::string& name, std::string& err) {
    if (g_lib_dir.empty()) { err = "no library"; return false; }
    const std::string dir = g_lib_dir + "/PERFS";
    mkdir(dir.c_str(), 0755);
    const std::string path = dir + "/" + name + ".PRF";
    FILE* f = std::fopen(path.c_str(), "w");
    if (!f) { err = "cannot write " + path; return false; }
    std::fprintf(f, "eps-perf 1\n");
    const bool bank = !x->bankRef->empty();
    if (bank) std::fprintf(f, "bank %s\n", x->bankRef->c_str());
    for (int k = 0; k < kParts; ++k) {
        const Part& P = x->parts[k];
        if (!P.plugin.empty()) std::fprintf(f, "plugin %d %s %d\n", k + 1, P.plugin.c_str(), P.pidx);
        else if (part_sampler(x, k) && !(bank && k < kBankTracks)) {
            const LibEntry& e = k == x->sel ? *x->entry : P.entry;
            if (!e.file.empty()) std::fprintf(f, "eps %d %s|%s\n", k + 1, e.file.c_str(), e.path.c_str());
        }
        std::fprintf(f, "mix %d %d %d %d %d %d %d %d %d %d\n", k + 1, P.vol, P.pan, P.send[0], P.send[1], P.channel,
                     P.mout, P.out, P.fx ? 1 : 0, P.send[2]);
    }
    std::fprintf(f, "outs 3\n");
    for (int i = 0; i < kModSlots; ++i) {           // the MOD matrix (the slots in use)
        const ModSlot& m = x->mod[i];
        if (m.in >= 0) std::fprintf(f, "mod %d %d %d %d %d %d\n", i + 1, m.in + 1, m.trk >= kModSel ? 0 : m.trk + 1,
                                    m.tgt + 1, m.amt, m.bi ? 1 : 0);
    }
    fxt_perf_save(x, f);
    std::fprintf(f, "sel %d\n", x->sel + 1);
    std::fclose(f);
    x->naming->perf = name;
    return true;
}

void perf_load(t_eps* x, const std::string& name) {
    const std::string path = g_lib_dir + "/PERFS/" + name + ".PRF";
    FILE* f = std::fopen(path.c_str(), "r");
    if (!f) { out_display(x, "PERF", "NOT FOUND " + name); return; }
    if (x->loader->state.load() != 0 || x->pending || !x->bankq->empty()) { std::fclose(f); out_display(x, "PERF", "BUSY"); return; }
    x->naming->perf = name;
    struct Mix { int k, vol, pan, s1, s2, ch, mout, out, fx, s3; };
    std::vector<Mix> mix;
    std::vector<std::array<int, 6>> modLines;
    std::vector<std::string> fxtLines;
    int outs = 0;                                    // the numbering of TRACK OUT (outs 2, 3)
    std::vector<std::pair<int, std::string>> eps, plugs;
    std::vector<int> pidx;
    std::string bank;
    int sel = 1;
    char line[1024];
    while (std::fgets(line, sizeof line, f)) {
        char w[32] = {0}, a[900] = {0}, b[64] = {0};
        int k = 0;
        if (std::sscanf(line, "%31s", w) != 1) continue;
        const std::string ws = w;
        if (ws == "bank" && std::sscanf(line, "bank %899[^\n]", a) == 1) bank = a;
        else if (ws == "eps" && std::sscanf(line, "eps %d %899[^\n]", &k, a) == 2) eps.push_back({k, a});
        else if (ws == "plugin") {
            int pi = -1;
            if (std::sscanf(line, "plugin %d %63s %d", &k, b, &pi) >= 2) { plugs.push_back({k, b}); pidx.push_back(pi); }
        } else if (ws == "mix") {
            Mix m{};
            if (std::sscanf(line, "mix %d %d %d %d %d %d %d %d %d %d", &m.k, &m.vol, &m.pan, &m.s1, &m.s2, &m.ch, &m.mout, &m.out,
                            &m.fx, &m.s3) >= 9) mix.push_back(m);
        } else if (ws == "outs") {
            std::sscanf(line, "outs %d", &outs);
        } else if (ws == "fxtrk" || ws == "fx2" || ws == "fx3" || ws == "fxprog") {
            fxtLines.push_back(line);
        } else if (ws == "sel") std::sscanf(line, "sel %d", &sel);
        else if (ws == "mod") {
            int i = 0, in = 0, t = 0, tg = 1, am = 0, bi = 0;
            if (std::sscanf(line, "mod %d %d %d %d %d %d", &i, &in, &t, &tg, &am, &bi) >= 5)
                modLines.push_back({i, in, t, tg, am, bi});
        }
    }
    std::fclose(f);
    for (ModSlot& m : x->mod) m = ModSlot();         // the matrix: as the perf says (none: empty)
    for (const auto& v : modLines) {
        if (v[0] < 1 || v[0] > kModSlots) continue;
        ModSlot& m = x->mod[v[0] - 1];
        m.in = std::clamp(v[1], 0, kCvIns) - 1;
        m.trk = v[2] <= 0 ? kModSel : std::clamp(v[2] - 1, 0, kParts - 1);
        m.tgt = std::max(0, v[3] - 1);
        m.amt = std::clamp(v[4], -100, 100);
        m.bi = v[5] != 0;
    }
    x->modDirty = true;
    auto split = [](const std::string& r, std::string& file, std::string& p) {
        const size_t bar = r.find('|');
        file = r.substr(0, bar);
        p = bar == std::string::npos ? "" : r.substr(bar + 1);
    };
    // the plugins first (they are made at once), then the bank, then the other instruments
    for (size_t i = 0; i < plugs.size(); ++i) {
        const int k = plugs[i].first - 1;
        if (k < kPlugFirst || k >= kParts) continue;
        plug_set(x, k, plugs[i].second);
        if (pidx[i] >= 0) {
            const int keep = x->sel;
            x->sel = k;                              // plug_preset acts on the selected track
            const std::string bd = *x->bdir;
            *x->bdir = kPlugDir + "/" + plugs[i].second;
            plug_preset(x, pidx[i]);
            *x->bdir = bd;
            x->sel = keep;
        }
    }
    for (int k = kPlugFirst; k < kParts; ++k) {      // plugin tracks not in the perf: none
        bool keep = false;
        for (const auto& pl : plugs) keep |= pl.first - 1 == k;
        if (!keep && !x->parts[k].plugin.empty()) plug_set(x, k, "");
    }
    std::string err;
    if (!bank.empty()) {
        BItem it{'B', "", "", "", -1};
        split(bank, it.file, it.path);
        if (!load_bank(x, it, err)) { out_display(x, "PERF", "BANK: " + err); }
    }
    for (const auto& e : eps) {
        const int k = e.first - 1;
        std::string file, p;
        split(e.second, file, p);
        const int li = lib_index(file, p, 0);
        if (k < 0 || k >= kParts || li < 0) continue;
        x->bankq->push_back({k, li, 100});
    }
    for (const Mix& m : mix) {
        if (m.k < 1 || m.k > kParts) continue;
        Part& P = x->parts[m.k - 1];
        P.vol = std::clamp(m.vol, 0, 127); P.pan = std::clamp(m.pan, -64, 63);
        P.channel = std::clamp(m.ch, 0, 16); P.mout = std::clamp(m.mout, 0, 16);
        int o = m.out;
        P.send[0] = P.send[1] = P.send[2] = 0;
        if (outs >= 3) {
            P.send[0] = std::clamp(m.s1, 0, 127); P.send[1] = std::clamp(m.s2, 0, 127); P.send[2] = std::clamp(m.s3, 0, 127);
        } else if (outs == 2) {                      // 0 WS 1 FX1 2 FX2 3 FX3 4 DRY 5 AUX 6.. DAC
            if (o == 2 || o == 3) { P.send[o - 2] = 127; o = kOutDRY; }
            else if (o >= 4) o -= 2;
        } else {                                     // 0 WS 1 FX1 2 BUS2 3 DRY 4 AUX 5.. DAC
            if ((m.s1 > 0 || m.s2 > 0) && o == 0) o = kOutFX1;   // the sends into the EPS effect
            o = o <= 1 ? o : o == 2 ? kOutWS : o - 1;
            P.send[1] = std::clamp(m.s3, 0, 127);   // the send to FX3 (sverb~): now SEND 2
        }
        P.out = std::clamp(o, 0, trk_out_count() - 1); P.fx = m.fx != 0;
    }
    fxt_perf_load(x, fxtLines);
    x->bankFirst = std::clamp(sel, 1, kParts) - 1;
    out_display(x, "PERF " + name, "loading");
    bank_next(x);
}

// SAVE BANK: the locations (their files on this disk), volumes, the bank effect, into the
// folder shown of a disk image.
bool save_bank(t_eps* x, std::string name, std::string& saved, std::string& err, int mode = 0) {
    const LibFile* lf = x->bfile->empty() ? nullptr : lib_file(*x->bfile);
    const bool folder = !lf;                     // a library folder: an EFE bank, its instruments EFEs there
    if (lf && !lf->image) { err = "a bank goes into a folder (of the library or a disk image), with its instruments"; return false; }
    std::vector<int> inst;
    if (folder) inst = efe_folder_instruments(*x->bdir);
    eps::Disk disk;
    std::string label;
    if (!folder && disk.open(join(g_lib_dir, *x->bfile), err)) label = disk.label();
    err.clear();
    eps::Bank b = *x->bank;
    b.name = eps::ensoniqName(name.empty() ? (b.name.empty() ? std::string("BANK") : b.name) : name);
    int device = x->bankDevice;
    for (int t = 0; t < kBankTracks && device < 0; ++t)
        if (b.track[t].valid && !b.track[t].copy) device = b.track[t].device;
    if (device < 0) {                                       // a floppy image, else SCSI 0
        struct stat st;
        device = stat(join(g_lib_dir, *x->bfile).c_str(), &st) == 0 && st.st_size <= 2 * 1024 * 1024 ? 0 : 1;
    }
    std::string missing;
    for (int t = 0; t < kBankTracks; ++t) {
        eps::BankTrack k = x->parts[t].bank;
        const LibEntry& e = t == x->sel ? *x->entry : x->parts[t].entry;
        const int* v = t == x->sel ? x->value : x->parts[t].value;
        if (!part_sampler(x, t)) { b.track[t].valid = false; continue; }
        int rank = -1;
        if (folder)
            for (size_t i = 0; i < inst.size(); ++i)
                if (g_lib[size_t(inst[i])].file == e.file) rank = int(i);
        if (folder ? rank < 0 : (e.file != *x->bfile || e.path.empty())) {
            missing += " " + std::to_string(t + 1);
            b.track[t].valid = false;
            continue;
        }
        k.valid = true;
        k.copy = false;
        for (int u = 0; u < t; ++u) {
            const LibEntry& f = u == x->sel ? *x->entry : x->parts[u].entry;
            if (part_sampler(x, u) && f.file == e.file && f.path == e.path && b.track[u].valid && !b.track[u].copy) {
                k.copy = true;
                k.copyOf = u;
                break;
            }
        }
        k.device = device;
        k.disk = label.substr(0, 7);
        k.path.clear();
        if (folder) k.path.push_back(rank + 1);
        for (size_t pos = 0; !folder && pos < e.path.size();) {
            const size_t sp = e.path.find(' ', pos);
            k.path.push_back(std::atoi(e.path.substr(pos, sp == std::string::npos ? std::string::npos : sp - pos).c_str()));
            pos = sp == std::string::npos ? e.path.size() : sp + 1;
        }
        k.volume = std::clamp(int(std::lround(v[kC_volume] * 127.0 / 100.0)), 0, 127);
        k.pan = std::clamp(0x80 + 2 * x->parts[t].pan, 0, 0xFF);
        {   // the output (bank: 0 WS, 1-3 BUS1-3 = FX1 FX2 DRY, 4 AUX, 5 ROTATE): the track's, a
            // DAC pair as WS
            const Part& P = x->parts[t];
            if (P.out != kOutWS || k.output != 5) k.output = out_to_bank(P.out);
        }
        b.track[t] = k;
    }
    fx_park(x);
    b.effect = x->fx->bank;
    if (!write_shown(x, b.name, eps::kPlusBank, eps::buildBank(b), folder, saved, err, mode)) return false;
    b.name = saved;
    *x->bank = b;
    if (!missing.empty()) {
        pd_error(x, "eps~: bank %s: location%s%s not saved in this folder's image: save the instrument there first",
                 saved.c_str(), missing.size() > 3 ? "s" : "", missing.c_str());
        err = "not in it:" + missing;
    }
    return true;
}

// ---- the wave recorder ---------------------------------------------------------------

const char* const kDestNames[6] = {"new_WS", "replace_WS", "new_layer", "new_inst", "new_chop", "replace_chop"};
const char* const kRecStates[5] = {"off", "level", "armed", "recording", "rootkey"};

int rec_rate_hz(const Recorder& R) { return eps::sampleRateOfIndex(eps::kRecordRateIndex[R.rate]); }

std::string rate_text(int hz) {
    char b[16];
    std::snprintf(b, sizeof b, "%.1fkHz", hz / 1000.0);
    return b;
}

// The threshold as amplitude: 0 = none, 1..19 = -54 .. 0 dB in 3 dB steps.
float rec_level(int t) { return t <= 0 ? 0.f : std::pow(10.f, (-57.f + 3.f * t) / 20.f); }

// Seconds of recording that fit into the memory left beside the instrument.
double rec_free_seconds(t_eps* x) {
    const Recorder& R = *x->rec;
    const bool fresh = R.dest == int(eps::RecordDest::NewInstrument) || !x->sampler;
    long words = fresh ? eps::kSampleMemoryWords : eps::freeWords(x->sampler->instrument());
    if (!fresh && R.dest == int(eps::RecordDest::Replace)) {
        auto it = x->sampler->instrument().waveSamples.find(x->editor->ws);
        if (it != x->sampler->instrument().waveSamples.end()) words += long(it->second.pcm.size());
    }
    return std::max(0.0, double(words - 300) / rec_rate_hz(R));
}

void out_recset(t_eps* x) {
    const Recorder& R = *x->rec;
    t_atom a[3];
    SETSYMBOL(&a[0], gensym("rate"));
    SETFLOAT(&a[1], R.rate);
    SETSYMBOL(&a[2], gensym(rate_text(rec_rate_hz(R)).c_str()));
    outlet_anything(x->info, gensym("recset"), 3, a);
    SETSYMBOL(&a[0], gensym("thresh"));
    SETFLOAT(&a[1], R.thresh);
    outlet_anything(x->info, gensym("recset"), 2, a);
    SETSYMBOL(&a[0], gensym("pre"));
    SETFLOAT(&a[1], R.pre);
    outlet_anything(x->info, gensym("recset"), 2, a);
    SETSYMBOL(&a[0], gensym("dest"));
    SETFLOAT(&a[1], R.dest);
    SETSYMBOL(&a[2], gensym(kDestNames[R.dest]));
    outlet_anything(x->info, gensym("recset"), 3, a);
    SETSYMBOL(&a[0], gensym("monitor"));
    SETFLOAT(&a[1], R.monitor ? 1 : 0);
    outlet_anything(x->info, gensym("recset"), 2, a);
    SETSYMBOL(&a[0], gensym("filter"));
    SETFLOAT(&a[1], R.filter ? 1 : 0);
    outlet_anything(x->info, gensym("recset"), 2, a);
    static const char* const kInputs[13] = {"inlet", "in_1", "in_2", "in_1+2", "resample", "track_9", "track_10",
                                            "track_11", "track_12", "track_13", "track_14", "track_15", "track_16"};
    SETSYMBOL(&a[0], gensym("input"));
    SETFLOAT(&a[1], R.input);
    SETSYMBOL(&a[2], gensym(kInputs[R.input]));
    outlet_anything(x->info, gensym("recset"), 3, a);
}

void out_recstate(t_eps* x, const std::string& info) {
    Recorder& R = *x->rec;
    t_atom a;
    if (R.state != R.shownState) {
        R.shownState = R.state;
        SETSYMBOL(&a, gensym(kRecStates[R.state]));
        outlet_anything(x->info, gensym("recstate"), 1, &a);
    }
    SETSYMBOL(&a, gensym(info.empty() ? "-" : info.c_str()));
    outlet_anything(x->info, gensym("recinfo"), 1, &a);
}

// What the recorder would do, for the display: "44.6kHz_new_WS_free_23.5s".
std::string rec_summary(t_eps* x) {
    const Recorder& R = *x->rec;
    char b[64];
    std::snprintf(b, sizeof b, "%s_%s_free_%.1fs", rate_text(rec_rate_hz(R)).c_str(), kDestNames[R.dest],
                  rec_free_seconds(x));
    return b;
}

// The level display of the EPS: 20 columns, '|' up to the peak, '*' the threshold.
void out_recmeter(t_eps* x) {
    Recorder& R = *x->rec;
    R.hold = std::max(R.peak, R.hold * 0.7f);
    R.peak = 0;
    const float db = R.hold > 0 ? 20.f * std::log10(R.hold) : -100.f;
    std::string m(20, '.');
    for (int c = 0; c < 20; ++c)
        if (db >= -57.f + 3.f * c) m[size_t(c)] = '|';
    if (R.thresh > 0) m[size_t(std::min(R.thresh, 19))] = '*';
    else m[0] = '*';
    t_atom a;
    SETSYMBOL(&a, gensym(m.c_str()));
    outlet_anything(x->info, gensym("recmeter"), 1, &a);
    lk_meter(x, db);
}

void rec_stop(t_eps* x);

void eps_rec_tick(t_eps* x) {
    Recorder& R = *x->rec;
    if (R.state == Recorder::Off || R.state == Recorder::RootKey) return;
    out_recmeter(x);
    if (R.state == Recorder::Recording) {
        char b[32];
        std::snprintf(b, sizeof b, "rec_%.1fs%s", R.len / R.recSr, R.full ? "_full" : "");
        out_recstate(x, b);
        if (R.full) {
            rec_stop(x);
            lk_refresh(x, false);
            return;
        }
    }
    clock_delay(x->recclock, 50);
}

// Level display (the SAMPLE button): the meter runs, nothing is recorded.
void rec_level_mode(t_eps* x, bool on) {
    Recorder& R = *x->rec;
    if (R.state == Recorder::Recording || R.state == Recorder::RootKey) return;
    R.state = on ? Recorder::Level : Recorder::Off;
    out_recstate(x, rec_summary(x));
    if (on) {
        out_display(x, "Sample", rate_text(rec_rate_hz(R)) + " " + kDestNames[R.dest]);
        clock_delay(x->recclock, 50);
    }
}

// ENTER: record now (threshold 0) or when the input crosses the threshold.
void rec_start(t_eps* x) {
    Recorder& R = *x->rec;
    if (R.state == Recorder::Recording || R.state == Recorder::Armed) return;
    if (R.dest == int(eps::RecordDest::Replace) &&
        (!x->sampler || !x->sampler->instrument().waveSamples.count(x->editor->ws))) {
        pd_error(x, "eps~: rec: no wavesample selected to replace");
        return;
    }
    if (R.dest == int(eps::RecordDest::NewLayer) && x->sampler && x->sampler->instrument().layers.size() >= 8) {
        pd_error(x, "eps~: rec: the instrument has 8 layers");
        return;
    }
    if (R.input >= 5) {                              // a plugin track: there must be one, into an EPS track
        const int k = kPlugFirst + R.input - 5;
        if (x->parts[k].plugin.empty() || !x->parts[x->sel].plugin.empty()) {
            out_display(x, "SAMPLE", x->parts[k].plugin.empty() ? "NO PLUGIN ON TRACK " + std::to_string(k + 1)
                                                                  : "SELECT AN EPS TRACK");
            pd_error(x, "eps~: rec: input track %d has no plugin, or the selected track is a plugin", k + 1);
            return;
        }
    }
    R.recSr = x->sr;
    const double secs = rec_free_seconds(x);
    if (secs < 0.05) { pd_error(x, "eps~: rec: no sample memory left"); out_display(x, "Memory", "full"); return; }
    R.buf.assign(size_t(secs * R.recSr), 0.f);
    R.ring.assign(size_t(0.128 * R.recSr) + 1, 0.f);
    R.preN = std::min(R.ring.size() - 1, size_t(R.pre * 0.001 * R.recSr));
    R.ringPos = 0;
    R.len = 0;
    R.full = false;
    R.level = rec_level(R.thresh);
    R.state = R.thresh > 0 ? Recorder::Armed : Recorder::Recording;
    out_recstate(x, R.state == Recorder::Armed ? "waiting_for_threshold" : "rec_0.0s");
    out_display(x, R.state == Recorder::Armed ? "Armed" : "Recording", rate_text(rec_rate_hz(R)));
    clock_delay(x->recclock, 50);
}

// CANCEL: stop the recording (then PLAY ROOT KEY), or leave the level display.
void rec_stop(t_eps* x) {
    Recorder& R = *x->rec;
    if (R.state == Recorder::Recording) {
        R.buf.resize(R.len);
        R.ring.clear();
        if (R.len < 16) {
            R.state = Recorder::Off;
            R.buf.clear();
            out_recstate(x, "nothing_recorded");
            return;
        }
        R.state = Recorder::RootKey;
        char b[48];
        std::snprintf(b, sizeof b, "%.2fs_PLAY_ROOT_KEY", R.len / R.recSr);
        out_recstate(x, b);
        out_display(x, "ROOT KEY?", "key / SMPL: C3");
        return;
    }
    if (R.state == Recorder::RootKey) R.buf.clear();
    R.state = Recorder::Off;
    R.buf.clear();
    R.ring.clear();
    out_recstate(x, "cancelled");
    out_display(x, "Sample", "cancelled");
}

// The root key: the recording goes into the instrument (in the loader thread).
void rec_place(t_eps* x, int root) {
    Recorder& R = *x->rec;
    if (R.state != Recorder::RootKey) return;
    wave_settle(x);
    x->jobkind = 1;
    R.state = Recorder::Off;
    eps::RecordDest dest = static_cast<eps::RecordDest>(R.dest);
    if (!x->sampler || x->sampler->instrument().layers.empty()) dest = eps::RecordDest::NewInstrument;
    auto base = std::make_shared<eps::Instrument>();
    if (dest != eps::RecordDest::NewInstrument) *base = x->sampler->instrument();
    auto rec = std::make_shared<std::vector<float>>(std::move(R.buf));
    R.buf.clear();
    auto res = std::make_shared<Recorder::Result>();
    R.result = res;
    const int layer = x->editor->layer, ws = x->editor->ws, idx = eps::kRecordRateIndex[R.rate];
    const double from = R.recSr, to = rec_rate_hz(R);
    const int sens = R.chopSens, limit = R.chopLimit;
    const bool chopNewLayer = R.chopNewLayer, filter = R.filter;
    R.chopNewLayer = false;
    R.job = [base, rec, res, dest, layer, ws, idx, from, to, root, sens, limit, chopNewLayer, filter](eps::Instrument& out, std::string& err) {
        const std::vector<int16_t> pcm = eps::resampleRecording(*rec, from, to, filter);
        int layerOut = layer, n = 0, count = 0;
        if (dest == eps::RecordDest::NewChop || dest == eps::RecordDest::ReplaceChop) {
            const int into = chopNewLayer ? -1 : layer;
            n = eps::placeChop(*base, into, dest == eps::RecordDest::ReplaceChop, pcm, idx, root, sens, limit, count, err);
            layerOut = into < 0 ? int(base->layers.size()) - 1 : layer;
        }
        else
            n = eps::placeRecording(*base, dest, layer, ws, pcm, idx, root, layerOut, err);
        if (!n) return false;
        std::vector<uint8_t> file;
        if (!eps::buildInstrument(*base, file, err)) return false;
        if (!eps::parseInstrument(file.data(), file.size(), base->name, out, err)) return false;
        res->layer = layerOut;
        res->ws = n;
        return true;
    };
    if (dest == eps::RecordDest::NewInstrument) {
        *x->entry = LibEntry();
        x->source = kSampled;
        x->index = -1;
    }
    R.waiting = true;
    out_recstate(x, "placing");
    clock_delay(x->poll, 5);
}

// A key played: the root key after a recording, or a key the editor waits for.
bool rec_key(t_eps* x, int note) {
    Recorder& R = *x->rec;
    if (x->wave->rs.phase) return true;          // RESAMPLE WITH EFFECT plays the key itself
    if (x->autos->phase) return true;            // AUTO SAMPLE too
    if (R.state == Recorder::RootKey) {
        rec_place(x, note);
        return true;
    }
    if (!R.learn || !x->sampler) return false;
    eps::Instrument& in = x->sampler->editInstrument();
    auto it = in.waveSamples.find(x->editor->ws);
    const int what = R.learn;
    R.learn = 0;
    if (R.asking && what == 2) R.learn = 3;          // the dialog after a recording goes on
    else R.asking = false;
    if (it == in.waveSamples.end()) return true;
    eps::WaveSample& w = it->second;
    if (what == 1) w.rootNote = note;
    else eps::setKeyRange(in, x->editor->layer, x->editor->ws, what == 2 ? note : w.keyLow, what == 3 ? note : w.keyHigh);
    out_sel(x);
    out_edump(x, "w");
    if (R.learn == 3) out_display(x, "PLAY HIGH KEY", "pad: keep");
    else out_display(x, what == 1 ? "Root key" : (what == 2 ? "Key low" : "Key high"), std::to_string(note));
    return true;
}

void rec_command(t_eps* x, int argc, t_atom* argv) {
    Recorder& R = *x->rec;
    if (argc < 1 || argv[0].a_type != A_SYMBOL) return;
    const std::string w = atom_getsymbol(argv)->s_name;
    const int n = argc > 1 ? static_cast<int>(atom_getfloat(argv + 1)) : 0;
    const bool idle = R.state == Recorder::Off || R.state == Recorder::Level;
    if (w == "rate" || w == "ratestep") {
        if (!idle) return;
        R.rate = w == "rate" ? std::clamp(n, 0, 6) : std::clamp(R.rate + (argc > 1 ? n : 1), 0, 6);
    } else if (w == "thresh") {
        R.thresh = std::clamp(n, 0, 19);
        R.level = rec_level(R.thresh);
    } else if (w == "pre") {
        if (!idle) return;
        R.pre = std::clamp(n, 0, 127);
    } else if (w == "dest") {
        if (!idle) return;
        R.dest = std::clamp(n, 0, 5);
    } else if (w == "chopsens") {
        R.chopSens = std::clamp(n, 1, 10);
    } else if (w == "chopnewlayer") {
        R.chopNewLayer = n != 0;
    } else if (w == "choplimit") {
        R.chopLimit = std::clamp(n, 2, 32);
    } else if (w == "input") {
        R.input = std::clamp(n, 0, 12);
    } else if (w == "monitor") {
        R.monitor = n != 0;
    } else if (w == "filter") {
        R.filter = n != 0;
    } else if (w == "level") {
        rec_level_mode(x, argc < 2 || n != 0);
        return;
    } else if (w == "start") {
        rec_start(x);
        return;
    } else if (w == "stop") {
        rec_stop(x);
        return;
    } else if (w == "cancel") {                      // armed, recording, root key: drop it
        if (R.state == Recorder::Armed || R.state == Recorder::Recording || R.state == Recorder::RootKey) {
            R.state = Recorder::RootKey;             // rec_stop then cancels
            rec_stop(x);
            rec_level_mode(x, true);
        }
        return;
    } else if (w == "root") {
        if (R.state == Recorder::RootKey && argc > 1) rec_place(x, std::clamp(n, 0, 127));
        return;
    } else if (w == "learn") {
        const std::string k = argc > 1 && argv[1].a_type == A_SYMBOL ? atom_getsymbol(argv + 1)->s_name : "";
        R.learn = k == "root" ? 1 : k == "lo" ? 2 : k == "hi" ? 3 : 0;
        R.asking = false;
        if (R.learn) out_display(x, "Play a key", k == "root" ? "root key" : (k == "lo" ? "low key" : "high key"));
        return;
    } else if (w == "status") {
        R.shownState = -1;
    } else {
        pd_error(x, "eps~: rec: no method '%s'", w.c_str());
        return;
    }
    out_recset(x);
    if (idle) out_recstate(x, rec_summary(x));
    if (w == "rate") out_display(x, "Sample rate", rate_text(rec_rate_hz(R)));
    else if (w == "dest") out_display(x, "Sample into", kDestNames[R.dest]);
}

// ---- the wavesample commands (COMMAND/Wave, LFO, Amp pages) ---------------------------

const char* const kSmoothNames[5] = {"very_fine", "fine", "medium", "coarse", "very_coarse"};

void out_wavestate(t_eps* x, const char* state, const std::string& info) {
    t_atom a;
    SETSYMBOL(&a, gensym(state));
    outlet_anything(x->info, gensym("cmdstate"), 1, &a);
    SETSYMBOL(&a, gensym(info.empty() ? "-" : info.c_str()));
    outlet_anything(x->info, gensym("cmdinfo"), 1, &a);
}

void out_waveset(t_eps* x) {
    const t_eps::Wave& W = *x->wave;
    const eps::WaveArgs& A = W.args;
    auto one = [x](const char* k, int v, const std::string& text) {
        t_atom a[3];
        SETSYMBOL(&a[0], gensym(k));
        SETFLOAT(&a[1], v);
        SETSYMBOL(&a[2], gensym(text.empty() ? "-" : text.c_str()));
        outlet_anything(x->info, gensym("cmdset"), 3, a);
    };
    char b[16];
    std::snprintf(b, sizeof b, "%.1fdB", eps::scaleDepthDb(A.depth));
    one("cmd", W.cmd, eps::waveCmdName(static_cast<eps::WaveCmd>(W.cmd)));
    one("range", static_cast<int>(A.range), eps::waveRangeName(A.range));
    one("depth", A.depth, b);
    one("zone", A.zone, "");
    one("sstart", A.scaleStart, "");
    one("send", A.scaleEnd, "");
    one("rate", A.rate, rate_text(eps::sampleRateOfIndex(eps::kRecordRateIndex[A.rate])));
    one("smooth", A.smooth, kSmoothNames[A.smooth]);
    one("layer", A.toLayer + 1, "");
    one("data", A.withData ? 1 : 0, A.withData ? "params_&_data" : "params_only");
    one("ws", A.toWs, A.toWs ? "WS_" + std::to_string(A.toWs) : "-");
    one("balance", A.balance, A.balance == 0 ? "equal" : A.balance < 0 ? "source" : "destination");
    one("clip", A.clipPrevent ? 1 : 0, A.clipPrevent ? "clip_prevention" : "-");
    one("frames", A.twFrames, "");
    one("cycle", A.twCycle, std::to_string(128 << A.twCycle));
    one("twmode", A.twMode, A.twMode == 2 ? "morph" : A.twMode ? "spectral" : "raw");
    one("rskey", A.rsKey, A.rsKey <= 20 ? "root_key" : std::to_string(A.rsKey));
    char t[16];
    std::snprintf(t, sizeof t, "%.1fs", A.rsTime / 10.0);
    one("rstime", A.rsTime, t);
    one("rsout", A.rsOut, A.rsOut == 1 ? "left" : A.rsOut == 2 ? "right" : "L+R");
}

void trash_sampler(t_eps* x, eps::Sampler* s) {
    if (!s) return;
    std::lock_guard<std::mutex> g(x->loader->m);
    x->loader->trash.emplace_back(s);
}

// Swap what plays with the other one (KEEP=OLD NEW).
void wave_swap(t_eps* x) {
    t_eps::Wave& W = *x->wave;
    if (!W.other || !x->sampler) return;
    x->sampler->allNotesOff();
    std::swap(x->sampler, W.other);
    W.showingOld = !W.showingOld;
    if (x->sampler->sampleRate() != x->sr) x->sampler->setSampleRate(x->sr);
    apply(x);
    x->editor->fit(x->sampler->instrument());
    out_sel(x);
    out_edump(x, "ilmwepf");
}

// The audition ends: what plays now stays (an edit, a load, a save ...).
void wave_settle(t_eps* x) {
    t_eps::Wave& W = *x->wave;
    if (!W.other) return;
    trash_sampler(x, W.other);
    W.other = nullptr;
    W.showingOld = false;
    out_wavestate(x, "idle", "");
}

void rs_start(t_eps* x);

void wave_run(t_eps* x) {
    t_eps::Wave& W = *x->wave;
    Recorder& R = *x->rec;
    if (!x->sampler) { pd_error(x, "eps~: cmd: no instrument"); return; }
    if (R.waiting || x->loader->state.load() != 0 || W.rs.phase) { pd_error(x, "eps~: cmd: busy"); return; }
    if (R.state != Recorder::Off && R.state != Recorder::Level) { pd_error(x, "eps~: cmd: the recorder is busy"); return; }
    if (static_cast<eps::WaveCmd>(W.cmd) == eps::WaveCmd::ResampleFx) { rs_start(x); return; }
    wave_settle(x);
    auto base = std::make_shared<eps::Instrument>(x->sampler->instrument());
    auto res = std::make_shared<Recorder::Result>();
    R.result = res;
    const int layer = x->editor->layer, ws = x->editor->ws;
    const eps::WaveCmd cmd = static_cast<eps::WaveCmd>(W.cmd);
    const eps::WaveArgs args = W.args;
    R.job = [base, res, layer, ws, cmd, args](eps::Instrument& out, std::string& err) {
        int sel = ws, selLayer = layer;
        if (!eps::waveCommand(*base, layer, ws, cmd, args, sel, err, &selLayer)) return false;
        std::vector<uint8_t> file;
        if (!eps::buildInstrument(*base, file, err)) return false;
        if (!eps::parseInstrument(file.data(), file.size(), base->name, out, err)) return false;
        res->layer = cmd == eps::WaveCmd::CopyWs ? args.toLayer : selLayer;
        res->ws = sel;
        return true;
    };
    x->jobkind = 2;
    R.waiting = true;
    out_wavestate(x, "busy", eps::waveCmdName(cmd));
    out_display(x, eps::waveCmdName(cmd), "DATA BEING PROCESSED");
    clock_delay(x->poll, 5);
}


// ---- RESAMPLE WITH EFFECT (COMMAND/Wave, as on the EPS-16 PLUS) ------------------------------
// The selected wavesample plays on one key (only it, whatever the key ranges), its output with
// the effect is recorded for the time set (key up when its data has played once), from the
// left, the right or both outputs; the recording replaces the target wavesample (the selected
// one, or WS n set with "cmd ws n": on the EPS a wavesample of the same instrument, NEW WS makes
// one), root key = the key played (C4 when the layer plays NO PITCH), the rate of the source.
// Then KEEP=OLD NEW as after every command. Keys are ignored meanwhile, CANCEL stops it.
// The layer (position) whose keys play wavesample ws, else `fallback`.
int layerOf(const eps::Instrument& in, int ws, int fallback) {
    if (fallback >= 0 && fallback < int(in.layers.size()))
        for (uint8_t k : in.layers[size_t(fallback)].keyMap) if (k == ws) return fallback;
    for (size_t l = 0; l < in.layers.size(); ++l)
        for (uint8_t k : in.layers[l].keyMap) if (k == ws) return int(l);
    return fallback;
}

void rs_restore(t_eps* x) {
    Recorder& R = *x->rec;
    const auto& S = x->wave->rs;
    R.input = S.input;
    R.thresh = S.thresh;
    R.level = rec_level(R.thresh);
    R.pre = S.pre;
    R.dest = S.dest;
    R.rsOut = 0;
}

void rs_end(t_eps* x, bool place) {
    t_eps::Wave& W = *x->wave;
    Recorder& R = *x->rec;
    auto& S = W.rs;
    if (!S.phase) return;
    clock_unset(x->rsclock);
    if (x->sampler) x->sampler->noteOff(S.key);
    S.phase = 0;
    const bool recorded = R.state == Recorder::Recording && R.len >= 16;
    R.buf.resize(recorded ? R.len : 0);
    R.ring.clear();
    R.state = Recorder::Off;
    rs_restore(x);
    const char* name = eps::waveCmdName(eps::WaveCmd::ResampleFx);
    if (!place || !recorded || !x->sampler) {
        R.buf.clear();
        out_recstate(x, place ? "nothing_recorded" : "cancelled");
        out_wavestate(x, "idle", place ? "NOTHING_RECORDED" : "CANCELLED");
        out_display(x, name, place ? "NOTHING RECORDED" : "CANCELLED");
        return;
    }
    out_recstate(x, "-");
    auto base = std::make_shared<eps::Instrument>(x->sampler->instrument());
    auto rec = std::make_shared<std::vector<float>>(std::move(R.buf));
    R.buf.clear();
    auto res = std::make_shared<Recorder::Result>();
    R.result = res;
    const int layer = S.layer, target = S.target, idx = S.rateIndex, root = S.root;
    const double from = R.recSr, to = eps::sampleRateOfIndex(idx);
    const bool filter = R.filter;
    R.job = [base, rec, res, layer, target, idx, from, to, root, filter](eps::Instrument& out, std::string& err) {
        const std::vector<int16_t> pcm = eps::resampleRecording(*rec, from, to, filter);
        int layerOut = layer;
        const int n = eps::placeRecording(*base, eps::RecordDest::Replace, layer, target, pcm, idx, root, layerOut, err);
        if (!n) return false;
        std::vector<uint8_t> file;
        if (!eps::buildInstrument(*base, file, err)) return false;
        if (!eps::parseInstrument(file.data(), file.size(), base->name, out, err)) return false;
        res->layer = layerOut;
        res->ws = n;
        return true;
    };
    x->jobkind = 2;
    R.waiting = true;
    out_wavestate(x, "busy", name);
    out_display(x, name, "DATA BEING PROCESSED");
    clock_delay(x->poll, 5);
}

void rs_tick(t_eps* x) {
    auto& S = x->wave->rs;
    if (S.phase == 1) {                          // the data has played once: key up, the tail
        if (x->sampler) x->sampler->noteOff(S.key);
        S.phase = 2;
        clock_delay(x->rsclock, std::max(1.0, S.totalMs - S.heldMs));
        return;
    }
    if (S.phase == 2) rs_end(x, true);
}

void rs_start(t_eps* x) {
    t_eps::Wave& W = *x->wave;
    Recorder& R = *x->rec;
    const eps::WaveArgs& A = W.args;
    auto& S = W.rs;
    const char* name = eps::waveCmdName(eps::WaveCmd::ResampleFx);
    const eps::Instrument& in = x->sampler->instrument();
    const int layer = x->editor->layer, src = x->editor->ws;
    auto it = in.waveSamples.find(src);
    if (layer < 0 || layer >= int(in.layers.size()) || it == in.waveSamples.end()) {
        out_display(x, name, "SELECT A WAVESAMPLE");
        pd_error(x, "eps~: resample_fx: no wavesample selected");
        return;
    }
    const int target = A.toWs > 0 ? A.toWs : src;
    if (!in.waveSamples.count(target)) {
        out_display(x, name, "NO WS " + std::to_string(target));
        pd_error(x, "eps~: resample_fx: no wavesample %d (NEW WS makes one)", target);
        return;
    }
    const eps::WaveSample& w = it->second;
    const eps::WaveSample& data = w.copyOfWaveSample && in.waveSamples.count(w.copyOfWaveSample)
                                      ? in.waveSamples.at(w.copyOfWaveSample) : w;
    S.key = A.rsKey > 20 ? A.rsKey : w.rootNote;
    S.layer = layerOf(in, target, layer);
    S.root = in.layers[size_t(S.layer)].pitchTable == 1 ? 60 : S.key;          // NO PITCH: C4
    S.src = src;
    S.target = target;
    S.rateIndex = data.sampleRateIndex;
    S.totalMs = A.rsTime * 100.0;
    // the data once at the pitch of the key (as the sampler plays it: root and sample rate)
    const double rate = data.sampleRate ? data.sampleRate : eps::sampleRateOfIndex(data.sampleRateIndex);
    const double len = w.sampleEnd > w.sampleStart ? double(w.sampleEnd - w.sampleStart) : 0.0;
    const double ms = rate > 0 ? 1000.0 * len / rate / std::pow(2.0, (S.key - w.rootNote) / 12.0) : S.totalMs;
    S.heldMs = std::clamp(ms, 1.0, S.totalMs);
    S.input = R.input;
    S.thresh = R.thresh;
    S.pre = R.pre;
    S.dest = R.dest;
    R.input = 4;
    R.thresh = 0;
    R.pre = 0;
    R.rsOut = A.rsOut;
    wave_settle(x);
    x->sampler->allNotesOff();
    rec_start(x);
    if (R.state != Recorder::Recording) { rs_restore(x); return; }
    S.phase = 1;
    x->sampler->noteOnWs(S.key, 127, layer, src);
    clock_delay(x->rsclock, S.heldMs);
    out_wavestate(x, "busy", name);
    out_display(x, name, "RESAMPLING");
}

void wave_command(t_eps* x, int argc, t_atom* argv) {
    t_eps::Wave& W = *x->wave;
    eps::WaveArgs& A = W.args;
    if (argc < 1) return;
    const int cnt = static_cast<int>(eps::WaveCmd::Count);
    if (argv[0].a_type == A_FLOAT) {                     // cmd n: the command by number
        W.cmd = std::clamp(static_cast<int>(atom_getfloat(argv)), 0, cnt - 1);
        out_waveset(x);
        out_display(x, "Command", eps::waveCmdName(static_cast<eps::WaveCmd>(W.cmd)));
        return;
    }
    const std::string w = atom_getsymbol(argv)->s_name;
    const int n = argc > 1 ? static_cast<int>(atom_getfloat(argv + 1)) : 0;
    int named = -1;
    for (int i = 0; i < cnt; ++i)
        if (w == eps::waveCmdName(static_cast<eps::WaveCmd>(i))) named = i;
    if (named >= 0) {                                    // cmd crossfade: the command by name
        W.cmd = named;
    } else if (w == "step") {
        W.cmd = ((W.cmd + (argc > 1 ? n : 1)) % cnt + cnt) % cnt;
    } else if (w == "range") {
        A.range = static_cast<eps::WaveRange>(std::clamp(n, 0, 3));
    } else if (w == "depth") {
        A.depth = std::clamp(n, 0, 5);
    } else if (w == "zone") {
        A.zone = std::clamp(n, 1, 99);
    } else if (w == "sstart") {
        A.scaleStart = std::clamp(n, 0, 200);
    } else if (w == "send") {
        A.scaleEnd = std::clamp(n, 0, 200);
    } else if (w == "rate") {
        A.rate = std::clamp(n, 0, 6);
    } else if (w == "balance") {
        A.balance = std::clamp(n, -127, 127);
    } else if (w == "clip") {
        A.clipPrevent = n != 0;
    } else if (w == "frames") {
        A.twFrames = std::clamp(n, 8, 64);
    } else if (w == "cycle") {
        A.twCycle = std::clamp(n, 0, 2);
    } else if (w == "morphws") {                    // MORPH: these wavesamples (none: the layer's)
        A.morphWs.clear();
        for (int i = 1; i < argc && A.morphWs.size() < 5; ++i) A.morphWs.push_back(static_cast<int>(atom_getfloat(argv + i)));
    } else if (w == "twmode") {
        A.twMode = std::clamp(n, 0, 2);
    } else if (w == "rskey") {
        A.rsKey = std::clamp(n, 20, 108);
    } else if (w == "rstime") {
        A.rsTime = std::clamp(n, 1, 300);
    } else if (w == "rsout") {
        A.rsOut = std::clamp(n, 0, 2);
    } else if (w == "smooth") {
        A.smooth = std::clamp(n, 0, 4);
    } else if (w == "layer") {
        A.toLayer = std::clamp(n, 1, 8) - 1;
    } else if (w == "data") {
        A.withData = n != 0;
    } else if (w == "ws") {
        A.toWs = std::clamp(n, 0, 127);
    } else if (w == "do") {
        wave_run(x);
        return;
    } else if (w == "old" || w == "new") {
        if (W.other && W.showingOld != (w == "old")) wave_swap(x);
        if (W.other) {
            out_wavestate(x, W.showingOld ? "old" : "new", "KEEP=OLD_NEW");
            out_display(x, eps::waveCmdName(static_cast<eps::WaveCmd>(W.cmd)), "KEEP=OLD NEW");
        }
        return;
    } else if (w == "keep" || w == "cancel") {
        if (w == "cancel" && W.rs.phase) { rs_end(x, false); return; }
        if (!W.other) return;
        if (W.showingOld == (w == "keep")) wave_swap(x);     // keep: NEW plays, cancel: OLD
        const bool kept = w == "keep";
        wave_settle(x);
        out_display(x, eps::waveCmdName(static_cast<eps::WaveCmd>(W.cmd)), kept ? "COMMAND COMPLETED" : "CANCELLED");
        return;
    } else if (w == "status") {
    } else {
        pd_error(x, "eps~: cmd: no command or setting '%s'", w.c_str());
        return;
    }
    out_waveset(x);
    if (named >= 0 || w == "step") out_display(x, "Command", eps::waveCmdName(static_cast<eps::WaveCmd>(W.cmd)));
}

// ---- the Launchkey surface -----------------------------------------------------------

std::string part_name(t_eps* x, int k);
struct PtRange { int lo, hi; };
// ---- pitch tables (CMD after PITCH, page E23) ---------------------------------------------

std::string pt_note_name(int n) {
    static const char* const k[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return std::string(k[((n % 12) + 12) % 12]) + std::to_string(n / 12 - 1);
}

// The Scala files: *.scl in the library folder SCALES (any case), sorted; a .kbm of the same
// name beside one is its keyboard mapping.
std::vector<std::string> g_scala;
std::string g_scalaDir = "\x01";          // the library they were read from
void pt_scan_scala() {
    g_scalaDir = g_lib_dir;
    g_scala.clear();
#ifndef _WIN32
    if (g_lib_dir.empty()) return;
    std::string folder;
    if (DIR* d = opendir(g_lib_dir.c_str())) {
        while (dirent* e = readdir(d))
            if (lower(e->d_name) == "scales") folder = e->d_name;
        closedir(d);
    }
    if (folder.empty()) return;
    if (DIR* d = opendir(join(g_lib_dir, folder).c_str())) {
        while (dirent* e = readdir(d)) {
            const std::string n = lower(e->d_name);
            if (n.size() > 4 && n.compare(n.size() - 4, 4, ".scl") == 0) g_scala.push_back(join(folder, e->d_name));
        }
        closedir(d);
    }
    std::sort(g_scala.begin(), g_scala.end(), [](const std::string& a, const std::string& b) { return lower(a) < lower(b); });
#endif
}
void pt_scala_check() { if (g_scalaDir != g_lib_dir) pt_scan_scala(); }
std::string pt_scala_name(int k) {
    if (k < 0 || k >= int(g_scala.size())) return "NO SCALA FILES";
    std::string n = g_scala[size_t(k)];
    const size_t sl = n.find_last_of('/');
    if (sl != std::string::npos) n = n.substr(sl + 1);
    return n.size() > 4 ? n.substr(0, n.size() - 4) : n;
}

// The table the selected layer plays (null: none) and the note of a key in it.
const eps::PitchTable* pt_table(t_eps* x) {
    if (!x->sampler) return nullptr;
    const eps::Instrument& in = x->sampler->instrument();
    const int t = eps::layerPitchTable(in, x->editor->layer);
    return t >= 0 ? &in.pitchTables[t] : nullptr;
}
double pt_note_of(t_eps* x, int key) {
    const eps::PitchTable* t = pt_table(x);
    return t && key >= 21 && key <= 108 ? t->note(key - 21) : double(key);
}

// The commands of the CMD page after PITCH (in the order of lk_cmds(3)) and the arguments
// each one shows on encoders 2-5 (the cells range, depth, zone, sstart).
enum { kPtEdit, kPtCopy, kPtDelete, kPtExtra, kPtEqual, kPtScale, kPtScala, kPtRestore };
const char* pt_arg(int cmd, const std::string& cell) {
    static const char* const kArgs[8][4] = {
        {"", "", "", ""}, {"pttrack", "", "", ""}, {"", "", "", ""}, {"ptlo", "pthi", "", ""},
        {"ptsteps", "ptint", "ptroot", ""}, {"ptdegs", "ptdeg", "ptdegint", "ptroot"},
        {"ptfile", "ptroot", "", ""}, {"", "", "", ""}};
    static const char* const kCells[4] = {"range", "depth", "zone", "sstart"};
    if (cmd < 0 || cmd > 7) return "";
    for (int i = 0; i < 4; ++i)
        if (cell == kCells[i]) return kArgs[cmd][i];
    return "";
}
PtRange pt_range(const std::string& k) {
    const int ints = int(eps::intervalList().size());
    if (k == "pttrack") return {1, 8};
    if (k == "ptsteps") return {1, 88};
    if (k == "ptint" || k == "ptdegint") return {0, ints - 1};
    if (k == "ptdegs") return {1, 24};
    if (k == "ptfile") { pt_scala_check(); return {0, std::max(0, int(g_scala.size()) - 1)}; }
    if (k == "src" || k == "note" || k == "ptlo" || k == "pthi" || k == "ptroot") return {21, 108};
    if (k == "ptdeg") return {1, 24};
    if (k == "frac") return {0, 63};
    return {0, 0};
}
int pt_value(t_eps* x, const std::string& k) {
    const PTab& P = *x->ptab;
    if (k == "pttrack") return P.track;
    if (k == "ptlo") return P.lo;
    if (k == "pthi") return P.hi;
    if (k == "ptsteps") return P.steps;
    if (k == "ptint") return P.interval;
    if (k == "ptroot") return P.root;
    if (k == "ptdegs") return int(P.deg.size());
    if (k == "ptdeg") return P.degPick + 1;
    if (k == "ptdegint") return P.deg[size_t(std::clamp(P.degPick, 0, int(P.deg.size()) - 1))];
    if (k == "ptfile") return P.file;
    if (k == "src") return P.src;
    const double n = pt_note_of(x, P.src);
    if (k == "note") return int(std::floor(n + 1e-9));
    if (k == "frac") return int(std::lround((n - std::floor(n + 1e-9)) * 64.0)) & 63;
    return 0;
}
std::string pt_text(t_eps* x, const std::string& k, bool& names) {
    const int v = pt_value(x, k);
    names = false;
    if (k == "pttrack") return "TRACK " + std::to_string(v);
    if (k == "ptlo" || k == "pthi" || k == "ptroot" || k == "src" || k == "note") return pt_note_name(v);
    if (k == "ptint" || k == "ptdegint") { names = true; return eps::intervalText(v); }
    if (k == "ptdeg") {
        const int iv = x->ptab->deg[size_t(std::clamp(v - 1, 0, int(x->ptab->deg.size()) - 1))];
        const auto& L = eps::intervalList();
        return std::to_string(v) + ": " + (iv >= 0 && iv < int(L.size()) ? std::to_string(L[size_t(iv)].num) + "/" + std::to_string(L[size_t(iv)].den) : "--");
    }
    if (k == "ptfile") { names = true; return pt_scala_name(v); }
    if (k == "frac") return std::to_string(int(std::lround(v * 100.0 / 64.0))) + " CENTS";
    return std::to_string(v);
}

#include "eps_lk.inc"
void eps_note(t_eps* x, t_float note, t_float velocity);
#include "eps_lcx.inc"

// ptable ...: the pitch table commands for the selected layer (see the help).
void pt_keep(t_eps* x) {                         // the tables before a change, for RESTORE
    PTab& P = *x->ptab;
    const eps::Instrument& in = x->sampler->instrument();
    for (int i = 0; i < 8; ++i) P.before[i] = in.pitchTables[i];
    P.beforeLayers.clear();
    for (const eps::Layer& l : in.layers) P.beforeLayers.push_back(l.pitchTable);
    P.has = true;
}
void pt_changed(t_eps* x) {
    x->sampler->editInstrument().pitchTablesSet = true;
    out_edump(x, "l");
}
void pt_show_key(t_eps* x) {
    const PTab& P = *x->ptab;
    const double n = pt_note_of(x, P.src);
    const int c = int(std::lround((n - std::floor(n + 1e-9)) * 64.0)) & 63;
    out_display(x, "KEY " + pt_note_name(P.src), "= " + pt_note_name(int(std::floor(n + 1e-9))) + " " +
                std::to_string(int(std::lround(c * 100.0 / 64.0))) + " CENTS");
}
// The layer's table, made if there is none (false: NO MORE PITCH TABLES, shown).
eps::PitchTable* pt_need(t_eps* x) {
    eps::Instrument& in = x->sampler->editInstrument();
    int t = -1;
    std::string err;
    if (!eps::createPitchTable(in, x->editor->layer, t, err)) { out_display(x, "PITCH TABLE", err); return nullptr; }
    return &in.pitchTables[t];
}
void ptable_command(t_eps* x, int argc, t_atom* argv) {
    if (argc < 1 || argv[0].a_type != A_SYMBOL || !x->sampler) return;
    PTab& P = *x->ptab;
    const std::string w = atom_getsymbol(argv)->s_name;
    auto num = [&](int i, int def) { return argc > i ? static_cast<int>(atom_getfloat(argv + i)) : def; };
    const int ints = int(eps::intervalList().size());
    std::string err;
    wave_settle(x);
    eps::Instrument& in = x->sampler->editInstrument();
    if (w == "src") { P.src = std::clamp(num(1, P.src), 21, 108); pt_show_key(x); return; }
    if (w == "track") { P.track = std::clamp(num(1, 1), 1, kParts); return; }
    if (w == "lo") { P.lo = std::clamp(num(1, P.lo), 21, 108); return; }
    if (w == "hi") { P.hi = std::clamp(num(1, P.hi), 21, 108); return; }
    if (w == "steps") { P.steps = std::clamp(num(1, 12), 1, 88); return; }
    if (w == "interval") { P.interval = std::clamp(num(1, P.interval), 0, ints - 1); out_display(x, "INTERVAL", eps::intervalText(P.interval)); return; }
    if (w == "root") { P.root = std::clamp(num(1, 60), 21, 108); return; }
    if (w == "degrees") {                        // the degrees of the scale (new ones: the octave)
        const int n = std::clamp(num(1, 12), 1, 24);
        P.deg.resize(size_t(n), eps::intervalIndex(2, 1));
        P.degPick = std::min(P.degPick, n - 1);
        return;
    }
    if (w == "degree") {                         // degree k (1..n) [interval]: show it, or set it
        P.degPick = std::clamp(num(1, 1), 1, int(P.deg.size())) - 1;
        if (argc > 2) P.deg[size_t(P.degPick)] = std::clamp(num(2, 0), 0, ints - 1);
        out_display(x, "DEGREE " + std::to_string(P.degPick + 1), eps::intervalText(P.deg[size_t(P.degPick)]));
        return;
    }
    if (w == "file") {
        pt_scala_check();
        P.file = std::clamp(num(1, 0), 0, std::max(0, int(g_scala.size()) - 1));
        out_display(x, "SCALA", pt_scala_name(P.file));
        return;
    }
    if (w == "files") {                          // the Scala files: ptfiles k name ...
        pt_scan_scala();
        for (size_t i = 0; i < g_scala.size(); ++i) {
            t_atom a[2];
            SETFLOAT(&a[0], float(i));
            SETSYMBOL(&a[1], gensym(pt_scala_name(int(i)).c_str()));
            outlet_anything(x->info, gensym("ptfile"), 2, a);
        }
        return;
    }
    if (w == "edit") {                           // EDIT PITCH TABLE: the layer's, or a new one
        const bool had = eps::layerPitchTable(in, x->editor->layer) >= 0;
        if (!had) pt_keep(x);
        if (!pt_need(x)) return;
        if (!had) pt_changed(x);
        if (x->lk) lk_do(x, x->lk->setPage(eps::kAreas[eps::kAreaPTable].first));
        pt_show_key(x);
        return;
    }
    if (w == "note" || w == "frac" || w == "key") {   // the source key plays: note, 1/64 semitone
        eps::PitchTable* t = pt_table(x) ? pt_need(x) : nullptr;
        if (!t) { out_display(x, "PITCH TABLE", "NO EDIT PITCH TABLE"); return; }
        if (w == "key") P.src = std::clamp(num(1, P.src), 21, 108);
        const double n = t->note(P.src - 21);
        int note = int(std::floor(n + 1e-9)), frac = int(std::lround((n - note) * 64.0)) & 63;
        if (w == "note") note = std::clamp(num(1, note), 21, 108);
        if (w == "frac") frac = std::clamp(num(1, frac), 0, 63);
        if (w == "key") { note = std::clamp(num(2, note), 0, 127); frac = std::clamp(num(3, 0) * 64 / 100, 0, 63); }
        t->set(P.src - 21, note + frac / 64.0);
        pt_changed(x);
        pt_show_key(x);
        return;
    }
    if (w == "delete") {
        pt_keep(x);
        if (!eps::deletePitchTable(in, x->editor->layer, err)) { P.has = false; out_display(x, "PITCH TABLE", err); return; }
        pt_changed(x);
        out_display(x, "PITCH TABLE", "DELETED");
        return;
    }
    if (w == "copy") {                           // into the instrument of another track
        const int k = std::clamp(num(1, P.track), 1, kParts) - 1;
        eps::Sampler* to = k == x->sel ? x->sampler : x->parts[k].sampler;
        if (!to) { out_display(x, "COPY PITCH TABLE", "NO INSTRUMENT ON TRACK " + std::to_string(k + 1)); return; }
        int t = -1;
        eps::Instrument& dst = to->editInstrument();
        if (!eps::copyPitchTable(in, x->editor->layer, dst, t, err)) { out_display(x, "COPY PITCH TABLE", err); return; }
        out_display(x, "PITCH TABLE " + std::to_string(t + 1), "CREATED ON TRACK " + std::to_string(k + 1));
        return;
    }
    if (w == "restore") {                        // the tables before the last change (again: back)
        if (!P.has) { out_display(x, "PITCH TABLE", "NOTHING TO RESTORE"); return; }
        for (int i = 0; i < 8; ++i) std::swap(P.before[i], in.pitchTables[i]);
        for (size_t l = 0; l < in.layers.size() && l < P.beforeLayers.size(); ++l)
            std::swap(P.beforeLayers[l], in.layers[l].pitchTable);
        pt_changed(x);
        out_display(x, "PITCH TABLE", "RESTORED");
        return;
    }
    // the commands that make the whole table: the layer's (made if it has none)
    if (w != "extrapolate" && w != "equal" && w != "scale" && w != "scala") {
        pd_error(x, "eps~: ptable: unknown %s", w.c_str());
        return;
    }
    if (w == "extrapolate" && argc > 2) { P.lo = std::clamp(num(1, P.lo), 21, 108); P.hi = std::clamp(num(2, P.hi), 21, 108); }
    if (w == "equal" && argc > 1) {
        P.steps = std::clamp(num(1, P.steps), 1, 88);
        if (argc > 2) P.interval = std::clamp(num(2, P.interval), 0, ints - 1);
        if (argc > 3) P.root = std::clamp(num(3, P.root), 21, 108);
    }
    if ((w == "scale") && argc > 1) P.root = std::clamp(num(1, P.root), 21, 108);
    if (w == "scala" && argc > 1) { P.file = num(1, P.file); if (argc > 2) P.root = std::clamp(num(2, P.root), 21, 108); }
    std::string scl, kbm, label;
    if (w == "scala") {
        pt_scala_check();
        if (P.file < 0 || P.file >= int(g_scala.size())) { out_display(x, "LOAD SCALA", "NO SCALA FILES"); return; }
        const std::string path = join(g_lib_dir, g_scala[size_t(P.file)]);
        const std::vector<uint8_t> a = read_whole(path), b = read_whole(path.substr(0, path.size() - 4) + ".kbm");
        scl.assign(a.begin(), a.end());
        kbm.assign(b.begin(), b.end());
        std::vector<double> dg;
        std::string desc;
        if (!eps::parseScala(scl, dg, desc, err)) { out_display(x, "LOAD SCALA", err); return; }
    }
    pt_keep(x);
    eps::PitchTable* t = pt_need(x);
    if (!t) { P.has = false; return; }
    eps::PitchTable keep = *t;
    bool ok = true;
    if (w == "extrapolate") {
        ok = eps::extrapolatePitchTable(*t, P.lo, P.hi, err);
        label = "EXTRAPOLATED";
    } else if (w == "equal") {
        const auto& L = eps::intervalList();
        eps::equalPitchTable(*t, P.steps, L[size_t(std::clamp(P.interval, 0, ints - 1))].cents(), P.root);
        label = std::to_string(P.steps) + " OF " + std::to_string(L[size_t(P.interval)].num) + "/" + std::to_string(L[size_t(P.interval)].den);
        t->name = eps::ensoniqName(std::to_string(P.steps) + " EQ " + std::to_string(L[size_t(P.interval)].num) + "/" + std::to_string(L[size_t(P.interval)].den));
    } else if (w == "scale") {
        std::vector<double> dg;
        for (int i : P.deg) dg.push_back(eps::intervalList()[size_t(std::clamp(i, 0, ints - 1))].cents());
        eps::scalePitchTable(*t, dg, P.root);
        label = std::to_string(P.deg.size()) + " DEGREES";
        t->name = "SCALE " + std::to_string(P.deg.size());
    } else {
        ok = eps::scalaPitchTable(*t, scl, kbm, P.root, err);
        label = pt_scala_name(P.file) + (kbm.empty() ? "" : " +KBM");
        t->name = eps::ensoniqName(pt_scala_name(P.file));
    }
    if (!ok) { *t = keep; P.has = false; out_display(x, "PITCH TABLE", err); return; }
    pt_changed(x);
    out_display(x, "PITCH TABLE", label);
}

// ---- SysEx with a real EPS ---------------------------------------------------------

// A name not yet used in the folder shown: the name itself, else with a number.
std::string unused_name(t_eps* x, const std::string& want) {
    const std::vector<BItem> v = folder_items(*x->bfile, *x->bdir);
    auto used = [&v](const std::string& n) {
        for (const BItem& it : v) if (it.name == spaces_to_underscore(n)) return true;
        return false;
    };
    const std::string base = eps::ensoniqName(want.empty() ? "FROM EPS" : want);
    if (!used(base)) return base;
    for (int k = 1; k < 1000; ++k) {
        const std::string suf = " " + std::to_string(k);
        std::string b = base;
        while (!b.empty() && b.size() + suf.size() > 12) b.pop_back();
        while (!b.empty() && b.back() == ' ') b.pop_back();
        if (!used(b + suf)) return b + suf;
    }
    return base;
}

// A fetched instrument file as a new file in the folder shown, then loaded.
bool store_fetched(t_eps* x, const std::string& want, std::vector<uint8_t> data, std::string& err) {
    const std::string name = unused_name(x, want);
    for (int i = 0; i < 12; ++i) data[size_t(10 + 2 * i)] = static_cast<uint8_t>(i < static_cast<int>(name.size()) ? name[size_t(i)] : ' ');
    const LibFile* lf = x->bfile->empty() ? nullptr : lib_file(*x->bfile);
    LibEntry ne;
    if (lf && lf->image) {
        const std::string img = join(g_lib_dir, *x->bfile);
        eps::Volume vol;
        if (!vol.open(img, err)) return false;
        vol.setJournal(img + ".undo");
        uint32_t dir = 3;
        int slot = -1;
        bool exists = false;
        if (!vol.dirOfPath(*x->bdir, false, dir, err) ||
            !vol.writeFile(dir, name, eps::kInstrument, data, -1, slot, exists, err)) return false;
        char num[8];
        std::snprintf(num, sizeof num, "%02d", slot);
        ne.file = *x->bfile;
        ne.path = x->bdir->empty() ? num : *x->bdir + " " + num;
    } else {
        ne.file = rel_join(*x->bdir, spaces_to_underscore(name) + ".efe");
        if (!eps::writeEfe(join(g_lib_dir, ne.file), name, eps::kInstrument, data, err)) return false;
    }
    scan_library(g_lib_dir);
    const int li = lib_index(ne.file, ne.path, 0);
    out_value(x, "presets", static_cast<t_float>(g_lib.size()));
    if (li >= 0) select_library(x, li);
    return true;
}

void eps_sx_tick(t_eps* x) {
    if (!x->sysex) return;
    const double now = clock_gettimesince(0) / 1000.0;
    x->sysex->tick(now);
    if (x->sysex->percent != x->sxpct) {
        x->sxpct = x->sysex->percent;
        t_atom a[2];
        SETSYMBOL(&a[0], gensym(x->sysex->step.c_str()));
        SETFLOAT(&a[1], x->sxpct);
        outlet_anything(x->info, gensym("sysex"), 2, a);
        out_display(x, "SysEx " + std::to_string(x->sxpct) + "%", x->sysex->step);
    }
    std::string err;
    switch (x->sysex->takeDone()) {
    case eps::SysexLink::Done::Instrument:
        if (!store_fetched(x, x->sysex->name, x->sysex->file, err)) {
            pd_error(x, "eps~: fetch: %s", err.c_str());
            out_display(x, "Not saved", err);
        }
        outlet_anything(x->info, gensym("fetched"), 0, nullptr);
        break;
    case eps::SysexLink::Done::WaveSample: {
        eps::WaveSample ws;
        ws.sampleRate = x->sysex->sampleRate;
        const std::string fn = join(g_lib_dir, spaces_to_underscore(eps::ensoniqName(x->sysex->name)) + ".wav");
        if (!eps::writeWav(fn, ws, x->sysex->pcm, err)) pd_error(x, "eps~: fetchws: %s", err.c_str());
        else { post("eps~: wavesample %s -> %s", x->sysex->name.c_str(), fn.c_str()); out_display(x, "Fetched", x->sysex->name); }
        outlet_anything(x->info, gensym("fetched"), 0, nullptr);
        break;
    }
    case eps::SysexLink::Done::Sent:
        out_display(x, "Sent", "to the EPS");
        outlet_anything(x->info, gensym("sent"), 0, nullptr);
        break;
    case eps::SysexLink::Done::Error:
        pd_error(x, "eps~: SysEx: %s", x->sysex->error.c_str());
        out_display(x, "SysEx failed", x->sysex->error);
        break;
    case eps::SysexLink::Done::None:
        break;
    }
    if (x->sysex->busy()) clock_delay(x->sxclock, 20);
}

// ---- the instrument locations 1-8 ------------------------------------------------------

std::string part_name(t_eps* x, int k) {
    if (!x->parts[k].plugin.empty()) {           // a plugin: its name (and preset, as reported)
        std::string up = x->parts[k].plugin;
        for (char& c : up) c = char(std::toupper(static_cast<unsigned char>(c)));
        return x->parts[k].name.empty() ? up : up + " " + x->parts[k].name;
    }
    const std::string& n = k == x->sel ? *x->name : x->parts[k].name;
    return part_sampler(x, k) && !n.empty() ? n : "EMPTY";
}

// inst k name channel: one location; instsel k: the selected one
void out_part(t_eps* x, int k) {
    t_atom a[3];
    SETFLOAT(&a[0], k + 1);
    SETSYMBOL(&a[1], gensym(spaces_to_underscore(part_name(x, k)).c_str()));
    SETFLOAT(&a[2], x->parts[k].channel);
    outlet_anything(x->info, gensym("inst"), 3, a);
    if (k == x->sel) outlet_anything(x->info, gensym("instcur"), 2, a + 1);   // the editor
}

// Select location k (as an INSTRUMENT button): what was selected keeps playing on its channel.
bool select_part(t_eps* x, int k) {
    if (k < 0 || k >= kParts) return false;
    x->fxt->on = false;                              // a track chosen: off the FX track
    const std::string label = "INST " + std::to_string(k + 1);
    if (k == x->sel) { out_display(x, label, part_name(x, k)); return true; }
    if (x->loader->state.load() != 0 || x->pending || x->rec->waiting || x->rec->state != Recorder::Off) {
        out_display(x, label, "busy: loading or sampling");
        return false;
    }
    wave_settle(x);                                  // KEEP: what plays
    t_eps::Fx& F = *x->fx;
    fx_park(x);
    Part& o = x->parts[x->sel];
    o.sampler = x->sampler;
    o.entry = *x->entry;
    o.name = *x->name;
    o.source = x->source;
    o.index = x->index;
    std::copy(x->value, x->value + kCtlCount, o.value);
    o.wheel = x->wheel; o.bend = x->bend; std::copy(x->ctl, x->ctl + 3, o.ctl); o.sustain = x->sustain;
    o.fxInst = F.inst;
    o.fxInstSet = F.instSet;
    Part& p = x->parts[k];
    x->sampler = p.sampler;
    p.sampler = nullptr;
    *x->entry = p.entry;
    *x->name = p.name;
    x->source = p.source;
    x->index = p.index;
    std::copy(p.value, p.value + kCtlCount, x->value);
    x->wheel = p.wheel; x->bend = p.bend; std::copy(p.ctl, p.ctl + 3, x->ctl); x->sustain = p.sustain;
    F.inst = p.fxInst;
    F.instSet = p.fxInstSet;
    x->sel = k;
    if (F.mode == 1) fx_play(x);                     // FX=INST: the selected instrument's effect
    else fx_page_out(x);
    for (int& v : x->shown) v = INT32_MIN;           // the controller layer follows
    report(x);
    if (x->sampler) {
        x->editor->fit(x->sampler->instrument());
        out_sel(x);
        out_edump(x, "ilmwepf");
    }
    out_value(x, "instsel", k + 1);
    out_part(x, k);
    out_display(x, label, part_name(x, k));
    lk_refresh(x, true);
    return true;
}

// DELETE INSTRUMENT: location k empty (its notes stop).
void delete_part(t_eps* x, int k, bool quiet) {
    if (k == x->sel) {
        if (x->loader->state.load() != 0) return;
        wave_settle(x);
        if (x->sampler) {
            std::lock_guard<std::mutex> g(x->loader->m);
            x->loader->trash.emplace_back(x->sampler);
        }
        x->sampler = nullptr;
        *x->name = "";
        *x->entry = LibEntry();
        x->source = kNone;
        x->fx->inst.clear();
        x->fx->instSet = false;
        if (x->fx->mode == 1) fx_play(x);
    } else {
        Part& p = x->parts[k];
        if (p.sampler) {
            std::lock_guard<std::mutex> g(x->loader->m);
            x->loader->trash.emplace_back(p.sampler);
        }
        p.sampler = nullptr;
        p.name.clear();
        p.fxInst.clear();
        p.fxInstSet = false;
    }
    out_part(x, k);
    if (!quiet) out_display(x, "INST " + std::to_string(k + 1), "deleted");
}

// A MIDI message for a location that is not selected (on its channel).
// Track k holds plugin nm ("" none): its EPS instrument goes, epsp.i~ makes / removes the plugin.
// The user bank of a plugin in the project folder (the folder of the patch that holds epsp.i~,
// as every <inst>.i~ keeps its bank): juno junouser-bank.syx, tx81z txuser-bank.syx, poly800
// p8user-bank.txt, the same files as the instruments on their own. "" for the bare eps~.
std::string plug_bank(const t_eps* x, const std::string& nm) {
    const std::string& lh = *x->libhome;
    if (lh.empty() || lh.rfind('/') == std::string::npos) return "";
    const std::string home = lh.substr(0, lh.rfind('/'));
    if (nm == "juno") return home + "/junouser-bank.syx";
    if (nm == "tx81z") return home + "/txuser-bank.syx";
    if (nm == "poly800") return home + "/p8user-bank.txt";
    return "";
}

// plugctl / plugwrite k <word> <file>
void plug_file_msg(t_eps* x, int k, const char* sel, const char* word, const std::string& file) {
    t_atom a[3];
    SETFLOAT(&a[0], k + 1);
    SETSYMBOL(&a[1], gensym(word));
    SETSYMBOL(&a[2], gensym(file.c_str()));
    outlet_anything(x->info, gensym(sel), 3, a);
}

// A plugin track's sound into its own user bank, the bank file in the project folder (plug_bank;
// the bare eps~: where the plugin keeps it). slot: that user slot (SAVE: NAME?); -1: the slot
// played or stored last (poly800: the one played, else the first).
void plug_store(t_eps* x, int slot) {
    Part& P = x->parts[x->sel];
    const std::string bank = plug_bank(x, P.plugin);
    if (P.plugin == "poly800") {                      // p8user: store u, then the file
        const int u = slot >= 0 ? slot : P.pidx >= 1000 ? P.pidx - 1000 : 0;
        t_atom a[4];
        SETFLOAT(&a[0], x->sel + 1);
        SETSYMBOL(&a[1], gensym("store"));
        SETFLOAT(&a[2], u);
        outlet_anything(x->info, gensym("plugusr"), 3, a);
        plug_file_msg(x, x->sel, "plugwrite", "write", bank.empty() ? "p8user-bank.txt" : bank);
        P.pidx = 1000 + u;
        P.name = plug_slot_name(P.plugin, u);
        out_part(x, x->sel);
        return;
    }
    t_atom a[3];
    SETFLOAT(&a[0], x->sel + 1);
    SETSYMBOL(&a[1], gensym("store"));
    if (slot >= 0) SETFLOAT(&a[2], slot);
    if (!bank.empty()) {                             // store, then the file
        // (tx81zn~ writes on store, into the file named last: name it first)
        if (P.plugin == "tx81z") plug_file_msg(x, x->sel, "plugctl", "userwrite", bank);
        outlet_anything(x->info, gensym("plugctl"), slot >= 0 ? 3 : 2, a);
        if (P.plugin != "tx81z") plug_file_msg(x, x->sel, "plugctl", "userwrite", bank);
    } else {                                         // the bare eps~: the plugin's own save
        if (slot >= 0) outlet_anything(x->info, gensym("plugctl"), 3, a);
        SETSYMBOL(&a[1], gensym("save"));
        outlet_anything(x->info, gensym("plugctl"), 2, a);
    }
    if (slot >= 0) {
        P.pidx = 1000 + slot;
        P.name = plug_slot_name(P.plugin, slot);
        out_part(x, x->sel);
    }
}

void plug_set(t_eps* x, int k, const std::string& nm0) {
    const std::string nm = nm0 == "pdoly8" ? "poly800" : nm0;   // (its name before 2026-12-23)
    Part& P = x->parts[k];
    if (nm == P.plugin) return;
    if (!nm.empty() && part_sampler(x, k)) delete_part(x, k, true);
    P.plugin = nm;
    x->modDirty = true;                              // its CV routes (audio-rate plugins)
    P.name.clear();
    t_atom a[2];
    SETFLOAT(&a[0], k + 1);
    SETSYMBOL(&a[1], gensym(nm.empty() ? "-" : nm.c_str()));
    outlet_anything(x->info, gensym("plugin"), 2, a);
    P.pidx = -1;
    {   // its user bank from the project folder, when there is one (else as the plugin starts)
        const std::string bank = plug_bank(x, nm);
        if (!bank.empty() && std::ifstream(bank).good()) {
            if (nm == "poly800") plug_file_msg(x, k, "plugwrite", "read", bank);
            else plug_file_msg(x, k, "plugctl", "userread", bank);
        }
    }
    if (nm == "juno") {                              // its preset names, for the browser
        t_atom q[2];
        SETFLOAT(&q[0], k + 1);
        SETSYMBOL(&q[1], gensym("presets"));
        outlet_anything(x->info, gensym("plugctl"), 2, q);
    }
    out_part(x, k);
    if (k == x->sel) out_display(x, "TRACK " + std::to_string(k + 1), part_name(x, k));
    lk_refresh(x, true);
}

// Preset i of the plugin of the selected track, from the browser: plugctl k <message> or
// plugpre k i (poly800: its factory programs, made beside it) to epsp-slot.
void plug_preset(t_eps* x, int i) {
    const int k = x->sel;
    if (k < kPlugFirst) { out_display(x, "PLUGINS", "TRACKS 9-16 ONLY"); return; }
    const std::string p = plug_of_dir(*x->bdir);
    if (p.empty()) return;
    if (x->parts[k].plugin != p) plug_set(x, k, p);
    Part& P = x->parts[k];
    P.pidx = i;
    const std::vector<std::string>& ps = plug_presets(p);
    P.name = i >= 0 && i < int(ps.size()) ? ps[size_t(i)] : "";
    std::vector<t_atom> a(4);
    SETFLOAT(&a[0], k + 1);
    int na = 3;
    t_symbol* sel = gensym("plugctl");
    if (i >= 1000) {                                 // a slot of its user bank
        const int u = i - 1000;
        P.name = plug_slot_name(p, u);
        SETSYMBOL(&a[1], gensym("user"));
        SETFLOAT(&a[2], u);
        if (p == "poly800") { sel = gensym("plugusr"); SETFLOAT(&a[1], u); na = 2; }
    } else if (p == "juno") { SETSYMBOL(&a[1], gensym("preset")); SETFLOAT(&a[2], i); }
    else if (p == "tx81z") {
        char b[2] = {i < 128 ? "ABCD"[i / 32] : 'I', 0};
        SETSYMBOL(&a[1], gensym("bank"));
        SETSYMBOL(&a[2], gensym(b));
        SETFLOAT(&a[3], i % 32 + 1);
        na = 4;
    } else { sel = gensym("plugpre"); SETFLOAT(&a[1], i); na = 2; }
    outlet_anything(x->info, sel, na, a.data());
    out_part(x, k);
    out_display(x, "TRACK " + std::to_string(k + 1), part_name(x, k));
}

// The MIDI of a plugin track goes to its plugin, byte by byte: trkbyte k <byte> (outlet 3;
// epsp.i~ passes them to the plugin's MIDI inlet); notes and bend also as trknote / trkctl.
bool plug_midi(t_eps* x, int k, int status, int d1, int d2) {
    if (k < kPlugFirst || x->parts[k].plugin.empty()) return false;
    const int t = status & 0xF0;
    if (x->midilog == 1 && t != 0xB0) post("eps~ midi plug %9.1f trk %2d %s %3d %3d", clock_gettimesince(0), k + 1,
                                        t == 0x90 ? (d2 ? "on " : "off") : t == 0x80 ? "off" : "msg", d1, d2);
    const int b[3] = {status & 0xFF, d1 & 0x7F, d2 & 0x7F};
    t_atom a[2];
    SETFLOAT(&a[0], k + 1);
    for (int i = 0; i < (t == 0xC0 || t == 0xD0 ? 2 : 3); ++i) {
        SETFLOAT(&a[1], b[i]);
        outlet_anything(x->info, gensym("trkbyte"), 2, a);
    }
    // the same for a plugin that takes notes as lists: trknote k note vel, trkctl k bend -1..1
    if (t == 0x90 || t == 0x80) {
        t_atom m[3];
        SETFLOAT(&m[0], k + 1);
        SETFLOAT(&m[1], b[1]);
        SETFLOAT(&m[2], t == 0x80 ? 0 : b[2]);
        outlet_anything(x->info, gensym("trknote"), 3, m);
    } else if (t == 0xE0) {
        t_atom m[3];
        SETFLOAT(&m[0], k + 1);
        SETSYMBOL(&m[1], gensym("bend"));
        SETFLOAT(&m[2], ((b[2] << 7 | b[1]) - 8192) / 8192.f);
        outlet_anything(x->info, gensym("trkctl"), 3, m);
    }
    return true;
}

// MIDI OUT of track k: what it receives (notes, controllers, bend, pressure) also out on its
// channel (outlet 3 as bytes, as the thru), e.g. to a real instrument. 0: off.
void trk_mout(t_eps* x, int k, int status, int d1, int d2) {
    const int ch = x->parts[k].mout;
    const int t = status & 0xF0;
    if (!ch || t < 0x80 || t > 0xE0) return;
    outlet_float(x->info, t | ((ch - 1) & 0x0F));
    outlet_float(x->info, d1 & 0x7F);
    if (t != 0xC0 && t != 0xD0) outlet_float(x->info, d2 & 0x7F);
}

// SAMPLE from a plugin track (rec input 5-12): the keys play it while the level display shows,
// armed or recording; key-ups always go there too, so none hangs. True: taken.
bool rec_plug_keys(t_eps* x, int status, int d1, int d2) {
    const Recorder& R = *x->rec;
    if (R.input < 5 || x->autos->phase) return false;
    const int k = kPlugFirst + R.input - 5;
    if (k == x->sel || x->parts[k].plugin.empty() || !x->parts[x->sel].plugin.empty()) return false;
    const int t = status & 0xF0;
    const bool live = R.state == Recorder::Level || R.state == Recorder::Armed || R.state == Recorder::Recording;
    if (t == 0x80 || (t == 0x90 && d2 == 0)) {
        plug_midi(x, k, status, d1, d2);
        return live;
    }
    if (live && (t == 0x90 || t == 0xE0)) {
        plug_midi(x, k, status, d1, d2);
        return true;
    }
    return false;
}

// ---- AUTO SAMPLE (epsp) ---------------------------------------------------------------------
// A plugin track played key by key (count keys from lo to hi, vel velocity layers, each with
// the top of its range), every take hold + rel long, recorded dry; then trimmed (the silence
// before and after), normalized together and placed into a new instrument on the selected EPS
// track: one layer per velocity range, each sample its root key and the keys around it
// (center) or from it up to the next (bottom). Any pad or `autosample cancel` stops it.
void as_show(t_eps* x, const std::string& b2);
void as_take(t_eps* x);
void out_recset(t_eps* x);

// the key to the source: the plugin, or MIDI out (outlet 3, bytes) on the channel of EXT
void as_note(t_eps* x, int note, int vel) {
    AutoS& A = *x->autos;
    if (!A.ext) { plug_midi(x, kPlugFirst + A.track, vel ? 0x90 : 0x80, note, vel); return; }
    outlet_float(x->info, (vel ? 0x90 : 0x80) | ((A.ch - 1) & 15));
    outlet_float(x->info, note & 127);
    outlet_float(x->info, vel & 127);
}

std::string as_note_name(int n) {
    static const char* const kN[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return std::string(kN[((n % 12) + 12) % 12]) + std::to_string(n / 12 - 1);
}

// The keys sampled: count of them from lo to hi, evenly (no key twice)
std::vector<int> as_notes(const AutoS& A) {
    std::vector<int> v;
    const int lo = std::min(A.lo, A.hi), hi = std::max(A.lo, A.hi);
    const int c = std::clamp(A.count, 1, hi - lo + 1);
    for (int i = 0; i < c; ++i) {
        const int k = c == 1 ? lo : lo + int(std::lround(double(i) * (hi - lo) / (c - 1)));
        if (v.empty() || v.back() != k) v.push_back(k);
    }
    return v;
}

// The velocity ranges of vel layers: 0-41 42-84 85-127 for three
std::vector<std::pair<int, int>> as_ranges(int vel) {
    std::vector<std::pair<int, int>> r;
    vel = std::clamp(vel, 1, 8);
    for (int i = 0; i < vel; ++i) r.push_back({i * 128 / vel, (i + 1) * 128 / vel - 1});
    return r;
}

// Memory: what the takes would need at most (before trimming) and the most allowed (size),
// both in MB (2 bytes a sample, 2.0 MB = the EPS-16 PLUS's 1024K words)
double as_need_mb(t_eps* x) {
    const AutoS& A = *x->autos;
    return double(as_notes(A).size()) * std::clamp(A.vel, 1, 8) * (A.hold + A.rel) / 10.0 *
           rec_rate_hz(*x->rec) * 2.0 / (1024.0 * 1024.0);
}
long as_budget_words(const AutoS& A) {
    return std::min<long>(long(std::clamp(A.size, 1, 20)) * 1024L * 1024L / 20L, eps::kSampleMemoryWords - 300);
}

void as_show(t_eps* x, const std::string& b2) {
    out_display(x, "AUTO SAMPLE", b2);
}

void as_end(t_eps* x, bool place) {
    AutoS& A = *x->autos;
    if (!A.phase) return;
    clock_unset(x->asclock);
    if (A.on || A.phase == 1) {                     // the key that sounds: up
        const int k = A.take < int(A.notes.size()) ? A.take : int(A.notes.size()) - 1;
        if (k >= 0) as_note(x, A.notes[size_t(k)], 0);
    }
    A.on = false;
    A.phase = 0;
    A.cur.clear();
    if (A.ext) {                                     // the recorder's input as before
        x->rec->input = A.savedInput;
        out_recset(x);
    }
    if (!place) {
        A.bufs.clear();
        as_show(x, "CANCELLED");
        return;
    }
    // trim each take (from -50 dB of its peak, 2 ms before; to -60 dB, 20 ms after), one gain for all
    float peak = 0;
    for (const auto& b : A.bufs) for (float v : b) peak = std::max(peak, std::fabs(v));
    if (peak < 1e-5f) { A.bufs.clear(); as_show(x, "NOTHING RECORDED"); return; }
    const float gain = std::min(0.95f / peak, 31.6f);           // at most +30 dB
    auto takes = std::make_shared<std::vector<std::vector<float>>>();
    const size_t pre = size_t(0.002 * A.sr), post = size_t(0.02 * A.sr);
    std::vector<size_t> starts;
    const size_t fadeN = size_t(0.01 * A.sr);
    for (auto& b : A.bufs) {
        if (b.size() >= A.capN && b.size() > fadeN)  // cut at the size: fade out
            for (size_t i = 0; i < fadeN; ++i) b[b.size() - 1 - i] *= float(i) / float(fadeN);
        float pk = 0;
        for (float v : b) pk = std::max(pk, std::fabs(v));
        size_t a = 0, e = b.size();
        if (pk > 0) {
            while (a < b.size() && std::fabs(b[a]) < pk * 0.00316f) ++a;
            while (e > a && std::fabs(b[e - 1]) < pk * 0.001f) --e;
        }
        a = a > pre ? a - pre : 0;
        e = std::min(b.size(), e + post);
        starts.push_back(a);
        std::vector<float> t(b.begin() + long(a), b.begin() + long(std::max(a, e)));
        for (float& v : t) v *= gain;
        takes->push_back(std::move(t));
    }
    A.bufs.clear();
    // the keys of each sample
    const std::vector<int> notes = as_notes(A);
    std::vector<std::pair<int, int>> zone(notes.size());
    for (size_t i = 0; i < notes.size(); ++i) {
        int lo = 21, hi = 108;
        if (A.root == 1) {                          // bottom: from its root up to the next
            if (i > 0) lo = notes[i];
            if (i + 1 < notes.size()) hi = notes[i + 1] - 1;
        } else {                                    // center: between the midpoints
            if (i > 0) lo = (notes[i - 1] + notes[i]) / 2 + 1;
            if (i + 1 < notes.size()) hi = (notes[i] + notes[i + 1]) / 2;
        }
        zone[i] = {lo, hi};
    }
    std::vector<eps::AutoTake> meta;
    for (size_t t = 0; t < A.notes.size() && t < takes->size(); ++t) {
        eps::AutoTake m;
        m.layer = A.layer[t];
        m.root = A.notes[t];
        const size_t zi = size_t(std::find(notes.begin(), notes.end(), A.notes[t]) - notes.begin());
        m.lo = zone[std::min(zi, zone.size() - 1)].first;
        m.hi = zone[std::min(zi, zone.size() - 1)].second;
        m.loop = A.loop != 0;
        const size_t held = A.holdN > starts[t] ? A.holdN - starts[t] : 0;   // key up, host samples
        m.sustain = uint32_t(double(std::min(held, (*takes)[t].size())) * eps::sampleRateOfIndex(A.rateIndex) / A.sr);
        meta.push_back(m);
    }
    Recorder& R = *x->rec;
    auto res = std::make_shared<Recorder::Result>();
    R.result = res;
    const auto ranges = A.ranges;
    const int idx = A.rateIndex;
    const double from = A.sr, to = eps::sampleRateOfIndex(idx);
    const bool filter = R.filter;
    const std::string name = A.name;
    R.job = [takes, meta, ranges, idx, from, to, filter, name, res](eps::Instrument& out, std::string& err) {
        std::vector<eps::AutoTake> all = meta;
        for (size_t t = 0; t < all.size(); ++t) all[t].pcm = eps::resampleRecording((*takes)[t], from, to, filter);
        eps::Instrument base;
        if (!eps::buildAutoSample(base, all, ranges, idx, name, err)) return false;
        std::vector<uint8_t> file;
        if (!eps::buildInstrument(base, file, err)) return false;
        if (!eps::parseInstrument(file.data(), file.size(), base.name, out, err)) return false;
        res->layer = 0;
        res->ws = out.waveSamples.empty() ? 0 : out.waveSamples.begin()->first;
        return true;
    };
    *x->entry = LibEntry();
    x->source = kSampled;
    x->index = -1;
    x->jobkind = 3;
    R.waiting = true;
    as_show(x, "DATA BEING PROCESSED");
    clock_delay(x->poll, 5);
}

void as_tick(t_eps* x) {
    AutoS& A = *x->autos;
    if (A.phase == 1) {                              // key up, then the tail
        as_note(x, A.notes[size_t(A.take)], 0);
        A.phase = 2;
        clock_delay(x->asclock, std::max(1, A.rel) * 100.0);
        return;
    }
    if (A.phase != 2) return;
    A.on = false;
    A.cur.resize(A.len);
    A.bufs.push_back(std::move(A.cur));
    A.cur.clear();
    if (++A.take < int(A.notes.size())) { as_take(x); return; }
    as_end(x, true);
}

void as_take(t_eps* x) {
    AutoS& A = *x->autos;
    const int t = A.take;
    A.cur.assign(std::min(size_t((A.hold + A.rel + 2) / 10.0 * A.sr), A.capN), 0.f);
    A.len = 0;
    A.on = true;
    A.phase = 1;
    as_note(x, A.notes[size_t(t)], std::max(1, A.velo[size_t(t)]));
    as_show(x, "L" + std::to_string(A.layer[size_t(t)] + 1) + " " + as_note_name(A.notes[size_t(t)]) + " " +
                   std::to_string(t + 1) + "/" + std::to_string(A.notes.size()));
    clock_delay(x->asclock, std::max(1, A.hold) * 100.0);
}

void as_start(t_eps* x) {
    AutoS& A = *x->autos;
    Recorder& R = *x->rec;
    if (A.phase) return;
    const bool ext = A.src <= 8;
    const int k = std::clamp(A.src, 9, 16) - 1;
    if (!ext && x->parts[k].plugin.empty()) { as_show(x, "NO PLUGIN ON TRACK " + std::to_string(k + 1)); return; }
    if (!x->parts[x->sel].plugin.empty() || (!ext && x->sel == k)) { as_show(x, "SELECT AN EPS TRACK"); return; }
    if (R.waiting || x->loader->state.load() != 0 || x->wave->rs.phase ||
        (R.state != Recorder::Off && R.state != Recorder::Level)) { as_show(x, "BUSY"); return; }
    const std::vector<int> notes = as_notes(A);
    A.ranges = as_ranges(A.vel);
    if (notes.size() * A.ranges.size() > 127) { as_show(x, "127 SAMPLES AT MOST"); return; }
    // each take at most its share of the size (at the rate of SAMPLE), longer ones are cut
    const double rate = rec_rate_hz(R);
    const long perTake = as_budget_words(A) / long(notes.size() * A.ranges.size()) - 8;
    if (perTake < long(0.1 * rate)) { as_show(x, "TOO MANY FOR SIZE"); return; }
    A.capN = size_t(double(perTake) * x->sr / rate);
    A.holdN = size_t(A.hold / 10.0 * x->sr);
    if (double(perTake) / rate < (A.hold + A.rel) / 10.0)
        post("eps~: autosample: takes cut to %.1f s (size %.1f MB)", double(perTake) / rate, A.size / 10.0);
    if (R.state == Recorder::Level) rec_level_mode(x, false);
    A.ext = ext;
    if (ext) {                                       // the recorder's input: the one chosen
        A.savedInput = R.input;
        R.input = std::clamp(A.in, 0, 3);
        out_recset(x);
    }
    A.track = k - kPlugFirst;
    A.notes.clear(); A.velo.clear(); A.layer.clear(); A.bufs.clear();
    for (size_t l = 0; l < A.ranges.size(); ++l)
        for (int nn : notes) {
            A.notes.push_back(nn);
            A.velo.push_back(A.ranges[l].second);
            A.layer.push_back(int(l));
        }
    A.sr = x->sr;
    A.rateIndex = eps::kRecordRateIndex[R.rate];
    std::string nm = ext ? "EXT CH " + std::to_string(A.ch) : part_name(x, k);
    for (char& ch : nm) ch = ch == '_' ? ' ' : char(std::toupper(static_cast<unsigned char>(ch)));
    A.name = nm.empty() ? "AUTO SAMPLE" : nm;
    A.take = 0;
    if (x->sampler) x->sampler->allNotesOff();
    as_take(x);
}

void as_command(t_eps* x, int argc, t_atom* argv) {
    AutoS& A = *x->autos;
    const std::string w = argc > 0 && argv[0].a_type == A_SYMBOL ? atom_getsymbol(argv)->s_name : "status";
    auto num = [&](int lo, int hi, int& v) { if (argc > 1) v = std::clamp(int(atom_getfloat(argv + 1)), lo, hi); };
    if (w == "start") { as_start(x); return; }
    if (w == "cancel") { as_end(x, false); return; }
    if (A.phase) return;                             // the settings wait
    if (w == "src") {
        if (argc > 1 && argv[1].a_type == A_SYMBOL) A.src = std::strcmp(atom_getsymbol(argv + 1)->s_name, "ext") ? A.src : 8;
        else num(8, 16, A.src);
    }
    else if (w == "ch") num(1, 16, A.ch);
    else if (w == "in") num(0, 3, A.in);
    else if (w == "loop") num(0, 1, A.loop);
    else if (w == "size") num(1, 20, A.size);
    else if (w == "rate") { int r = x->rec->rate; num(0, 6, r); x->rec->rate = r; }
    else if (w == "lo") num(21, 108, A.lo);
    else if (w == "hi") num(21, 108, A.hi);
    else if (w == "count") num(1, 88, A.count);
    else if (w == "vel") num(1, 8, A.vel);
    else if (w == "hold") num(1, 100, A.hold);
    else if (w == "rel") num(1, 100, A.rel);
    else if (w == "root") {
        if (argc > 1) A.root = argv[1].a_type == A_SYMBOL ? std::strcmp(atom_getsymbol(argv + 1)->s_name, "bottom") == 0
                                                          : atom_getfloat(argv + 1) != 0;
    }
    // report: autosample <key> <value> (all of them for `autosample` / `autosample status`),
    // then autosample need <seconds of takes> <seconds of memory>
    const std::pair<const char*, int> kv[] = {{"src", A.src}, {"lo", A.lo}, {"hi", A.hi}, {"count", A.count},
                                              {"vel", A.vel}, {"hold", A.hold}, {"rel", A.rel}, {"root", A.root},
                                              {"ch", A.ch}, {"in", A.in}, {"loop", A.loop}, {"size", A.size},
                                              {"rate", x->rec->rate}};
    for (const auto& p : kv) {
        if (w != "status" && w != p.first) continue;
        t_atom a[2];
        SETSYMBOL(&a[0], gensym(p.first));
        SETFLOAT(&a[1], p.second);
        outlet_anything(x->info, gensym("autosample"), 2, a);
    }
    t_atom a[3];
    SETSYMBOL(&a[0], gensym("need"));                // MB the takes need at most, MB allowed
    SETFLOAT(&a[1], float(as_need_mb(x)));
    SETFLOAT(&a[2], A.size / 10.f);
    outlet_anything(x->info, gensym("autosample"), 3, a);
}

void part_midi(t_eps* x, int k, int status, int d1, int d2) {
    trk_mout(x, k, status, d1, d2);
    if (plug_midi(x, k, status, d1, d2)) return;
    Part& p = x->parts[k];
    eps::Sampler* s = p.sampler;
    switch (status & 0xF0) {
        case 0x90:
            if (!s) return;
            if (d2 > 0) s->noteOn(d1, d2);
            else s->noteOff(d1);
            return;
        case 0x80:
            if (s) s->noteOff(d1);
            return;
        case 0xB0:
            if (d1 == p.value[kC_xcc]) p.ctl[2] = d2 / 127.0f;
            else if (d1 == 1) p.wheel = d2 / 127.0f;
            else if (d1 == 4) p.ctl[1] = d2 / 127.0f;
            else if (d1 == 7) p.value[kC_volume] = std::clamp(d2, 0, 127);
            else if (d1 == 64) p.sustain = d2 >= 64;
            else if ((d1 == 120 || d1 == 123) && s) { s->allNotesOff(); return; }
            else return;
            apply_part(x, k);
            return;
        case 0xA0:
            if (s) s->setPolyPressure(d1, d2 / 127.0f);
            return;
        case 0xD0:
            p.ctl[0] = d1 / 127.0f;
            if (s) s->setPressure(p.ctl[0]);
            return;
        case 0xE0:
            p.bend = ((d2 << 7 | d1) - 8192) / 8192.0f;
            if (s) s->setBend(p.bend);
            return;
        default:
            return;
    }
}

void eps_command_core(t_eps* x, t_symbol* s, int argc, t_atom* argv) {
    fx_sync(x);
    const char* c = s->s_name;
    const t_float f = argc > 0 ? atom_getfloat(argv) : 0;
    const int n = static_cast<int>(f);
    auto is = [c](const char* k) { return std::strcmp(c, k) == 0; };
    const Control* touched = nullptr;
    if (fxt_command(x, c, argc, argv)) return;       // the FX track (eps_fxtrk.inc)

    if (const Control* ctl = find_control(c)) {
        if (argc > 0) {
            x->value[control_index(ctl)] = std::clamp(n, ctl->lo, ctl->hi);
            touched = ctl;
        } else {
            out_info(x, control_index(ctl));
        }
    } else if (is("n")) {
        if (argc < 2 || argv[0].a_type != A_SYMBOL) return;
        const char* name = atom_getsymbol(argv)->s_name;
        const Control* nc = find_control(name);
        if (!nc) {
            if (std::strcmp(name, "none") && std::strcmp(name, "-")) pd_error(x, "eps~: n: no control '%s'", name);
            return;
        }
        const int i = control_index(nc);
        const int before = x->value[i];
        x->value[i] = from127(*nc, atom_getfloat(argv + 1));
        x->parts[x->sel].ov[i] = -1;                 // turned: the sequencer's CC no longer lies over it
        touched = nc;
        if (x->value[i] == before) out_info(x, i);   // always answered
    } else if (is("e")) {
        wave_settle(x);
        // e <name> <0-127>: change a parameter of the loaded instrument (editor)
        if (argc < 2 || argv[0].a_type != A_SYMBOL || !x->sampler) return;
        const int id = eps::Editor::find(atom_getsymbol(argv)->s_name);
        if (id < 0) { pd_error(x, "eps~: e: no parameter '%s'", atom_getsymbol(argv)->s_name); return; }
        x->editor->set127(x->sampler->editInstrument(), id, atom_getfloat(argv + 1));
        {   // AUTO-LOOP FINDING: a moved loop point goes where the loop joins best
            const std::string pn = eps::kEditParams[id].name;
            const bool lend = pn == "w_lend" || pn == "w_lendf", lstart = pn == "w_lst" || pn == "w_lstf";
            if (x->value[kC_alf] && (lend || lstart))
                eps::autoLoopSnap(x->sampler->editInstrument(), x->editor->ws, lend);
        }
        const char sc = eps::kEditParams[id].scope;
        if (sc == 'p' || sc == 'f') out_edump(x, "pf");   // the points limit each other
        else out_einfo(x, id);
        out_shown(x, eps::kEditParams[id].name, eps::kEditParams[id].label,
                  x->editor->text(x->sampler->editInstrument(), id));
        if (sc == 'i' || sc == 'm') apply(x);
        return;
    } else if (is("einfo")) {
        if (argc < 1 || argv[0].a_type != A_SYMBOL) return;
        const int id = eps::Editor::find(atom_getsymbol(argv)->s_name);
        if (id >= 0) out_einfo(x, id);
        return;
    } else if (is("edump")) {
        out_sel(x);
        out_edump(x, "ilmwepf");
        return;
    } else if (is("sel")) {
        // sel layer|ws|env <n>, sel layerstep|wsstep <+-1>
        if (argc < 2 || argv[0].a_type != A_SYMBOL || !x->sampler) return;
        const std::string what = atom_getsymbol(argv)->s_name;
        const int v = static_cast<int>(atom_getfloat(argv + 1));
        const eps::Instrument& in = x->sampler->instrument();
        eps::Editor& e = *x->editor;
        if (what == "layer") e.layer = std::clamp(v - 1, 0, std::max(0, int(in.layers.size()) - 1));
        else if (what == "layerstep" && !in.layers.empty())
            e.layer = ((e.layer + v) % int(in.layers.size()) + int(in.layers.size())) % int(in.layers.size());
        else if (what == "env") e.env = std::clamp(v - 1, 0, 2);
        else if (what == "ws") e.selectWs(in, v);
        else if (what == "wsstep") e.stepWs(in, v);
        e.fit(in);
        out_sel(x);
        out_edump(x, what == "env" ? "e" : "lmwepf");
        return;
    } else if (is("follow")) {
        x->editor->follow = n != 0;
        out_sel(x);
        return;
    } else if (is("zerox")) {
        x->editor->zeroCross = n != 0;
        out_sel(x);
        return;
    } else if (is("cycle")) {
        if (argc < 1 || argv[0].a_type != A_SYMBOL) return;
        const Control* nc = find_control(atom_getsymbol(argv)->s_name);
        if (!nc) return;
        const int span = nc->hi - nc->lo + 1;
        const int by = argc > 1 ? static_cast<int>(atom_getfloat(argv + 1)) : 1;
        const int i = control_index(nc);
        x->value[i] = nc->lo + (((x->value[i] - nc->lo + by) % span) + span) % span;
        touched = nc;
    } else if (is("ninfo")) {
        if (argc < 1 || argv[0].a_type != A_SYMBOL) return;
        if (const Control* nc = find_control(atom_getsymbol(argv)->s_name)) out_info(x, control_index(nc));
    } else if (is("dump")) {
        for (int i = 0; i < kCtlCount; ++i) out_info(x, i);
    } else if (is("library")) {
        const std::string dir = argc > 0 && argv[0].a_type == A_SYMBOL ? atom_getsymbol(argv)->s_name
                                                                         : g_ext_dir + "/eps";
        const int got = scan_library(dir);
        post("eps~: library %s: %d instruments", dir.c_str(), got);
        out_value(x, "presets", got);
    } else if (is("libhome") || is("libarg") || is("libset")) {
        // Where the library is (eps.i~): libhome <folder of the patch>/eps at load; libarg <path>
        // from argument 3 of eps.i~ (relative to the patch's folder, ~ = home); libset <path>
        // (the editor's folder dialog) chooses it and keeps it in eps-library.txt beside the
        // patch. Order: argument 3, then eps-library.txt, then eps/ beside the patch.
        const std::string a = argc > 0 && argv[0].a_type == A_SYMBOL ? atom_getsymbol(argv)->s_name : "";
        if (is("libhome")) *x->libhome = a;
        else if (is("libarg")) *x->libarg = a == "0" ? std::string() : a;
        const std::string& lh = *x->libhome;
        const std::string home = lh.empty() ? std::string() : lh.substr(0, lh.rfind('/'));
        if (home != g_plugHome) {                    // the user slots' names: read again from there
            g_plugHome = home;
            g_plugNames.clear();
            g_plugNamesRead.clear();
        }
        auto resolve = [&home](std::string p) {
            if (p.empty()) return p;
            if (p[0] == '~') { const char* h = getenv("HOME"); p = std::string(h ? h : "") + p.substr(1); }
            if (p[0] != '/' && !home.empty()) p = home + "/" + p;
            while (p.size() > 1 && p.back() == '/') p.pop_back();
            return p;
        };
        const std::string keep = home.empty() ? std::string() : home + "/eps-library.txt";
        std::string dir;
        if (is("libset")) {
            if (a.empty()) return;
            dir = resolve(a);
            if (!keep.empty()) {
                // inside the patch's folder: kept relative, so the folder can move as a whole
                std::string stored = dir;
                if (dir.compare(0, home.size() + 1, home + "/") == 0) stored = dir.substr(home.size() + 1);
                FILE* f = std::fopen(keep.c_str(), "w");
                if (f) { std::fprintf(f, "%s\n", stored.c_str()); std::fclose(f); }
                else pd_error(x, "eps~: libset: cannot write %s", keep.c_str());
            }
        } else if (!x->libarg->empty()) {
            dir = resolve(*x->libarg);
        } else if (!keep.empty()) {
            if (FILE* f = std::fopen(keep.c_str(), "r")) {
                char line[1024] = {};
                if (std::fgets(line, sizeof line, f)) {
                    std::string s = line;
                    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
                    dir = resolve(s);
                }
                std::fclose(f);
            }
            if (dir.empty()) dir = lh;
        }
        if (dir.empty()) return;
        if (dir == g_lib_dir && !is("libset")) return;
        const int got = scan_library(dir);
        post("eps~: library %s: %d instruments", dir.c_str(), got);
        out_value(x, "presets", got);
        t_atom at;
        SETSYMBOL(&at, gensym(dir.c_str()));
        outlet_anything(x->info, gensym("libdir"), 1, &at);
        if (is("libset") && got > 0) select_library(x, 0);
        return;
    } else if (is("rescan")) {
        out_value(x, "presets", scan_library(g_lib_dir.empty() ? g_ext_dir + "/eps" : g_lib_dir));
    } else if (is("preset")) {
        // past the end: the last one (the number box of the editor goes to 9999)
        if (g_lib.empty()) pd_error(x, "eps~: preset: the library (%s) is empty", g_lib_dir.c_str());
        else if (argc > 0) select_library(x, std::clamp(n, 0, static_cast<int>(g_lib.size()) - 1));
    } else if (is("presetstep")) {
        if (g_lib.empty()) { out_display(x, "Library", "empty"); return; }
        const int cnt = static_cast<int>(g_lib.size());
        const int from = x->source == kLibrary ? x->index : (argc > 0 && n < 0 ? 0 : -1);
        select_library(x, ((from + (argc > 0 ? n : 1)) % cnt + cnt) % cnt);
    } else if (is("open")) {
        if (argc < 1 || argv[0].a_type != A_SYMBOL) return;
        LibEntry e;
        e.file = atom_getsymbol(argv)->s_name;
        e.index = argc > 1 ? static_cast<int>(atom_getfloat(argv + 1)) : 0;
        e.name = e.file;
        set_defaults(x, true);
        x->source = kOpen;
        x->index = -1;
        request(x, e);
        apply(x);
    } else if (is("epsch")) {
        x->epsch = std::clamp(n, 1, 16);
        if (x->sysex) x->sysex->setChannel(x->epsch - 1);
        return;
    } else if (is("fetch") || is("fetchws") || is("send") || is("sendws")) {
        const double now = clock_gettimesince(0) / 1000.0;
        auto num = [&](int i, int def) { return argc > i && argv[i].a_type == A_FLOAT ? static_cast<int>(atom_getfloat(argv + i)) : def; };
        const int inst = std::clamp(num(0, 1), 1, 8) - 1;
        bool ok = false;
        x->sysex->setChannel(x->epsch - 1);
        if (is("fetch")) ok = x->sysex->fetchInstrument(inst, now);
        else if (is("fetchws")) ok = x->sysex->fetchWaveSample(inst, std::clamp(num(1, 1), 1, 8) - 1, std::clamp(num(2, 1), 1, 127), now);
        else if (is("send")) {
            std::vector<uint8_t> data;
            std::string err;
            if (!x->sampler || !eps::encodeInstrument(x->sampler->instrument(), data, err)) {
                pd_error(x, "eps~: send: %s", x->sampler ? err.c_str() : "nothing loaded");
                return;
            }
            ok = x->sysex->sendInstrument(inst, data, now);
        } else {
            std::vector<int16_t> pcm;
            int rate = 0;
            std::string err;
            const std::string wav = argc > 3 && argv[3].a_type == A_SYMBOL ? join(g_lib_dir, atom_getsymbol(argv + 3)->s_name) : "";
            if (wav.empty() || !eps::readWav(wav, pcm, rate, err)) { pd_error(x, "eps~: sendws: %s", wav.empty() ? "give a WAV file" : err.c_str()); return; }
            ok = x->sysex->sendWaveSample(inst, std::clamp(num(1, 1), 1, 8) - 1, std::clamp(num(2, 1), 1, 127), pcm, now);
        }
        if (!ok) { pd_error(x, "eps~: %s: a SysEx transfer is running (sxcancel stops it)", c); return; }
        x->sxpct = -1;
        clock_delay(x->sxclock, 20);
        return;
    } else if (is("lkdim")) {                        // 1: dimmed pads as before, 0: all bright
        x->lk->full = n == 0;
        lk_refresh(x, true);
        return;
    } else if (is("lkhold")) {                       // 1 (default): the screen stays, 0: it goes after 2 s
        lkg_pd_hold(x->gfx, n != 0);
        return;
    } else if (is("lkgfxgap")) {                     // ms between the picture's messages (Bela)
        lkg_pd_gap(x->gfx, atom_getfloat(argv));
        return;
    } else if (is("lkgfx")) {
        lkg_pd_on(x->gfx, n != 0);
        return;
    } else if (is("lk")) {
        lk_message(x, argc, argv);
        return;
    } else if (is("lcx")) {
        lcx_message(x, argc, argv);
        return;
    } else if (is("env")) {
        // env copy: the selected envelope of the selected wavesample into the buffer,
        // env paste: the buffer into it (the template SAVED of the EPS)
        if (argc < 1 || argv[0].a_type != A_SYMBOL || !x->sampler) return;
        const std::string w = atom_getsymbol(argv)->s_name;
        eps::Instrument& in = x->sampler->editInstrument();
        auto it = in.waveSamples.find(x->editor->ws);
        if (it == in.waveSamples.end()) return;
        eps::WaveSample& ws = it->second;
        eps::Envelope& e = x->editor->env == 0 ? ws.pitchEnv : (x->editor->env == 1 ? ws.filterEnv : ws.ampEnv);
        const std::string nm = "ENV" + std::to_string(x->editor->env + 1);
        if (w == "copy") {
            if (!x->envbuf) x->envbuf = new eps::Envelope();
            *x->envbuf = e;
            out_display(x, nm, "COPIED");
        } else if (w == "paste") {
            if (!x->envbuf) { out_display(x, nm, "NOTHING COPIED"); return; }
            wave_settle(x);
            e = *x->envbuf;
            out_edump(x, "e");
            out_display(x, nm, "PASTED");
        } else if (w == "pick") {                      // env pick k: the template TEMPLATE uses
            if (g_envTemplates.empty()) return;
            x->envTpl = std::clamp(argc > 1 ? static_cast<int>(atom_getfloat(argv + 1)) : 0, 0,
                                   int(g_envTemplates.size()) - 1);
            out_display(x, nm + " TEMPLATE", g_envTemplates[size_t(x->envTpl)].name);
        } else if (w == "template") {                  // env template [k]: into the envelope (RND: new values)
            if (g_envTemplates.empty()) return;
            if (argc > 1) x->envTpl = std::clamp(static_cast<int>(atom_getfloat(argv + 1)), 0, int(g_envTemplates.size()) - 1);
            const eps::EnvTemplate& t = g_envTemplates[size_t(x->envTpl)];
            wave_settle(x);
            if (!x->envUndo) x->envUndo = new eps::Envelope();
            *x->envUndo = e;
            x->envUndoWs = x->editor->ws;
            x->envUndoEnv = x->editor->env;
            static uint32_t draws = 0;
            const uint32_t seed = static_cast<uint32_t>(std::chrono::steady_clock::now().time_since_epoch().count()) + ++draws;
            e = eps::envFromTemplate(t, seed);
            out_edump(x, "e");
            out_display(x, nm, t.name);
        } else if (w == "restore") {                   // back to the envelope before TEMPLATE
            if (!x->envUndo || x->envUndoWs != x->editor->ws || x->envUndoEnv != x->editor->env) {
                out_display(x, nm, "NOTHING TO RESTORE");
                return;
            }
            wave_settle(x);
            std::swap(e, *x->envUndo);
            out_edump(x, "e");
            out_display(x, nm, "RESTORED");
        } else {
            pd_error(x, "eps~: env: copy, paste, pick, template or restore");
        }
        return;
    } else if (is("padchannel")) {
        x->padch = std::clamp(n, 1, 16);
        return;
    } else if (is("rec")) {
        rec_command(x, argc, argv);
        return;
    } else if (is("cmd")) {
        wave_command(x, argc, argv);
        return;
    } else if (is("ptable")) {
        ptable_command(x, argc, argv);
        return;
    } else if (is("sxcancel")) {
        if (x->sysex) x->sysex->cancel();
        out_display(x, "SysEx", "cancelled");
        return;
    } else if (is("browse")) {
        out_folder(x);
        return;
    } else if (is("bstep") || is("bselect")) {
        const int cnt = static_cast<int>(folder_items(*x->bfile, *x->bdir).size());
        if (cnt) x->bsel = is("bselect") ? std::clamp(n, 0, cnt - 1)
                                         : ((x->bsel + (argc > 0 ? n : 1)) % cnt + cnt) % cnt;
        out_folder(x);
        return;
    } else if (is("benter")) {
        const std::vector<BItem> v = folder_items(*x->bfile, *x->bdir);
        if (x->bsel < 0 || x->bsel >= static_cast<int>(v.size())) return;
        const BItem& it = v[size_t(x->bsel)];
        if (it.kind == 'D') {
            *x->bfile = it.file;
            *x->bdir = it.path;
            x->bsel = 0;
            out_folder(x);
        } else if (it.kind == 'B') {
            std::string err;
            if (!load_bank(x, it, err)) { pd_error(x, "eps~: bank: %s", err.c_str()); out_display(x, "Bank", err); }
        } else if (it.lib >= 0) {
            select_library(x, it.lib);
        }
        return;
    } else if (is("banksave")) {   // banksave [name]: SAVE BANK into the folder shown (an image)
        std::string err, saved;
        if (save_bank(x, argc >= 1 ? pd_text(argc, argv) : std::string(), saved, err)) {
            out_display(x, "Bank saved", saved + (err.empty() ? "" : " - " + err));
            follow_entry(x);
        } else {
            pd_error(x, "eps~: banksave: %s", err.c_str());
            out_display(x, "Bank not saved", err);
        }
        return;
    } else if (is("bankdevice")) {   // bankdevice n: 0 floppy, 1-8 SCSI 0-7 (-1: as loaded / guessed)
        x->bankDevice = std::clamp(n, -1, 8);
        return;
    } else if (is("bup")) {
        if (x->bfile->empty() && x->bdir->empty()) return;
        const std::string from = *x->bdir;
        if (x->bfile->empty()) {                     // a folder of the library: its parent
            *x->bdir = rel_dir(from);
            const std::vector<BItem> v = folder_items("", *x->bdir);
            for (size_t i = 0; i < v.size(); ++i) if (v[i].kind == 'D' && v[i].path == from) x->bsel = static_cast<int>(i);
        } else if (x->bdir->empty()) {
            const std::string was = *x->bfile;
            x->bfile->clear();
            *x->bdir = rel_dir(was);
            const std::vector<BItem> v = folder_items("", *x->bdir);
            for (size_t i = 0; i < v.size(); ++i) if (v[i].file == was) x->bsel = static_cast<int>(i);
        } else {
            *x->bdir = parent_path(from);
            const std::vector<BItem> v = folder_items(*x->bfile, *x->bdir);
            for (size_t i = 0; i < v.size(); ++i) if (v[i].path == from) x->bsel = static_cast<int>(i);
        }
        out_folder(x);
        return;
    } else if (is("nav")) {
        // the folders from the pads: nav step n (an instrument loads, a folder is shown),
        // nav open (into the folder shown), nav up (one level up; the top: the library)
        const std::string w = argc > 0 && argv[0].a_type == A_SYMBOL ? atom_getsymbol(argv)->s_name : "";
        x->startTop = false;
        std::vector<BItem> v = folder_items(*x->bfile, *x->bdir);
        if (w == "step") {
            const int by = argc > 1 && atom_getfloat(argv + 1) < 0 ? -1 : 1;
            const int cnt = static_cast<int>(v.size());
            if (cnt) x->bsel = ((x->bsel + by) % cnt + cnt) % cnt;
            if (cnt && v[size_t(x->bsel)].kind == 'Q' && !x->lk->saveTo)   // heard at once (not while SAVE TO?:
                plug_preset(x, v[size_t(x->bsel)].lib);                     // the slot to save into is chosen)
        } else if (w == "open") {          // a folder: into it; an instrument: load it
            if (x->bsel < 0 || x->bsel >= static_cast<int>(v.size())) return;
            const BItem it = v[size_t(x->bsel)];
            if (it.kind == 'Q') { plug_preset(x, it.lib); lk_refresh(x, false); return; }
            if (it.kind == 'P') { perf_load(x, it.name); lk_refresh(x, false); return; }
            if (it.kind == 'D' && it.file.empty() && plug_dir(it.path) && !plug_of_dir(it.path).empty()) {
                if (x->sel < kPlugFirst) {          // a plugin: onto the selected track (9-16)
                    out_display(x, "PLUGINS", "TRACKS 9-16 ONLY");
                    return;
                }
                plug_set(x, x->sel, plug_of_dir(it.path));
            }
            if (it.kind == 'B') {
                std::string err;
                if (!load_bank(x, it, err)) { pd_error(x, "eps~: bank: %s", err.c_str()); out_display(x, "Bank", err); }
                lk_refresh(x, false);
                return;
            }
            if (it.kind != 'D') {
                if (it.lib >= 0) select_library(x, it.lib);
                lk_refresh(x, false);
                return;
            }
            *x->bfile = it.file;
            *x->bdir = it.path;
            x->bsel = 0;
        } else if (w == "up") {
            if (x->bfile->empty() && x->bdir->empty()) return;
            const std::string from = *x->bdir, was = *x->bfile;
            if (was.empty()) *x->bdir = rel_dir(from);           // a folder of the library
            else if (from.empty()) { x->bfile->clear(); *x->bdir = rel_dir(was); }
            else *x->bdir = parent_path(from);
            v = folder_items(*x->bfile, *x->bdir);
            for (size_t i = 0; i < v.size(); ++i) {
                const bool hit = was.empty() ? v[i].kind == 'D' && v[i].file.empty() && v[i].path == from
                               : from.empty() ? v[i].file == was && v[i].kind == 'D' : v[i].path == from;
                if (hit) x->bsel = static_cast<int>(i);
            }
        } else {
            return;
        }
        out_folder(x);
        lk_show_nav(x);                   // where I am: the folder and what is selected in it
        lk_refresh(x, false);
        return;
    } else if (is("delete")) {
        // delete the entry selected in the folder shown: an instrument, an empty folder, an
        // EFE file of the library (an image itself is not deleted)
        const std::vector<BItem> v = folder_items(*x->bfile, *x->bdir);
        if (x->bsel < 0 || x->bsel >= static_cast<int>(v.size())) return;
        const BItem it = v[size_t(x->bsel)];
        std::string err;
        bool ok = false;
        if (x->bfile->empty()) {
            if (it.kind == 'D') err = "an image is not deleted here";
            else ok = std::remove(join(g_lib_dir, it.file).c_str()) == 0 || ((err = "cannot delete " + it.file), false);
        } else {
            eps::Volume vol;
            const std::string img = join(g_lib_dir, *x->bfile);
            uint32_t dir = 3;
            if (vol.open(img, err)) {
                vol.setJournal(img + ".undo");
                const size_t sp = it.path.rfind(' ');
                const int slot = std::atoi(it.path.c_str() + (sp == std::string::npos ? 0 : sp + 1));
                ok = vol.dirOfPath(*x->bdir, false, dir, err) && vol.deleteFile(dir, slot, err);
                vol.close();
            }
        }
        if (!ok) {
            pd_error(x, "eps~: delete %s: %s", it.name.c_str(), err.c_str());
            out_display(x, "Not deleted", err);
            return;
        }
        scan_library(g_lib_dir);
        const LibEntry& e = *x->entry;      // the one playing keeps playing; its number may move
        x->index = x->source == kLibrary ? lib_index(e.file, e.path, e.index) : -1;
        if (x->index < 0 && x->source == kLibrary) x->source = kSampled;
        out_value(x, "presets", static_cast<t_float>(g_lib.size()));
        out_folder(x);
        out_display(x, "Deleted", it.name);
        lk_refresh(x, false);
        return;
    } else if (is("userstep")) {
        // the next instrument in the folder of the one playing
        follow_entry(x);
        const std::vector<BItem> v = folder_items(*x->bfile, *x->bdir);
        const int cnt = static_cast<int>(v.size()), by = argc > 0 && n < 0 ? -1 : 1;
        for (int k = 1; k <= cnt; ++k) {
            const BItem& it = v[size_t(((x->bsel + by * k) % cnt + cnt) % cnt)];
            if (it.kind == 'I' && it.lib >= 0) { select_library(x, it.lib); break; }
        }
    } else if (is("perfsave") || ((is("saveas") || is("replace")) && *x->bdir == kPerfDir && x->bfile->empty())) {
        // SAVE PERF: perfsave [name], or SAVE with the browser in PERFS (a new name PERF01 ...)
        std::string nm = argc >= 1 && argv[0].a_type == A_SYMBOL && is("perfsave") ? atom_getsymbol(argv)->s_name : "";
        if (nm.empty()) {
            const std::vector<std::string> have = perf_files();
            for (int i = 1; i < 1000 && nm.empty(); ++i) {
                char b[16];
                std::snprintf(b, sizeof b, "PERF%02d", i);
                if (std::find(have.begin(), have.end(), b) == have.end()) nm = b;
            }
        }
        std::string err;
        if (perf_save(x, nm, err)) out_display(x, "PERF SAVED", nm);
        else { pd_error(x, "eps~: perfsave: %s", err.c_str()); out_display(x, "PERF NOT SAVED", err); }
        x->lk->saveTo = false;
        x->lk->saveBank = false;
        out_folder(x);
        lk_refresh(x, false);
        return;
    } else if (is("perfload")) {    // perfload <name>: LOAD PERF (from PERFS of the library)
        if (argc >= 1 && argv[0].a_type == A_SYMBOL) perf_load(x, atom_getsymbol(argv)->s_name);
        return;
    } else if ((is("saveas") || is("replace") || is("save")) && !x->parts[x->sel].plugin.empty()) {
        plug_store(x, -1);
        out_display(x, "SAVED", part_name(x, x->sel));
        x->lk->saveTo = false;
        x->lk->saveBank = false;
        lk_refresh(x, false);
        return;
    } else if ((is("saveas") || is("replace") || is("save")) && plug_dir(*x->bdir)) {
        out_display(x, "SAVE", "NOT INTO PLUGINS");
        return;
    } else if (is("saveas") || is("replace") || is("save")) {
        wave_settle(x);
        std::string err;
        const bool rep = is("replace");
        const std::string name = is("save") ? free_name(x) : pd_text(argc, argv);
        if (!rep && name.empty()) { pd_error(x, "eps~: saveas: give a name"); return; }
        if (!save_instrument(x, name, rep, err)) {
            pd_error(x, "eps~: %s: %s", c, err.c_str());
            out_display(x, "Not saved", err);
        } else {
            out_display(x, "Saved", *x->name);
            outlet_anything(x->info, gensym("saved"), 0, nullptr);
        }
        report(x);
        return;
    } else if (is("mkdir")) {
        std::string err;
        const LibFile* lf = lib_file(*x->bfile);
        if (!lf || !lf->image) { pd_error(x, "eps~: mkdir: open a folder in a disk image first"); return; }
        eps::Volume vol;
        const std::string img = join(g_lib_dir, *x->bfile);
        uint32_t dir = 3;
        int slot = -1;
        const std::string nm = eps::ensoniqName(pd_text(argc, argv));
        if (nm.empty() || !vol.open(img, err) || (vol.setJournal(img + ".undo"), !vol.dirOfPath(*x->bdir, false, dir, err)) ||
            !vol.makeDir(dir, nm, slot, err)) {
            pd_error(x, "eps~: mkdir: %s", nm.empty() ? "give a name" : err.c_str());
            return;
        }
        vol.close();
        scan_library(g_lib_dir);
        out_folder(x);
        return;
    } else if (is("init")) {
        // INIT (the pads' INIT, twice): a new instrument in the selected location as the EPS's
        // CREATE NEW INSTRUMENT: one layer, no wavesamples; every control back to 0
        Recorder& R = *x->rec;
        if (R.waiting || x->loader->state.load() != 0 || R.state != Recorder::Off) { pd_error(x, "eps~: init: busy"); return; }
        set_defaults(x, true);
        x->rec->result.reset();
        x->jobkind = 0;
        R.job = [](eps::Instrument& out, std::string& err) {
            eps::Instrument in;
            eps::newInstrument(in);
            in.layers.push_back(eps::newLayer(1));
            in.patches[0] = 1;
            in.keyDownLayers = 1;
            std::vector<uint8_t> file;
            if (!eps::buildInstrument(in, file, err)) return false;
            return eps::parseInstrument(file.data(), file.size(), in.name, out, err);
        };
        *x->entry = LibEntry();
        x->source = kInit;
        x->index = -1;
        R.waiting = true;
        clock_delay(x->poll, 5);
    } else if (is("reload")) {
        if (x->source == kLibrary) select_library(x, x->index);
    } else if (is("presets")) {
        for (size_t i = 0; i < g_lib.size(); ++i) out_slot(x, "preset", static_cast<int>(i), g_lib[i].name);
        out_value(x, "presets", static_cast<t_float>(g_lib.size()));
    } else if (is("channel")) {
        x->channel = std::clamp(n, 0, 16);
        out_value(x, "channel", x->channel);
    } else if (is("inst")) {     // inst k: select location k (1-8); inst: the list
        if (argc >= 1) select_part(x, n - 1);
        else {
            out_value(x, "instsel", x->sel + 1);
            for (int k = 0; k < kParts; ++k) out_part(x, k);
        }
    } else if (is("inststep")) { // inststep 1 / -1: the next / previous location (after 16 the FX track)
        fxt_step(x, n < 0 ? -1 : 1);
    } else if (is("instch")) {   // instch k ch: the MIDI channel of location k (0 = only selected);
        if (argc >= 2 && n >= 1 && n <= kParts) {   // instch ch: of the selected one
            x->parts[n - 1].channel = std::clamp(static_cast<int>(atom_getfloat(argv + 1)), 0, 16);
            out_part(x, n - 1);
        } else if (argc == 1) {
            x->parts[x->sel].channel = std::clamp(n, 0, 16);
            out_part(x, x->sel);
        }
    } else if (is("trk")) {
        // trk pan -64..63 | out 0..n | fx 0/1 | vol 0..127 | send1 / send2 / send3 0..127 |
        // mout 0..16: the TRACK of the selected location (or trk <what> <v> <k>: of track k).
        // out: 0 WS BUS, 1 FX1 (the EPS effect), 2 DRY, 3 AUX, 4.. DAC 3-4, 5-6 ...; send1 /
        // send2: into the FX track's SEND 1 / SEND 2 effects, send3: into bus 1 of the EPS effect;
        // mout: the notes it plays also out on that channel
        if (argc < 2 || argv[0].a_type != A_SYMBOL) { pd_error(x, "eps~: trk pan|out|fx|vol|send1|send2|send3|mout <value> [track]"); return; }
        const std::string w = atom_getsymbol(argv)->s_name;
        const int v = static_cast<int>(atom_getfloat(argv + 1));
        const int k = argc >= 3 ? std::clamp(static_cast<int>(atom_getfloat(argv + 2)) - 1, 0, kParts - 1) : x->sel;
        Part& P = x->parts[k];
        if (w == "pan") P.ovPan = -999;
        if (w == "vol") P.ovVol = -1;
        if (w == "send1" || w == "send2" || w == "send3") P.ovSend[w[4] - '1'] = -1;
        if (w == "pan") P.pan = std::clamp(v, -64, 63);
        else if (w == "out") P.out = std::clamp(v, 0, trk_out_count() - 1);
        else if (w == "fx") P.fx = v != 0;
        else if (w == "vol") P.vol = std::clamp(v, 0, 127);
        else if (w == "mout") P.mout = std::clamp(v, 0, 16);
        else if (w == "send1" || w == "send2" || w == "send3") P.send[w[4] - '1'] = std::clamp(v, 0, 127);
        else { pd_error(x, "eps~: trk pan|out|fx|vol|send1|send2|send3|mout"); return; }
        t_atom a[3];
        SETFLOAT(&a[0], k + 1);
        SETSYMBOL(&a[1], gensym(w.c_str()));
        SETFLOAT(&a[2], w == "pan" ? P.pan : w == "out" ? P.out : w == "fx" ? P.fx : w == "vol" ? P.vol :
                        w.compare(0, 4, "send") == 0 ? P.send[w[4] - '1'] : P.mout);
        outlet_anything(x->info, gensym("trk"), 3, a);
        return;
    } else if (is("plugin")) {
        // plugin <name> [k]: track k (9-16, default the selected) holds the plugin <name>
        // (juno, tx81z, poly800: epsp.i~ makes it, its audio comes into the plugin inlets);
        // plugin none [k]: none (the track is an EPS track again). Outlet: plugin k <name> / -
        const int k = argc >= 2 ? static_cast<int>(atom_getfloat(argv + 1)) - 1 : x->sel;
        if (argc < 1 || argv[0].a_type != A_SYMBOL) { pd_error(x, "eps~: plugin <name>|none [track]"); return; }
        if (k < kPlugFirst || k >= kParts) {
            out_display(x, "PLUGIN", "TRACKS 9-16 ONLY");
            pd_error(x, "eps~: plugin: only tracks 9-16");
            return;
        }
        std::string nm = atom_getsymbol(argv)->s_name;
        if (nm == "none" || nm == "-") nm.clear();
        plug_set(x, k, nm);
    } else if (is("fxidle")) {      // fxidle 0/1: the chip sleeps when nothing comes out; fxidle: status
        if (argc > 0 && argv[0].a_type == A_FLOAT) { fx_sync(x); x->fx->idleOn = atom_getfloat(argv) != 0; }
        t_atom a[4];
        SETFLOAT(&a[0], x->fx->idleOn ? 1 : 0);
        SETFLOAT(&a[1], x->fx->asleep ? 1 : 0);
        SETFLOAT(&a[2], float(x->fx->quietIn / x->sr));     // seconds of silent input, of still output
        SETFLOAT(&a[3], float(x->fx->quietOut / x->sr));
        outlet_anything(x->info, gensym("fxidle"), 4, a);
    } else if (is("engine")) {      // engine eps|classic; engine: status
        if (!x->sampler) { pd_error(x, "eps~: engine: no instrument loaded"); return; }
        if (argc > 0 && argv[0].a_type == A_SYMBOL) {
            const std::string e = atom_getsymbol(argv)->s_name;
            if (e == "classic") x->sampler->setEngine(eps::Sampler::kEngineClassic);
            else if (e == "mirage") x->sampler->setEngine(eps::Sampler::kEngineMirage);
            else if (e == "eps") x->sampler->setEngine(eps::Sampler::kEngineEps);
            else { pd_error(x, "eps~: engine eps, classic or mirage"); return; }
            apply(x);
        }
        t_atom a[2];
        const int en = x->sampler->engine();
        SETSYMBOL(&a[0], gensym(en == eps::Sampler::kEngineClassic ? "classic"
                                : en == eps::Sampler::kEngineMirage ? "mirage" : "eps"));
        SETFLOAT(&a[1], x->sampler->chipRate());
        outlet_anything(x->info, gensym("engine"), 2, a);
    } else if (is("resonance")) {   // resonance -127..127 (offset); resonance: status
        if (!x->sampler) { pd_error(x, "eps~: resonance: no instrument loaded"); return; }
        if (argc > 0 && argv[0].a_type == A_FLOAT) x->sampler->setResonance(int(atom_getfloat(argv)));
        t_atom a;
        SETFLOAT(&a, float(x->sampler->resonance()));
        outlet_anything(x->info, gensym("resonance"), 1, &a);
    } else if (is("fxcompile")) {   // fxcompile 0/1: the ESP program as native code; fxcompile: status
        t_eps::Fx& F = *x->fx;
        if (argc > 0 && argv[0].a_type == A_FLOAT) {
            fx_sync(x);
            F.compileOn = atom_getfloat(argv) != 0;
            F.compileTold = false;
            if (!F.compileOn) F.m.esp().setCompiled(nullptr);
            else fx_compile_poll(x);
        }
        int state = 0;
        if (F.m.loaded() && g_espc) state = g_espc->status(F.m.esp().program().key);
        t_atom a[3];
        SETFLOAT(&a[0], F.compileOn ? 1 : 0);
        SETFLOAT(&a[1], F.compileOn && F.m.esp().usingCompiled() ? 1 : 0);
        SETFLOAT(&a[2], float(state));
        outlet_anything(x->info, gensym("fxcompile"), 3, a);
    } else if (is("fxthread")) {    // fxthread 0/1: the effect on a core of its own; fxthread: status
        if (argc > 0 && argv[0].a_type == A_FLOAT) fx_thread(x, atom_getfloat(argv) != 0);
        t_atom a[3];
        SETFLOAT(&a[0], x->fx->work ? 1 : 0);
        SETFLOAT(&a[1], x->fx->work ? float(x->fx->work->overruns) : 0.f);
        SETFLOAT(&a[2], float(std::thread::hardware_concurrency()));
        outlet_anything(x->info, gensym("fxthread"), 3, a);
    } else if (is("autosample")) {
        as_command(x, argc, argv);
    } else if (is("plugmsg")) {
        // plugmsg k <message of the plugin> (epsp-slot): preset i name (juno: its list and
        // what it plays), name <n> (juno), voice <n> (tx81z): what the track shows
        if (argc < 2 || argv[1].a_type != A_SYMBOL) return;
        const int k = n - 1;
        if (k < kPlugFirst || k >= kParts || x->parts[k].plugin.empty()) return;
        Part& P = x->parts[k];
        const std::string w = atom_getsymbol(argv + 1)->s_name;
        auto sym = [&](int i) { return argc > i ? (argv[i].a_type == A_SYMBOL ? std::string(atom_getsymbol(argv + i)->s_name)
                                                                              : std::to_string(int(atom_getfloat(argv + i)))) : std::string(); };
        bool shown = false;
        if (w == "preset" && argc >= 4) {
            const int i = static_cast<int>(atom_getfloat(argv + 2));
            std::vector<std::string>& ps = g_plugPresets[P.plugin];
            if (i >= 0 && i < 1024) {
                if (int(ps.size()) <= i) ps.resize(size_t(i + 1), "");
                ps[size_t(i)] = sym(3);
            }
            if (i == P.pidx) { P.name = sym(3); shown = true; }
        } else if ((w == "info" || w == "fm") && argc >= 4 && argv[2].a_type == A_SYMBOL) {
            // a parameter's value (tx81z: fm <macro> <0-127> <text> for its PERFORM row)
            const std::string pn = atom_getsymbol(argv + 2)->s_name;
            // the encoder being turned keeps its own position: a switch answers with the middle
            // of its zone (saw on: 96), which sent back would pull the encoder there at every
            // step and it could never leave the zone (range, chorus, model ... not editable)
            const bool turning = k == x->sel && pn == *x->plugLast && clock_gettimesince(x->plugLastT) < 1000;
            if (!turning) P.pval[pn] = static_cast<int>(atom_getfloat(argv + 3));
            P.ptext[pn] = sym(4);
            if (k == x->sel) lk_plug_info(x, pn);
            return;
        } else if (w == "name" || w == "voice") {
            const std::vector<std::string>& ps = plug_presets(P.plugin);
            const std::string code = P.plugin == "tx81z" && P.pidx >= 0 && P.pidx < int(ps.size()) ? ps[size_t(P.pidx)] + " " : "";
            P.name = code + sym(2);
            shown = true;
        }
        if (shown) {
            out_part(x, k);
            if (k == x->sel) lk_refresh(x, false);
        }
    } else if (is("plugname")) {    // plugname k <name>: what the plugin plays (its preset), shown
        if (argc >= 2) {
            const int k = n - 1;
            if (k >= kPlugFirst && k < kParts && !x->parts[k].plugin.empty()) {
                x->parts[k].name = argv[1].a_type == A_SYMBOL ? atom_getsymbol(argv + 1)->s_name : "";
                out_part(x, k);
                if (k == x->sel) lk_refresh(x, false);
            }
        }
    } else if (is("instdelete")) {   // instdelete [k]: DELETE INSTRUMENT (default the selected)
        const int k = argc >= 1 ? n - 1 : x->sel;
        if (k >= 0 && k < kParts) delete_part(x, k, false);
    } else if (is("txchannel")) {
        x->txchannel = std::clamp(n, 1, 16);
        out_value(x, "txchannel", x->txchannel);
    } else if (is("thru")) {
        x->thru = n != 0;
        out_value(x, "thru", x->thru);
    } else if (is("mod")) {
        // mod <slot 1-15> <cv 1-8, 0 off> <track 1-16, 0 the selected> <target 1..> <amount -100..100> <bi 0|1>
        // (the targets: EPS track WHEEL PEDAL XCTRL PRESS, tx81z WHEEL BREATH FOOT); mod <slot>: shows it
        if (argc < 1) return;
        const int i = std::clamp(int(atom_getfloat(argv)) - 1, 0, kModSlots - 1);
        ModSlot& m = x->mod[i];
        if (argc >= 2) m.in = std::clamp(int(atom_getfloat(argv + 1)), 0, kCvIns) - 1;
        if (argc >= 3) { const int t = int(atom_getfloat(argv + 2)); m.trk = t <= 0 ? kModSel : std::clamp(t - 1, 0, kParts - 1); }
        if (argc >= 4) m.tgt = std::max(0, int(atom_getfloat(argv + 3)) - 1);
        if (argc >= 5) m.amt = std::clamp(int(atom_getfloat(argv + 4)), -100, 100);
        if (argc >= 6) m.bi = atom_getfloat(argv + 5) != 0;
        x->modDirty = true;
        post("eps~: mod %d: %s", i + 1, mod_text(x, i).c_str());
        lk_refresh(x, false);
    } else if (is("cv")) {
        // cv: the CV inputs now (0..1, smoothed) to the Pd window
        std::string t;
        for (int c = 0; c < kCvIns; ++c) { char b[24]; std::snprintf(b, sizeof b, " %d:%.3f", c + 1, x->cvS[c]); t += b; }
        post("eps~: cv%s", t.c_str());
    } else if (is("local")) {
        // local 1: the keys play the selected track; local 0 (local off): only the sequencer
        // (midiin) plays, the keys go out to it and come back; local: toggle. Pad 8 in PLAY.
        x->local = argc > 0 ? (n != 0) : !x->local;
        out_value(x, "local", x->local);
        if (!lk_text(x, x->local ? "LOCAL ON" : "LOCAL OFF", x->local ? "KEYS PLAY" : "KEYS SILENT"))
            out_display_text(x, x->local ? "LOCAL ON" : "LOCAL OFF", x->local ? "keys play" : "keys silent");
        lk_refresh(x, false);
    } else if (is("midiin")) {
        // midiin hw:2 (card 2, device 0): eps~ reads that MIDI port itself (not through Bela: its input came
        // late under load); midiin off: no more. The port must not be opened by bela_setMidi.
        rmi_open(x, argc > 0 && argv[0].a_type == A_SYMBOL ? atom_getsymbol(argv)->s_name
                    : argc > 0 && atom_getfloat(argv) == 0 ? "off" : "");
    } else if (is("midilog")) {
        // midilog 1: every MIDI message eps~ receives (in) and every one it passes to a plugin
        // track (plug) to the Pd window, with the time in ms - to find notes that go missing
        // midilog 2: only what does not add up (eps~ check: ...), every 10 s a summary and
        // juno~'s own count (juno~ check: ...); midilog 0: off
        const int was = x->midilog;
        x->midilog = n;
        if (n == 2 && was != 2) {
            *x->mchk = MidiCheck();
            post("eps~ check: on - only problems, every 10 s a summary");
            clock_delay(x->mchkclock, 10000);
        } else if (n != 2) {
            clock_unset(x->mchkclock);
        }
    } else if (is("status")) {
        out_source(x);
        out_value(x, "channel", x->channel);
        out_value(x, "txchannel", x->txchannel);
        out_value(x, "thru", x->thru);
        out_value(x, "presets", static_cast<t_float>(g_lib.size()));
        out_value(x, "sounding", x->sampler ? x->sampler->activeVoiceCount() : 0);
    } else if (is("fx")) {
        // fx 0 / 1: FX=OFF / back to the mode before; fx (no argument) = the effect, parameters
        if (argc >= 1) fx_set_mode(x, f != 0 ? std::max(1, x->fx->lastMode) : 0);
        fx_info(x);
        fx_page_out(x);
        if (argc == 0) {
            const auto& ps = x->fx->m.params();
            for (size_t k = 0; k < ps.size(); ++k) {
                t_atom a[6];
                SETFLOAT(&a[0], static_cast<t_float>(k));
                SETSYMBOL(&a[1], gensym(spaces_to_underscore(ps[k].name.empty() ? "-" : ps[k].name).c_str()));
                SETFLOAT(&a[2], ps[k].lo);
                SETFLOAT(&a[3], ps[k].hi);
                SETFLOAT(&a[4], ps[k].value);
                const std::string item = ps[k].items.empty() ? "" :
                    ps[k].items[size_t(std::clamp(ps[k].value, 0, int(ps[k].items.size()) - 1))];
                SETSYMBOL(&a[5], gensym(item.empty() ? "-" : spaces_to_underscore(item).c_str()));
                outlet_anything(x->info, gensym("fxparam"), 6, a);
            }
        }
        return;
    } else if (is("fxmode")) {
        // fxmode off / inst / bank / rom n, fxmode step 1 / -1, fxmode n (0 OFF 1 INST 2 BANK 3.. ROM)
        t_eps::Fx& F = *x->fx;
        int m = F.mode;
        const std::string w = argc >= 1 && argv[0].a_type == A_SYMBOL ? atom_getsymbol(argv)->s_name : "";
        const int arg2 = argc >= 2 ? static_cast<int>(atom_getfloat(argv + 1)) : 1;
        if (w == "off") m = 0;
        else if (w == "inst") m = 1;
        else if (w == "bank") m = 2;
        else if (w == "rom") m = 2 + std::clamp(arg2, 1, std::max(1, fx_mode_count() - 3));
        else if (w == "step") m = ((F.mode + (arg2 < 0 ? -1 : 1)) % fx_mode_count() + fx_mode_count()) % fx_mode_count();
        else if (argc >= 1 && argv[0].a_type == A_FLOAT) m = n;
        else { pd_error(x, "eps~: fxmode off|inst|bank|rom n|step 1|-1"); return; }
        fx_set_mode(x, m);
        const std::string head = "FX=" + fx_mode_text(F.mode);
        if (lk_drawing(x)) {
            std::string a1, b1;
            lk_split(fx_mode_name(x, F.mode), a1, b1);
            lk_screen(x, 10, head + (F.m.loaded() ? "  " + std::to_string(int(F.m.rate() / 1000 + 0.5)) + "KHZ" : ""), a1, b1);
        } else {
            out_display_text(x, head, fx_mode_name(x, F.mode));
        }
        return;
    } else if (is("fxtype")) {
        // The Launchkey's FX pad: fxtype show, fxtype step: OFF -> ROM -> DISK (the bank
        // effect, effect files load there) -> INST (if the instrument has one) -> OFF.
        t_eps::Fx& F = *x->fx;
        const std::string w = argc >= 1 && argv[0].a_type == A_SYMBOL ? atom_getsymbol(argv)->s_name : "show";
        if (w == "step") {
            const int cat = F.mode <= 0 ? 0 : (F.mode >= 3 ? 1 : (F.mode == 2 ? 2 : 3));
            int m = 0;
            for (int k = 1; k <= 4; ++k) {
                const int c = (cat + k) % 4;
                if (c == 1 && g_fxRomList.empty()) continue;
                if (c == 3 && F.inst.empty()) continue;
                m = c == 0 ? 0 : (c == 1 ? std::clamp(F.lastRom, 3, fx_mode_count() - 1) : (c == 2 ? 2 : 1));
                break;
            }
            fx_set_mode(x, m);
        }
        lk_fx_type_show(x);
        return;
    } else if (is("fxpage")) {   // fxpage 1 / -1 / 0: the next / previous / first 8 parameters
        if (argc >= 1 && n == 0) x->fx->page = 0;   // fxpage 0: the first
        else x->fx->page += n < 0 ? -1 : 1;
        fx_page_out(x);
        return;
    } else if (is("fxsel") || is("fxfolder")) {
        // LOAD EFFECT, the effect files by folder: fxsel 1 / -1 the next / previous in the
        // folder, fxfolder 1 / -1 the next / previous folder (its first file), fxsel k / fxfolder
        // k with "set": the k-th (from 0); fxsel cancel: stop. Outlet fxpick name k/n folder.
        t_eps::Fx& F = *x->fx;
        if (is("fxsel") && argc >= 1 && argv[0].a_type == A_SYMBOL && !std::strcmp(atom_getsymbol(argv)->s_name, "cancel")) {
            F.picking = false;
            fx_page_out(x);
            return;
        }
        const int cnt = fx_file_count();
        if (cnt == 0) {
            if (!lk_text(x, "LOAD EFFECT", "NO EFFECTS")) out_display_text(x, "Load effect", "no effects");
            return;
        }
        const bool set = argc >= 2 && argv[0].a_type == A_SYMBOL && !std::strcmp(atom_getsymbol(argv)->s_name, "set");
        const int arg = set ? static_cast<int>(atom_getfloat(argv + 1)) : n;
        if (!F.picking) { F.picking = true; F.pick = std::clamp(F.pick, 0, cnt - 1); if (!set && is("fxsel")) F.pick -= arg < 0 ? 0 : 1; }
        int first = 0, num = 0;
        if (is("fxfolder")) {
            const std::vector<std::string> fo = fx_folders();
            const int nf = int(fo.size());
            const int cur = fx_folder_of(std::clamp(F.pick, 0, cnt - 1));
            const int to = set ? std::clamp(arg, 0, nf - 1) : ((cur + (arg < 0 ? -1 : 1)) % nf + nf) % nf;
            for (int k = 0; k < cnt; ++k) if (g_fxFileList[size_t(k)].folder == fo[size_t(to)]) { F.pick = k; break; }
        } else {
            fx_folder_span(std::clamp(F.pick, 0, cnt - 1), first, num);
            if (F.pick < 0) { fx_folder_span(0, first, num); F.pick = first + num - 1; }
            const int in = set ? std::clamp(arg, 0, num - 1) : ((F.pick - first + (arg < 0 ? -1 : 1)) % num + num) % num;
            F.pick = first + in;
        }
        fx_folder_span(F.pick, first, num);
        const std::string nm = fx_file_name(F.pick), fo = fx_folder_text(g_fxFileList[size_t(F.pick)].folder);
        t_atom a[3];
        SETSYMBOL(&a[0], gensym(spaces_to_underscore(nm).c_str()));
        SETSYMBOL(&a[1], gensym((std::to_string(F.pick - first + 1) + "/" + std::to_string(num)).c_str()));
        SETSYMBOL(&a[2], gensym(spaces_to_underscore(fo).c_str()));
        outlet_anything(x->info, gensym("fxpick"), 3, a);
        std::string head = rel_name(fo);
        for (char& ch : head) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        head += " " + std::to_string(F.pick - first + 1) + "/" + std::to_string(num);
        const std::string& bus = g_fxFileList[size_t(F.pick)].buses;
        if (lk_drawing(x)) {
            std::string a1, b1;
            lk_split(nm, a1, b1);
            if (!bus.empty() && b1.empty()) b1 = bus;   // what FX1 / FX2 do
            lk_screen(x, 10, head, a1, b1);
        } else {
            out_display_text(x, "Load effect " + head, nm + (bus.empty() ? "" : "  " + bus));
        }
        return;
    } else if (is("fxload")) {   // fxload: the file browsed to; fxload k: file k (fxlist): the bank effect
        if (argc < 1 && fx_file_count() == 0) {
            if (!lk_text(x, "LOAD EFFECT", "NO EFFECTS")) pd_error(x, "eps~: fxload: no effect files");
            return;
        }
        const int k = argc >= 1 ? n : std::clamp(x->fx->pick, 0, fx_file_count() - 1);
        if (fx_load_file(x, k)) out_display(x, "Bank effect", fx_file_name(k));
        return;
    } else if (is("fxlist")) {   // the effect files: fxsource k name; the ROM effects: fxrom k name
        for (int k = 0; k < fx_file_count(); ++k) {
            t_atom a[2];
            SETFLOAT(&a[0], k);
            SETSYMBOL(&a[1], gensym(spaces_to_underscore(fx_file_name(k)).c_str()));
            outlet_anything(x->info, gensym("fxsource"), 2, a);
        }
        for (size_t k = 0; k < g_fxRomList.size(); ++k) {
            t_atom a[2];
            SETFLOAT(&a[0], static_cast<t_float>(k + 1));
            SETSYMBOL(&a[1], gensym(spaces_to_underscore(g_fxRomList[k].name).c_str()));
            outlet_anything(x->info, gensym("fxrom"), 2, a);
        }
        return;
    } else if (is("fxcopy")) {   // fxcopy bank / inst: COPY CURRENT EFFECT TO BANK / TO INST
        const bool toBank = argc >= 1 && argv[0].a_type == A_SYMBOL && !std::strcmp(atom_getsymbol(argv)->s_name, "bank");
        std::string err;
        if (fx_copy(x, toBank, err)) out_display(x, toBank ? "Copied to bank" : "Copied to inst", fx_mode_name(x, toBank ? 2 : 1));
        else { pd_error(x, "eps~: fxcopy: %s", err.c_str()); out_display(x, "Not copied", err); }
        return;
    } else if (is("fxdelete")) { // DELETE INST EFFECT: the instrument keeps no effect (saved so)
        t_eps::Fx& F = *x->fx;
        if (!x->sampler) return;
        fx_park(x);
        F.inst.clear();
        F.instSet = true;
        if (F.mode == 1) fx_play(x);
        else fx_page_out(x);
        out_display(x, "Inst effect", "deleted");
        return;
    } else if (is("fxsave")) {   // fxsave [name]: SAVE BANK EFFECT into the folder shown
        std::string err, saved;
        if (fx_save(x, argc >= 1 ? pd_text(argc, argv) : std::string(), saved, err)) out_display(x, "Effect saved", saved);
        else { pd_error(x, "eps~: fxsave: %s", err.c_str()); out_display(x, "Not saved", err); }
        return;
    } else if (is("fxvar")) {    // fxvar 1 / -1: the next / previous variation (round)
        fx_edit_prepare(x);
        const int v = fx_variation(x->fx->m);
        if (v >= 0) {
            const auto& p = x->fx->m.params()[size_t(v)];
            const int span = p.hi - p.lo + 1;
            x->fx->m.setParam(v, p.lo + ((p.value - p.lo + (n < 0 ? -1 : 1)) % span + span) % span);
            out_display(x, "Variation", fx_value_text(x->fx->m.params()[size_t(v)]));
        }
        fx_page_out(x);
        return;
    } else if (is("fxcell")) {   // fxcell k 0-127: parameter k of the page shown
        const std::vector<int> cells = fx_cells(x->fx->m);
        const size_t c = size_t(x->fx->page * 8 + n);
        if (argc >= 2 && n >= 0 && n < 8 && c < cells.size() && cells[c] >= 0) {
            const bool wasRom = x->fx->mode >= 3;
            fx_edit_prepare(x);
            const auto& p = x->fx->m.params()[size_t(cells[c])];
            x->fx->m.setParam(cells[c], fx_from127(p, static_cast<int>(atom_getfloat(argv + 1))));
            const auto& q = x->fx->m.params()[size_t(cells[c])];
            out_display(x, q.name, fx_value_text(q));
            if (wasRom || q.variation) {
                fx_page_out(x);             // a ROM effect became the bank effect / all values new
            } else {
                t_atom b[4];
                SETFLOAT(&b[0], n);
                SETSYMBOL(&b[1], gensym(spaces_to_underscore(q.name.empty() ? "-" : q.name).c_str()));
                SETFLOAT(&b[2], fx_to127(q));
                SETSYMBOL(&b[3], gensym(spaces_to_underscore(fx_value_text(q)).c_str()));
                outlet_anything(x->info, gensym("fxcell"), 4, b);
            }
        }
        return;
    } else if (is("fxparam")) {
        // fxparam k value: parameter k of the effect (as "fx" lists them)
        fx_edit_prepare(x);
        if (argc >= 2 && x->fx->m.setParam(n, static_cast<int>(atom_getfloat(argv + 1)))) {
            const auto& p = x->fx->m.params()[size_t(n)];
            out_display(x, p.name, p.items.empty() ? std::to_string(p.value) :
                        p.items[size_t(std::clamp(p.value, 0, int(p.items.size()) - 1))]);
        }
        return;
    } else if (is("bend")) {
        x->bend = f;
        if (x->sampler) x->sampler->setBend(f);
        return;
    } else if (is("mod")) {
        x->wheel = f;
        if (x->sampler) x->sampler->setModWheel(f);
        return;
    } else if (is("pressure") || is("pedal") || is("xctrl")) {
        if (x->sampler) {
            if (is("pressure")) x->sampler->setPressure(f);
            else if (is("pedal")) x->sampler->setPedal(f);
            else x->sampler->setXctrl(f);
        }
        x->ctl[is("pressure") ? 0 : (is("pedal") ? 1 : 2)] = f;
        return;
    } else if (is("polypressure")) {
        if (argc >= 2 && x->sampler) x->sampler->setPolyPressure(n, atom_getfloat(argv + 1));
        return;
    } else if (is("sustain")) {
        x->sustain = f != 0;
        if (x->sampler) x->sampler->setSustain(x->sustain);
        return;
    } else if (is("stop") || is("reset")) {
        if (x->sampler) x->sampler->allNotesOff();
        return;
    } else {
        pd_error(x, "eps~: no method for '%s'", c);
        return;
    }
    apply(x);
    report(x);
    if (touched) out_shown(x, touched->name, touched->label, value_text(*touched, x->value[control_index(touched)]));
}

void eps_command(t_eps* x, t_symbol* s, int argc, t_atom* argv) {
    eps_command_core(x, s, argc, argv);
    lk_refresh(x, false);
}

// follow key: the editor shows the layer and wavesample of the key played
void follow_note(t_eps* x, int n) {
    if (!x->sampler || !x->editor->follow) return;
    const eps::Instrument& in = x->sampler->instrument();
    const int mask = in.patches[std::clamp(x->value[kC_patch], 0, 3)];
    if (x->editor->followKey(in, n, mask)) {
        out_sel(x);
        out_edump(x, "lmwepf");
    }
}

void eps_note(t_eps* x, t_float note, t_float velocity) {
    const int n = static_cast<int>(note);
    if (n < 0 || n > 127) return;
    if (x->thru) {
        const int v = std::clamp(static_cast<int>(velocity), 0, 127);
        outlet_float(x->info, 0x90 | ((x->txchannel - 1) & 0x0F));
        outlet_float(x->info, n);
        outlet_float(x->info, v);
    }
    if (velocity > 0 && rec_key(x, n)) return;
    if (rec_plug_keys(x, 0x90, n, std::clamp(static_cast<int>(velocity), 0, 127))) return;
    trk_mout(x, x->sel, 0x90, n, std::clamp(static_cast<int>(velocity), 0, 127));
    if (plug_midi(x, x->sel, 0x90, n, std::clamp(static_cast<int>(velocity), 0, 127))) return;
    if (!x->sampler) return;
    if (velocity > 0 && x->lkOn && (x->lk->area() == eps::kAreaPTable || !std::strcmp(x->lk->current().id, "E8"))) {   // the source key
        x->ptab->src = std::clamp(x->sampler->keyOf(n), 21, 108);
        pt_show_key(x);
        lk_refresh(x, false);
    }
    if (velocity > 0) x->sampler->noteOn(n, std::clamp(static_cast<int>(velocity), 1, 127));
    else x->sampler->noteOff(n);
    if (velocity > 0) follow_note(x, n);
}

void eps_float(t_eps* x, t_float f) { eps_note(x, f, x->velocity); }

void part_midi(t_eps* x, int k, int status, int d1, int d2);

void eps_list(t_eps* x, t_symbol*, int argc, t_atom* argv) {
    if (argc >= 3 && x->channel && static_cast<int>(atom_getfloat(argv + 2)) != x->channel) {
        const int chan = static_cast<int>(atom_getfloat(argv + 2));   // the locations on it
        const int nt = std::clamp(static_cast<int>(atom_getfloat(argv)), 0, 127);
        const int vel = std::clamp(static_cast<int>(atom_getfloat(argv + 1)), 0, 127);
        for (int k = 0; k < kParts; ++k)
            if (x->parts[k].channel == chan) {
                if (k == x->sel) eps_note(x, nt, vel);
                else part_midi(x, k, 0x90, nt, vel);
            }
        return;
    }
    if (argc >= 2) eps_note(x, atom_getfloat(argv), atom_getfloat(argv + 1));
    else if (argc == 1) eps_float(x, atom_getfloat(argv));
}

void eps_proxy_anything(t_eps_proxy* p, t_symbol* s, int argc, t_atom* argv) {
    eps_command(p->owner, s, argc, argv);
}

// ---- raw MIDI -------------------------------------------------------------------

void midi_selected(t_eps* x, int status, int d1, int d2);

void midi_message(t_eps* x, int status, int d1, int d2);
void midi_selected(t_eps* x, int status, int d1, int d2);
void part_midi(t_eps* x, int k, int status, int d1, int d2);
void midi_check(t_eps* x, int status, int d1, int d2);

// A CC 20-119 from the sequencer to a plugin track: the controller layer's pages, as on the
// Mac (juno CC 20 cutoff, 21 res ...): the same as turning that encoder, the track selected or
// not; the Launchkey's encoders follow, the display stays quiet.
bool seq_plug_cc(t_eps* x, int k, int cc, int v) {
    Part& P = x->parts[k];
    if (k < kPlugFirst || P.plugin.empty()) return false;
    int pg = 0, enc = 0;
    if (!eps::Surface::ccPage(cc, pg, enc)) return false;
    const PlugDef* d = nullptr;
    for (const PlugDef& e : kPlugDefs) if (P.plugin == e.name) d = &e;
    if (!d) return false;
    if (pg >= d->rows || !*d->row[pg].names[enc]) return true;   // a place without a control
    const char* nm = d->row[pg].names[enc];
    P.pval[nm] = v;
    t_atom a[4];
    SETFLOAT(&a[0], k + 1);
    SETSYMBOL(&a[1], gensym("n"));
    SETSYMBOL(&a[2], gensym(nm));
    SETFLOAT(&a[3], v);
    outlet_anything(x->info, gensym("plugctl"), 4, a);
    return true;
}

// A CC 20-42 from the sequencer to an EPS track: the cells of T1 TRACK (volume, pan, sends),
// P1 PERFORM and P2 PLAY as the encoders of PLAY have them (CC page 1-3); the value lies over the
// track's own while playing (Part::ov), the encoder shows and keeps its own.
bool seq_eps_cc(t_eps* x, int k, int cc, int v) {
    Part& P = x->parts[k];
    if (!P.plugin.empty()) return false;
    if (cc == (k == x->sel ? x->value : P.value)[kC_xcc]) return false;   // XCTRL wins
    int pg = 0, enc = 0;
    if (!eps::Surface::ccPage(cc, pg, enc) || pg > 2) return false;
    const eps::PageCell& c = eps::kPages[pg].cell[enc];
    if (c.kind == 'c') {
        const Control* nc = find_control(c.target);
        if (!nc) return true;
        P.ov[control_index(nc)] = from127(*nc, v);
        apply_part(x, k);
        return true;
    }
    if (c.kind == 't') {
        const std::string n = c.target;
        if (n == "vol") P.ovVol = std::clamp(v, 0, 127);
        else if (n == "pan") P.ovPan = std::clamp(v - 64, -64, 63);
        else if (n.compare(0, 4, "send") == 0) P.ovSend[std::clamp(n[4] - '1', 0, 2)] = std::clamp(v, 0, 127);
        return true;                                 // MIDI IN / OUT, OUTPUT: not from the sequencer
    }
    return false;
}

// A message from the sequencer's port (midiin): every track on its channel plays it, selected
// or not. The base channel (the keys play the selected track) and the Launchkey's pads and
// encoders are for the keyboard ports only - the Cirklon's track 1 on channel 1 went to the
// selected track, its drums on channel 10 (the pad channel) worked the pads.
void midi_message_seq(t_eps* x, int status, int d1, int d2) {
    if (x->midilog == 2) midi_check(x, status, d1, d2);
    if (x->midilog == 1 && (status & 0xF0) != 0xB0)
        post("eps~ midi seq  %9.1f ch %2d %s %3d %3d", clock_gettimesince(0), (status & 0x0F) + 1,
             (status & 0xF0) == 0x90 ? (d2 ? "on " : "off") : (status & 0xF0) == 0x80 ? "off" : "msg", d1, d2);
    const int chan = (status & 0x0F) + 1;
    for (int k = 0; k < kParts; ++k)
        if (x->parts[k].channel == chan) {
            if ((status & 0xF0) == 0xB0 && (seq_plug_cc(x, k, d1, d2) || seq_eps_cc(x, k, d1, d2))) continue;
            if (k == x->sel) midi_selected(x, status, d1, d2);
            else part_midi(x, k, status, d1, d2);
        }
}

void rmi_tick(t_eps* x) {
    RawMidiIn* R = x->rmi;
    if (!R) return;
    RawMidiIn::Msg m;
    bool any = false;
    while (R->pop(m)) {
        const double lat = (RawMidiIn::nowUs() - m.t) / 1000.0;
        if (lat > x->rmiLatMax) x->rmiLatMax = lat;
        midi_message_seq(x, m.st, m.d1, m.d2);
        any = true;
    }
    if (any) lk_refresh(x, false);
    clock_delay(x->rmiclock, 1);
}

void rmi_close(t_eps* x) {
    if (!x->rmi) return;
    x->rmi->quit.store(true, std::memory_order_release);
    if (x->rmi->th.joinable()) x->rmi->th.join();
#ifdef __linux__
    if (x->rmi->fd >= 0) ::close(x->rmi->fd);
#endif
    post("eps~: midiin: %s closed", x->rmi->dev.c_str());
    delete x->rmi;
    x->rmi = nullptr;
    clock_unset(x->rmiclock);
}

// midiin hw:C,D[,S] | /dev/snd/midiCcDd: read that port here; midiin off: no more
void rmi_open(t_eps* x, const std::string& spec) {
    rmi_close(x);
    if (spec.empty() || spec == "off" || spec == "0") return;
#ifdef __linux__
    std::string path = spec;
    int c = 0, d = 0;
    if (std::sscanf(spec.c_str(), "hw:%d,%d", &c, &d) >= 1) path = "/dev/snd/midiC" + std::to_string(c) + "D" + std::to_string(d);
    const int fd = ::open(path.c_str(), O_RDONLY | O_NONBLOCK);
    if (fd < 0) {
        pd_error(x, "eps~: midiin: cannot open %s (%s) - is it in use (bela_setMidi)?", path.c_str(), std::strerror(errno));
        return;
    }
    RawMidiIn* R = new RawMidiIn();
    R->fd = fd;
    R->dev = spec;
    R->th = std::thread([R] { R->run(); });
    x->rmi = R;
    x->rmiLatMax = 0;
    post("eps~: midiin: reading %s (%s) itself", spec.c_str(), path.c_str());
    clock_delay(x->rmiclock, 1);
#else
    pd_error(x, "eps~: midiin: only on Linux (the Bela)");
#endif
}

void midi_check(t_eps* x, int status, int d1, int d2) {
    MidiCheck& M = *x->mchk;
    const int ch = status & 0x0F, k = d1 & 0x7F;
    const double now = clock_gettimesince(0);
    const int type = status & 0xF0;
    if (type != 0x90 && type != 0x80) {             // what else comes: some of it stops or holds notes
        if (type == 0xB0) {
            ++M.ccs;
            M.ccSeen[k] = true;
            if (k == 64 || k == 120 || k == 121 || k == 123 || k == 7)
                post("eps~ check: ch %d CC %d = %d (%s)", ch + 1, k, d2 & 0x7F,
                     k == 64 ? "sustain: notes held on" : k == 7 ? "volume" : k == 121 ? "reset controllers" : "all notes off");
        } else if (type == 0xC0) {
            ++M.pcs;
            post("eps~ check: ch %d program change %d (the plugin changes its preset)", ch + 1, k);
        } else if (type == 0xE0) {
            ++M.bends;
        } else {
            ++M.others;
        }
        return;
    }
    if (type == 0x90 && d2 > 0) {
        ++M.ons;
        if (M.held[ch][k])
            post("eps~ check: ch %d key %d on again, still held since %.0f ms (its off lost, or notes overlap)",
                 ch + 1, k, now - M.onT[ch][k]), ++M.onHeld;
        M.held[ch][k] = true;
        M.onT[ch][k] = now;
        if (now - M.lastOn > 30) {                   // a new chord (notes within 30 ms: one chord)
            if (M.chords > 0 || M.lastOn > 0) {
                const double gap = now - M.chordStart;
                M.gaps.push_back(gap);
                if (M.medGap > 0 && std::fabs(gap - M.medGap) > 0.15 * M.medGap + 3)
                    post("eps~ check: chord %.0f ms after the one before (usually %.0f ms)", gap, M.medGap);
            }
            M.chordStart = now;
            M.chordN = 0;
            ++M.chords;
        }
        ++M.chordN;
        const double sp = now - M.chordStart;
        if (sp > M.spreadMax) M.spreadMax = sp;
        if (sp >= 10) post("eps~ check: ch %d key %d came %.0f ms after the first note of its chord (late)", ch + 1, k, sp);
        M.lastOn = now;
    } else {
        ++M.offs;
        if (!M.held[ch][k]) post("eps~ check: ch %d key %d off without its on (the on was lost)", ch + 1, k), ++M.offNoOn;
        else {
            const double d = now - M.onT[ch][k];
            M.durs.push_back(d);
            if (M.medDur > 0 && std::fabs(d - M.medDur) > 0.15 * M.medDur + 3)
                post("eps~ check: ch %d key %d lasted %.0f ms (usually %.0f ms)", ch + 1, k, d, M.medDur);
        }
        M.held[ch][k] = false;
    }
}

void midi_check_tick(t_eps* x) {
    MidiCheck& M = *x->mchk;
    const double now = clock_gettimesince(0);
    int heldNow = 0;
    for (int c = 0; c < 16; ++c)
        for (int k = 0; k < 128; ++k)
            if (M.held[c][k]) {
                ++heldNow;
                if (now - M.onT[c][k] > 4000)
                    post("eps~ check: ch %d key %d held for %.1f s (its off lost?)", c + 1, k, (now - M.onT[c][k]) / 1000);
            }
    post("eps~ check 10 s: %u on %u off, %u chords, off without on %u, on while held %u, chord spread max %.1f ms, keys held now %d",
         M.ons, M.offs, M.chords, M.offNoOn, M.onHeld, M.spreadMax, heldNow);
    std::string cl;
    for (int c = 0; c < 128; ++c) if (M.ccSeen[c]) cl += " " + std::to_string(c);
    const long late = x->fx->work ? x->fx->work->overruns : 0;
    post("eps~ check 10 s: %u CC%s%s, %u program change, %u bend, %u other; EPS effect late blocks (lost) %ld",
         M.ccs, cl.empty() ? "" : " (", cl.empty() ? "" : (cl.substr(1) + ")").c_str(), M.pcs, M.bends, M.others,
         M.fxLate0 < 0 ? 0 : late - M.fxLate0);
    M.fxLate0 = late;
    if (x->rmi) {
        post("eps~ check 10 s: midiin %s: port to eps~ at most %.1f ms%s", x->rmi->dev.c_str(), x->rmiLatMax,
             x->rmi->lost.load() ? " - messages lost (ring full)" : "");
        x->rmiLatMax = 0;
    }
    auto stats = [](std::vector<double>& v, double& med, const char* what) {
        if (v.empty()) return;
        std::sort(v.begin(), v.end());
        med = v[v.size() / 2];
        post("eps~ check 10 s: %s min %.0f median %.0f max %.0f ms (%d)", what, v.front(), med, v.back(), int(v.size()));
        v.clear();
    };
    stats(M.durs, M.medDur, "note length");
    stats(M.gaps, M.medGap, "chord to chord");
    M.ccs = M.pcs = M.bends = M.others = 0;
    std::fill(std::begin(M.ccSeen), std::end(M.ccSeen), false);
    M.ons = M.offs = M.offNoOn = M.onHeld = M.chords = 0;
    M.spreadMax = 0;
    for (int k = kPlugFirst; k < kParts; ++k)          // juno~ tells what its voices did
        if (x->parts[k].plugin == "juno") {
            t_atom a[2];
            SETFLOAT(&a[0], k + 1);
            SETSYMBOL(&a[1], gensym("check"));
            outlet_anything(x->info, gensym("plugctl"), 2, a);
        }
    if (x->midilog == 2) clock_delay(x->mchkclock, 10000);
}

void midi_message(t_eps* x, int status, int d1, int d2) {
    const int type = status & 0xF0;
    if (x->midilog == 2) midi_check(x, status, d1, d2);
    if (x->midilog == 1 && type != 0xB0) post("eps~ midi in   %9.1f ch %2d %s %3d %3d", clock_gettimesince(0), (status & 0x0F) + 1,
                                           type == 0x90 ? (d2 ? "on " : "off") : type == 0x80 ? "off" : "msg", d1, d2);
    // The Launchkey surface takes its pads and encoders first (they are not passed thru).
    if (x->lkOn && (status & 0x0F) + 1 == x->padch && x->padch != lk_channel(x)) {   // the pads
        if ((type == 0x90 || type == 0x80) && d1 >= 36 && d1 <= 51) lk_pad(x, d1, type == 0x90 && d2 > 0);
        else if (type == 0xB0 && d1 == 3) lk_refresh(x, true);   // Drum mode entered: the colours
        return;
    }
    // Track < / Track > of the Launchkey (MK4: CC 103 / 102, in standalone mode on channel 16,
    // the Mini: Shift + Up / Down; from the Programmer's Reference Guide, not yet tried with the
    // own firmware): the previous / next track, in TRACK MODE and in EDIT
    if (x->lkOn && type == 0xB0 && (d1 == 102 || d1 == 103) && d2 > 0 && (status & 0x0F) == 15 && lk_channel(x) != 16) {
        fxt_step(x, d1 == 102 ? 1 : -1);            // after track 16 the FX track
        if (x->fxt->on) return;
        if (lk_plug_edit(x)) { lk_plug_show(x); lk_refresh(x, true); }
        else lk_show_home(x);
        return;
    }
    const bool mine = !x->channel || (status & 0x0F) + 1 == x->channel;
    if (x->lkOn && mine && type == 0xB0 && d1 == 3) {          // the Launchkey asks for the values
        lk_refresh(x, true);
        return;
    }
    if (x->lkOn && mine && type == 0xB0 && lk_encoder(x, d1, d2)) return;
    // local off: what the keys play is left out (their notes come back through the sequencer)
    if (!x->local && (type == 0x80 || type == 0x90 || type == 0xA0 || type == 0xD0 || type == 0xE0 ||
                      (type == 0xB0 && (d1 == 1 || d1 == 64))))
        return;
    if (x->thru) {
        outlet_float(x->info, status);
        outlet_float(x->info, d1);
        const int t = status & 0xF0;
        if (t != 0xC0 && t != 0xD0) outlet_float(x->info, d2);
    }
    const int chan = (status & 0x0F) + 1;
    if (x->channel && chan != x->channel) {          // another channel: the locations on it
        for (int k = 0; k < kParts; ++k)
            if (x->parts[k].channel == chan) {
                if (k != x->sel) part_midi(x, k, status, d1, d2);
                else midi_selected(x, status, d1, d2);
            }
        return;
    }
    midi_selected(x, status, d1, d2);
}

// The selected location: the base channel (the keys), or its own channel.
void midi_selected(t_eps* x, int status, int d1, int d2) {
    eps::Sampler* s = x->sampler;
    if (rec_plug_keys(x, status, d1, d2)) return;
    trk_mout(x, x->sel, status, d1, d2);
    if (plug_midi(x, x->sel, status, d1, d2)) return;
    switch (status & 0xF0) {
        case 0x90:
            if (d2 > 0 && rec_key(x, d1)) return;
            if (!s) return;
            if (d2 > 0) s->noteOn(d1, d2);
            else s->noteOff(d1);
            if (d2 > 0) follow_note(x, d1);
            return;
        case 0x80:
            if (s) s->noteOff(d1);
            return;
        case 0xB0:
            if (d1 == x->value[kC_xcc]) {                // the XCTRL controller (2 by default)
                x->ctl[2] = d2 / 127.0f;
                if (s) s->setXctrl(x->ctl[2]);
                return;
            }
            switch (d1) {
                case 1:
                    x->wheel = d2 / 127.0f;
                    if (s) s->setModWheel(x->wheel);
                    return;
                case 4:
                    x->ctl[1] = d2 / 127.0f;
                    if (s) s->setPedal(x->ctl[1]);
                    return;
                case 7:
                    x->value[kC_volume] = std::clamp(d2, 0, 127);
                    apply(x);
                    report(x);
                    return;
                case 64:
                    x->sustain = d2 >= 64;
                    if (s) s->setSustain(x->sustain);
                    return;
                case 120:
                case 123:
                    if (s) s->allNotesOff();
                    return;
                default:
                    return;   // the CC pages belong to [epscc]
            }
        case 0xC0:
            select_library(x, d1);
            report(x);
            return;
        case 0xA0:
            if (s) s->setPolyPressure(d1, d2 / 127.0f);
            return;
        case 0xD0:
            x->ctl[0] = d1 / 127.0f;
            if (s) s->setPressure(x->ctl[0]);
            return;
        case 0xE0:
            x->bend = ((d2 << 7 | d1) - 8192) / 8192.0f;
            if (s) s->setBend(x->bend);
            return;
        default:
            return;
    }
}

void eps_proxy_float(t_eps_proxy* p, t_float f) {
    t_eps* x = p->owner;
    Midi& m = *x->midi;
    const int b = static_cast<int>(f) & 0xFF;
    if (x->sysex && (b == 0xF0 || m.in_sx)) x->sysex->receive(static_cast<uint8_t>(b), clock_gettimesince(0) / 1000.0);
    if (b >= 0xF8) {
        if (x->thru) outlet_float(x->info, b);
        return;
    }
    if (b == 0xF0) { m.in_sx = true; if (x->thru) outlet_float(x->info, b); return; }
    if (m.in_sx) {
        if (x->thru) outlet_float(x->info, b);
        if (b < 0x80) return;
        m.in_sx = false;
        if (b == 0xF7) return;
    }
    if (b >= 0xF0) { m.status = 0; return; }
    if (b >= 0x80) { m.status = b; m.have = 0; return; }
    if (!m.status) return;
    m.data[m.have++] = b;
    const int need = ((m.status & 0xF0) == 0xC0 || (m.status & 0xF0) == 0xD0) ? 1 : 2;
    if (m.have < need) return;
    m.have = 0;
    midi_message(x, m.status, m.data[0], need == 2 ? m.data[1] : 0);
    lk_refresh(x, false);
}

void eps_proxy_list(t_eps_proxy* p, t_symbol*, int argc, t_atom* argv) {
    for (int i = 0; i < argc; ++i) eps_proxy_float(p, atom_getfloat(argv + i));
}

// ---- dsp ------------------------------------------------------------------------

// The recorder's part of the audio: meter, threshold and pre-trigger, recording.
// Before the sampler writes: the input may share its buffer with an output.
void record_block(Recorder& R, const t_sample* in, int n) {
    if (R.state < Recorder::Level || R.state > Recorder::Recording) return;
    float pk = R.peak;
    for (int i = 0; i < n; ++i) {
        const float v = in[i];
        const float a = std::fabs(v);
        if (a > pk) pk = a;
        if (R.state == Recorder::Armed) {
            R.ring[R.ringPos] = v;
            R.ringPos = (R.ringPos + 1) % R.ring.size();
            if (a >= R.level) {
                // start: the last pre-trigger samples first (this one included)
                const size_t m = std::min(R.preN + 1, R.buf.size());
                const size_t sz = R.ring.size();
                for (size_t k = 0; k < m; ++k) R.buf[k] = R.ring[(R.ringPos + sz - m + k) % sz];
                R.len = m;
                R.state = Recorder::Recording;
            }
        } else if (R.state == Recorder::Recording) {
            if (R.len < R.buf.size()) R.buf[R.len++] = v;
            else R.full = true;
        }
    }
    R.peak = pk;
}

// ---- MOD matrix ------------------------------------------------------------------

int mod_track(const t_eps* x, const ModSlot& m) { return m.trk >= kModSel ? x->sel : std::clamp(m.trk, 0, kParts - 1); }

// the targets a track has: EPS 4 sources, tx81z 3 controllers, others none (yet)
int mod_targets(const t_eps* x, int k, const char* const** names) {
    const std::string& pl = x->parts[k].plugin;
    if (pl.empty()) { *names = kModEps; return 4; }
    if (pl == "tx81z") { *names = kModTx; return 6; }
    if (pl == "juno") { *names = kModJuno; return 5; }
    if (pl == "poly800") { *names = kModP8; return 9; }
    *names = nullptr;
    return 0;
}

void mod_block(t_eps* x, int n) {
    const float ks = 1.f - std::exp(-float(n) / (x->sr * 0.005f));   // 5 ms
    for (int c = 0; c < kCvIns; ++c) {
        float m = 0.f;
        if (x->cvin[c]) { for (int i = 0; i < n; ++i) m += x->cvin[c][i]; m /= float(n); }
        x->cvS[c] += ks * (std::clamp(m, 0.f, 1.f) - x->cvS[c]);
    }
    float sum[kParts][4] = {};
    bool use[kParts] = {}, used[kParts][4] = {};
    for (const ModSlot& m : x->mod) {
        if (m.in < 0 || !m.amt) continue;
        const int k = mod_track(x, m);
        const char* const* nm;
        if (m.tgt < 0 || m.tgt >= mod_targets(x, k, &nm)) continue;
        const std::string& pl = x->parts[k].plugin;
        if (!(pl.empty() || (pl == "tx81z" && m.tgt < kModTxMidi))) continue;   // audio rate: the plugin
        const float c = x->cvS[m.in], v = m.bi ? 2.f * c - 1.f : c;
        sum[k][m.tgt] += float(m.amt) / 100.f * v;
        use[k] = used[k][m.tgt] = true;
    }
    for (int k = 0; k < kParts; ++k) {
        Part& P = x->parts[k];
        if (P.plugin.empty()) {
            if (!use[k] && !x->modWas[k]) continue;
            x->modWas[k] = use[k];
            eps::Sampler* sp = part_sampler(x, k);
            if (!sp) continue;
            const float wheel = k == x->sel ? x->wheel : P.wheel;
            const float* ctl = k == x->sel ? x->ctl : P.ctl;
            auto c01 = [](float v) { return std::clamp(v, 0.f, 1.f); };
            sp->setModWheel(c01(wheel + sum[k][0]));
            sp->setPedal(c01(ctl[1] + sum[k][1]));
            sp->setXctrl(c01(ctl[2] + sum[k][2]));
            sp->setPressure(c01(ctl[0] + sum[k][3]));
        } else if (P.plugin == "tx81z") {
            for (int t = 0; t < 3; ++t)
                x->modTxWant[k][t] = used[k][t] ? std::clamp(int(std::lround(sum[k][t] * 127.f)), 0, 127) : -1;
        }
    }
}

bool plug_midi(t_eps* x, int k, int status, int d1, int d2);

bool mod_audio_plugin(const std::string& pl) { return pl == "juno" || pl == "poly800" || pl == "tx81z"; }

// the routes to the audio-rate plugins (juno, poly800): cvmod clear, cvmod <target> <cv> <amount> <bi>
void mod_send_routes(t_eps* x) {
    for (int k = kPlugFirst; k < kParts; ++k) {
        if (!mod_audio_plugin(x->parts[k].plugin)) continue;
        auto send = [&](std::initializer_list<t_atom> v) {
            std::vector<t_atom> a(v);
            outlet_anything(x->info, gensym("plugctl"), int(a.size()), a.data());
        };
        t_atom h[3];
        SETFLOAT(&h[0], k + 1); SETSYMBOL(&h[1], gensym("cvmod")); SETSYMBOL(&h[2], gensym("clear"));
        send({h[0], h[1], h[2]});
        for (const ModSlot& m : x->mod) {
            if (m.in < 0 || !m.amt || mod_track(x, m) != k) continue;
            const char* const* nm;
            if (m.tgt >= mod_targets(x, k, &nm)) continue;
            if (x->parts[k].plugin == "tx81z" && m.tgt < kModTxMidi) continue;   // as MIDI (mod_tick)
            t_atom a[6];
            SETFLOAT(&a[0], k + 1); SETSYMBOL(&a[1], gensym("cvmod")); SETSYMBOL(&a[2], gensym(nm[m.tgt]));
            SETFLOAT(&a[3], m.in + 1); SETFLOAT(&a[4], m.amt); SETFLOAT(&a[5], m.bi ? 1 : 0);
            send({a[0], a[1], a[2], a[3], a[4], a[5]});
        }
    }
    x->modDirty = false;
    x->modSentSel = x->sel;
}

// every 5 ms: the tx81z controllers that changed (as MIDI; nothing while no slot drives them),
// the routes of the audio-rate plugins when the matrix, a plugin or the selected track changed
void mod_tick(t_eps* x) {
    if (x->modDirty || x->modSentSel != x->sel) mod_send_routes(x);
    for (int k = kPlugFirst; k < kParts; ++k) {
        if (x->parts[k].plugin != "tx81z") continue;
        const int ch = std::max(1, x->parts[k].channel);
        for (int t = 0; t < 3; ++t) {
            const int w = x->modTxWant[k][t];
            if (w < 0) {
                if (x->modTxSent[k][t] > 0) plug_midi(x, k, 0xB0 | (ch - 1), kModTxCc[t], 0);   // given back
                x->modTxSent[k][t] = -1;
                continue;
            }
            if (w == x->modTxSent[k][t]) continue;
            x->modTxSent[k][t] = w;
            plug_midi(x, k, 0xB0 | (ch - 1), kModTxCc[t], w);
        }
    }
    clock_delay(x->modclock, 5);
}

std::string mod_text(const t_eps* x, int i) {
    const ModSlot& m = x->mod[i];
    if (m.in < 0) return "OFF";
    const int k = mod_track(x, m);
    const char* const* nm;
    const int nt = mod_targets(x, k, &nm);
    char b[96];
    std::snprintf(b, sizeof b, "CV%d>%s %s %+d%%%s", m.in + 1, m.trk >= kModSel ? "SEL" : ("T" + std::to_string(m.trk + 1)).c_str(),
                  m.tgt < nt ? nm[m.tgt] : "-", m.amt, m.bi ? " BI" : "");
    return b;
}

t_int* eps_perform(t_int* w) {
    t_eps* x = reinterpret_cast<t_eps*>(w[1]);
    t_sample* l = reinterpret_cast<t_sample*>(w[3]);
    t_sample* r = reinterpret_cast<t_sample*>(w[4]);
    const int n = static_cast<int>(w[5]);
    Recorder& R = *x->rec;
    const t_sample* in = reinterpret_cast<t_sample*>(w[2]);
    const bool resample = R.input == 4;   // RESAMPLE: the main out is recorded (below), never monitored
    const int recPlug = R.input >= 5 ? 2 * (R.input - 5) : -1;   // a plugin track: its audio, dry
    const bool mon = !resample && recPlug < 0 && R.monitor && static_cast<int>(R.mon.size()) >= n;   // on / off, whatever the state
    if (mon) std::copy(in, in + n, R.mon.begin());
    if (!resample && recPlug < 0) record_block(R, in, n);
    t_eps::Fx& F = *x->fx;
    mod_block(x, n);                                 // the CV inputs (read before any outlet is written)
    for (int c = 0; c < 2 * kPlugTracks; ++c)        // the plugins' audio, before any outlet is written
        if (x->pin[c] && static_cast<int>(x->pbuf[c].size()) >= n) std::copy(x->pin[c], x->pin[c] + n, x->pbuf[c].begin());
    auto plugOk = [&](int j) { return j >= 0 && j + 1 < 2 * kPlugTracks && static_cast<int>(x->pbuf[j].size()) >= n &&
                                      static_cast<int>(x->pbuf[j + 1].size()) >= n; };
    if (recPlug >= 0 && plugOk(recPlug) && static_cast<int>(R.mon.size()) >= n) {   // SAMPLE from a plugin
        for (int i = 0; i < n; ++i) R.mon[size_t(i)] = 0.5f * (x->pbuf[recPlug][size_t(i)] + x->pbuf[recPlug + 1][size_t(i)]);
        record_block(R, R.mon.data(), n);
    }
    AutoS& AS = *x->autos;
    if (AS.on && AS.ext)                             // AUTO SAMPLE of an external instrument: the input
        for (int i = 0; i < n && AS.len < AS.cur.size(); ++i) AS.cur[AS.len++] = in[i];
    else if (AS.on && plugOk(2 * AS.track))          // AUTO SAMPLE of a plugin: the take
        for (int i = 0; i < n && AS.len < AS.cur.size(); ++i)
            AS.cur[AS.len++] = 0.5f * (x->pbuf[2 * AS.track][size_t(i)] + x->pbuf[2 * AS.track + 1][size_t(i)]);
    // every location (each its own chip) by its TRACK settings: panned, onto the effect's
    // channels (bus as the wavesamples say or as chosen, dry when FX is off) or a DAC pair
    std::vector<float>* T = x->tmp;
    const bool tmpOk = static_cast<int>(T[0].size()) >= n && static_cast<int>(F.ch[0].size()) >= n;
    for (float* a : x->aux) if (a) std::fill(a, a + n, 0.f);
    for (float* a : x->fxo) if (a) std::fill(a, a + n, 0.f);
    if (!tmpOk) {
        std::fill(l, l + n, 0.f);
        std::fill(r, r + n, 0.f);
        return w + 6;
    }
    FxWork* W = F.work;
    bool started = false;                            // the worker does the block before, meanwhile
    if (W && static_cast<int>(W->in[0].size()) >= n) {
#ifdef __linux__
        if (W->audioCpu.load(std::memory_order_relaxed) < 0) W->audioCpu.store(sched_getcpu(), std::memory_order_relaxed);
#endif
        const int st = W->state.load(std::memory_order_acquire);
        if (st == 2) W->state.store(0, std::memory_order_release);   // a late block: dropped
        if (st != 1 && W->pending) {
            W->n = n;
            W->sr = x->sr;
            W->pending = false;
            W->state.store(1, std::memory_order_release);
            started = true;
        }
    }
    float* ch[8];
    for (int c = 0; c < 8; ++c) { ch[c] = F.ch[c].data(); std::fill(ch[c], ch[c] + n, 0.f); }
    bool any = false;
    float* sl3 = T[10].data();                       // the sends 3: into bus 1 of the EPS effect
    float* sr3 = T[11].data();
    std::fill(sl3, sl3 + n, 0.f);
    std::fill(sr3, sr3 + n, 0.f);
    bool send3 = false;
    for (int k = 0; k < kParts; ++k) {
        const Part& P = x->parts[k];
        const bool plug = k >= kPlugFirst && !P.plugin.empty();
        eps::Sampler* s = k == x->sel ? x->sampler : x->parts[k].sampler;
        if (!s && !plug) continue;
        float* tc[8];
        for (int c = 0; c < 8; ++c) tc[c] = T[c].data();
        if (plug) {                                  // the plugin's audio onto one bus (chip pair):
            // WS BUS / DRY: DRY (6), FX1 (0), AUX (2); effect off: AUX
            const int j = 2 * (k - kPlugFirst);
            if (static_cast<int>(x->pbuf[j].size()) < n) continue;
            static const int kPair[kOutDac] = {6, 0, 6, 2};
            const int pr = !P.fx ? 2 : kPair[std::clamp(P.out, 0, kOutDac - 1)];
            for (int c = 0; c < 8; ++c) std::fill(tc[c], tc[c] + n, 0.f);
            std::copy(x->pbuf[j].begin(), x->pbuf[j].begin() + n, tc[pr]);
            std::copy(x->pbuf[j + 1].begin(), x->pbuf[j + 1].begin() + n, tc[pr + 1]);
        } else {
            // the sampler's buses: 0 FX1 1 FX2 2 DRY 3 AUX, -1 as the wavesamples say
            s->setBusOverride(!P.fx ? 3 : P.out == kOutFX1 ? 0 : P.out == kOutDRY ? 2
                              : P.out == kOutAUX ? 3 : -1);
            s->processChannels(tc, n);
        }
        any = true;
        const float gv = trk_gain(P.effVol());
        const int pan = P.effPan();
        const float gl = (pan > 0 ? 1.f - pan / 64.f : 1.f) * gv, gr = (pan < 0 ? 1.f + pan / 64.f : 1.f) * gv;
        // the sends, after volume and pan: 1 / 2 into the FX track's effects (outlets 12-15; no
        // effect there or bypassed: nothing), 3 into bus 1 of the EPS effect (sl3 / sr3)
        for (int q = 0; q < 3; ++q) {
            if (!P.fx || !P.effSend(q)) continue;
            float *dl, *dr;
            if (q < 2) {
                if (!x->fxt->fx[q] || x->fxt->fxByp[q] || !x->fxo[2 * q] || !x->fxo[2 * q + 1]) continue;
                dl = x->fxo[2 * q]; dr = x->fxo[2 * q + 1];
            } else {
                dl = sl3; dr = sr3;
                send3 = true;
            }
            const float sg = P.effSend(q) / 127.f;
            for (int i = 0; i < n; ++i) {
                dl[i] += (tc[0][i] + tc[2][i] + tc[4][i] + tc[6][i]) * gl * sg;
                dr[i] += (tc[1][i] + tc[3][i] + tc[5][i] + tc[7][i]) * gr * sg;
            }
        }
        if (P.out >= kOutDac) {                      // a DAC pair: the whole track there
            const int j = P.out - kOutDac;
            t_sample* al = x->aux[2 * j];
            t_sample* ar = x->aux[2 * j + 1];
            if (!al || !ar) continue;
            for (int i = 0; i < n; ++i) {
                al[i] += (tc[0][i] + tc[2][i] + tc[4][i] + tc[6][i]) * gl;
                ar[i] += (tc[1][i] + tc[3][i] + tc[5][i] + tc[7][i]) * gr;
            }
        } else {
            for (int c = 0; c < 8; ++c) {
                const float g = c & 1 ? gr : gl;
                for (int i = 0; i < n; ++i) ch[c][i] += tc[c][i] * g;
            }
        }
    }
    static const int kIn[6] = {0, 1, 4, 5, 6, 7};
    const float g1 = x->fxt->lvl1 / 127.f, g2 = x->fxt->lvl2 / 127.f;   // the FX track: FX1 / FX2 in
    const float kInGain[6] = {g1, g1, g2, g2, 1.f, 1.f};
    // bus 1: the voices on FX1 (scaled by the FX track's level) and the sends 3; a Waveboy +X
    // effect with BUS 1 = EXTERNAL: the sends 3 only (the X input of the EPS-16 PLUS)
    const bool xin = fx_x_external(F);
    auto in_sample = [&](int k, int i) {
        const float v = xin && k < 2 ? 0.f : ch[kIn[k]][i] * kInGain[k];
        return k < 2 && send3 ? v + (k ? sr3[i] : sl3[i]) : v;
    };
    const bool plainIn = !xin && !send3;
    const bool esp = any && F.on && F.m.loaded();
    float* el = T[8].data();
    float* er = T[9].data();
    bool wetHere = false;                            // el, er hold the effect's output
    if (W && static_cast<int>(W->in[0].size()) >= n) {
        if (started) {                               // its block: wait a little for it (a fifth of a block, a longer spin costs the audio thread its time), take it
            const auto until = std::chrono::steady_clock::now() + std::chrono::microseconds(long(0.2e6 * n / x->sr));
            while (W->state.load(std::memory_order_acquire) == 1 && std::chrono::steady_clock::now() < until) {}
            if (W->state.load(std::memory_order_acquire) == 2) {
                std::copy(W->out[0].begin(), W->out[0].begin() + n, el);
                std::copy(W->out[1].begin(), W->out[1].begin() + n, er);
                wetHere = true;
                W->state.store(0, std::memory_order_release);
            } else {
                ++W->overruns;                       // late: its output is lost (dropped when done)
            }
        }
        if (esp && W->state.load(std::memory_order_acquire) == 0) {   // this block for the next perform
            for (int k = 0; k < 6; ++k) {
                const float g = kInGain[k];
                if (k < 2 && !plainIn) for (int i = 0; i < n; ++i) W->in[k][size_t(i)] = in_sample(k, i);
                else if (g == 1.f) std::copy(ch[kIn[k]], ch[kIn[k]] + n, W->in[k].begin());
                else for (int i = 0; i < n; ++i) W->in[k][size_t(i)] = ch[kIn[k]][i] * g;
            }
            W->pending = true;
        }
    } else if (esp) {
        const float* in6[6];
        for (int k = 0; k < 6; ++k) {
            in6[k] = ch[kIn[k]];
            if (kInGain[k] != 1.f || (k < 2 && !plainIn)) {   // the FX track's level, the sends 3: a copy
                float* t = T[k].data();
                for (int i = 0; i < n; ++i) t[i] = in_sample(k, i);
                in6[k] = t;
            }
        }
        fx_esp(F, x->sr, in6, n, el, er);
        wetHere = true;
    }
    if (esp || wetHere) {
        // the chip's channels: 0, 2, 3 into the ESP, 1 (aux) dry; FX mix towards the voices
        // that went into the ESP, without it
        const int fxm = x->parts[x->sel].ov[kC_fxmix];
        const float wet = float(fxm >= 0 ? fxm : x->value[kC_fxmix]) / 127.f;
        for (int i = 0; i < n; ++i) {
            const float wl = wetHere ? el[i] : 0.f, wr = wetHere ? er[i] : 0.f;
            const float dl = ch[0][i] + ch[4][i] + ch[6][i], dr = ch[1][i] + ch[5][i] + ch[7][i];
            if (!esp) {                              // the effect's last block, the voices dry
                l[i] = wl * wet + dl + ch[2][i];
                r[i] = wr * wet + dr + ch[3][i];
            } else if (wet < 1.f) {
                l[i] = wl * wet + dl * (1.f - wet) + ch[2][i];
                r[i] = wr * wet + dr * (1.f - wet) + ch[3][i];
            } else {
                l[i] = wl + ch[2][i];
                r[i] = wr + ch[3][i];
            }
        }
    } else {
        for (int i = 0; i < n; ++i) {
            l[i] = ch[0][i] + ch[2][i] + ch[4][i] + ch[6][i];
            r[i] = ch[1][i] + ch[3][i] + ch[5][i] + ch[7][i];
        }
    }
    if (mon)
        for (int i = 0; i < n; ++i) { l[i] += R.mon[size_t(i)]; r[i] += R.mon[size_t(i)]; }
    if (resample && static_cast<int>(R.mon.size()) >= n) {   // the main out, mono, into the recorder
        if (R.rsOut == 1) std::copy(l, l + n, R.mon.begin());
        else if (R.rsOut == 2) std::copy(r, r + n, R.mon.begin());
        else for (int i = 0; i < n; ++i) R.mon[size_t(i)] = 0.5f * (l[i] + r[i]);
        record_block(R, R.mon.data(), n);
    }
    return w + 6;
}

void eps_dsp(t_eps* x, t_signal** sp) {
    x->sr = sp[0]->s_sr;
    x->rec->mon.assign(static_cast<size_t>(sp[0]->s_n), 0.f);
    for (auto& c : x->fx->ch) c.assign(static_cast<size_t>(sp[0]->s_n), 0.f);
    if (FxWork* W = x->fx->work) {                   // a running block first (the buffers change)
        fx_sync(x);
        W->state.store(0);
        W->pending = false;
        for (auto& c : W->in) c.assign(static_cast<size_t>(sp[0]->s_n), 0.f);
        for (auto& c : W->out) c.assign(static_cast<size_t>(sp[0]->s_n), 0.f);
    }
    for (int c = 0; c < 12; ++c) x->tmp[c].assign(static_cast<size_t>(sp[0]->s_n), 0.f);
    if (x->sampler) x->sampler->setSampleRate(x->sr);
    for (int k = 0; k < kParts; ++k)
        if (x->parts[k].sampler) x->parts[k].sampler->setSampleRate(x->sr);
    // sp[0]: the audio to sample (inlet 4), sp[1 .. 16]: the plugins of tracks 9-16 (L R),
    // sp[17 .. 24]: CV 1-8, sp[25], sp[26]: left, right, sp[27 ..]: the AUX outlets, then FX2 and
    // FX3 (L R L R)
    const int P0 = 1, C0 = 1 + 2 * kPlugTracks, O0 = C0 + kCvIns;
    for (int c = 0; c < kCvIns; ++c) x->cvin[c] = sp[C0 + c]->s_vec;
    for (int c = 0; c < 2 * kPlugTracks; ++c) {
        x->pin[c] = sp[P0 + c]->s_vec;
        x->pbuf[c].assign(static_cast<size_t>(sp[0]->s_n), 0.f);
    }
    for (int c = 0; c < 2 * kAuxPairs; ++c) x->aux[c] = sp[O0 + 2 + c]->s_vec;
    for (int c = 0; c < 4; ++c) x->fxo[c] = sp[O0 + 2 + 2 * kAuxPairs + c]->s_vec;
    dsp_add(eps_perform, 5, x, sp[0]->s_vec, sp[O0]->s_vec, sp[O0 + 1]->s_vec, static_cast<t_int>(sp[0]->s_n));
}

// ---- lifetime -------------------------------------------------------------------

void* eps_new(t_symbol*, int argc, t_atom* argv) {
    t_eps* x = reinterpret_cast<t_eps*>(pd_new(eps_class));
    load_data();
    x->velocity = 100;
    x->info = nullptr;
    x->sampler = nullptr;
    x->loader = new Loader();
    x->midi = new Midi();
    x->entry = new LibEntry();
    x->pending_entry = new LibEntry();
    x->name = new std::string();
    x->pending = false;
    x->editor = new eps::Editor();
    x->rec = new Recorder();
    x->wave = new t_eps::Wave();
    x->jobkind = 0;
    x->sr = sys_getsr() > 0 ? sys_getsr() : 44100.0f;
    x->channel = 0;
    x->txchannel = 1;
    x->thru = 1;
    x->midilog = 0;
    x->local = 1;
    x->mchk = new MidiCheck();
    x->mchkclock = clock_new(x, reinterpret_cast<t_method>(midi_check_tick));
    x->rmi = nullptr;
    x->rmiLatMax = 0;
    x->rmiclock = clock_new(x, reinterpret_cast<t_method>(rmi_tick));
    x->source = kNone;
    x->index = -1;
    x->bfile = new std::string();
    x->startTop = true;
    x->bsel = 0;
    x->bdir = new std::string();
    x->bsel = 0;
    x->wheel = 0;
    x->bend = 0;
    x->ctl[0] = x->ctl[1] = x->ctl[2] = 0;
    x->sustain = false;
    set_defaults(x, false);
    for (int& v : x->shown) v = INT32_MIN;
    x->poll = clock_new(x, reinterpret_cast<t_method>(eps_poll));
    x->fx = new t_eps::Fx();
    x->parts = new Part[kParts];
    x->sel = 0;
    x->tmp = new std::vector<float>[12];
    x->bankq = new std::vector<BankJob>();
    x->bankFirst = -1;
    x->bank = new eps::Bank();
    x->bankDevice = -1;
    for (int k = 0; k < kParts; ++k) {
        x->parts[k].channel = k + 1;                 // location k on channel k
        std::copy(x->value, x->value + kCtlCount, x->parts[k].value);
    }
    x->fxclock = clock_new(x, reinterpret_cast<t_method>(fx_tick));
    clock_delay(x->fxclock, 13);
    x->sxclock = clock_new(x, reinterpret_cast<t_method>(eps_sx_tick));
    x->recclock = clock_new(x, reinterpret_cast<t_method>(eps_rec_tick));
    x->rsclock = clock_new(x, reinterpret_cast<t_method>(rs_tick));
    x->autos = new AutoS();
    x->asclock = clock_new(x, reinterpret_cast<t_method>(as_tick));
    x->epsch = 1;
    x->sxpct = -1;
    x->sysex = new eps::SysexLink([x](const std::vector<uint8_t>& p) {
        for (uint8_t b : p) outlet_float(x->info, b);
    });

    floatinlet_new(&x->obj, &x->velocity);
    x->proxy.pd = eps_proxy_class;
    x->proxy.owner = x;
    inlet_new(&x->obj, &x->proxy.pd, nullptr, nullptr);
    inlet_new(&x->obj, &x->obj.ob_pd, &s_signal, &s_signal);
    for (int c = 0; c < 2 * kPlugTracks; ++c)        // inlets 5-20: the plugins of tracks 9-16, L R
        inlet_new(&x->obj, &x->obj.ob_pd, &s_signal, &s_signal);
    for (int c = 0; c < kCvIns; ++c)                 // inlets 21-28: CV 1-8 (0..1), the MOD matrix
        inlet_new(&x->obj, &x->obj.ob_pd, &s_signal, &s_signal);
    for (int c = 0; c < kCvIns; ++c) { x->cvin[c] = nullptr; x->cvS[c] = 0.f; }
    for (int k = 0; k < kParts; ++k) {
        x->modWas[k] = false;
        for (int t = 0; t < 3; ++t) x->modTxWant[k][t] = x->modTxSent[k][t] = -1;
    }
    for (ModSlot& m : x->mod) m = ModSlot();
    x->modView = false;
    x->modSlot = 0;
    x->modDirty = true;
    x->modSentSel = -1;
    x->modclock = clock_new(x, reinterpret_cast<t_method>(mod_tick));
    clock_delay(x->modclock, 5);
    x->pbuf = new std::vector<float>[2 * kPlugTracks];
    for (auto& p : x->pin) p = nullptr;
    outlet_new(&x->obj, &s_signal);
    outlet_new(&x->obj, &s_signal);
    x->info = outlet_new(&x->obj, nullptr);
    for (int c = 0; c < 2 * kAuxPairs; ++c) {      // outlets 4-11: AUX, DAC 3-4 ... 9-10
        outlet_new(&x->obj, &s_signal);
        x->aux[c] = nullptr;
    }
    for (int c = 0; c < 4; ++c) {                    // outlets 12-15: FX2 and FX3 (epsp-fx: sverb~ vrs23~)
        outlet_new(&x->obj, &s_signal);
        x->fxo[c] = nullptr;
    }
    x->fxt = new FxTrk();
    x->fxtclock = clock_new(x, reinterpret_cast<t_method>(fxt_tick));
    x->gfx = new lkg_pd_t();
    lkg_pd_init(x->gfx, x->info, gfx_draw, x);
    lkg_pd_hold(x->gfx, 1);                          // the screen stays until the next one
    x->touchedOffset = 0;
    x->lk = new eps::Surface();
    x->lcx = new eps::Lcx3();
    x->lcxOn = false;
    x->lcxGroup = 0;
    new (&x->lcxLeds) std::vector<eps::Lcx3::Bytes>();
    x->lcxclock = clock_new(x, reinterpret_cast<t_method>(eps_lcx_tick));
    x->lkOn = false;
    x->lkResync = 0;
    x->lkResyncN = 0;
    x->padch = 10;
    for (int& v : x->fbSent) v = -1;
    for (int& v : x->ledSent) v = -1;
    x->lkclock = clock_new(x, reinterpret_cast<t_method>(eps_lk_tick));
    x->scr = new LkScreen();
    x->naming = new LkName();
    x->legendUntil = 0;
    x->plugCmdArm = -1e9;
    x->plugLast = new std::string();
    x->plugLastT = -1e9;
    x->bankRef = new std::string();
    x->envbuf = nullptr;
    x->envUndo = nullptr;
    x->envUndoWs = x->envUndoEnv = -1;
    x->envTpl = 0;
    x->ptab = new PTab();
    x->libhome = new std::string();
    x->libarg = new std::string();

    Loader* L = x->loader;
    L->thread = std::thread([L] { L->run(); });

    // [eps~ n]: start with library instrument n, [eps~ file.efe]: with that file
    if (argc > 0 && argv[0].a_type == A_FLOAT) select_library(x, static_cast<int>(atom_getfloat(argv)));
    else if (argc > 0 && argv[0].a_type == A_SYMBOL) {
        LibEntry e;
        e.file = atom_getsymbol(argv)->s_name;
        e.name = e.file;
        x->source = kOpen;
        request(x, e);
    }
    for (int i = 0; i < kCtlCount; ++i) x->shown[i] = x->value[i];   // quiet at creation
    return x;
}

void eps_free(t_eps* x) {
    clock_free(x->poll);
    clock_free(x->mchkclock);
    clock_free(x->modclock);
    rmi_close(x);
    clock_free(x->rmiclock);
    delete x->mchk;
    clock_free(x->fxclock);
    fx_thread(x, false);
    delete x->fx;
    clock_free(x->sxclock);
    clock_free(x->recclock);
    clock_free(x->rsclock);
    clock_free(x->asclock);
    delete x->autos;
    lkg_pd_free(x->gfx);
    delete x->gfx;
    clock_free(x->lkclock);
    delete x->lk;
    clock_free(x->lcxclock);
    delete x->lcx;
    x->lcxLeds.~vector();
    delete x->scr;
    delete x->naming;
    delete x->envbuf;
    delete x->envUndo;
    delete x->ptab;
    delete x->libhome;
    delete x->libarg;
    delete x->sysex;
    x->loader->quit.store(true);
    if (x->loader->thread.joinable()) x->loader->thread.join();
    delete x->loader;
    delete x->sampler;
    for (int k = 0; k < kParts; ++k) delete x->parts[k].sampler;
    delete[] x->parts;
    delete[] x->tmp;
    delete[] x->pbuf;
    delete x->plugLast;
    clock_free(x->fxtclock);
    delete x->fxt;
    delete x->bankRef;
    delete x->bankq;
    delete x->bank;
    delete x->midi;
    delete x->entry;
    delete x->pending_entry;
    delete x->name;
    delete x->editor;
    delete x->rec;
    delete x->wave->other;
    delete x->wave;
    delete x->bfile;
    delete x->bdir;
}

}  // namespace

#ifdef __linux__
// A crash anywhere in the process (Bela's own backtrace shows "??" for code in an external):
// the faulting instruction and the call chain as <file> + <offset>, so that addr2line on the
// same build finds the source line; then Bela's handler as before.
namespace {
struct sigaction g_oldSegv, g_oldBus;

void crash_line(const char* what, void* a) {
    char b[300];
    Dl_info di{};
    int n;
    if (dladdr(a, &di) && di.dli_fname) {
        const char* f = std::strrchr(di.dli_fname, '/');
        n = std::snprintf(b, sizeof b, "eps~ crash: %s %s+0x%lx (%s)\n", what, f ? f + 1 : di.dli_fname,
                          static_cast<unsigned long>(reinterpret_cast<uintptr_t>(a) - reinterpret_cast<uintptr_t>(di.dli_fbase)),
                          di.dli_sname ? di.dli_sname : "?");
    } else {
        n = std::snprintf(b, sizeof b, "eps~ crash: %s %p\n", what, a);
    }
    if (n > 0) { ssize_t r = write(2, b, size_t(std::min(n, int(sizeof b) - 1))); (void)r; }
}

void crash_handler(int sig, siginfo_t* si, void* ctx) {
    char b[120];
    const int n = std::snprintf(b, sizeof b, "eps~ crash: signal %d at address %p, thread %ld\n", sig,
                                si ? si->si_addr : nullptr, long(syscall(SYS_gettid)));
    if (n > 0) { ssize_t r = write(2, b, size_t(n)); (void)r; }
    const ucontext_t* uc = static_cast<const ucontext_t*>(ctx);
#if defined(__aarch64__)
    crash_line("pc", reinterpret_cast<void*>(uc->uc_mcontext.pc));
    crash_line("lr", reinterpret_cast<void*>(uc->uc_mcontext.regs[30]));
#elif defined(__x86_64__)
    crash_line("pc", reinterpret_cast<void*>(uc->uc_mcontext.gregs[REG_RIP]));
#elif defined(__arm__)
    crash_line("pc", reinterpret_cast<void*>(uc->uc_mcontext.arm_pc));
    crash_line("lr", reinterpret_cast<void*>(uc->uc_mcontext.arm_lr));
#endif
    void* fr[32];
    const int k = backtrace(fr, 32);
    for (int i = 1; i < k; ++i) crash_line("at", fr[i]);
    // back to the handler before: the instruction faults again and that one reports as always
    sigaction(SIGSEGV, &g_oldSegv, nullptr);
    sigaction(SIGBUS, &g_oldBus, nullptr);
}

void crash_install() {
    struct sigaction sa{};
    sa.sa_sigaction = crash_handler;
    sa.sa_flags = SA_SIGINFO;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGSEGV, &sa, &g_oldSegv);
    sigaction(SIGBUS, &sa, &g_oldBus);
}
}  // namespace
#endif

extern "C" {
#if defined(_WIN32)
__declspec(dllexport)
#else
__attribute__((visibility("default")))
#endif
void eps_tilde_setup(void) {
#ifdef __linux__
    crash_install();
#endif
    eps_class = class_new(gensym("eps~"), reinterpret_cast<t_newmethod>(eps_new),
                          reinterpret_cast<t_method>(eps_free), sizeof(t_eps), CLASS_DEFAULT, A_GIMME, 0);
    class_addfloat(eps_class, reinterpret_cast<t_method>(eps_float));
    class_addlist(eps_class, reinterpret_cast<t_method>(eps_list));
    class_addanything(eps_class, reinterpret_cast<t_method>(eps_command));
    class_addmethod(eps_class, reinterpret_cast<t_method>(eps_dsp), gensym("dsp"), A_CANT, 0);

    eps_proxy_class = class_new(gensym("eps~ midi"), nullptr, nullptr, sizeof(t_eps_proxy),
                                CLASS_PD | CLASS_NOINLET, A_NULL);
    class_addanything(eps_proxy_class, reinterpret_cast<t_method>(eps_proxy_anything));
    class_addfloat(eps_proxy_class, reinterpret_cast<t_method>(eps_proxy_float));
    class_addlist(eps_proxy_class, reinterpret_cast<t_method>(eps_proxy_list));
}
}
