// eps_pdshim — the plugins' Pd externals (juno~, tx81zn~, poly800~) inside the native host,
// without Pd: the part of Pd's API those externals use, implemented here (m_pd.h is Pd's own
// header, BSD). An external is created, gets its messages and renders its audio as in a patch
// of one object; what it sends on its message outlet comes back as text lines.
//
// Threads: create, message and tick on the control thread (the host's lock held while the
// audio thread could render the object), process on the audio thread.
#pragma once
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace eps {

class PdObject {
  public:
    // the external's class by name (its setup function run once); args as in a Pd box
    static std::unique_ptr<PdObject> create(const std::string &cls, const std::vector<std::string> &args,
                                            const std::string &dir, float sampleRate, int block,
                                            std::string &err);
    ~PdObject();
    // a message to inlet 0 (words: numbers become floats), or a float / list into inlet k
    void send(const std::string &msg);
    void sendFloat(int inlet, float f);
    void sendList(int inlet, const std::vector<float> &v);
    // the first two signal outlets (stereo); the signal inlets get silence. n: a multiple of
    // the block (else silence)
    void process(float *l, float *r, int n);
    // an effect: inL / inR into its first two signal inlets
    void processIO(const float *inL, const float *inR, float *l, float *r, int n);
    // what came out of the message outlets since the last call ("display T1 VALUE", ...)
    std::vector<std::string> take();
    // its clocks (clock_delay), on the control thread: nowMs from the host
    static void tick(double nowMs);
    int block() const;

  private:
    PdObject() = default;
    struct Impl;
    std::unique_ptr<Impl> p_;
};

// where post() / pd_error() go (the host's console)
void pdShimLog(std::function<void(const std::string &)> fn);

}  // namespace eps
