# Virtual 7.1 Sound Card Utility

A free, open-source Windows utility that turns **any stereo headphone output into a virtual 7.1 sound card**: games and apps send 7.1 (or plain stereo) audio in, and the utility renders it to headphones with HRTF/HRIR convolution, an equalizer and level compensation.

> **Windows x64 preview 0.1.5.** Tested by the maintainer on a PreSonus Studio 24c. Version 0.1.4 ran one 4-hour session without dropouts, but logged 331 short dropouts in another 7-hour session; 0.1.5 holds a larger queue to fix this and still needs a long session on hardware. The microphone path and some settings are not yet tested on hardware. Formal stage 6 acceptance is pending.

![Virtual 7.1 main window: HRIR profile, speaker layout and channel mixer while streaming](docs/images/main-window-0.1.4-v2.png)

## Download

Get `Virtual71-Setup.exe` or `Virtual71-portable.zip` from [Releases](https://github.com/shadowdark242-dev/Virtual-7.1-sound-card-utility/releases). Each release lists SHA-256 checksums. Builds of every push are also available as short-lived artifacts on the [Actions](https://github.com/shadowdark242-dev/Virtual-7.1-sound-card-utility/actions/workflows/windows.yml) page.

## What it does

- **Virtual 7.1 for headphones** on any stereo output (USB interface, onboard audio, DAC). Games send 7.1 or 5.1 to VB-Cable; the app convolves each speaker with an HRIR profile and plays the result on your device.
- **Auto format follows the content.** Plain stereo (videos, music, voice chat) passes through untouched. When a game sends real surround audio, the spatial render fades in; it fades out a few seconds after the surround content stops. The status line shows what Auto detected.
- **HeSuVi profiles** (7- and 14-channel WAV) from a local HeSuVi installation, A/B slots, loudness matching per profile, 10-band EQ, per-channel levels, draggable speaker positions, optional stereo upmix.
- **Stable long sessions:** clock-drift compensation between the virtual cable and the output device, and a two-stage convolver that keeps long profiles cheap.
- **Microphone path** with gain, EQ, noise attenuation, gate and compressor. Pick your microphone and where the processed voice goes; settings are remembered per microphone (for example desk mic and VR headset mic).

## Run

Install with `Virtual71-Setup.exe` or unzip the entire portable package and run `Virtual71.exe`. Requires Windows 10/11 x64 and the [WebView2 Runtime](https://developer.microsoft.com/microsoft-edge/webview2/). The per-user installer registers an uninstall entry and Start menu shortcut. Close the application before upgrading or uninstalling. Settings and third-party drivers are preserved.

1. In Settings, use **Download & install** if VB-Cable is missing. Confirm the vendor installer and restart Windows. Use **Refresh** to enumerate endpoints. **Set 7.1** targets only the standard CABLE Input endpoint after confirmation. If unavailable, choose 7.1 and 24-bit 48 kHz in Windows Sound.
2. Send the game to CABLE Input. Before testing, disable any existing HeSuVi processing and forwarding on that route to avoid processing or hearing the same audio twice. The app does not change the default Windows device.
3. The app selects the eight-channel **CABLE Input** for input and **System output** for playback by default. System output displays the current Windows playback device and follows its changes. You can select a specific physical output instead, which is remembered. If Windows uses the same cable as its default output, choose your headphones or speakers explicitly to avoid routing back into the input. Start with low volume. Turn on the engine and use **Test 7.1**. Leave Format on Auto unless overriding the content layout. Disabling Virtual surround keeps stereo forwarding active. Turning off the engine stops the route.
4. Search a local profile by name and press Enter. A and B remember independent choices. On first use the app selects sonic-.wav if found, otherwise the built-in synthetic profile. EQ starts flat and upmix is off. Ctrl+Alt+V toggles the engine and Ctrl+Alt+B changes slots. Minimize to tray, close to exit.
5. Microphone starts disabled every session. On the Microphone tab choose **Input** (your real microphone, for example the onboard mic or a VR headset mic) and **Output** (where the processed voice goes), then enable it with the engine on. To use the processed voice in Discord, OBS or a game, send it to a *separate* virtual cable and pick that cable's recording end as the microphone there; the panel shows which device to pick. The cable used by surround and the microphone's own device are marked as unavailable to prevent mixing and feedback. A physical output is for monitoring only. Output, routing and gain are remembered per microphone, so switching between, say, a desk mic and a VR mic restores its own settings. This utility does not register a new microphone driver.

Settings and diagnostic logs live in `%LOCALAPPDATA%\Virtual71`. Open **Settings → Open diagnostic logs** for the current and previous files. Diagnostic events include errors, stream changes and grouped dropout counts. No audio samples are recorded. Disable logging in Settings if desired.

**Show latency and DSP load** hides or displays the two performance readouts. The **Restart service** button restarts Windows Audio (Audiosrv) after administrator approval and refreshes the application audio devices. System audio is briefly interrupted.

Channel meters show the selected speaker layout before its channel faders, and Master shows the processed stereo output. Format 7.1 keeps the eight channels separate. 5.1 folds each rear channel into its respective side channel. Stereo folds all channels into left/right and uses direct stereo playback unless Upmix is enabled. The cable itself stays configured for eight channels.

**Auto** uses the cable's layout but looks at the content: while only the front pair carries signal, audio bypasses the HRIR convolution and plays exactly as it would without the app (status: *Auto stereo · bypass*). Signal in the center, LFE, side or rear channels above -50 dB relative to the front pair fades the spatial render in within 0.2 s (status: *Auto 7.1* or *Auto 5.1*); it fades out over 0.6 s after 4 s without surround content. Manual 7.1 and 5.1 always render spatially, including plain stereo, which then sounds like two virtual front speakers. **Upmix** spreads stereo across all virtual speakers on purpose; enable it only if you want that effect.

**Test 7.1** plays a short burst of pink noise on each speaker in turn, clockwise from front left (FL, FC, FR, SR, RR, RL, SL), then low-passed noise on the subwoofer. Clicking a speaker on the radar plays noise on that speaker only. Noise is much easier to localise than speech or a pure tone. The test respects the selected format, channel faders and Master.

The first log line shows the version and build commit, for example `v0.1.5 (1a2b3c4)`. Discontinuities during the first 2 s after a stream starts are logged as INFO startup events; later ones are warnings.

### Microphone in chat apps

The app plays the processed voice into a playback device; Discord, OBS or a game then records it from the matching recording device. That has to be a **second virtual cable**: CABLE Input already carries the game audio for surround, so sending the voice there would mix it with the game. The Microphone tab marks that cable as *used by surround* and shows which recording device to pick for the output you choose. Options for the second cable:

- **Steam Streaming Microphone** pair, installed with Steam: output *Speakers (Steam Streaming Microphone)*, record from *Microphone (Steam Streaming Microphone)*. Not usable while that same device is your input (for example a VR headset microphone streamed by Steam).
- **VB-CABLE A+B** from VB-Audio: donationware, the download link is provided through the VB-Audio shop.
- **Voicemeeter** virtual inputs.

### Tips

- To keep browsers and music players out of the virtual cable entirely, set their output to your headphones in Windows **Settings → System → Sound → App volume and device preferences**. Auto already bypasses stereo, but this also keeps them out of the shared mix with the game.
- Remove any older HeSuVi or forwarding setup on CABLE Input first, otherwise audio is processed or heard twice.

### Cable layout

When the standard CABLE Output is stereo, the app selects the eight-channel CABLE Input loopback instead, including for previously saved selections. Other stereo sources display a warning.

## Build

See [Windows build and checks](win/README.md). Portable DSP tests use CMake and C++20. For architecture, see [the plan](docs/PLAN.md).

## Why

A hardware-free virtual 7.1 setup already works today, but it is a chain of five separate tools:

```
game (7.1) -> VB-Cable (virtual 8-channel device)
           -> Equalizer APO + HeSuVi (HRIR convolution)
           -> a forwarding APO (nnyj/virtual-surround-sound)
           -> physical stereo device (e.g. a USB audio interface)
```

It sounds good (measured, see [`docs/MEASUREMENTS.md`](docs/MEASUREMENTS.md)) but takes a lot of manual setup, has no single UI, and the output level jumps by about 20 dB when the chain is switched on. This project replaces the processing and routing middle of that chain with **one application and an installer**; VB-Cable remains the only external piece.

## Goals

- [x] One app: receives 8 channels from a virtual device, convolves with HRIR profiles, outputs to the chosen physical device.
- [x] Reads 7-channel symmetric and 14-channel HeSuVi WAV profiles.
- [x] Fast A/B switching between profiles with automatic loudness matching.
- [x] Built-in equalizer, per-channel levels and virtual speaker positions.
- [x] Level compensation (static per-profile gain + limiter) so switching the effect on or off does not change the loudness.
- [x] Installer that fetches VB-Cable from the vendor and verifies it.
- [x] Auto format that leaves stereo untouched and renders real surround content.
- [ ] "Everything through the effect" mode as a one-click option: today it works by making CABLE Input the Windows default and enabling Upmix; per-application exclusions are missing.
- [ ] Long-session and listening acceptance on more hardware (stage 6).

## Non-goals

- No kernel driver of our own (a virtual 8-channel device from VB-Audio is the only external runtime dependency; it is **not** bundled).
- No console support in the software version (a separate hardware idea is noted in the plan).
- No redistribution of commercial-algorithm HRIR profiles.

## Layout

```
core/   portable C++20 audio core (convolution, profiles, upmix, EQ); no Windows dependencies
win/    Windows layer (WASAPI I/O, tray UI, installer)
tests/  unit tests for the core, offline tests against reference recordings
docs/   plan, measurements, review protocol
```

## Documentation

- [`docs/PLAN.md`](docs/PLAN.md): decisions, stages, open questions
- [`docs/MEASUREMENTS.md`](docs/MEASUREMENTS.md): reference measurements the app must reproduce
- [`docs/REVIEW.md`](docs/REVIEW.md): how contributions are written and cross-reviewed
- [`AGENTS.md`](AGENTS.md): conventions for AI assistants and contributors (language, build, constraints)

## License

GPL-3.0, see [`LICENSE`](LICENSE).

## AI tools used

This project is planned and written with the help of AI assistants. They are listed here for transparency; they are not repository contributors.

- Claude (Anthropic): planning, analysis of test recordings, initial repository scaffold, review fixes (drift compensation, two-stage convolver, loudness matching, Auto format, noise channel test), microphone routing panel, Windows CI and release workflow.
- Codex (OpenAI): interface, audio engine, Windows integration, packaging and tests.
