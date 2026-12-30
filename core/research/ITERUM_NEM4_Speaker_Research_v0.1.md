# Project ITERUM: Original Nokia N-Gage NEM-4 speaker research

**Research checkpoint v0.1 | December 29, 2026 | RazvanG**

## Objective

Derive a model of the acoustic playback of the NEM-4, prioritizing the stock Jungle.mid ringtone, using the supplied 773.87-second NEM-4 ringtone video. No changes to ITERUM. This experiment was performed in a separate scratch directory against the existing v0.43.6 source and original NEM-4 firmware supplied in the older APK. The firmware identifies as genuine Nokia V04.03 (MCU nem440.3c1 and PPM nem440.ppm). The NEM-4 audio DSP firmware was loaded as supplied in that APK.

The recording shows a stationary phone under a dedicated microphone with surrounding acoustic foam, particularly during the Jungle preview. No introductory noise, phone setup or button clicks were intended for the calibration. The source is stereo AAC at 44.1 kHz with near-identical channels (correlation 0.99998 in the Jungle interval). Decode, average to mono and resample to 48 kHz, retaining the original digital playback reference.

## Method

1. Build the unmodified older ITERUM source in an isolated host workspace; boot a copy of the NEM-4 flash profile from the supplied APK. Select Jungle.mid in original Symbian Profiles > General > Personalise > Ringing tone. Capture 42 seconds of signed 16-bit mono PCM via the existing core control interface at 48 kHz. This is actual firmware playback, not a separate MIDI synthesizer or a recreated melody.
2. Identify Jungle in the video from the ringtone selection screen. Match log-frequency frame features, then refine timing using band-limited waveform cross-correlation. Estimated initial recording timeline offset: 75.2797 s relative to the emulator capture.
3. Fit a provisional FIR and estimate clock drift using local correlation windows in the stationary/training portion. Fit a linear clock offset only to training data, estimate drift ~2.06 ppm and fractional resampling offset -1.831 samples. Correct recording time alignment once via cubic interpolation. The fitted filter itself does not change playback rate.
4. Solve regularized Toeplitz normal equations using time-domain autocorrelation of digital input and cross-correlation against aligned recording. Ridge term: 0.0001 times zero-lag input autocorrelation. This identifies an FIR impulse response including amplitude and phase. Charge the model with a small deliberate causal delay of 64 samples (192 taps) or 96 samples (512 taps). Normalize each FIR to unity peak sampled frequency response to avoid arbitrary microphone gain and allow integration with the existing volume.
5. Fit taps on digital capture 12–25 s, roughly 87.28–100.28 s of the video; assess on 26–40 s of capture, roughly 101.28–115.28 s of the video. The phone remains stationary throughout these windows. Filter length selection uses holdout performance so it is not a completely untouched model-selection test. A separate Medieval preview provides an independent musical-content check.
6. Compute spectral RMS discrepancy of relative one-third-octave band powers (250–8000 Hz, reference 1000 Hz; Welch estimate, 8192-sample Hann windows, 50% overlap), not RMS waveform distortion. Waveform correlation is Pearson correlation on aligned time samples; residual RMS after optimal single gain is reported separately.

## Results: Jungle, excluded time segment

| Method | Relative spectral RMS discrepancy |
|---|---:|
| Clean ITERUM | 23.893 dB |
| Original experimental QD profile | 11.125 dB |
| NEM-4 192-tap FIR | 0.947 dB |
| NEM-4 512-tap FIR | 0.580 dB |

The 512-tap model reduces the dB-valued spectral discrepancy by 97.6% versus clean audio; this percentage is a comparison of the specified error metric, not a psychoacoustic accuracy score. In the same held-out window, waveform correlation is 0.977083, optimal-gain normalized waveform residual is 21.29% RMS (-13.44 dB residual energy ratio). For the 192-tap model: correlation 0.971718, residual 23.61% RMS. These are not absolute SPL or listening-test measurements.

### Independent content: Medieval

11 locally aligned one-second segments around video 129.5–140.5 s. The handset is held in the hand, unlike the stationary Jungle calibration. The same 512-tap Jungle profile, without refitting, improves relative spectral discrepancy from 23.027 dB to 3.212 dB. Waveform correlation after local alignment: 0.890. The different grip, angle and acoustic path likely contribute to the higher discrepancy. This is a secondary check, not proof of universal matching.

## Frequency-domain measurement

The following values are relative to the 1 kHz band. Coherence is source-power-weighted magnitude-squared coherence in each band, estimated from the training interval. Low coherence at 125–250 Hz and above 8 kHz means precise values there are uncertain; avoid extrapolating a measured physical response. Model responses use source-spectrum-weighted magnitude in each band.

