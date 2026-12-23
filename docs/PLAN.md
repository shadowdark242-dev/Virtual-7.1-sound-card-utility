# Plan

Status: Windows 0.1.5 preview. Stages 1–5 and 7 have initial implementations. Stage 6 is pending. Last updated 2026-12-20.

## Implementation notes

- Prefer loopback on the 8-channel CABLE Input endpoint when CABLE Output exposes only stereo. Shared WASAPI converts to and from 48 kHz float. Routing is explicit. The user keeps control of system defaults.
- The DSP uses a two-stage partitioned convolver (128-frame head for the first 1024 samples, 1024-frame tail for longer profiles, about 4.5 times cheaper on 65536-sample profiles), an in-tree FFT, a PCM/float WAV reader and Kaiser-windowed sinc 44.1 to 48 kHz HRIR conversion. Symmetric 7-channel files use mirrored ear pairs. Separate 14-channel files use both banks. The built-in profile is synthetic.
- Profile changes prepare a new convolver outside the audio callback and crossfade for 512 frames. The mixer uses gain and stereo panning approximations for speaker movement. The level matcher is a static gain per profile, computed once at load from the profile's response at four points per octave between 100 Hz and 10 kHz against the plain downmix weights. It does not ride the signal, so it cannot pump. It is still an approximation to perceptual loudness. The limiter is sample-peak based.
- The mic path has independent EQ, gain, mono routing, adaptive level-based noise attenuation, transient suppression, gate and compression. Chat routing requires an available virtual output. The app does not include a microphone driver.
- Automatic 7.1 format configuration is opt-in and uses the undocumented Windows IPolicyConfig ABI. If unavailable, Windows Sound provides manual configuration. VB-Cable setup is launched explicitly from Settings, checks the official package digest and publisher, and leaves elevation, reboot and driver removal to the user.
- Capture and render clocks are reconciled by a band-limited variable-ratio resampler (32-tap Kaiser sinc) driven by a PI controller. The controller learns the natural queue depth during the first two seconds, but never holds less than one device buffer plus one period and one block (about 35 ms), and raises the level by 5 ms (up to 25 ms) whenever the device runs dry. A field log of 0.1.4 showed clusters of dropouts about every 290 s when a start-up resync left only 12-24 ms queued; the ratio is limited to +/-2000 ppm. Hard resynchronisation only happens if the queue exceeds that level by 50 ms.
- Format Auto follows the content, not just the endpoint: while only the front pair carries signal the HRIR convolution is bypassed and the audio plays untouched. Energy in C, LFE, sides or backs above -50 dB relative to the front pair (and above -90 dBFS) fades the spatial render in over 0.2 s; it fades out over 0.6 s after 4 s without surround content. The status line shows "Auto 7.1", "Auto 5.1" or "Auto stereo · bypass". Upmix in Auto, and the manual 7.1/5.1 formats, always render spatially.
- The channel test plays band-limited pink-noise bursts (0.9 s, about -18 dBFS) clockwise from front left, then low-passed noise on the LFE. Single-speaker tests also use noise. Speech synthesis is no longer used.
- The window and the first log line show the version and the short commit of the build. Discontinuities in the first 2 s after a stream starts are logged as INFO startup events, not warnings.
- Input channels are placed by the endpoint channel mask, so 5.1 with back or side speakers and other layouts land in the right slots.
- Known limits include no per-application exclusions, no automatic reconnect after device removal and no guarantee that pre-existing APO processing can be bypassed. Device changes may restart streams. Stereo upmix on an eight-channel endpoint uses channel activity detection. Force Stereo when needed.

## Dependency record

