// ES5510 programs compiled to native code (step 3 of the native restructuring, project doc
// eps-native-plan.md).
//
// An effect's program (at most 160 instructions) does not change while it runs, only its GPRs
// (the parameters). generateSource writes it as C++: every instruction a call of the same step()
// the interpreter runs (es5510_frame.h), with the decoded instruction a constant, so the
// compiler drops every decision that does not depend on the data. The result is compiled on the
// machine itself (clang++ on the Bela Gem, the Xcode compiler on the Mac) into a shared library
// in a cache folder and loaded; ES5510::runFrame then uses it while the program is unchanged.
// The code comes from the effect (the user's ROM, OS, instruments): it only ever lives in the
// user's cache, never in the repository.
//
// Threads: compile() blocks (seconds); request() does it in the background, and ready() /
// install() pick the result up later (never from the audio thread: they may load a library).
#pragma once
#include "es5510.h"

#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace eps {

// The C++ source of one program (extern "C" esp_frame(esp::State *)); empty if it has no END.
std::string esp5510Source(const ES5510::Program &p);
// The key of the compiled code: the program's key and the frame source (a changed step() makes
// the cache entries of before stale).
uint64_t esp5510CodeKey(uint64_t programKey);

class EspCompiler {
public:
    // dir: the cache (created if missing); cxx: the compiler command (default: $ESP_CXX, else
    // clang++, else c++)
    explicit EspCompiler(std::string dir, std::string cxx = "");
    ~EspCompiler();
    EspCompiler(const EspCompiler &) = delete;
    EspCompiler &operator=(const EspCompiler &) = delete;

    // The frame function for the program: from the libraries loaded already, from the cache,
    // else compiled now (blocks). Null with a reason in err.
    ES5510::Frame compile(const ES5510::Program &p, std::string &err);
    // The same in the background; ready() returns it once done (null meanwhile or on error).
    void request(const ES5510::Program &p);
    ES5510::Frame ready(uint64_t programKey);
    // For the chip's current program: install it if compiled, else request it. Call from a
    // control thread now and then (not the audio thread). True if the chip now has it.
    bool install(ES5510 &chip);

    // where the chip's program stands: 0 not asked, 1 compiling, 2 ready, 3 failed
    int status(uint64_t programKey) const;
    std::string lastError() const;
    double lastCompileSeconds() const { return lastSeconds_; }

private:
    struct Entry { void *lib = nullptr; ES5510::Frame fn = nullptr; bool failed = false; };
    ES5510::Frame load(uint64_t codeKey, const std::string &so, std::string &err);
    bool build(const std::string &src, const std::string &so, std::string &err);
    std::string path(uint64_t codeKey, const char *ext) const;

    std::string dir_, cxx_;
    mutable std::mutex m_;
    std::map<uint64_t, Entry> done_;          // by program key
    std::map<uint64_t, bool> pending_;
    std::map<uint64_t, ES5510::Compiled> objects_;   // handed to the chips: never removed
    int running_ = 0;                         // background compiles (detached threads)
    std::string err_;
    double lastSeconds_ = 0;
};

}  // namespace eps
