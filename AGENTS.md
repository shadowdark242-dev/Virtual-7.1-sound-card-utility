# AGENTS.md

Instructions for AI assistants and contributors working in this repository.

## Language

- **All repository content is in English**: README, docs, code comments, identifiers, commit messages, issues and pull request text.
- The maintainer may talk to assistants in Russian in chat. That does not change the language of anything written to the repository.

## Project in one paragraph

Windows utility that provides virtual 7.1 / binaural rendering on any stereo output. Pipeline: 8-channel virtual device (VB-Cable) -> our app (HRIR convolution, EQ, level compensation) -> physical device via WASAPI. Details: `docs/PLAN.md`.

## Code conventions

- C++20, CMake. No compiler extensions.
- `core/` must not include any Windows header and must build and test on Linux. Windows-only code lives in `win/`.
- Modern C++: RAII, `std::span`/`std::vector`/`std::array`, no owning raw pointers, no manual `new`/`delete`.
- The real-time audio path must not allocate, lock or perform I/O. Allocate and prepare everything before the stream starts.
- Add unit tests for every new core component. Run tests with sanitizers (`-fsanitize=address,undefined`) before proposing a change.
- Prefer small, permissively licensed or GPL-compatible dependencies (FFT, WAV, resampler). Record the licence of every dependency in `docs/PLAN.md`.

## Constraints

- Do **not** commit HRIR profiles taken from commercial algorithms (Dolby, DTS, Razer, SBX and similar), including the HeSuVi profile pack. The app reads them from a locally installed HeSuVi.
- Do **not** bundle VB-Cable or Equalizer APO. The installer downloads them from the official sites.
- Keep large binaries out of git. Reference recordings go to GitHub releases or Git LFS, never plain git.
- No secrets, tokens or personal data in the repository.

## Commits

- Short imperative subject line in English.
- Do not add `Co-authored-by` trailers or AI attribution lines to commits. AI tools are listed at the end of `README.md` instead.

## Review

Work is cross-reviewed by a different author than the one who wrote it. Read `docs/REVIEW.md` before writing or reviewing code. Reviewers must state which checks they actually ran.

## What cannot be verified in a Linux sandbox

WASAPI behaviour, device switching, latency on real hardware and listening quality can only be checked on the maintainer's Windows machine (reference interface: PreSonus Studio 24c). Say clearly in the pull request which parts were not run.
