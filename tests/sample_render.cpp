#include "test_sample.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <windows.h>

int main(int argc, char **argv) {
  if (argc != 4 && argc != 5) {
    std::cerr << "Usage: v71_sample_render local-test.ogg local-profile.wav "
                 "output-prefix\n";
    return 1;
  }
  if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)))
    return 6;
  const auto frames = argc == 5 ? desktop::makeChannelTest(argv[1])
                                : desktop::loadTestSample(argv[1]);
  CoUninitialize();
  if (frames.empty())
    return 2;
  std::ifstream wav(argv[2], std::ios::binary);
  const std::vector<unsigned char> bytes(std::istreambuf_iterator<char>(wav),
                                         {});
  if (bytes.empty())
    return 3;
  const auto filters = v71::read_hrir(bytes);
  std::cout << "Decoded " << frames.size() << " frames at 48 kHz\n";
  for (int format : {8, 6, 2}) {
    v71::Processor processor(filters);
    v71::Controls controls;
    controls.format = format;
    processor.set(controls);
    const auto prefix = std::string(argv[3]) + "-" + std::to_string(format);
    std::ofstream audio(prefix + ".f32", std::ios::binary);
    std::ofstream meters(prefix + "-meters.f32", std::ios::binary);
    for (size_t offset = 0; offset < frames.size(); offset += v71::block) {
      std::array<v71::Frame, v71::block> in{};
      std::array<v71::Stereo, v71::block> out{};
      const auto count = std::min(size_t(v71::block), frames.size() - offset);
      std::copy_n(frames.begin() + offset, count, in.begin());
      processor.process(in, out);
      for (auto frame : out)
        for (float x : frame)
          if (!std::isfinite(x))
            return 4;
      audio.write(reinterpret_cast<const char *>(out.data()),
                  count * sizeof(v71::Stereo));
      meters.write(reinterpret_cast<const char *>(processor.levels().data()),
                   sizeof(v71::Frame));
    }
    if (!audio || !meters)
      return 5;
  }
}
