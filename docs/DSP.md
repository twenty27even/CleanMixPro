# DSP documentation

Signal chain (stereo, 32-bit float I/O, 64-bit internal filters, zero latency):

`HPF -> 8-band EQ -> LPF -> Mud (dynamic EQ) -> Harsh (dynamic EQ) -> 3-band compressor -> Mid/Side width -> auto-gain -> output gain -> bypass crossfade`

| Module (`Source/DSP`) | What it does | Key design decisions |
|---|---|---|
| `Biquad.h` | RBJ peak / shelf / HP / LP / notch / band-pass / all-pass, magnitude response | TDF2, double precision, denormals flushed below -480 dBFS |
| `Smoother.h` | One-pole parameter smoothing | exact multi-sample skip, so control-rate updates equal per-sample ones |
| `CutFilter.h` | HPF/LPF 12/24/36/48 dB/oct | Butterworth cascade, cutoff smoothed, enable = 10 ms crossfade |
| `ParametricEQ.h` | 8 bands (low shelf, 6 bells, high shelf) | freq (log domain), Q, gain smoothed; coefficients refreshed every 16 samples; analytic response function for the UI |
| `Dynamics.h` | Compressor (per band) and **dynamic EQ band** | dB-domain gain computer with soft knee; attack/release on the gain reduction; stereo-linked peak detector (10 ms release). Dynamic EQ = bell whose gain follows a band-pass detector at the band's own frequency, with a range limit |
| `MultibandCompressor.h` | 3 bands, Linkwitz-Riley 4th order crossover | low band all-pass aligned so bands sum flat; whole module skipped (bit-exact) when no band is on |
| `StereoProcessor.h` | Mid/Side width 0-200 %, mid/side gain, mono-bass | only SIDE is modified, so L+R (mono fold-down) is mathematically unchanged |
| `AutoGain.h` | Loudness matching | 400 ms power windows (dry vs wet), +/-6 dB limit, holds on silence. Plain power, not LUFS |
| `BypassFader.h` | Click-free bypass | 15 ms linear crossfade, ends bit-exact dry |

## SIMPLE mode mapping (`Engine/SimpleMapping.h`)
Each macro amount is multiplied by the Strength slider and a source factor (Master = 0.6), then:
* **EQ Clean**: subsonic HPF (25 Hz beat, 80 Hz vocal) + up to -2 dB gentle dip at 400 Hz
* **Mud Control**: dynamic cut at 250-300 Hz, threshold -22..-34 dB, range 2-8 dB (acts only when the area gets loud)
* **Bass Control**: low band (<150 Hz) compressor, ratio 1.5-4:1
* **Harshness**: dynamic cut at 4.5-5.5 kHz, range 1.5-6.5 dB
* **Dynamics**: gentle mid/high band compression, ratio 1.3-3:1
* **Stereo**: width up to +25 %, never for Vocal, mono bass below 120 Hz

Everything is deliberately conservative. Thresholds are fixed values (not yet calibrated from the incoming
signal - the planned "smart analysis" stage).

## Not implemented yet (be aware)
Resonance suppressor, mid/side EQ (different EQ for mid and side), LUFS meter, stereo-correlation meter,
smart signal-adaptive threshold calibration, output limiter, user-preset save/load files, linear-phase mode.