- [nlohmann/json 3.11.3](https://github.com/nlohmann/json/tree/v3.11.3), MIT. Header-only settings and message parsing.
- [stb_vorbis 1.25](https://github.com/nothings/stb/blob/033efa1bcb750136ac98e997d53833b758e0089b/stb_vorbis.c), MIT option. Decodes a local HeSuVi test recording for the offline `v71_sample_render` tool. The installer includes the decoder license and no recordings.
- [WebView2 SDK 1.0.2903.40](https://www.nuget.org/packages/Microsoft.Web.WebView2/1.0.2903.40), BSD-3-Clause SDK license. SDK notices and loader accompany the build. The separately installed Microsoft Edge WebView2 Runtime is a Windows prerequisite.
- [LLVM-MinGW](https://github.com/mstorsjo/llvm-mingw), LLVM runtime under Apache-2.0 with LLVM exceptions. The build packages the toolchain license. CMake and Ninja are build tools. Windows provides WASAPI, COM, PowerShell and the .NET Framework installer runtime.
- [VB-Cable](https://vb-audio.com/Cable/) is external donationware subject to vendor licensing. HeSuVi profiles are loaded locally and remain subject to their individual licenses. Neither is redistributed.

## Reference setup (maintainer)

- Audio interface: PreSonus Studio 24c (stereo-only in Windows, no onboard effects).
- Working reference chain: VB-Cable (CABLE Input set to 7.1) -> Equalizer APO + HeSuVi -> `nnyj/virtual-surround-sound` forwarding APO -> Studio 24c.
- Windows 10.

## Findings so far

1. A stereo-only interface cannot receive 7.1 from games directly, so a virtual 8-channel device is required. Writing our own signed kernel driver is out of scope.
2. HeSuVi already provides the signal processing (HRIR convolution, EQ, profiles). The missing piece for a good user experience is routing, packaging and level handling in one tool.
3. The reference chain was verified with a 7.1 test file (see `MEASUREMENTS.md`): it reproduces interaural time differences and a softer interaural level difference compared with a plain downmix, and adds high-frequency cues.
4. With the chain on, the output is about 20 dB louder than a direct downmix. The app must compensate.
5. Whether a particular game sends real multichannel audio is separate from whether the chain works. Stereo-only games only get the stereo upmix mode.

## Decisions

- Language: **C++20**, CMake.
- `core/`: portable audio core, no Windows dependencies, built and tested on Linux. It can later run on an embedded device.
- `win/`: WASAPI I/O, tray UI, installer.
- External runtime dependency: VB-Cable (not bundled; installer downloads it from the official site). Equalizer APO and HeSuVi are **not** required by the final app; their profile files are only read if present.
- Licence: GPL-3.0.

Alternatives considered and not chosen for now:

- Own virtual-audio driver (needs driver signing; high effort).
- Own APO on the physical device without a virtual cable (stereo input only, weaker spatial effect). May be added later as a fallback mode.

## Stages

1. **I/O prototype.** Receive 8 channels from VB-Cable's `CABLE Input` (WASAPI), play to a chosen device (WASAPI shared mode). Measure latency and CPU. Target: no glitches, roughly 10-20 ms added latency.
2. **Convolution.** 8 channels -> 2 using HeSuVi-format HRIR (14-channel WAV, 44.1/48 kHz), partitioned FFT convolution. Offline tests against the reference recordings.
3. **Settings.** Profile selection, master and per-channel levels, virtual speaker positions, headphone equalizer, clipping protection.
4. **UI.** Tray icon: on/off, profile list, output device, hotkeys, persistent settings.
5. **Installer.** Checks for and downloads VB-Cable, sets `CABLE Input` to 8 channels / 24 bit / 48 kHz, selects the output device, autostart, uninstall. Handle the reboot VB-Cable may require.
6. **Verification.** Channel test, comparison with the reference chain on the 7.1 test file (numbers in `MEASUREMENTS.md`), tests in a few games. Optional: a second reviewer listens to A/B recordings (a model with native audio understanding or a human) as a hint, not a verdict.
7. **Microphone (optional).** Mono-to-both-channels for interfaces with independent mono inputs, noise suppression.

### Profile handling

- Read HeSuVi-format WAV profiles directly from a local HeSuVi installation; allow user-supplied files.
- Searchable list, favourites, fast A/B switch (hotkey).
- Automatic loudness matching between profiles.
- Resample profiles to the device rate.
- Never ship commercial-algorithm profiles with the app.

### "Everything through the effect" mode

Some USB headset sound cards apply a virtual 7.1 effect to all audio, including system sounds, by upmixing stereo and adding a tuned EQ. Provide the same as a mode: stereo upmix + HRIR + EQ, one-key toggle, per-application exclusions.

### Level compensation

Measure the loudness difference between the effect on and off and compensate with gain plus a limiter, so toggling does not change perceived loudness.

## Deferred ideas

- Hardware version ("one button, any device", e.g. consoles): run the portable core on a small single-board computer with a USB audio interface and an open convolution engine such as CamillaDSP. Console USB audio compatibility is not guaranteed.
- Windows spatial-sound platform integration, if the target device exposes it.

## Open questions

- Single-user tool or public release (affects profile licensing and the installer)?
- A Windows CI build.
- The 1024-frame tail stage runs once every eight blocks. With very long profiles this is a short CPU burst that the capture and device buffers have to absorb; spreading the tail work across blocks is a possible follow-up.
- Cross-review process details: see `REVIEW.md`.
