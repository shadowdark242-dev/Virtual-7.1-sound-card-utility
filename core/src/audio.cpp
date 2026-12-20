#include "v71/audio.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace v71 {
constexpr float pi = std::numbers::pi_v<float>;
void Convolver::fft(Spectrum &x, bool inverse) const noexcept {
  constexpr int n = 2 * block;
  for (int i = 1, j = 0; i < n; ++i) {
    int k = n / 2;
    while (j & k) {
      j ^= k;
      k /= 2;
    }
    j ^= k;
    if (i < j)
      std::swap(x[i], x[j]);
  }
  for (int len = 1; len < n; len *= 2)
    for (int i = 0; i < n; i += 2 * len)
      for (int j = 0; j < len; ++j) {
        auto w = roots[j * block / len];
        auto t = x[i + j + len] * (inverse ? std::conj(w) : w);
        x[i + j + len] = x[i + j] - t;
        x[i + j] += t;
      }
  if (inverse)
    for (auto &v : x)
      v /= n;
}
Convolver::Convolver(const Filters &f) {
  for (int i = 0; i < block; ++i)
    roots[i] = std::polar(1.f, -pi * i / block);
  for (int c = 0; c < 8; ++c)
    for (int e = 0; e < 2; ++e) {
      auto &parts = impulses[c][e];
      const auto &ir = f[c][e];
      parts.resize((ir.size() + block - 1) / block);
      count = std::max(count, parts.size());
      for (size_t i = 0; i < ir.size(); ++i)
        parts[i / block][i % block] = ir[i];
      for (auto &part : parts)
        fft(part, false);
    }
  for (auto &channel : history)
    channel.resize(count);
}
void Convolver::run(const Frame *in, Stereo *out) noexcept {
  Spectrum sums[2]{};
  for (int c = 0; c < 8; ++c) {
    auto &input = history[c][cursor];
    input.fill({});
    for (int i = 0; i < block; ++i)
      input[i] = in[i][c];
    fft(input, false);
    for (int ear = 0; ear < 2; ++ear) {
      auto &parts = impulses[c][ear];
      for (size_t p = 0; p < parts.size(); ++p) {
        auto &old = history[c][(cursor + count - p) % count];
        for (int k = 0; k < 2 * block; ++k)
          sums[ear][k] += old[k] * parts[p][k];
      }
    }
  }
  for (int e = 0; e < 2; ++e) {
    fft(sums[e], true);
    for (int i = 0; i < block; ++i) {
      out[i][e] = sums[e][i].real() + tail[i][e];
      tail[i][e] = sums[e][block + i].real();
    }
  }
  cursor = (cursor + 1) % count;
}
void Convolver::reset() noexcept {
  for (auto &channel : history)
    for (auto &partition : channel)
      partition.fill({});
  tail.fill({});
  cursor = 0;
}
void Biquad::tune(float hz, float db) noexcept {
  float amp = std::pow(10.f, db / 40), w = 2 * pi * hz / rate;
  float alpha = std::sin(w) / 2.8f, norm = 1 / (1 + alpha / amp);
  a = (1 + alpha * amp) * norm;
  b = d = -2 * std::cos(w) * norm;
  c = (1 - alpha * amp) * norm;
  e = (1 - alpha / amp) * norm;
}
float Biquad::step(float v) noexcept {
  float result = v * a + x;
  x = v * b - d * result + y;
  y = v * c - e * result;
  return result;
}
Processor::Processor(const Filters &f, bool microphone)
    : conv(f), mic(microphone) {
  const float w = 2 * pi * 111 / rate;
  const float alpha = std::sin(w) / std::sqrt(2.f);
  const float norm = 1 / (1 + alpha);
  sub.a = sub.c = (1 - std::cos(w)) * norm * .5f;
  sub.b = 2 * sub.a;
  sub.d = -2 * std::cos(w) * norm;
  sub.e = (1 - alpha) * norm;
  set({});
}
void Processor::set(const Controls &p) noexcept {
  if (p.format != params.format || p.surround != params.surround ||
      p.upmix != params.upmix) {
    conv.reset();
    refPower = wetPower = 0;
    correction = 1;
  }
  if (p.test != params.test)
    tone = 0;
  params = p;
  constexpr float freq[] = {31,   63,   125,  250,  500,
                            1000, 2000, 4000, 8000, 16000};
  for (auto &ear : bands)
    for (int i = 0; i < 10; ++i)
      ear[i].tune(freq[i], p.eq[i] + (i < 3              ? p.bass * 6
                                      : i == 6 || i == 7 ? p.clarity * 5
                                                         : 0));
  releaseFactor = std::exp(-1.f / (.001f * rate * std::max(1.f, p.release)));
  gateLevel = std::pow(10.f, p.gate / 20);
  compLevel = std::pow(10.f, p.threshold / 20);
}
void Processor::process(std::span<const Frame, block> in,
                        std::span<Stereo, block> out) noexcept {
  const auto &p = params;
  channelPeaks = {};
  if (!mic && p.upmix && (p.format == 8 || p.format == 6)) {
    multiHold = std::max(0, multiHold - block);
    for (const auto &frame : in)
      for (int k = 2; k < 8; ++k)
        if (std::abs(frame[k]) > .0001f)
          multiHold = rate;
  }
  bool stereo = p.format == 2 ||
                (p.upmix && (p.format == 8 || p.format == 6) && multiHold == 0);
  for (int i = 0; i < block; ++i) {
    Frame s = in[i];
    if (mic) {
      float mono = p.routing == 2   ? s[0]
                   : p.routing == 3 ? s[1]
                                    : (s[0] + s[1]) * .5f;
      direct[i] = p.routing == 1 ? Stereo{s[0], s[1]} : Stereo{mono, mono};
      continue;
    }
    if (p.test >= 0 && p.test < 8) {
      s = {};
      if (tone < rate * 3 / 4) {
        float ramp =
            std::min({1.f, tone / 480.f, (rate * 3 / 4 - tone) / 480.f});
        s[p.test] = .35f * ramp *
                    std::sin(2 * pi * (p.test == 3 ? 70 : 440) * tone / rate);
        ++tone;
      }
    }
    s[3] = sub.step(s[3]);
    // Fold channels into the selected speaker layout without losing content.
    if (p.format == 2) {
      for (int e = 0; e < 2; ++e)
        s[e] += .70710678f * (s[2] + s[4 + e] + s[6 + e]) + .5f * s[3];
      std::fill(s.begin() + 2, s.end(), 0);
    } else if (p.format == 6) {
      for (int e = 0; e < 2; ++e)
        s[6 + e] += .70710678f * s[4 + e];
      s[4] = s[5] = 0;
    }
    if (p.upmix && p.test < 0) {
      if (stereo) {
        s[2] = (s[0] + s[1]) * .35f;
        s[6] = (s[0] - s[1]) * .45f;
        s[7] = -s[6];
      }
      if (stereo && p.format != 6) {
        s[4] = .6f * s[6];
        s[5] = .6f * s[7];
      }
    }
    for (int c = 0; c < 8; ++c) {
      channelPeaks[c] = std::max(channelPeaks[c], std::abs(s[c]));
      s[c] *= p.gain[c];
    }
    for (int e = 0; e < 2; ++e)
      direct[i][e] = s[e] + .707f * (s[2] + s[4 + e] + s[6 + e]) + .5f * s[3];
    source[i] = {};
    for (int c = 0; c < 8; ++c) {
      float pan = std::clamp(p.pan[c], -1.f, 1.f);
      float x = s[c] * p.distance[c];
      source[i][c] += x * (1 - std::abs(pan));
      source[i][pan < 0 ? 0 : 1] += x * std::abs(pan);
    }
  }
  bool spatial = !mic && p.surround && (p.format != 2 || p.upmix);
  if (spatial)
    conv.run(source.data(), out.data());
  else
    std::copy(direct.begin(), direct.end(), out.begin());
  for (int i = 0; i < block; ++i) {
    auto &pair = out[i];
    for (int e = 0; e < 2; ++e) {
      for (auto &filter : bands[e])
        pair[e] = filter.step(pair[e]);
      if (!std::isfinite(pair[e]))
        pair[e] = 0;
    }
    float gain = p.gain[8];
    if (spatial && p.match) {
      auto power = [](Stereo v) { return v[0] * v[0] + v[1] * v[1]; };
      refPower += .00008f * (power(direct[i]) - refPower);
      wetPower += .00008f * (power(pair) - wetPower);
      if (wetPower > 1e-8f)
        correction +=
            .00012f * (std::clamp(std::sqrt(refPower / wetPower), .05f, 4.f) -
                       correction);
      gain *= correction;
    }
    float peak = std::max(std::abs(pair[0]), std::abs(pair[1])) * gain;
    float prev = env;
    env = std::max(peak, env * releaseFactor);
    if (mic) {
      floor += (peak - floor) * (peak < floor ? .003f : .000004f);
      float strength = std::clamp(1 - peak / (env + .00001f), 0.f, 1.f);
      float noise =
          std::clamp(1 - env / (4 * std::min(.02f, floor) + .00001f), 0.f, 1.f);
      float target =
          env < gateLevel && p.gate > -100 ? 0.f : 1 - p.suppression * noise;
      gateGain +=
          (target - gateGain) * (target > gateGain ? .02f : 1 - releaseFactor);
      gain *= gateGain *
              (1 - p.transient * std::clamp((peak - 3 * prev) * 5, 0.f, 1.f) *
                       (1 - strength));
    }
    if (p.threshold < 0 && env > compLevel)
      gain *= std::pow(compLevel / env, 1 - 1 / std::max(p.ratio, 1.f));
    if (p.limit) {
      protection = std::min(protection + .0002f, .98f / std::max(peak, .98f));
      gain *= protection;
    }
    for (auto &x : pair)
      x = std::clamp(x * gain, -1.f, 1.f);
  }
}
} // namespace v71
