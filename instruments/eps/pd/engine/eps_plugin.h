// eps_plugin — a plugin of a plugin track (9-16) in the native EPSP host: juno~, tx81zn~,
// poly800~, syncussion~, sophie~, chords~ or lofichords~, the Pd externals of bela-workstation run through eps_pdshim, as epsp-slot.pd makes
// them in the Pd version. MIDI as each takes it (juno raw bytes into inlet 2, tx81z into
// inlet 0, poly800 notes as lists), presets as the browser's folder PLUGINS lists them, the
// parameters `n <name> <0-127>` of the controller layer (epsp_plugins.h) and what the plugin
// reports (info / fm: a parameter's value and text, name / voice / preset: names).
//
// Threads as PdObject: made on the control thread; messages and poll() with the host's lock
// held, process() on the audio thread.
#pragma once
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "eps_pdshim.h"
#include "epsp_plugins.h"

namespace eps {

class Plugin {
  public:
    // juno, tx81z, poly800, syncussion, sophie, chords, lofichords; dir: where the plugin finds its files (tx81z: the ROM
    // tx81z-v1.6.bin and tx81z.nvram)
    static const std::vector<std::string> &names();
    // the presets of a plugin without making it (the browser)
    static std::vector<std::string> presetList(const std::string &name);
    static std::unique_ptr<Plugin> make(const std::string &name, const std::string &dir, float sampleRate,
                                        std::string &err);
    const std::string &name() const { return name_; }
    const PlugDef *def() const { return def_; }

    void midi(int status, int d1, int d2);
    // the presets (juno: its names once it reported them, tx81z A01-D32 I01-I32, poly800 PROG 11-88)
    const std::vector<std::string> &presets() const { return presets_; }
    void preset(int i);
    // a patch by chance (random <kind> <seed>: the same seed gives the same patch)
    static const std::vector<std::string> &randomKinds(const std::string &plugin);   // PLUCK BASS ... TOTAL (tx81z: + EVOLVING STAB)
    void random(int kind, unsigned seed);
    void param(const std::string &name, int v);         // n <name> <v>
    void ask(const std::string &name);                  // its value reported (row shown)
    void askAll();                                      // all values reported
    void init();
    // the messages since the last poll: the values (pval / ptext) and names they carry
    void poll();
    void process(float *l, float *r, int n);
    void message(const std::string &m) { obj_->send(m); }

    std::map<std::string, int> pval;                    // a parameter's position 0-127
    std::map<std::string, std::string> ptext;           // ... and its value as text
    std::string shown;                                  // what it plays (name / voice), "" none yet
    // its own pictures (the envelope, timbre, filter ... it draws for the Launchkey: "lkgfx"
    // SysEx pieces of a 128 x 48 picture), put together here; picNew: a whole one came ("show")
    uint8_t pic[6][128] = {};
    bool picNew = false;
    // poly800's memory (the tape, the user bank): what it answers to taperead / syxread
    // ("bank <n> poly800 ...": program n as a preset line), to dump ("dump poly800 ..."), and
    // its status line ("syxstatus ...")
    std::vector<std::string> bankIn = std::vector<std::string>(64);
    int bankGot = 0;
    std::string dumpLine, syxStatus;
    std::string turning;                                // the parameter being turned (its position
    double turningMs = -1e9;                            //   stays the encoder's for a second)
    double nowMs = 0;

  private:
    // syncussion~, sophie~ (the drums of the ESP programs): preset <i>, dump, ninfo as juno / poly800
    // chords~, lofichords~ (CHORDS, LOFI CHORDS of the ESP programs) work the same way
    bool drum() const { return name_ == "syncussion" || name_ == "sophie" || name_ == "chords" || name_ == "lofichords"; }
    std::string name_;
    const PlugDef *def_ = nullptr;
    std::unique_ptr<PdObject> obj_;
    std::vector<std::string> presets_;
    std::string code_;                                  // tx81z: the preset's code (A04)
    int block_ = 16;
};

}  // namespace eps
