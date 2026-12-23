#pragma once
#include "v71/audio.hpp"
#include <cstddef>
#include <cstdint>
#include <vector>

namespace v71 {
// Stereo FIFO with a variable-ratio band-limited read side. It absorbs the
// small clock difference between the capture device (virtual cable) and the
// render device. All memory is allocated in the constructor; push, pull and
// skip are real-time safe.
class Resampler {
public:
  static constexpr int taps = 32, phases = 256;
  explicit Resampler(std::size_t capacity = 1 << 15);
  void reset() noexcept;
  // Appends frames. Returns false if old, unread frames had to be dropped.
  bool push(const Stereo *, std::size_t) noexcept;
  // Input frames that are written but not yet consumed.
  double buffered() const noexcept;
  // Output frames that can be produced now at `ratio` input frames per output
  // frame.
  std::size_t available(double ratio) const noexcept;
  // Produces up to `count` frames and returns how many were produced.
  std::size_t pull(Stereo *, std::size_t count, double ratio) noexcept;
  // Discards input frames (used for hard resynchronisation).
  void skip(double frames) noexcept;

private:
  std::vector<Stereo> ring;
  std::vector<float> table; // (phases + 1) * taps
  std::size_t mask;
  std::int64_t written = 0;
  double position = 0;
};

// PI controller that keeps the total queue between capture and the render
// device at the level measured during the first seconds of playback.
class DriftController {
public:
  static constexpr double maxDeviation = .002; // 2000 ppm, about 3.5 cents
  static constexpr double starveStep = rate * .005, maxExtra = rate * .025;
  // `minimum`: lowest queue level to hold, in frames. A level learned from a
  // lucky start can be too small once the two device periods slide past each
  // other, so the learned level never goes below this.
  explicit DriftController(double minimum = 0) noexcept : floor(minimum) {}
  void reset() noexcept;
  // Call when the device ran dry: raises the held level by 5 ms, up to 25 ms.
  void starved() noexcept;
  // `queued`: frames waiting in the FIFO plus the device buffer.
  // `seconds`: time since the previous call. Returns the read ratio.
  double update(double queued, double seconds) noexcept;
  bool locked() const noexcept { return warm >= warmup; }
  double target() const noexcept { return goal + extra; }
  double ratio() const noexcept { return current; }

private:
  static constexpr double warmup = 2, smoothing = .5, kp = .1,
                          ki = kp * kp / 4;
  double floor = 0, extra = 0;
  double warm = 0, sum = 0, weight = 0, goal = 0, smooth = 0, integral = 0,
         current = 1;
};
} // namespace v71
