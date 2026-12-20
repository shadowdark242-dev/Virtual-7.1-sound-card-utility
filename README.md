# Virtual 7.1 Sound Card Utility

A free, open-source Windows utility that turns **any stereo headphone output into a virtual 7.1 sound card**: games and apps send 7.1 (or plain stereo) audio in, and the utility renders it to headphones with HRTF/HRIR convolution, an equalizer and level compensation.

> **Windows x64 preview 0.1.3.** The native WASAPI pipeline and desktop UI are available for testing. Stage 6 listening and hardware acceptance are pending.

## Run

Install with `Virtual71-Setup.exe` or unzip the entire portable package and run `Virtual71.exe`. Requires Windows 10/11 x64 and the [WebView2 Runtime](https://developer.microsoft.com/microsoft-edge/webview2/). The per-user installer registers an uninstall entry and Start menu shortcut. Close the application before upgrading or uninstalling. Settings and third-party drivers are preserved.

1. In Settings, use **Download & install** if VB-Cable is missing. Confirm the vendor installer and restart Windows. Use **Refresh** to enumerate endpoints. **Set 7.1** targets only the standard CABLE Input endpoint after confirmation. If unavailable, choose 7.1 and 24-bit 48 kHz in Windows Sound.
2. Send the game to CABLE Input. Before testing, disable any existing HeSuVi processing and forwarding on that route to avoid processing or hearing the same audio twice. The app does not change the default Windows device.
3. The app selects the eight-channel **CABLE Input** for input and **System output** for playback by default. System output displays the current Windows playback device and follows its changes. You can select a specific physical output instead, which is remembered. If Windows uses the same cable as its default output, choose your headphones or speakers explicitly to avoid routing back into the input. Start with low volume. Turn on the engine and use **Test 7.1**. Leave Format on Auto unless overriding the content layout. Disabling Virtual surround keeps stereo forwarding active. Turning off the engine stops the route.
4. Search a local profile by name and press Enter. A and B remember independent choices. On first use the app selects sonic-.wav if found, otherwise the built-in synthetic profile. EQ starts flat and upmix is off. Ctrl+Alt+V toggles the engine and Ctrl+Alt+B changes slots. Minimize to tray, close to exit.
5. Microphone starts disabled every session. Select its input and a **separate** output, then enable it with the engine on. For chat, use a second virtual cable and choose its recording end in the chat app. Physical output is monitoring only. Avoid speaker feedback. This utility does not register a new microphone driver.

Settings and diagnostic logs live in `%LOCALAPPDATA%\Virtual71`. Open **Settings → Open diagnostic logs** for the current and previous files. Diagnostic events include errors, stream changes and grouped dropout counts. No audio samples are recorded. Disable logging in Settings if desired.

**Show latency and DSP load** hides or displays the two performance readouts. The **Restart service** button restarts Windows Audio (Audiosrv) after administrator approval and refreshes the application audio devices. System audio is briefly interrupted.

Channel meters show the selected speaker layout before its channel faders, and Master shows the processed stereo output. Format 7.1 keeps the eight channels separate. 5.1 folds each rear channel into its respective side channel. Stereo folds all channels into left/right and uses direct stereo playback unless Upmix is enabled. Auto follows the capture device layout. The cable itself stays configured for eight channels.

Test 7.1 speaks the name of each channel using the Windows speech voice, followed by a low-frequency tone for the subwoofer. The test respects the selected format, channel faders and Master. The local HeSuVi `test_surround.ogg` provides a fallback if speech synthesis is unavailable. If neither source is available, the app plays labeled tones.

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

It sounds good (measured, see [`docs/MEASUREMENTS.md`](docs/MEASUREMENTS.md)) but takes a lot of manual setup, has no single UI, and the output level jumps by about 20 dB when the chain is switched on. This project aims to replace the processing and routing middle of that chain with **one application and a one-click installer**.

## Goals

- One app: receives 8 channels from a virtual device, convolves with HRIR profiles, outputs to the chosen physical device.
- Reads 7-channel symmetric and 14-channel HeSuVi WAV profiles.
- Fast A/B switching between profiles with automatic loudness matching.
- Built-in equalizer, per-channel levels and virtual speaker positions.
- "Everything through the effect" mode: stereo content (including system sounds) is upmixed and virtualised, similar to the one-button 7.1 mode of some USB headset sound cards.
- Level compensation (normalisation + limiter) so switching the effect on or off does not change the loudness.
- One-click installer that fetches the third-party pieces it needs from their official sources.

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

- Claude (Anthropic): planning, analysis of test recordings, initial repository scaffold.
- Codex (OpenAI): interface, audio engine, Windows integration, packaging and tests.
