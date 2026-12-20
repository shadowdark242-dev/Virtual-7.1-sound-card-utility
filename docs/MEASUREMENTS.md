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

## Preview checks, 2026-12-20

The supplied AAC stereo desktop capture was aligned by RMS envelope. Matching 11-second windows starting at 2.00 and 26.54 seconds measured -24.2 and -45.0 LUFS with FFmpeg ebur128. The first run was 20.7 dB louder by unweighted RMS. These levels describe the recording, not a fixed application gain.

With the local HeSuVi test_surround.ogg decoded as Windows 7.1 and the local sonic- profile, v71_render measured -18.6 LUFS direct and -18.6 LUFS spatial at the meter's 0.1 LU resolution after routing 111 Hz low-passed LFE through the center HRIR. This compares two offline renders. It does not verify live loudness, perceptual quality or every acceptance target above.

For a directional cross-check, align the first run to the source by envelope (1.97 s offset). Concatenate 50 ms windows in which a speaker accounts for over 80% of non-LFE source power and exceeds 1% of its peak window power. Compare left-minus-right energy and the signed lag of maximum correlation within ±48 samples. Center and LFE were tested separately with synthetic impulses.

| Speaker | Reference ILD (dB) | Render ILD (dB) | Reference lag (samples) | Render lag (samples) |
|---|---:|---:|---:|---:|
| FL | 2.83 | 2.86 | 14 | 12 |
| FR | -2.29 | -2.64 | -12 | -12 |
| BL | 4.03 | 2.91 | 21 | 18 |
| BR | -2.85 | -2.77 | -16 | -16 |
| SL | 5.53 | 5.89 | 36 | 36 |
| SR | -4.12 | -4.59 | -35 | -35 |

Two short muted 8-channel loopback tests on Studio 24c with twelve profile switches and 2,880 synthetic diagnostic messages each reported no discontinuities. Final queue estimates were 16 and 12 ms, with a separate control run at 22 ms. These are instantaneous software estimates. Physical end-to-end latency and long-session drift require further measurement.
