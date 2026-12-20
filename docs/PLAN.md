# Plan

Status: planning. Last updated 2026-12-20.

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
- Which FFT, WAV and resampler libraries (licence check required)?
- Windows build: MSVC on the maintainer's PC or CI.
- Cross-review process details: see `REVIEW.md`.
