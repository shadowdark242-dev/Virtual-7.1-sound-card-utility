#include "test_sample.hpp"
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <memory>
#include <numbers>
#include <stb_vorbis.c>

namespace desktop {
std::vector<v71::Frame> loadTestSample(const std::filesystem::path &path) {
  std::error_code ec;
  const auto bytes = std::filesystem::file_size(path, ec);
  if (ec || !bytes || bytes > 16 * 1024 * 1024)
    return {};
  std::ifstream file(path, std::ios::binary);
  std::vector<unsigned char> encoded(std::istreambuf_iterator<char>(file), {});
  int error = 0;
  std::unique_ptr<stb_vorbis, decltype(&stb_vorbis_close)> decoder(
      stb_vorbis_open_memory(encoded.data(), int(encoded.size()), &error,
                             nullptr),
      &stb_vorbis_close);
  if (!decoder)
    return {};
  const auto info = stb_vorbis_get_info(decoder.get());
  if (info.channels != 8 || info.sample_rate != v71::rate)
    return {};
  const auto length = stb_vorbis_stream_length_in_samples(decoder.get());
  if (!length || length > 60 * v71::rate)
    return {};
  constexpr int order[] = {0, 2, 1, 7, 5, 6, 3, 4};
  std::array<float, 8 * 1024> buffer{};
  std::vector<v71::Frame> frames;
  frames.reserve(length);
  float peak = 0;
  while (frames.size() < length) {
    int count = stb_vorbis_get_samples_float_interleaved(
        decoder.get(), 8, buffer.data(), int(buffer.size()));
    if (!count)
      break;
    for (int i = 0; i < count && frames.size() < length; ++i) {
      v71::Frame frame{};
      for (int c = 0; c < 8; ++c) {
        auto value = buffer[i * 8 + order[c]];
        if (!std::isfinite(value))
          return {};
        frame[c] = value;
        peak = std::max(peak, std::abs(value));
      }
      frames.push_back(frame);
    }
  }
  if (frames.empty() || peak < .001f)
    return {};
  // Normalize the test only. Playback still respects the master fader.
  const float gain = .85f / peak;
  for (auto &frame : frames)
    for (auto &sample : frame)
      sample *= gain;
  return frames;
}
std::vector<v71::Frame>
makeChannelTest(const std::filesystem::path &) {
  // Pink-noise bursts per speaker are clearer than speech for judging
  // direction. The reference path is kept for API compatibility.
  return v71::channel_test();
}
} // namespace desktop
