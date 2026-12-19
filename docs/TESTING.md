# Testing report

All numbers below come from the reports in `Reports/` (generated in the Linux build sandbox, gcc 13, -O1/-O2).

## Automated, passing
| Suite | Result | What it proves |
|---|---|---|
| `test_stage1_core_dsp` | 24/24 | filter designs exact, Butterworth slopes exact, flat EQ transparent, no clicks, denormal-free, gain compensation +/-0.5 dB, bypass click-free, 1500-case fuzz, block-size independence (bit-identical) |
| `test_stage2_dynamics_stereo` | 29/29 | crossover flat 0.000 dB, band isolation, compressor curve/attack/release timing, dynamic EQ curve/selectivity/timing, mono compatibility (L+R unchanged), bass-mono, fuzz |
| `test_stage5_engine` | 12/12 | **all 79 PRO parameters measurably change the audio**, defaults transparent, bypass bit-exact, SIMPLE strength monotonic, presets finite and loudness-matched, 500-case random fuzz |
| `CleanMixProSelfTest` (real plugin object) | 10/10 | all PRO/SIMPLE/global controls change audio through the real host parameters, state save/restore bit-identical, A/B, 7 presets, editor renders (RU/EN, SIMPLE/PRO) |
| pluginval 1.x, strictness 5 | pass | VST3 validator, editor open while processing, state, automation, bus layouts (Linux build) |
| installer scripts (PowerShell 7 on Linux) | 7 scenarios | fresh install, upgrade+backup, user data kept, missing/damaged package errors, uninstall variants |

## NOT tested (be honest)
* **No real Windows build or run** - the sandbox is Linux. The Windows VST3 is produced by the GitHub workflow; first run may
  reveal MSVC-specific compile errors that I could not see.
* **Not loaded in FL Studio** - host-specific behaviour is unverified (pluginval passing is encouraging, not proof).
* `INSTALL.bat` elevation prompt, Windows PowerShell 5.1, Program Files write, locked-file handling: logic reviewed, not run on Windows.
* Rollback path of the installer (failure while swapping) is written but was not triggered in a test.
* Audio tested with synthetic signals only (tones, noise, bursts) - never with real music; musical quality is unjudged.
* CPU figures are from the Linux sandbox (about 1-2 % of one core for the whole chain), not Windows.
* Sample rates other than 48 kHz were not individually tested.

## Manual checklist after first install (5 minutes)
1. Insert on a mixer track, play a loop: plugin loads, UI opens in RU, language switch RU/EN works.
2. CLEAN button off/on: audio changes smoothly without clicks.
3. Move Strength 0 -> 100: effect grows; no volume jump (auto gain on).
4. Switch to PRO, press "Import from SIMPLE", tweak a band gain while playing: no clicks.
5. Automate a knob in FL (right-click > Create automation clip): it follows.
6. Save the project, reopen: settings are restored.
7. Resize FL's buffer to 64 samples: no crackles.
