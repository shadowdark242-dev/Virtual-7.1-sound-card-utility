#pragma once
#include <array>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace v71 {
constexpr int rate = 48000, block = 128;
using Frame = std::array<float, 8>; // Windows: FL FR FC LFE BL BR SL SR
using Stereo = std::array<float, 2>;
using Filters = std::array<std::array<std::vector<float>, 2>, 8>;
Filters read_hrir(std::span<const unsigned char> wav);
Filters studio();

// Channel test: band-limited pink-noise bursts, one speaker at a time,
// clockwise from front left (FL, FC, FR, SR, RR, RL, SL), then the LFE.
// Each burst lasts `burstSeconds` with short gaps.
std::vector<Frame> channel_test(float burstSeconds = .9f);
// Order in which channel_test() visits the Frame slots.
constexpr std::array<int, 8> channel_test_order{0, 2, 1, 7, 5, 4, 6, 3};

// Pink-noise generator (Paul Kellet's filter) with a deterministic seed.
class PinkNoise {
  std::uint32_t state;
  std::array<float, 7> b{};
  float hp = 0, last = 0;

public:
  explicit PinkNoise(std::uint32_t seed = 0x9e3779b9u) : state(seed | 1u) {}
  float next() noexcept; // RMS about 0.1, no DC
};

// Maps interleaved source channels described by a WAVEFORMATEXTENSIBLE
// channel mask to Frame indices. Entries are -1 for dropped channels.
// A zero mask falls back to the default 2/6/8-channel layouts.
std::array<int, 8> channel_map(std::uint32_t mask, int channels) noexcept;

// Static loudness correction for a profile: the gain that makes the spatial
// render roughly as loud as the plain downmix for equal-power, uncorrelated
// channel content, weighted per octave between 100 Hz and 10 kHz.
float match_gain(const Filters &);

struct Controls {
  std::array<float, 9> gain{1, 1, 1, 1, 1, 1, 1, 1, 1};
  std::array<float, 10> eq{};
  std::array<float, 8> pan{}, distance{1, 1, 1, 1, 1, 1, 1, 1};
  bool surround = true, upmix = false, match = true, limit = true;
  // Auto format: render spatially only while the source carries real
  // surround content; plain stereo bypasses the HRIR convolution.
  bool automatic = false;
  float bass = 0, clarity = 0, threshold = 0, ratio = 3, suppression = 0,
        transient = 0, gate = -100, release = 120;
  int routing = 0, format = 0, test = -1;
};

// Uniformly partitioned overlap-add convolution of 8 inputs to 2 ears with a
// fixed partition size. Covers the impulse-response range [offset, offset +
// length). All memory is allocated in the constructor.
class Partitioned {
  using Complex = std::complex<float>;
  std::size_t n = 0, size = 0, count = 1, cursor = 0;
  std::vector<Complex> roots;
  std::array<std::vector<Complex>, 8> history;
  std::array<std::array<std::vector<Complex>, 2>, 8> impulses;
  std::array<std::array<std::size_t, 2>, 8> parts{};
  std::array<std::vector<float>, 2> tail;
  std::array<std::vector<Complex>, 2> sums;
  void fft(Complex *, bool) const noexcept;

public:
  Partitioned() = default;
  Partitioned(const Filters &, std::size_t offset, std::size_t length,
              std::size_t partition);
  bool empty() const noexcept { return n == 0; }
  void reset() noexcept;
  // Reads `partition` frames and writes `partition` stereo samples.
  void run(const Frame *, Stereo *) noexcept;
};

// Two-stage convolver: a 128-sample head for low latency and, for long
// profiles, a 1024-sample tail stage whose cost is about eight times lower
// per sample. The output is identical to a direct convolution.
class Convolver {
  Partitioned head, rest;
  std::vector<Frame> restIn;
  std::vector<Stereo> restOut;
  std::size_t restPos = 0;

public:
  static constexpr std::size_t split = 1024, tailBlock = 1024;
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
  float env = 0, floor = .003f, gateGain = 0, correction = 1, protection = 1;
  Biquad sub;
  float releaseFactor = 0, gateLevel = 0, compLevel = 1;
  unsigned tone = 0;
  int multiHold = 0;
  PinkNoise noise;
  // Auto format state: hold time after the last surround activity and the
  // current spatial share of the output (0 = bypass, 1 = full spatial).
  int autoHold = 0;
  float autoMix = 0;
  bool autoActive = false;
  Frame channelPeaks{};

public:
  Processor(const Filters &, bool microphone = false);
  void set(const Controls &) noexcept;
  void process(std::span<const Frame, block>,
               std::span<Stereo, block>) noexcept;
  const Frame &levels() const noexcept { return channelPeaks; }
  float matchGain() const noexcept { return correction; }
  // Layout Auto currently renders: 0 when Auto is off, 2 for stereo bypass,
  // otherwise the channel layout (6 or 8).
  int detected() const noexcept;
  static constexpr float autoAttack = .2f, autoRelease = .6f, autoHoldSeconds = 4,
                         autoRelativeDb = -50, autoFloorDb = -90;
};
} // namespace v71
