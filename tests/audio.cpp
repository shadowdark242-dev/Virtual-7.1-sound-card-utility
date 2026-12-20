#include "v71/audio.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace v71;
void check(bool ok) {
  if (!ok)
    throw std::runtime_error("Audio assertion failed");
}
void near(float a, float b) { check(std::abs(a - b) < .0001f); }
int main(int argc, char **argv) {
  if (argc > 1) {
    int ok = 0, bad = 0;
    for (auto &f : std::filesystem::recursive_directory_iterator(argv[1])) {
      if (f.path().extension() != ".wav")
        continue;
      std::ifstream file(f.path(), std::ios::binary);
      std::vector<unsigned char> bytes(std::istreambuf_iterator<char>(file),
                                       {});
      try {
        read_hrir(bytes);
        ++ok;
      } catch (...) {
        ++bad;
      }
    }
    std::cout << ok << " accepted, " << bad << " rejected\n";
    return !ok;
  }
  for (int channels : {7, 14}) {
    std::vector<unsigned char> w(44 + 2 * channels);
    auto put = [&](int i, int n) {
      w[i] = n & 255;
      w[i + 1] = n >> 8;
    };
    std::copy_n("RIFF", 4, w.begin());
    put(4, w.size() - 8);
    std::copy_n("WAVEfmt ", 8, w.begin() + 8);
    put(16, 16);
    put(20, 1);
    put(22, channels);
    put(24, 44100);
    put(32, channels * 2);
    put(34, 16);
    std::copy_n("data", 4, w.begin() + 36);
    put(40, channels * 2);
    for (int i = 0; i < channels; ++i)
      put(44 + i * 2, (i + 1) * 1024);
    auto f = read_hrir(w);
    check(f[0][0].size() == 2);
    constexpr int left[] = {1, 9, 7, 7, 5, 13, 3, 11};
    constexpr int right[] = {2, 8, 14, 14, 6, 12, 4, 10};
    for (int c = 0; c < 8; ++c) {
      Convolver channel(f);
      std::array<Frame, block> pulse{};
      std::array<Stereo, block> rendered{};
      pulse[0][c] = 1;
      channel.run(pulse.data(), rendered.data());
      near(rendered[0][0], ((left[c] - 1) % channels + 1) / 32.f);
      near(rendered[0][1], ((right[c] - 1) % channels + 1) / 32.f);
    }
    w.pop_back();
    try {
      read_hrir(w);
      return 1;
    } catch (const std::runtime_error &) {
    }
  }
  std::array<Frame, block> input{};
  std::array<Stereo, block> out{};
  Filters f;
  f[4][1].resize(300);
  f[4][1][290] = .25f;
  f[4][1][2] = .5f;
  Convolver fft(f);
  input.back()[4] = 1;
  for (int k = 0; k < 6; ++k) {
    fft.run(input.data(), out.data());
    input = {};
    for (int i = 0; i < block; ++i) {
      near(out[i][0], 0);
      int t = k * block + i - (block - 1);
      near(out[i][1], t == 2 ? .5f : t == 290 ? .25f : 0);
    }
  }
  Processor playback(studio()), mic({}, true);
  Controls p;
  p.surround = false;
  playback.set(p);
  input[0][0] = .4f;
  input[0][1] = -.2f;
  playback.process(input, out);
  near(out[0][0], .4f);
  near(out[0][1], -.2f);
  p.gain[8] = 10;
  playback.set(p);
  playback.process(input, out);
  near(out[0][0], .98f);
  p = {};
  p.routing = 2;
  mic.set(p);
  for (auto &v : input)
    v[0] = .2f;
  for (int i = 0; i < 10; ++i)
    mic.process(input, out);
  near(out.back()[1], .2f);
  near(out.back()[0], .2f);
  p.threshold = -24;
  p.ratio = 4;
  mic.set(p);
  mic.process(input, out);
  check(out.back()[0] < .1f);
  p = {};
  p.eq[5] = 6;
  playback.set(p);
  playback.process(input, out);
  for (auto v : out)
    for (float x : v)
      check(std::isfinite(x) && std::abs(x) <= 1);
  Biquad eq;
  eq.tune(1000, 6);
  float peak = 0;
  for (int i = 0; i < 4800; ++i)
    peak = std::max(peak, eq.step(std::sin(i * .130899694f)));
  check(peak > 1.9f && peak < 2.1f);
  Processor routes(studio());
  p = {};
  p.surround = false;
  p.upmix = true;
  p.format = 8;
  routes.set(p);
  input = {};
  input[0][0] = .2f;
  input[0][1] = -.2f;
  routes.process(input, out);
  check(out[0][0] > .2f && out[0][1] < -.2f);
  input[0][2] = .1f;
  routes.process(input, out);
  near(out[0][0], .2707f);
  p.test = 1;
  routes.set(p);
  routes.process(input, out);
  near(out.back()[0], 0);
  check(std::abs(out.back()[1]) > .001f);
  input = {};
  p = {};
  p.gate = -20;
  p.suppression = 1;
  p.transient = 1;
  Processor quiet({}, true);
  quiet.set(p);
  for (auto &frame : input)
    frame[0] = frame[1] = .001f;
  quiet.process(input, out);
  near(out.back()[0], 0);
  p = {};
  p.routing = 3;
  quiet.set(p);
  for (auto &frame : input)
    frame[1] = .3f;
  for (int i = 0; i < 10; ++i)
    quiet.process(input, out);
  near(out.back()[0], .3f);
  near(out.back()[1], .3f);
  Filters boosted;
  boosted[0][0] = {10};
  boosted[1][1] = {10};
  Processor matcher(boosted);
  for (auto &frame : input)
    frame[0] = frame[1] = .05f;
  for (int i = 0; i < 900; ++i)
    matcher.process(input, out);
  check(std::abs(out.back()[0] - .05f) < .001f);
  for (int channel = 0; channel < 8; ++channel) {
    for (int format : {2, 6, 8}) {
      Processor layout(studio());
      Controls settings;
      settings.format = format;
      settings.match = false;
      layout.set(settings);
      input = {};
      for (auto &frame : input)
        frame[channel] = .1f;
      for (int i = 0; i < 16; ++i)
        layout.process(input, out);
      const auto levels = layout.levels();
      check(levels[0] + levels[1] + levels[2] + levels[3] + levels[4] +
                levels[5] + levels[6] + levels[7] >
            .04f);
      if (format == 2) {
        for (int c = 2; c < 8; ++c)
          near(levels[c], 0);
        near(out.back()[0], levels[0]);
        near(out.back()[1], levels[1]);
      }
      if (format == 6) {
        near(levels[4], 0);
        near(levels[5], 0);
        if (channel == 4 || channel == 5)
          near(levels[channel + 2], .070710678f);
      }
      if (format == 8 && channel != 3)
        near(levels[channel], .1f);
    }
  }
}
