// Tests for the two-stage convolver, channel-mask mapping, static loudness
// matching and clock-drift compensation.
#include "v71/audio.hpp"
#include "v71/resample.hpp"
#include <cmath>
#include <cstdio>
#include <numbers>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>
using namespace v71;

static void check(bool ok, const char *what) {
  if (!ok)
    throw std::runtime_error(what);
}

// Two-stage output must equal a direct convolution, including the hand-over
// between the 128-sample head and the 1024-sample tail.
static void long_profile_matches_direct_convolution() {
  std::mt19937 rng(7);
  std::normal_distribution<float> noise(0, 1);
  const std::size_t lengths[] = {300, 2048, 2049, 5000};
  for (std::size_t length : lengths) {
    Filters f;
    for (auto &channel : f)
      for (auto &ir : channel) {
        ir.resize(length);
        for (auto &x : ir)
          x = noise(rng) * .05f;
      }
    Convolver conv(f);
    const int blocks = 80;
    std::vector<Frame> in(blocks * block);
    for (auto &frame : in)
      for (auto &x : frame)
        x = noise(rng) * .1f;
    std::vector<Stereo> out(in.size());
    for (int b = 0; b < blocks; ++b)
      conv.run(&in[b * block], &out[b * block]);
    double worst = 0, peak = 0;
    for (std::size_t t = 0; t < in.size(); t += 7) {
      for (int e = 0; e < 2; ++e) {
        double ref = 0;
        for (int c = 0; c < 8; ++c)
          for (std::size_t k = 0; k < length && k <= t; ++k)
            ref += double(in[t - k][c]) * f[c][e][k];
        worst = std::max(worst, std::abs(ref - out[t][e]));
        peak = std::max(peak, std::abs(ref));
      }
    }
    std::printf("convolver L=%zu: max error %.2e of peak %.2f\n", length, worst,
                peak);
    check(worst < 1e-4 * peak, "two-stage convolution differs from direct");
    conv.reset();
    std::vector<Stereo> again(block);
    std::vector<Frame> silence(block);
    conv.run(silence.data(), again.data());
    check(again[0][0] == 0 && again[0][1] == 0, "reset left state behind");
  }
}

static void masks_map_to_frame_slots() {
  auto side51 = channel_map(0x60f, 6);
  check(side51[4] == 6 && side51[5] == 7, "5.1 side mapping");
  auto back51 = channel_map(0x3f, 6);
  check(back51[4] == 4 && back51[5] == 5, "5.1 back mapping");
  auto full71 = channel_map(0x63f, 8);
  for (int c = 0; c < 8; ++c)
    check(full71[c] == c, "7.1 identity mapping");
  auto wide71 = channel_map(0xff, 8);
  check(wide71[6] == 6 && wide71[7] == 7, "7.1 wide centre pair");
  auto none = channel_map(0, 6);
  check(none[4] == 6 && none[5] == 7, "maskless 5.1 fallback");
  auto stereo = channel_map(3, 2);
  check(stereo[0] == 0 && stereo[1] == 1 && stereo[2] == -1, "stereo");
  auto quad = channel_map(0x33, 4);
  check(quad[2] == 4 && quad[3] == 5, "quad uses back slots");
}

static void loudness_match_is_static_and_sensible() {
  Filters unit;
  unit[0][0] = {1};
  unit[1][1] = {1};
  check(std::abs(match_gain(unit) - 1) < 1e-4f, "identity profile gain");
  Filters loud = unit;
  loud[0][0] = {10};
  loud[1][1] = {10};
  check(std::abs(match_gain(loud) - .1f) < 1e-4f, "+20 dB profile gain");
  check(match_gain(Filters{}) == 1, "empty profile gain");
  float studio_gain = match_gain(studio());
  check(studio_gain > .25f && studio_gain < 4, "built-in profile gain range");
  Processor p(loud);
  check(std::abs(p.matchGain() - .1f) < 1e-4f, "processor uses static gain");
}

