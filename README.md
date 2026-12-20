# Virtual 7.1 Sound Card Utility

A free, open-source Windows utility that turns **any stereo headphone output into a virtual 7.1 sound card**: games and apps send 7.1 (or plain stereo) audio in, and the utility renders it to headphones with HRTF/HRIR convolution, an equalizer and level compensation.

> **Status: planning.** No working code yet. See [`docs/PLAN.md`](docs/PLAN.md).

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
- Reads existing HeSuVi-format HRIR profiles (14-channel WAV) so the large existing profile library is usable.
- Fast A/B switching between profiles with automatic loudness matching.
- Built-in equalizer, per-channel levels and virtual speaker positions.
- "Everything through the effect" mode: stereo content (including system sounds) is upmixed and virtualised, similar to the one-button 7.1 mode of some USB headset sound cards.
- Level compensation (normalisation + limiter) so switching the effect on or off does not change the loudness.
- One-click installer that fetches the third-party pieces it needs from their official sources.

## Non-goals

- No kernel driver of our own (a virtual 8-channel device from VB-Audio is the only external runtime dependency; it is **not** bundled).
- No console support in the software version (a separate hardware idea is noted in the plan).
- No redistribution of commercial-algorithm HRIR profiles.

## Planned layout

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
