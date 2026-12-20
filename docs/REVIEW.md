# Cross-review protocol

Several authors (humans and AI assistants) may work on this project. To catch mistakes early, every change is written by one author and reviewed by a different one.

## Flow

1. Work on a branch named `<topic>` (for example `stage1-wasapi-io`). One topic per branch.
2. Open a pull request with: what changed, how it was tested, **what was not tested**.
3. A reviewer who is not the author reviews it. Review comments are written in English.
4. The author addresses the comments. The maintainer merges.

## Reviewer checklist

- Builds from a clean checkout (`cmake -S . -B build && cmake --build build && ctest --test-dir build`).
- `core/` has no Windows includes and builds on Linux.
- No allocation, locking or I/O on the real-time audio path.
- Tests exist for new core code and pass with `-fsanitize=address,undefined`.
- New dependencies: licence recorded and GPL-compatible.
- No commercial HRIR profiles, no bundled VB-Cable or Equalizer APO, no large binaries, no secrets.
- Numeric acceptance targets from `docs/MEASUREMENTS.md` are met, or the pull request says clearly that they are not yet checked.

## Reviewer honesty rules

- State which checks you actually ran and which you only read.
- Do not claim a Windows or listening-quality result you could not verify. Mark it "needs maintainer test on Windows".
- If you disagree with the plan, say so in the pull request instead of silently changing direction.

## Listening checks

Listening quality is decided by the maintainer. A model with native audio understanding can give an extra opinion on A/B recordings (where sounds come from, front/back confusion), but it is a hint, not a pass or fail.