| Hz | Measured dB | Coherence | 192-tap dB | 512-tap dB |
|---:|---:|---:|---:|---:|
| 125 | -56.36 | 0.01 | -75.30 | -54.93 |
| 160 | -58.31 | 0.04 | -77.28 | -57.94 |
| 200 | -56.46 | 0.08 | -62.50 | -51.95 |
| 250 | -53.80 | 0.31 | -53.46 | -52.96 |
| 315 | -49.32 | 0.74 | -47.12 | -47.36 |
| 400 | -42.08 | 0.93 | -42.35 | -41.51 |
| 500 | -29.30 | 0.97 | -31.73 | -29.72 |
| 630 | -18.17 | 0.97 | -18.26 | -17.72 |
| 800 | -7.60 | 0.98 | -8.23 | -7.45 |
| 1000 | +0.00 | 0.98 | +0.00 | +0.00 |
| 1250 | -0.06 | 0.97 | -0.27 | +0.12 |
| 1600 | -4.98 | 0.96 | -5.49 | -4.95 |
| 2000 | -3.65 | 0.97 | -3.80 | -3.59 |
| 2500 | -7.48 | 0.93 | -7.88 | -7.59 |
| 3150 | -4.36 | 0.92 | -4.72 | -4.53 |
| 4000 | +2.97 | 0.93 | +2.67 | +2.90 |
| 5000 | -0.09 | 0.89 | -0.58 | -0.40 |
| 6300 | -15.06 | 0.77 | -15.80 | -15.77 |
| 8000 | -24.88 | 0.49 | -25.65 | -25.96 |
| 10000 | -43.28 | 0.03 | -33.64 | -46.72 |
| 12000 | -40.88 | 0.03 | -31.22 | -46.92 |

The NEM-4 recording exhibits a far steeper bass roll-off than the earlier QD video and stronger upper-midrange response around 4 kHz. The two experiments used different recording equipment, so these are empirical playback profiles, not proof that the physical speaker components differ by those exact amounts.

## Implementation guidance (not implemented)

Use the 512-tap FIR profile for highest fidelity. A 192-tap alternative preserves nearly the same spectral and waveform match with less computation. Both use 48 kHz mono, unity peak-gain normalization, and fixed causal taps. Direct convolution requires 24.576 million MAC/s at 512 taps or 9.216 million MAC/s at 192 taps. Actual runtime overhead requires measurement on the target phone; use float, SIMD or a contiguous mirrored ring buffer to optimize. The deliberate filter alignment latency is 96 samples (2 ms) or 64 samples (1.333 ms); the full impulse span is about 10.67 or 4 ms, respectively. No large FFT block or extra buffering is necessary.

Apply once downstream of the emulated audio mix, at a consistent 48 kHz output rate; after host resampling if it produces fixed 48 kHz. Keep state per live phone/emulator instance. Bypass on clean-audio mode and crossfade short transitions. Reset state at playback-session reset. Final PCM clipping can be avoided with fixed headroom and safe conversion; a unity frequency response maximum does not guarantee peak-safe time-domain output.

Equation: y[n] = sum(h[k] * x[n-k], k = 0 to N-1). FIR taps are in newest-to-oldest order. The separate JSON supplies the full coefficients and validation metrics. Do not use the raw estimated microphone gain; the exported kernels are already normalized. No arbitrary noise, degradation, soft saturation or limiter is claimed as hardware behavior.

## Listening comparison

The separate 26-second WAV is derived from the supplied video and the matching firmware PCM, with equal RMS levels, common peak-safe scaling, and 10 ms fades at segment edges.

| Time | Audio |
|---|---|
| 00:00–00:08 | Physical NEM-4 recording (time-aligned) |
| 00:09–00:17 | Clean ITERUM digital output |
| 00:18–00:26 | ITERUM output with the 512-tap NEM-4 profile |

All play the same 8-second portion of Jungle. Listen through headphones or neutral monitors because a host phone's speaker adds its own coloration. Loudness matching is deliberate for comparison, not a claim of real handset loudness.

## Limitations and next steps

This is a linear empirical transfer estimate for one physical unit and its recording environment. The microphone response, acoustic foam, phone orientation, enclosure, amplifier, gain setting and video codec cannot be individually separated. It does not model nonlinear distortion, absolute sound pressure, sample-rate-dependent behavior or volume-dependent roll-off. The recording device's firmware version is unknown. The same firmware source sequence matches well, but the latest ITERUM has not been tested. A calibrated sweep at multiple volume levels on the user's NEM-4 would be the next step for proving hardware-specific accuracy. Do not merge the QD and NEM-4 profiles without further validation.

ITERUM is completely unchanged. No APK or project archive has been modified or exported.
