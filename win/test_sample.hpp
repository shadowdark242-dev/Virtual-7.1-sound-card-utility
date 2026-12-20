#pragma once
#include "v71/audio.hpp"
#include <filesystem>

namespace desktop {
// Reads the installed 48 kHz, eight-channel HeSuVi test. Empty on failure.
std::vector<v71::Frame> loadTestSample(const std::filesystem::path &path);
// Generates isolated spoken channels using the installed Windows voice.
// Falls back to the local reference if speech synthesis is unavailable.
std::vector<v71::Frame> makeChannelTest(const std::filesystem::path &reference);
} // namespace desktop
