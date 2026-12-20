#pragma once
#include <array>
#include <complex>
#include <cstddef>
#include <span>
#include <vector>

namespace v71 {
constexpr int rate = 48000, block = 128;
using Frame = std::array<float, 8>; // Windows: FL FR FC LFE BL BR SL SR
using Stereo = std::array<float, 2>;
using Filters = std::array<std::array<std::vector<float>, 2>, 8>;
Filters read_hrir(std::span<const unsigned char> wav);
Filters studio();
struct Controls {
  std::array<float, 9> gain{1, 1, 1, 1, 1, 1, 1, 1, 1};
  std::array<float, 10> eq{};
  std::array<float, 8> pan{}, distance{1, 1, 1, 1, 1, 1, 1, 1};
  bool surround = true, upmix = false, match = true, limit = true;
  float bass = 0, clarity = 0, threshold = 0, ratio = 3, suppression = 0,
        transient = 0, gate = -100, release = 120;
  int routing = 0, format = 0, test = -1;
};
class Convolver {
  using Spectrum = std::array<std::complex<float>, block * 2>;
  std::array<std::complex<float>, block> roots{};
  std::array<std::vector<Spectrum>, 8> history;
  std::array<std::array<std::vector<Spectrum>, 2>, 8> impulses;
  std::array<Stereo, block> tail{};
  std::size_t cursor = 0, count = 1;
  void fft(Spectrum &, bool) const noexcept;

public:
  explicit Convolver(const Filters &);
  void reset() noexcept;
  void run(const Frame *, Stereo *) noexcept;
};
struct Biquad {
  float a = 1, b = 0, c = 0, d = 0, e = 0, x = 0, y = 0;
  void tune(float frequency, float db) noexcept;
  float step(float value) noexcept;
};
class Processor {
  Convolver conv;
  Controls params;
  bool mic;
  std::array<std::array<Biquad, 10>, 2> bands{};
  std::array<Frame, block> source{};
  std::array<Stereo, block> direct{};
  float env = 0, floor = .003f, gateGain = 0, refPower = 0, wetPower = 0,
        correction = 1, protection = 1;
  Biquad sub;
  float releaseFactor = 0, gateLevel = 0, compLevel = 1;
  unsigned tone = 0;
  int multiHold = 0;
  Frame channelPeaks{};

public:
  Processor(const Filters &, bool microphone = false);
  void set(const Controls &) noexcept;
  void process(std::span<const Frame, block>,
               std::span<Stereo, block>) noexcept;
  const Frame &levels() const noexcept { return channelPeaks; }
};
} // namespace v71
