#include "v71/resample.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <numbers>

namespace v71 {
namespace {
double bessel_i0(double x) {
  double sum = 1, term = 1;
  for (int k = 1; k < 30; ++k) {
    term *= (x / (2 * k)) * (x / (2 * k));
    sum += term;
  }
  return sum;
}
} // namespace

Resampler::Resampler(std::size_t capacity)
    : ring(std::bit_ceil(std::max<std::size_t>(capacity, 4 * taps))),
      table(std::size_t(phases + 1) * taps), mask(ring.size() - 1) {
  // Kaiser-windowed sinc, cutoff slightly below Nyquist. Tap t sits at
  // sample offset t - (taps / 2 - 1) from floor(position).
  constexpr double beta = 8, cutoff = .95;
  const double norm = bessel_i0(beta);
  for (int p = 0; p <= phases; ++p) {
    double frac = double(p) / phases, total = 0;
    float *row = table.data() + std::size_t(p) * taps;
    for (int t = 0; t < taps; ++t) {
      double x = frac - double(t - (taps / 2 - 1));
      double u = x / (taps / 2);
      double window =
          std::abs(u) >= 1 ? 0 : bessel_i0(beta * std::sqrt(1 - u * u)) / norm;
      double arg = std::numbers::pi * cutoff * x;
      double sinc = std::abs(arg) < 1e-12 ? 1 : std::sin(arg) / arg;
      row[t] = float(sinc * window);
      total += row[t];
    }
    for (int t = 0; t < taps; ++t)
      row[t] = float(row[t] / total); // unity gain at DC
  }
}
void Resampler::reset() noexcept {
  std::fill(ring.begin(), ring.end(), Stereo{});
  written = 0;
  position = 0;
}
bool Resampler::push(const Stereo *in, std::size_t count) noexcept {
  for (std::size_t i = 0; i < count; ++i)
    ring[std::size_t(written++) & mask] = in[i];
  // Keep the filter history (taps) plus a margin inside the ring.
  const double limit = double(ring.size() - 2 * taps);
  if (written - position > limit) {
    position = double(written) - limit;
    return false;
  }
  return true;
}
double Resampler::buffered() const noexcept {
  return double(written) - position;
}
std::size_t Resampler::available(double ratio) const noexcept {
  // The newest tap of output k is floor(position + k * ratio) + taps / 2.
  double room = double(written - taps / 2 - 1) - position;
  if (room < 0 || ratio <= 0)
    return 0;
  return std::size_t(room / ratio) + 1;
}
std::size_t Resampler::pull(Stereo *out, std::size_t count,
                            double ratio) noexcept {
  std::size_t produced = 0;
  for (; produced < count; ++produced) {
    auto base = std::int64_t(std::floor(position));
    if (base + taps / 2 >= written)
      break;
    double frac = (position - double(base)) * phases;
    int p = std::min(int(frac), phases - 1);
    float mix = float(frac - p);
    const float *a = table.data() + std::size_t(p) * taps;
    const float *b = a + taps;
    float left = 0, right = 0;
    for (int t = 0; t < taps; ++t) {
      std::int64_t index = base + t - (taps / 2 - 1);
      if (index < 0)
        continue;
      const auto &s = ring[std::size_t(index) & mask];
      float k = a[t] + mix * (b[t] - a[t]);
      left += s[0] * k;
      right += s[1] * k;
    }
    out[produced] = {left, right};
    position += ratio;
  }
  return produced;
}
void Resampler::skip(double frames) noexcept {
  position = std::min(position + std::max(frames, 0.0), double(written));
}

void DriftController::reset() noexcept { *this = DriftController{floor}; }
void DriftController::starved() noexcept {
  extra = std::min(extra + starveStep, maxExtra);
}
double DriftController::update(double queued, double seconds) noexcept {
  seconds = std::clamp(seconds, 0.0, .5);
  if (warm < warmup) {
    // Learn the natural queue depth of this device pair first.
    warm += seconds;
    sum += queued * seconds;
    weight += seconds;
    if (warm >= warmup && weight > 0) {
      smooth = sum / weight;
      goal = std::max(smooth, floor);
    }
    current = 1;
    return current;
  }
  smooth += (queued - smooth) * (1 - std::exp(-seconds / smoothing));
  const double error = (smooth - target()) / rate; // seconds of extra queue
  // Do not integrate while moving to a new level, which would overshoot.
  if (std::abs(error) < .005)
    integral = std::clamp(integral + ki * error * seconds, -maxDeviation,
                          maxDeviation);
  current = 1 + std::clamp(kp * error + integral, -maxDeviation, maxDeviation);
  return current;
}
} // namespace v71
