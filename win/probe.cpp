#include "diagnostics.hpp"
#include "engine.hpp"
#include <iostream>
#include <windows.h>

int main(int argc, char **argv) {
  if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)))
    return 1;
  desktop::Route route;
  std::wcout << L"System output ID: " << desktop::defaultOutput() << L"\n";
  for (bool capture : {true, false}) {
    for (auto &ep : desktop::devices(capture)) {
      std::wstring name = ep.name;
      for (auto &c : name)
        if (c > 127)
          c = '?';
      std::wcout << (capture ? L"IN " : L"OUT ") << name << L" " << ep.channels
                 << L"ch " << ep.hz << L" Hz " << ep.bits << L" bits\n";
      if (!capture && name.find(L"CABLE Input") != name.npos)
        route.input = L"loop:" + ep.id;
      if (!capture && name.find(L"Studio 24c") != name.npos)
        route.output = ep.id;
    }
  }
  int result = 0;
  if (argc == 4 && std::string_view(argv[1]) == "--verify-test" &&
      !route.input.empty() && !route.output.empty()) {
    route.testSample = argv[2];
    route.profile = argv[3];
    desktop::Engine engine;
    v71::Controls controls;
    controls.gain[8] = 0;
    controls.test = 8;
    controls.format = 8;
    engine.update(route, controls);
    for (int i = 0; i < 100 && !engine.channels && !engine.error; ++i)
      Sleep(50);
    if (!engine.channels || !engine.sampleAvailable)
      result = 2;
    for (int format : {8, 6, 2}) {
      if (result)
        break;
      controls.format = format;
      engine.update(route, controls);
      Sleep(3000);
      std::wcout << L"Format " << format << L": test " << engine.testState
                 << L", channels " << engine.channels << L", error " << std::hex
                 << engine.error.load() << std::dec << L", dropout count "
                 << engine.drops << L"\n";
      if (engine.error || engine.testState != 1 || engine.peaks[8] ||
          engine.peaks[9])
        result = 3;
    }
    engine.stop();
  }
  if (argc > 1 && std::string_view(argv[1]) == "--muted" &&
      !route.input.empty() && !route.output.empty()) {
    desktop::Engine e;
    v71::Controls p;
    p.gain[8] = 0;
    e.update(route, p);
    Sleep(1200);
    if (argc >= 3) {
      desktop::Diagnostics logger;
      bool stress = argc == 4 && std::string_view(argv[3]) == "--stress-log";
      if (stress)
        logger.open(std::filesystem::current_path() / L"probe-data");
      for (int i = 0; i < 12; ++i) {
        route.profile =
            i % 2 ? std::filesystem::path{} : std::filesystem::path(argv[2]);
        e.update(route, p);
        for (int k = 0; k < 30; ++k) {
          if (stress)
            for (int j = 0; j < 8; ++j)
              logger.write("WARN synthetic test event");
          Sleep(10);
        }
      }
      if (logger.failed)
        return 2;
    }
    Sleep(1000);
    std::wcout << L"Muted route: " << e.channels.load() << L" channels, "
               << e.latency.load() << L" ms estimated, " << e.drops.load()
               << L" discontinuities, " << e.gaps.load() << L" capture gaps, "
               << e.overruns.load() << L" overruns, " << e.cpu.load() / 10.0
               << L"% DSP time, HRESULT " << std::hex << e.error.load()
               << L"\n";
    result = e.error || !e.channels || !e.latency;
  }
  CoUninitialize();
  return result;
}