// Simulates a capture clock running 150 ppm fast against the render clock,
// with 10 ms capture packets and a 10 ms render period.
static void drift_is_absorbed_without_drops() {
  for (double ppm : {150.0, -150.0, 0.0}) {
    Resampler fifo;
    DriftController control;
    const double inRate = rate * (1 + ppm * 1e-6);
    double produced = 0, inPhase = 0;
    std::vector<Stereo> chunk(block), out(4096);
    int drops = 0, starves = 0;
    double device = 0, maxDev = 0;
    bool started = false;
    const double period = .01;
    for (int tick = 0; tick < 30000; ++tick) { // 300 simulated seconds
      // Capture: deliver whole blocks as the input clock advances.
      inPhase += inRate * period;
      while (inPhase >= block) {
        for (auto &s : chunk) {
          float v = float(std::sin(2 * std::numbers::pi * 1000 * produced / rate));
          s = {v, v};
          produced += 1;
        }
        if (!fifo.push(chunk.data(), chunk.size()))
          ++drops;
        inPhase -= block;
      }
      // Render: the device plays one period. Running dry is a glitch.
      if (started && device < rate * period)
        ++starves;
      device = std::max(0.0, device - rate * period);
      if (!started && fifo.buffered() < rate / 100 + block)
        continue;
      started = true;
      double ratio = control.update(fifo.buffered() + device, period);
      auto want = std::size_t(2 * rate * period - device);
      auto n = std::min(want, fifo.available(ratio));
      device += double(fifo.pull(out.data(), n, ratio));
      if (control.locked() && tick > 12000)
        maxDev = std::max(maxDev, std::abs(fifo.buffered() + device -
                                           control.target()));
    }
    std::printf("drift %+.0f ppm: ratio %.6f, late queue error %.1f ms, "
                "drops %d, starved periods %d\n",
                ppm, control.ratio(), maxDev * 1000 / rate, drops, starves);
    check(drops == 0, "overflow while tracking drift");
    check(starves <= 1, "device ran dry while tracking drift");
    check(std::abs((control.ratio() - 1) - ppm * 1e-6) < 30e-6,
          "ratio did not converge to the clock difference");
    check(maxDev < rate * .006, "queue wandered more than 6 ms");
  }
}

static void resampler_is_transparent_at_unity() {
  Resampler fifo;
  std::vector<Stereo> in(4800), out(4800);
  for (std::size_t i = 0; i < in.size(); ++i) {
    float v = float(std::sin(2 * std::numbers::pi * 1000 * double(i) / rate));
    in[i] = {v, -v};
  }
  fifo.push(in.data(), in.size());
  auto n = fifo.available(1);
  check(n == in.size() - Resampler::taps / 2, "availability at unity");
  check(fifo.pull(out.data(), n, 1) == n, "pull count at unity");
  double err = 0;
  for (std::size_t i = 100; i < n; ++i)
    err = std::max(err, double(std::abs(out[i][0] - in[i][0])) +
                            std::abs(out[i][1] - in[i][1]));
  std::printf("resampler unity error at 1 kHz: %.2e\n", err);
  check(err < 2e-3, "unity resampling changes a 1 kHz tone");
  fifo.skip(1e9);
  check(fifo.buffered() == 0 && fifo.available(1) == 0, "skip to end");
}

// Two event-driven devices with 10 ms periods whose clocks differ by 34 ppm:
// the periods slide past each other about every 290 s. Wake-ups are jittered.
// Returns the number of times the output device ran dry in `seconds`.
static int sliding_periods(double minimum, bool adapt, double seconds) {
  constexpr int period = rate / 100, capacity = 1056;
  Resampler fifo;
  DriftController control(minimum);
  std::mt19937 rng(3);
  std::exponential_distribution<double> jitter(1 / .0006);
  std::vector<Stereo> chunk(block), out(capacity);
  double inClock = 0, outClock = .0003, inWake = 0, outWake = .0003, last = 0;
  int partial = 0, padding = 0, dry = 0;
  bool started = false;
  while (std::min(inWake, outWake) < seconds) {
    const bool capture = inWake <= outWake;
    const double now = capture ? inWake : outWake;
    if (capture) {
      for (partial += period; partial >= block; partial -= block)
        fifo.push(chunk.data(), block);
      inClock += .01 * (1 + 34e-6);
      inWake = std::max(now, inClock + std::min(jitter(rng), .008));
    } else {
      outClock += .01;
      outWake = std::max(now, outClock + std::min(jitter(rng), .008));
      if (started) {
        if (padding < period) {
          ++dry;
          if (adapt)
            control.starved();
          started = false;
        }
        padding = std::max(0, padding - period);
      }
    }
    if (!started && fifo.buffered() < period + block)
      continue;
    started = true;
    const double ratio = control.ratio();
    const auto n = std::min(fifo.available(ratio), std::size_t(capacity - padding));
    padding += int(fifo.pull(out.data(), n, ratio));
    control.update(fifo.buffered() + padding, now - last);
    last = now;
  }
  return dry;
}
static void queue_margin_survives_sliding_periods() {
  const double margin = 1056 + rate / 100 + block;
  const int before = sliding_periods(0, false, 600);
  const int adaptive = sliding_periods(0, true, 600);
  const int after = sliding_periods(margin, true, 600);
  std::printf("sliding periods, 10 min: dry %d learned level only, %d adaptive, "
              "%d with margin\n", before, adaptive, after);
  check(before > 10, "simulation no longer reproduces the field dropouts");
  check(adaptive < before / 2, "adapting the level does not help");
  check(after <= 3, "device still runs dry with the margin");
}

int main() {
  try {
    long_profile_matches_direct_convolution();
    masks_map_to_frame_slots();
    loudness_match_is_static_and_sensible();
    resampler_is_transparent_at_unity();
    drift_is_absorbed_without_drops();
    queue_margin_survives_sliding_periods();
  } catch (const std::exception &e) {
    std::fprintf(stderr, "FAILED: %s\n", e.what());
    return 1;
  }
  std::puts("review fix tests passed");
  return 0;
}
