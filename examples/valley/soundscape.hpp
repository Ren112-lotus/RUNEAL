#pragma once
#include <runeal/audio.hpp>

namespace valley {
// All sound is synthesized in memory. The 24-second score loops with the film.
runeal::Clip lakeMusic();
runeal::Clip chime();
} // namespace valley
