#pragma once
#include "v71/audio.hpp"
#include <filesystem>

namespace desktop {
// Reads the installed 48 kHz, eight-channel HeSuVi test. Empty on failure.
std::vector<v71::Frame> loadTestSample(const std::filesystem::path &path);
// Returns the pink-noise channel test (see v71::channel_test).
std::vector<v71::Frame> makeChannelTest(const std::filesystem::path &reference);
} // namespace desktop
