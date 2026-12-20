# win/

## Build on Windows x64

Put the LLVM-MinGW UCRT x64 toolchain, CMake and Ninja on PATH. The tested versions were LLVM-MinGW 20261215, CMake 3.30.2 and Ninja 1.12.1. The package builder uses the .NET Framework 4.x compiler installed with Windows. From the repository root in PowerShell run

```powershell
.\win\build.ps1
```

This downloads the pinned JSON header and WebView2 SDK under build/sdk, compiles with C++20, runs CTest, builds both packages under out/ and compares the installer payload to the staging directory. No installation takes place. The UI source is shared with docs/prototype/index.html. CMake embeds it with bridge.js. Launch Virtual71.exe --smoke to verify WebView2 initialization without opening an audio device.

## Checks

```powershell
cmake -S . -B build/san -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DV71_SANITIZE=ON -DV71_APP=OFF
cmake --build build/san
ctest --test-dir build/san --output-on-failure
build/app/win/v71_probe.exe
```

Run the same CMake commands on Linux with an installed C++20 compiler for portable tests. The probe lists active endpoints. Its optional --muted mode runs a short, silent CABLE Input loopback to Studio 24c when both exist. Add a local WAV profile path to alternate profiles twelve times. A final --stress-log argument generates synthetic events under probe-data in the current directory.

The offline v71_render test tool accepts a raw 48 kHz interleaved float32 Windows 7.1 stream, a local HRIR WAV, and two raw stereo float32 output paths (direct and processed). Input order is FL FR FC LFE BL BR SL SR. Ensure the source has been decoded with the corresponding speaker mapping.

Run `v71_sample_render.exe test_surround.ogg profile.wav output-prefix` to decode the local Vorbis file and render 7.1, 5.1 and stereo into separate raw float32 audio and per-block meter files. Append `--voice` to render the generated spoken test. The optional `v71_probe.exe --verify-test test_surround.ogg profile.wav` changes format during a muted hardware test.

## Diagnostics

With Node.js, Playwright and Chrome installed, run `node tests/ui.cjs` to check route selection, migration from a saved stereo cable endpoint and individual input/output meter mappings.

Audio workers publish counters and HRESULTs via atomics. The UI groups repeated dropout reports over five seconds. A bounded 256-message queue feeds a below-normal-priority writer. It sleeps when idle and batches messages over 200 ms. Overload drops diagnostics and reports the count with the next event. Two rotating files are capped at 2 MiB each. The diagnostic switch persists across launches.

Nothing in `core/` may depend on this directory.
