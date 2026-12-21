// Tests for the Auto format detector and the noise channel test.
#include "v71/audio.hpp"
#include <cmath>
#include <cstdio>
#include <algorithm>
#include <numbers>
#include <stdexcept>
#include <vector>
using namespace v71;

static void check(bool ok, const char *what) {
  if (!ok)
    throw std::runtime_error(what);
}

namespace {
struct Rig {
  Processor proc{studio()};
  std::array<Frame, block> in{};
  std::array<Stereo, block> out{};
  explicit Rig(bool upmix = false) {
    Controls c;
    c.format = 8;
    c.automatic = true;
    c.upmix = upmix;
    proc.set(c);
  }
  // Runs `seconds` of a 1 kHz tone on the front pair plus `surround` on SL.
  void run(double seconds, float surround, float front = .2f) {
    for (long b = 0; b < std::lround(seconds * rate / block); ++b) {
      for (int i = 0; i < block; ++i) {
        float x = std::sin(2 * std::numbers::pi_v<float> * 1000 * float(t++) / rate);
        in[i] = {};
        in[i][0] = front * x;
        in[i][1] = -front * x;
        in[i][6] = surround * x;
      }
      proc.process(in, out);
    }
  }
  long t = 0;
};
} // namespace

static void stereo_bypasses_convolution() {
  Rig rig;
  rig.run(.5, 0);
  check(rig.proc.detected() == 2, "stereo source not detected as stereo");
  double err = 0;
  for (int i = 0; i < block; ++i)
    err = std::max({err, double(std::abs(rig.out[i][0] - rig.in[i][0])),
                    double(std::abs(rig.out[i][1] - rig.in[i][1]))});
  std::printf("auto stereo bypass error %.2e\n", err);
  check(err < 1e-6, "stereo was processed in Auto");
}

static void quiet_residue_stays_stereo() {
  Rig rig;
  rig.run(1, .2f * .001f); // -60 dB relative to the front pair
  check(rig.proc.detected() == 2, "-60 dB residue switched Auto to surround");
}

static void surround_switches_fast_and_releases_slowly() {
  Rig rig;
  rig.run(.5, 0);
  rig.run(.05, .1f);
  check(rig.proc.detected() == 8, "surround not detected within 50 ms");
  rig.run(1, .1f);
  double diff = 0;
  for (int i = 0; i < block; ++i)
    diff = std::max(diff, double(std::abs(rig.out[i][0] - rig.in[i][0])));
  check(diff > 1e-3, "surround content was not rendered spatially");
  rig.run(3, 0); // still inside the hold time
  check(rig.proc.detected() == 8, "Auto released during the hold time");
  rig.run(2, 0); // hold (4 s) plus release (0.6 s) have passed
  check(rig.proc.detected() == 2, "Auto did not return to stereo");
  double err = 0;
  for (int i = 0; i < block; ++i)
    err = std::max(err, double(std::abs(rig.out[i][0] - rig.in[i][0])));
  check(err < 1e-6, "output not bypassed after release");
}

static void fade_has_no_jumps() {
  Rig rig;
  rig.run(.5, 0);
  // Track the largest sample-to-sample step through switch-on and release.
  float last = rig.out.back()[0], worst = 0;
  for (int b = 0; b < int(6 * rate / block); ++b) {
    float s = b < int(.3 * rate / block) ? .1f : 0.f;
    rig.run(double(block) / rate, s);
    for (auto &o : rig.out) {
      worst = std::max(worst, std::abs(o[0] - last));
      last = o[0];
    }
  }
  std::printf("auto largest step through the fades %.3f\n", worst);
  // A 1 kHz tone at 0.2 changes by up to 0.026 per sample on its own.
  check(worst < .06f, "audible jump while switching Auto");
}

static void explicit_upmix_still_upmixes() {
  Rig rig(true);
  rig.run(1.5, 0);
  check(rig.proc.detected() == 8, "upmix in Auto should stay spatial");
}

static void manual_formats_are_untouched() {
  Processor proc(studio());
  Controls c;
  c.format = 8; // manual 7.1, automatic stays false
  proc.set(c);
  std::array<Frame, block> in{};
  std::array<Stereo, block> out{};
  for (auto &f : in)
    f[0] = f[1] = .1f;
  for (int b = 0; b < 20; ++b)
    proc.process(in, out);
  check(proc.detected() == 0, "manual format reports Auto state");
  check(std::abs(out.back()[0] - .1f) > 1e-3, "manual 7.1 should render stereo spatially");
}

static void channel_test_plays_one_speaker_at_a_time() {
  auto frames = channel_test();
  const std::size_t burst = std::size_t(.9 * rate), slot = burst + rate * 3 / 10;
  check(frames.size() == 8 * slot, "channel test length");
  for (int k = 0; k < 8; ++k) {
    std::array<double, 8> energy{};
    for (std::size_t i = k * slot; i < k * slot + burst; ++i)
      for (int c = 0; c < 8; ++c)
        energy[c] += double(frames[i][c]) * frames[i][c];
    const int expected = channel_test_order[k];
    for (int c = 0; c < 8; ++c)
      check(c == expected ? energy[c] > 0 : energy[c] == 0,
            "burst leaked into another channel");
    const double rms = std::sqrt(energy[expected] / double(burst));
    check(rms > .08 && rms < .2, "burst level outside -22..-14 dBFS");
    for (std::size_t i = k * slot + burst; i < (k + 1) * slot; ++i)
      for (float x : frames[i])
        check(x == 0, "gap is not silent");
  }
  float peak = 0;
  for (auto &f : frames)
    for (float x : f)
      peak = std::max(peak, std::abs(x));
  check(peak < .8f, "channel test clips");
}

static void single_channel_test_uses_noise() {
  Processor proc(Filters{});
  Controls c;
  c.surround = false;
  c.format = 8;
  c.test = 6;
  c.limit = false;
  proc.set(c);
  std::array<Frame, block> in{};
  std::array<Stereo, block> out{};
  int signChanges = 0;
  float prev = 0;
  for (int b = 0; b < 20; ++b) {
    proc.process(in, out);
    for (auto &o : out) {
      if ((o[0] > 0) != (prev > 0))
        ++signChanges;
      prev = o[0];
    }
  }
  check(proc.levels()[6] > .05f, "speaker test is silent");
  // Noise crosses zero far more often than the old 440 Hz tone.
  std::printf("speaker test zero crossings %d (440 Hz tone: about 47)\n", signChanges);
  check(signChanges > 200, "speaker test is not broadband");
}

int main() {
  try {
    stereo_bypasses_convolution();
    quiet_residue_stays_stereo();
    surround_switches_fast_and_releases_slowly();
    fade_has_no_jumps();
    explicit_upmix_still_upmixes();
    manual_formats_are_untouched();
    channel_test_plays_one_speaker_at_a_time();
    single_channel_test_uses_noise();
  } catch (const std::exception &e) {
    std::fprintf(stderr, "FAILED: %s\n", e.what());
    return 1;
  }
  std::puts("auto format tests passed");
  return 0;
}
