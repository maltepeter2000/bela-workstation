// eps_envtpl — envelope templates for eps~: the EPS-16 PLUS's own (read from the ROM the user
// has, never stored here), eps~'s complex ones and random ones (new values each time).
//
// Each one is a whole Envelope (levels soft / hard, times 1-6, release level, attack velocity,
// keyboard time scaling, mode), as the EPS's ENVELOPE= page copies a template into the
// envelope of the selected wavesample. Not real-time safe.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "eps_loader.h"

namespace eps {

struct EnvTemplate {
    std::string name;
    Envelope env;
    int random = -1;          // >= 0: a random kind (randomEnvelope), env unused
};

// The templates in the EPS-16 PLUS ROM (128 KB, as eps~ reads it): FULL ON ... REVERB, 14 on
// ROM 1.00F; empty if the ROM is not there or the table is not found. Their type field is
// the template's number, as the EPS stores it.
std::vector<EnvTemplate> romEnvTemplates(const std::vector<uint8_t> &rom);

// eps~'s own: complex shapes (some repeating) and the random kinds.
const std::vector<EnvTemplate> &ownEnvTemplates();

// A random envelope of a kind (0 RND SOFT, 1 RND FAST, 2 RND REPEAT, 3 RND DRIFT), from seed.
Envelope randomEnvelope(int kind, uint32_t seed);

// The template's envelope (a random one drawn from seed).
Envelope envFromTemplate(const EnvTemplate &t, uint32_t seed);

} // namespace eps
