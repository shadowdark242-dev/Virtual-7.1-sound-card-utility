#include "v71/audio.hpp"
#include <array>
#include <cmath>
#include <fstream>
#include <iostream>

int main(int argc, char **argv) {
  if (argc != 5) {
    std::cerr << "Usage: v71_render input-8ch.f32 profile.wav direct.f32 "
                 "spatial.f32\n";
    return 1;
  }
  std::ifstream input(argv[1], std::ios::binary),
      file(argv[2], std::ios::binary);
  if (!input || !file)
    return 2;
  std::vector<unsigned char> bytes(std::istreambuf_iterator<char>(file), {});
  v71::Processor spatial(v71::read_hrir(bytes)), direct({});
  v71::Controls config;
  config.surround = false;
  direct.set(config);
  std::ofstream dry(argv[3], std::ios::binary), wet(argv[4], std::ios::binary);
  std::array<v71::Frame, v71::block> frames{};
  std::array<v71::Stereo, v71::block> buffer{};
  while (input) {
    frames = {};
    input.read(reinterpret_cast<char *>(frames.data()), sizeof frames);
    auto count = input.gcount();
    if (count % sizeof(v71::Frame))
      return 3;
    direct.process(frames, buffer);
    dry.write(reinterpret_cast<const char *>(buffer.data()), count / 4);
    spatial.process(frames, buffer);
    for (auto &pair : buffer)
      for (float x : pair)
        if (!std::isfinite(x))
          return 4;
    wet.write(reinterpret_cast<const char *>(buffer.data()), count / 4);
  }
  return dry && wet ? 0 : 5;
}
