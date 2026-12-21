#include "v71/audio.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace v71 {
constexpr float pi = std::numbers::pi_v<float>;
void Partitioned::fft(Complex *x, bool inverse) const noexcept {
  const std::size_t m = 2 * n;
  for (std::size_t i = 1, j = 0; i < m; ++i) {
    std::size_t k = m / 2;
    while (j & k) {
      j ^= k;
      k /= 2;
    }
    j ^= k;
    if (i < j)
      std::swap(x[i], x[j]);
  }
  for (std::size_t len = 1; len < m; len *= 2)
    for (std::size_t i = 0; i < m; i += 2 * len)
      for (std::size_t j = 0; j < len; ++j) {
        auto w = roots[j * n / len];
        auto t = x[i + j + len] * (inverse ? std::conj(w) : w);
        x[i + j + len] = x[i + j] - t;
        x[i + j] += t;
      }
  if (inverse)
    for (std::size_t i = 0; i < m; ++i)
      x[i] /= float(m);
}
Partitioned::Partitioned(const Filters &f, std::size_t offset,
                         std::size_t length, std::size_t partition)
    : n(partition), size(2 * partition) {
  roots.resize(n);
  for (std::size_t i = 0; i < n; ++i)
    roots[i] = std::polar(1.f, -pi * float(i) / float(n));
  for (int c = 0; c < 8; ++c)
    for (int e = 0; e < 2; ++e) {
      const auto &ir = f[c][e];
      std::size_t stop = std::min(ir.size(), offset + length);
      std::size_t used = stop > offset ? stop - offset : 0;
      parts[c][e] = (used + n - 1) / n;
      count = std::max(count, parts[c][e]);
      auto &spectra = impulses[c][e];
      spectra.assign(parts[c][e] * size, {});
      for (std::size_t i = 0; i < used; ++i)
        spectra[(i / n) * size + i % n] = ir[offset + i];
      for (std::size_t p = 0; p < parts[c][e]; ++p)
        fft(spectra.data() + p * size, false);
    }
  for (auto &channel : history)
    channel.assign(count * size, {});
  for (int e = 0; e < 2; ++e) {
    tail[e].assign(n, 0);
    sums[e].assign(size, {});
  }
}
void Partitioned::reset() noexcept {
  for (auto &channel : history)
    std::fill(channel.begin(), channel.end(), Complex{});
  for (auto &t : tail)
    std::fill(t.begin(), t.end(), 0.f);
  cursor = 0;
}
void Partitioned::run(const Frame *in, Stereo *out) noexcept {
  for (auto &s : sums)
    std::fill(s.begin(), s.end(), Complex{});
  for (int c = 0; c < 8; ++c) {
    if (!parts[c][0] && !parts[c][1])
      continue;
    auto *input = history[c].data() + cursor * size;
    std::fill(input, input + size, Complex{});
    for (std::size_t i = 0; i < n; ++i)
      input[i] = in[i][c];
    fft(input, false);
    for (int ear = 0; ear < 2; ++ear) {
      auto *acc = sums[ear].data();
      for (std::size_t p = 0; p < parts[c][ear]; ++p) {
        const auto *old = history[c].data() + ((cursor + count - p) % count) * size;
        const auto *h = impulses[c][ear].data() + p * size;
        for (std::size_t k = 0; k < size; ++k)
          acc[k] += old[k] * h[k];
      }
    }
  }
  for (int e = 0; e < 2; ++e) {
    fft(sums[e].data(), true);
    for (std::size_t i = 0; i < n; ++i) {
      out[i][e] = sums[e][i].real() + tail[e][i];
      tail[e][i] = sums[e][n + i].real();
    }
  }
  cursor = (cursor + 1) % count;
}
Convolver::Convolver(const Filters &f) {
  std::size_t longest = 0;
  for (const auto &c : f)
    for (const auto &ir : c)
      longest = std::max(longest, ir.size());
  if (longest <= 2 * split) {
    head = Partitioned(f, 0, longest, block);
    return;
  }
  // The tail stage needs one full 1024-frame chunk before it can run, so it
  // starts exactly one chunk into the response and adds no latency.
  static_assert(split >= tailBlock && tailBlock % block == 0);
  head = Partitioned(f, 0, split, block);
  rest = Partitioned(f, split, longest - split, tailBlock);
  restIn.assign(tailBlock, Frame{});
  restOut.assign(tailBlock, Stereo{});
}
void Convolver::run(const Frame *in, Stereo *out) noexcept {
  head.run(in, out);
  if (rest.empty())
    return;
  for (int i = 0; i < block; ++i) {
    restIn[restPos + i] = in[i];
    out[i][0] += restOut[restPos + i][0];
    out[i][1] += restOut[restPos + i][1];
  }
  restPos += block;
  if (restPos == tailBlock) {
    rest.run(restIn.data(), restOut.data());
    restPos = 0;
  }
}
void Convolver::reset() noexcept {
  head.reset();
  rest.reset();
  std::fill(restIn.begin(), restIn.end(), Frame{});
  std::fill(restOut.begin(), restOut.end(), Stereo{});
  restPos = 0;
}
std::array<int, 8> channel_map(std::uint32_t mask, int channels) noexcept {
  std::array<int, 8> map;
  map.fill(-1);
  channels = std::clamp(channels, 0, 8);
  if (!mask || channels <= 2) {
    for (int c = 0; c < channels; ++c)
      map[c] = channels == 6 && c >= 4 ? c + 2 : c;
    return map;
  }
  int c = 0;
  for (int bit = 0; bit < 32 && c < channels; ++bit) {
    std::uint32_t speaker = 1u << bit;
    if (!(mask & speaker))
      continue;
    int dst = -1;
    switch (speaker) {
    case 0x1: dst = 0; break;   // front left
    case 0x2: dst = 1; break;   // front right
    case 0x4: dst = 2; break;   // front center
    case 0x8: dst = 3; break;   // low frequency
    case 0x10: dst = 4; break;  // back left
    case 0x20: dst = 5; break;  // back right
    case 0x40: dst = mask & 0x200 ? -1 : 6; break; // front left of center
    case 0x80: dst = mask & 0x400 ? -1 : 7; break; // front right of center
    case 0x200: dst = 6; break; // side left
    case 0x400: dst = 7; break; // side right
    default: break;             // back center, top speakers: dropped
    }
    map[c++] = dst;
  }
  return map;
}
float match_gain(const Filters &f) {
  // Plain downmix weights per channel and ear (see Processor::process).
  constexpr float g = .70710678f;
  constexpr float w[8][2] = {{1, 0}, {0, 1}, {g, g}, {0, 0},
                             {g, 0}, {0, g}, {g, 0}, {0, g}};
  constexpr int points = 28; // four per octave, 100 Hz to about 10 kHz
  double wet = 0, dry = 0;
  for (int c = 0; c < 8; ++c) {
    if (c == 3)
      continue; // LFE is band-limited and handled separately
    double channelWet = 0, channelDry = 0;
    for (int e = 0; e < 2; ++e) {
      channelDry += points * double(w[c][e]) * w[c][e];
      for (int k = 0; k < points; ++k) {
        double omega = 2 * std::numbers::pi * 100 * std::pow(2.0, k / 4.0) / rate;
        const std::complex<double> step = std::polar(1.0, -omega);
        std::complex<double> phase = 1, sum = 0;
        for (float x : f[c][e]) {
          sum += double(x) * phase;
          phase *= step;
        }
        channelWet += std::norm(sum);
      }
    }
    // Channels the profile does not render are left out of the comparison.
    if (channelWet > 0) {
      wet += channelWet;
      dry += channelDry;
    }
  }
  if (wet < 1e-12)
    return 1;
  return float(std::clamp(std::sqrt(dry / wet), .01, 10.0));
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
    : conv(f), mic(microphone), correction(microphone ? 1.f : match_gain(f)) {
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
      p.upmix != params.upmix || p.automatic != params.automatic) {
    conv.reset();
    autoHold = 0;
    autoMix = 0;
    autoActive = false;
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
  // Auto: plain stereo (nothing in C, LFE, sides or backs relative to the
  // front pair) bypasses the convolution; real surround content fades it in
  // quickly and it fades out only after a few seconds without surround.
  const bool autoBypass = !mic && p.automatic && !p.upmix && p.test < 0 &&
                          p.surround && (p.format == 8 || p.format == 6);
  float autoTarget = 1;
  if (autoBypass) {
    double front = 0, around = 0;
    for (const auto &frame : in) {
      front += double(frame[0]) * frame[0] + double(frame[1]) * frame[1];
      for (int k = 2; k < 8; ++k)
        around += double(frame[k]) * frame[k];
    }
    const double relative = std::pow(10.0, autoRelativeDb / 10);
    const double floorPower = block * std::pow(10.0, autoFloorDb / 10);
    if (around > floorPower && around > front * relative)
      autoHold = int(autoHoldSeconds * rate);
    else
      autoHold = std::max(0, autoHold - block);
    autoTarget = autoHold > 0 ? 1.f : 0.f;
    if (autoTarget > 0 && autoMix == 0)
      conv.reset(); // start the spatial path from a clean state
    autoActive = autoTarget > 0;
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
        // Broadband noise is far easier to localise than a sine tone.
        s[p.test] = 1.2f * ramp * noise.next();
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
  bool blended = false;
  if (spatial && autoBypass && autoTarget == 0 && autoMix == 0)
    spatial = false; // stereo source: leave it untouched
  if (spatial)
    conv.run(source.data(), out.data());
  else
    std::copy(direct.begin(), direct.end(), out.begin());
  if (spatial && autoBypass) {
    // Crossfade between the plain mix and the spatial render. The match gain
    // is applied here so both sides of the fade have the same loudness.
    const float wetGain = p.match ? correction : 1.f;
    const float step =
        autoTarget > autoMix ? 1.f / (autoAttack * rate) : 1.f / (autoRelease * rate);
    for (int i = 0; i < block; ++i) {
      autoMix = autoTarget > autoMix ? std::min(autoTarget, autoMix + step)
                                     : std::max(autoTarget, autoMix - step);
      for (int e = 0; e < 2; ++e)
        out[i][e] = autoMix * wetGain * out[i][e] + (1 - autoMix) * direct[i][e];
    }
    blended = true;
  }
  for (int i = 0; i < block; ++i) {
    auto &pair = out[i];
    for (int e = 0; e < 2; ++e) {
      for (auto &filter : bands[e])
        pair[e] = filter.step(pair[e]);
      if (!std::isfinite(pair[e]))
        pair[e] = 0;
    }
    float gain = p.gain[8];
    if (spatial && p.match && !blended)
      gain *= correction;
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
int Processor::detected() const noexcept {
  if (mic || !params.automatic)
    return 0;
  if (params.upmix)
    return params.format;
  return autoActive || autoMix > 0 ? params.format : 2;
}
float PinkNoise::next() noexcept {
  state ^= state << 13;
  state ^= state >> 17;
  state ^= state << 5;
  const float white = float(int32_t(state)) / 2147483648.f;
  b[0] = .99886f * b[0] + white * .0555179f;
  b[1] = .99332f * b[1] + white * .0750759f;
  b[2] = .96900f * b[2] + white * .1538520f;
  b[3] = .86650f * b[3] + white * .3104856f;
  b[4] = .55000f * b[4] + white * .5329522f;
  b[5] = -.7616f * b[5] - white * .0168980f;
  const float pink =
      b[0] + b[1] + b[2] + b[3] + b[4] + b[5] + b[6] + white * .5362f;
  b[6] = white * .115926f;
  // First-order high-pass at about 40 Hz removes the DC and sub-bass drift.
  constexpr float r = .9948f;
  const float out = pink - last + r * hp;
  last = pink;
  hp = out;
  return out * .068f;
}
std::vector<Frame> channel_test(float burstSeconds) {
  const int burst = int(burstSeconds * rate), gap = rate * 3 / 10,
            ramp = rate / 100;
  std::vector<Frame> frames;
  frames.reserve(std::size_t(8 * (burst + gap)));
  PinkNoise noise;
  Biquad low; // the LFE burst is low-passed noise
  {
    const float w = 2 * pi * 90.f / rate, alpha = std::sin(w) / std::sqrt(2.f),
                norm = 1 / (1 + alpha);
    low.a = low.c = (1 - std::cos(w)) * norm * .5f;
    low.b = 2 * low.a;
    low.d = -2 * std::cos(w) * norm;
    low.e = (1 - alpha) * norm;
  }
  for (int slot : channel_test_order) {
    for (int i = 0; i < burst + gap; ++i) {
      Frame f{};
      if (i < burst) {
        const float edge = std::min({1.f, float(i) / ramp, float(burst - i) / ramp});
        const float shaped = .5f - .5f * std::cos(pi * edge);
        float x = noise.next();
        if (slot == 3)
          x = 3.f * low.step(x);
        f[slot] = 1.2f * shaped * x;
      }
      frames.push_back(f);
    }
  }
  return frames;
}
} // namespace v71
