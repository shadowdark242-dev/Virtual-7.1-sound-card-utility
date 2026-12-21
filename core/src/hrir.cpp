#include "v71/audio.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <stdexcept>
#include <string_view>
#include <vector>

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
// Band-limited conversion to the engine rate with a Kaiser-windowed sinc
// (32 taps on each side, beta 8). Runs once when a profile is loaded.
std::vector<float> resample(const std::vector<float> &src, int hz) {
  constexpr int half = 32;
  constexpr double beta = 8;
  const double ratio = double(hz) / rate;
  // Upsampling keeps the full source band (exact at shared sample instants);
  // downsampling filters slightly below the target Nyquist frequency.
  const double cutoff = ratio <= 1 ? 1.0 : .97 / ratio;
  const double norm = bessel_i0(beta);
  std::vector<float> out((src.size() * rate + hz - 1) / hz);
  for (size_t i = 0; i < out.size(); ++i) {
    double pos = double(i) * ratio;
    long centre = long(std::floor(pos));
    double acc = 0;
    for (long j = centre - half + 1; j <= centre + half; ++j) {
      if (j < 0 || j >= long(src.size()))
        continue;
      double x = pos - double(j);
      double t = x / half;
      if (std::abs(t) >= 1)
        continue;
      double window = bessel_i0(beta * std::sqrt(1 - t * t)) / norm;
      double arg = std::numbers::pi * cutoff * x;
      double sinc = std::abs(arg) < 1e-9 ? 1 : std::sin(arg) / arg;
      acc += src[size_t(j)] * cutoff * sinc * window;
    }
    out[i] = float(acc);
  }
  return out;
}
} // namespace

Filters read_hrir(std::span<const unsigned char> wav) {
  auto require = [](bool ok) {
    if (!ok)
      throw std::runtime_error(
          "Invalid HRIR. Use a 7/14-channel PCM or float WAV at 44.1/48 kHz.");
  };
  auto u = [&](size_t p, int n = 4) {
    require(p + n <= wav.size());
    uint32_t v = 0;
    for (int i = 0; i < n; ++i)
      v |= uint32_t(wav[p + i]) << (8 * i);
    return v;
  };
  auto id = [&](size_t p) {
    return std::string_view(reinterpret_cast<const char *>(wav.data() + p), 4);
  };
  require(wav.size() >= 12 && id(0) == "RIFF" && id(8) == "WAVE");
  size_t end = 8ull + u(4), data = 0, length = 0;
  require(end <= wav.size());
  int channels = 0, hz = 0, bytes = 0, type = 0;
  for (size_t p = 12; p + 8 <= end;) {
    size_t n = u(p + 4), q = p + 8;
    require(q + n <= end);
    if (id(p) == "fmt ") {
      require(n >= 16);
      type = u(q, 2);
      channels = u(q + 2, 2);
      hz = u(q + 4);
      if (type == 65534) {
        require(n >= 40);
        type = u(q + 24, 2);
      }
      int bits = u(q + 14, 2);
      require((type == 3 && bits == 32) ||
              (type == 1 && (bits == 16 || bits == 24 || bits == 32)));
      bytes = bits / 8;
      require(u(q + 12, 2) == unsigned(bytes * channels));
    } else if (id(p) == "data") {
      data = q;
      length = n;
    }
    p = q + n + (n & 1);
  }
  require((channels == 7 || channels == 14) && (hz == 44100 || hz == 48000) &&
          length > 0);
  auto frames = length / (channels * bytes);
  require(frames <= 65536 && frames * channels * bytes == length);
  // HeSuVi: left direct/cross pairs (front, side, back), center, then mirrored
  // right.
  constexpr int index[8][2] = {{0, 1}, {8, 7},   {6, 13}, {-1, -1},
                               {4, 5}, {12, 11}, {2, 3},  {10, 9}};
  Filters out;
  double energy = 0;
  for (int c = 0; c < 8; ++c)
    for (int ear = 0; ear < 2; ++ear) {
      auto &ir = out[c][ear];
      if (c == 3) {
        // HeSuVi routes the low-passed LFE through the center HRIR.
        ir = out[2][ear];
        continue;
      }
      int k = index[c][ear] % channels;
      std::vector<float> src(frames);
      for (size_t i = 0; i < frames; ++i) {
        auto v = u(data + (i * channels + k) * bytes, bytes);
        float x = type == 3 ? std::bit_cast<float>(v)
                            : std::bit_cast<int32_t>(v << (32 - 8 * bytes)) /
                                  2147483648.f;
        require(std::isfinite(x) && std::abs(x) < 64);
        src[i] = x;
      }
      ir = hz == rate ? src : resample(src, hz);
      for (float x : ir)
        energy += double(x) * x;
    }
  require(energy > 1e-10);
  return out;
}

Filters studio() {
  // Original synthetic head shadow and interaural delays, no external profiles.
  Filters f;
  constexpr float az[] = {-.55f, .55f, 0, 0, -.7f, .7f, -1, 1};
  for (int c = 0; c < 8; ++c)
    for (int ear = 0; ear < 2; ++ear) {
      float side = az[c] * (ear ? 1 : -1);
      auto &v = f[c][ear];
      v.resize(96);
      int delay = int(std::max(0.f, -side) * 31);
      float pole = side < 0 ? .73f : (c == 4 || c == 5 ? .48f : .12f);
      float level = c == 3 ? .5f : .69f + .28f * side;
      for (int i = delay; i < delay + 36; ++i) {
        v[i] = level * (1 - pole);
        level *= pole;
      }
      if (c >= 4)
        v[delay + 47] = -.13f;
    }
  return f;
}
} // namespace v71
