# Reference measurements

These numbers come from recordings of a 7.1 test file (`test_surround`, OGG, 48 kHz, 7.1) played in AIMP and captured as a screen recording with audio on 2026-12-20. They define what the app must reproduce.

## Setups compared

- **A (chain):** WASAPI -> `CABLE Input` (48 kHz, 7.1) -> Equalizer APO + HeSuVi (profile `sonic-`) -> forwarding APO -> Studio 24c.
- **B (direct):** WASAPI -> Studio 24c (stereo). The 7.1 file is downmixed by the player, no HRTF.

Both runs play the same sequence of per-channel announcements (left, centre, right, left order of bursts) and the chain keeps that left/right assignment.

## Results (per test burst)

| Quantity | B (direct) | A (chain) |
|---|---|---|
| Interaural level difference (L-R) | hard panned, about 12 to 24 dB | softer, about 2 to 6 dB |
| Interaural time difference (cross-correlation lag) | 0 | about 0.2 to 0.75 ms, sign follows the side |
| 5-12 kHz energy share | low | often 5 to 10 dB higher |
| Level in the recording | about -43.8 LUFS | about -23.5 LUFS |

The 20 dB level offset is a consequence of the chain's gain staging (HeSuVi master/LFE settings, etc.) and must be compensated in the app so that toggling the effect does not change loudness.

## Method notes

- Bursts were found by thresholding the 50 ms RMS envelope; ITD by cross-correlation of the left and right channels within +/- 1 ms.
- Loudness: ITU-R BS.1770 K-weighting with a relative gate (30 dB below the loudest 100 ms frame).
- Recordings are AAC-compressed screen captures, so absolute spectrum values are approximate; compare relative differences.
- Capture note: a desktop recorder captures only the default playback device. To record the direct setup, make that device the default.

## Acceptance targets for the app

Playing the same 7.1 test file through the app (offline render or live capture) with the `sonic-` profile should give, within measurement tolerance:

- ITD between ears per burst: about 0.2 to 0.75 ms with the same sign as the reference chain.
- ILD between ears per burst: within about 2 dB of the reference chain.
- 5-12 kHz energy share: within about 3 dB of the reference chain.
- Integrated loudness equal to the direct downmix within 1 dB when level compensation is on.

The reference recordings are not stored in git. They will be attached to a GitHub release.
