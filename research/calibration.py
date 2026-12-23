#!/usr/bin/env python3
"""OpenPickup — Optional 10-Second Adaptive Calibration & Default Source Presets.

Supports three user-selectable Source Compensation modes:
  1. `default`   : Zero-setup out-of-the-box source presets (no calibration needed):
                   - `default_neutral` (balanced standard)
                   - `generic_humbucker_bridge`
                   - `generic_humbucker_neck`
                   - `generic_single_coil`
                   - `generic_p90`
  2. `off`       : Direct mode (no source neutralization; applies target character directly).
  3. `calibrated`: Optional 10-second guided guitar analysis producing a stable
                   minimum-phase neutralizer (biquad SOS cascade, gain-clamped
                   to +/-12 dB with high-frequency noise-floor roll-off).

Also supports continuous `source_match` scaling (0.0 to 1.0) so users can dial
in exact compensation intensity in either Default or Calibrated mode.
"""

from __future__ import annotations

from dataclasses import asdict, dataclass, field
import math
import numpy as np
from scipy.optimize import least_squares
from scipy.signal import sosfilt, sosfreqz, welch

from pickup_physics import (
    biquad_highpass,
    biquad_highshelf,
    biquad_lowshelf,
    biquad_peaking,
)


# 6 logarithmically spaced parametric EQ bands covering the electric guitar band
# (Directly maps to 6-biquad SOS cascade in C++20 dsp_core!)
NEUTRALIZER_BAND_HZ = np.array([120.0, 280.0, 650.0, 1450.0, 2900.0, 5200.0], dtype=np.float64)
NEUTRALIZER_BAND_Q = np.array([0.80, 0.90, 0.95, 1.05, 1.15, 1.10], dtype=np.float64)
# Physically grounded per-band bounds: prevent low-register note-choice overfitting
# while allowing full compensation in the 1.5-6.5 kHz RLC pickup resonance band.
BAND_MAX_GAIN_DB = np.array([4.0, 4.5, 6.0, 7.0, 10.0, 10.5], dtype=np.float64)
MAX_GAIN_DB = 12.0
REFERENCE_RMS_DBFS = -22.0

# Empirical neutral reference LTAS across multi-guitar dry DI corpus (EGSet12 + Guitar-TECHS)
# Anchored around 230-700 Hz body mean = 0 dB (~ -13.5 dB/oct string harmonic roll-off)
REFERENCE_LTAS_FREQS = np.array(
    [80, 110, 160, 230, 330, 480, 700, 1000, 1450, 2100, 3000, 4300, 6200, 8500],
    dtype=np.float64,
)
REFERENCE_LTAS_DB = np.array(
    [-9.2, -9.0, -6.8, 5.5, 2.3, -0.5, -6.8, -12.6, -19.2, -22.5, -28.5, -37.8, -50.5, -58.5],
    dtype=np.float64,
)


@dataclass
class CalibrationProfile:
    name: str
    mode: str                                 # "off", "default", "calibrated"
    rms_dbfs: float
    gain_compensation_db: float
    estimated_f0_hz: float
    estimated_q: float
    spectral_tilt_db: float
    transient_ratio: float
    band_gains_db: list[float]                # 6 peaking/shelf gains (clamped +/-12 dB)
    active_duration_sec: float = 0.0
    ltas_freqs_hz: list[float] = field(default_factory=list)
    ltas_measured_db: list[float] = field(default_factory=list)
    ltas_correction_db: list[float] = field(default_factory=list)

    def to_dict(self) -> dict:
        return asdict(self)


# ---------------------------------------------------------------------------
# Ready-to-Play Default Source Presets (Zero Calibration Required!)
# ---------------------------------------------------------------------------

DEFAULT_SOURCE_PRESETS: dict[str, CalibrationProfile] = {
    "direct_off": CalibrationProfile(
        name="Direct / Off (No Neutralizer)",
        mode="off",
        rms_dbfs=REFERENCE_RMS_DBFS,
        gain_compensation_db=0.0,
        estimated_f0_hz=3500.0,
        estimated_q=1.2,
        spectral_tilt_db=0.0,
        transient_ratio=1.0,
        band_gains_db=[0.0, 0.0, 0.0, 0.0, 0.0, 0.0],
    ),
    "default_neutral": CalibrationProfile(
        name="Default (Transparent Standard)",
        mode="default",
        rms_dbfs=REFERENCE_RMS_DBFS,
        gain_compensation_db=0.0,
        estimated_f0_hz=3400.0,
        estimated_q=1.4,
        spectral_tilt_db=0.0,
        transient_ratio=1.0,
        # Transparent out-of-the-box baseline for users who skip calibration and source selection
        band_gains_db=[0.0, 0.0, 0.0, 0.0, 0.0, 0.0],
    ),
    "generic_humbucker_bridge": CalibrationProfile(
        name="Generic Humbucker (Bridge)",
        mode="default",
        rms_dbfs=-20.5,
        gain_compensation_db=-1.5,
        estimated_f0_hz=2500.0,
        estimated_q=1.7,
        spectral_tilt_db=-3.5,
        transient_ratio=0.88,
        # Flattens typical dual-coil low-mid fullness & restores upper sparkle above 3.5 kHz
        band_gains_db=[-1.5, -2.0, -1.2, -0.5, 2.2, 4.8],
    ),
    "generic_humbucker_neck": CalibrationProfile(
        name="Generic Humbucker (Neck)",
        mode="default",
        rms_dbfs=-21.0,
        gain_compensation_db=-1.0,
        estimated_f0_hz=2200.0,
        estimated_q=1.5,
        spectral_tilt_db=-5.5,
        transient_ratio=0.82,
        band_gains_db=[-3.2, -3.5, -1.0, 1.0, 3.4, 5.5],
    ),
    "generic_single_coil": CalibrationProfile(
        name="Generic S-Style Single-Coil",
        mode="default",
        rms_dbfs=-24.0,
        gain_compensation_db=2.0,
        estimated_f0_hz=4200.0,
        estimated_q=2.3,
        spectral_tilt_db=3.2,
        transient_ratio=1.22,
        # Gently fills lower body and tames bright ~4 kHz single-coil peak
        band_gains_db=[2.2, 1.5, 1.2, 0.0, -1.5, -3.5],
    ),
    "generic_p90": CalibrationProfile(
        name="Generic P90 Soapbar",
        mode="default",
        rms_dbfs=-21.5,
        gain_compensation_db=-0.5,
        estimated_f0_hz=3000.0,
        estimated_q=2.0,
        spectral_tilt_db=-1.0,
        transient_ratio=1.05,
        band_gains_db=[-1.0, -1.2, -2.2, -1.2, 1.0, 2.8],
    ),
}


def get_default_source_profile(preset_key: str = "default_neutral") -> CalibrationProfile:
    if preset_key not in DEFAULT_SOURCE_PRESETS:
        valid = ", ".join(DEFAULT_SOURCE_PRESETS.keys())
        raise KeyError(f"Unknown default source preset '{preset_key}'. Valid: {valid}")
    return DEFAULT_SOURCE_PRESETS[preset_key]


def extract_active_signal(
    audio: np.ndarray,
    sr: float,
    gate_dbfs: float = -65.0,
    relative_gate_db: float = 28.0,
    max_seconds: float = 15.0,
) -> np.ndarray:
    """Select active played segments using a level-invariant relative gate.

    Using a gate relative to the 95th-percentile frame RMS (floored at -65 dBFS)
    ensures quiet vintage single-coils and hot humbuckers select the exact same
    musical portions regardless of input gain staging.
    """
    mono = audio.mean(axis=1) if audio.ndim == 2 else audio
    mono = mono.astype(np.float64, copy=False)
    frame = int(sr * 0.04)  # 40 ms frames
    hop = frame // 2
    n_frames = max(1, (len(mono) - frame) // hop)

    frame_rms = np.empty(n_frames, dtype=np.float64)
    for idx in range(n_frames):
        seg = mono[idx * hop : idx * hop + frame]
        frame_rms[idx] = math.sqrt(float(np.mean(seg * seg)) + 1e-18)

    abs_floor = 10.0 ** (gate_dbfs / 20.0)
    top_rms = float(np.percentile(frame_rms, 95))
    rel_thresh = max(top_rms * (10.0 ** (-relative_gate_db / 20.0)), abs_floor)

    chunks: list[np.ndarray] = []
    collected = 0
    max_samples = int(sr * max_seconds)

    for idx in range(n_frames):
        if frame_rms[idx] >= rel_thresh:
            start = idx * hop
            chunks.append(mono[start : start + hop])
            collected += hop
            if collected >= max_samples:
                break

    if not chunks:
        return mono[: min(len(mono), max_samples)]
    return np.concatenate(chunks)


def smooth_third_octave(freqs: np.ndarray, psd_db: np.ndarray, centers_hz: np.ndarray) -> np.ndarray:
    """1/3-octave fractional-band smoothing of power spectral density."""
    out = np.empty(len(centers_hz), dtype=np.float64)
    half_bw = 2.0 ** (1.0 / 6.0)  # +/- 1/6 octave = 1/3 octave band
    for idx, fc in enumerate(centers_hz):
        lo = fc / half_bw
        hi = fc * half_bw
        mask = (freqs >= lo) & (freqs <= hi)
        if np.any(mask):
            # Average in linear power then convert to dB for unbiased energy integration
            power = np.mean(10.0 ** (psd_db[mask] / 10.0))
            out[idx] = 10.0 * math.log10(max(power, 1e-18))
        else:
            out[idx] = float(np.interp(fc, freqs, psd_db))
    return out


def compute_neutralizer_sos(
    band_gains_db: list[float] | np.ndarray,
    sr: float,
    source_match: float = 1.0,
) -> np.ndarray:
    """Convert 6 band gains into a stable minimum-phase SOS cascade."""
    scale = float(np.clip(source_match, 0.0, 1.0))
    gains = np.clip(np.asarray(band_gains_db, dtype=np.float64), -MAX_GAIN_DB, MAX_GAIN_DB) * scale

    sections = [biquad_highpass(32.0, 0.707, sr)]
    for idx, (fc, q, g_db) in enumerate(zip(NEUTRALIZER_BAND_HZ, NEUTRALIZER_BAND_Q, gains)):
        if idx == 0:
            sections.append(biquad_lowshelf(fc, float(g_db), sr, slope=0.75))
        elif idx == len(gains) - 1:
            sections.append(biquad_highshelf(fc, float(g_db), sr, slope=0.75))
        else:
            sections.append(biquad_peaking(fc, float(q), float(g_db), sr))
    return np.vstack(sections)


def fit_neutralizer_bands(
    target_corr_db: np.ndarray,
    eval_freqs_hz: np.ndarray,
    sr: float,
) -> np.ndarray:
    """Fit 6 minimum-phase biquad gains to match desired correction curve safely."""
    # Weight core pickup coloration & RLC resonance region highest
    weights = np.ones_like(eval_freqs_hz)
    weights[(eval_freqs_hz >= 200.0) & (eval_freqs_hz <= 5200.0)] = 1.6
    weights[eval_freqs_hz < 140.0] = 0.5
    weights[eval_freqs_hz > 6500.0] = 0.6

    def residual(gains: np.ndarray) -> np.ndarray:
        sos = compute_neutralizer_sos(gains, sr, source_match=1.0)
        _, h = sosfreqz(sos, worN=eval_freqs_hz, fs=sr)
        mag_db = 20.0 * np.log10(np.maximum(np.abs(h), 1e-9))
        # Smoothness regularization enforces physical RLC-inverse curves (no jagged peaks)
        smooth_reg = 0.35 * np.diff(gains)
        err = weights * (mag_db - target_corr_db)
        return np.concatenate([err, smooth_reg])

    x0 = np.zeros(len(NEUTRALIZER_BAND_HZ), dtype=np.float64)
    res = least_squares(residual, x0, bounds=(-BAND_MAX_GAIN_DB, BAND_MAX_GAIN_DB), max_nfev=100)
    return np.clip(res.x, -BAND_MAX_GAIN_DB, BAND_MAX_GAIN_DB)


def analyze_guitar_calibration(
    di_audio: np.ndarray,
    sr: float,
    profile_name: str = "Calibrated Guitar",
    reference_ltas_db: np.ndarray | None = None,
    max_seconds: float = 12.0,
) -> CalibrationProfile:
    """Analyze ~10s of dry DI audio and produce a stable minimum-phase neutralizer."""
    active = extract_active_signal(di_audio, sr, gate_dbfs=-46.0, max_seconds=max_seconds)
    active_dur = len(active) / sr

    # 1. Active RMS & level normalization (clamped to +/-12 dB)
    rms = math.sqrt(float(np.mean(active * active)) + 1e-18)
    rms_dbfs = 20.0 * math.log10(max(rms, 1e-12))
    gain_comp_db = float(np.clip(REFERENCE_RMS_DBFS - rms_dbfs, -12.0, 12.0))

    # 2. Welch PSD + 1/3-octave smoothed LTAS
    nperseg = min(4096, max(1024, len(active) // 4))
    freqs, psd = welch(active, fs=sr, nperseg=nperseg, window="hann")
    psd_db = 10.0 * np.log10(np.maximum(psd, 1e-18))

    eval_freqs = REFERENCE_LTAS_FREQS
    measured_ltas = smooth_third_octave(freqs, psd_db, eval_freqs)
    # Anchor LTAS to 330-480 Hz body reference so level doesn't bias spectral shape
    anchor_idx = (eval_freqs >= 230.0) & (eval_freqs <= 700.0)
    measured_rel = measured_ltas - float(np.mean(measured_ltas[anchor_idx]))

    ref_curve = REFERENCE_LTAS_DB if reference_ltas_db is None else np.asarray(reference_ltas_db, dtype=np.float64)
    ref_rel = ref_curve - float(np.mean(ref_curve[anchor_idx]))

    # 3. Slope-detrended excess spectrum -> estimate resonant peak (f0, Q)
    excess_db = measured_rel - ref_rel
    res_mask = (eval_freqs >= 1200.0) & (eval_freqs <= 6500.0)
    res_freqs = eval_freqs[res_mask]
    res_excess = excess_db[res_mask]
    peak_idx = int(np.argmax(res_excess))
    est_f0 = float(res_freqs[peak_idx])
    peak_prominence_db = float(res_excess[peak_idx] - np.min(res_excess))
    est_q = float(np.clip(0.8 + 0.16 * max(peak_prominence_db, 0.0), 0.7, 3.8))

    # Spectral tilt (2-6 kHz vs 110-480 Hz relative to neutral reference)
    hi_band = (eval_freqs >= 2000.0) & (eval_freqs <= 6200.0)
    lo_band = (eval_freqs >= 110.0) & (eval_freqs <= 480.0)
    spectral_tilt = float(np.mean(excess_db[hi_band]) - np.mean(excess_db[lo_band]))

    # 4. Transient / sustain ratio from short vs long RMS frames
    win_fast = max(1, int(sr * 0.008))
    win_slow = max(1, int(sr * 0.080))
    n_blocks = max(1, len(active) // win_slow)
    ratios = []
    for i in range(min(n_blocks, 150)):
        blk = active[i * win_slow : (i + 1) * win_slow]
        slow_rms = math.sqrt(float(np.mean(blk * blk)) + 1e-12)
        if slow_rms < 1e-3:
            continue
        sub = blk[: (len(blk) // win_fast) * win_fast].reshape(-1, win_fast)
        fast_peak = float(np.max(np.sqrt(np.mean(sub * sub, axis=1) + 1e-12)))
        ratios.append(fast_peak / slow_rms)
    transient_ratio = float(np.median(ratios)) if ratios else 1.5

    # 5. Noise-aware regularized inverse correction curve
    # Smoothly taper correction above 6.8 kHz to avoid amplifying hum/hiss
    hf_taper = 1.0 / (1.0 + (eval_freqs / 6800.0) ** 4)
    desired_corr_db = np.clip(-0.92 * excess_db * hf_taper, -MAX_GAIN_DB, MAX_GAIN_DB)

    band_gains = fit_neutralizer_bands(desired_corr_db, eval_freqs, sr)

    # Re-measure active RMS *after* applying the fitted neutralizer EQ so output
    # level calibration lands precisely on REFERENCE_RMS_DBFS regardless of EQ tilt.
    sos_preview = compute_neutralizer_sos(band_gains, sr, source_match=1.0)
    active_post_eq = sosfilt(sos_preview, active)
    rms_post = math.sqrt(float(np.mean(active_post_eq * active_post_eq)) + 1e-18)
    rms_post_dbfs = 20.0 * math.log10(max(rms_post, 1e-12))
    gain_comp_db = float(np.clip(REFERENCE_RMS_DBFS - rms_post_dbfs, -12.0, 12.0))

    return CalibrationProfile(
        name=profile_name,
        mode="calibrated",
        rms_dbfs=round(rms_dbfs, 2),
        gain_compensation_db=round(gain_comp_db, 2),
        estimated_f0_hz=round(est_f0, 1),
        estimated_q=round(est_q, 2),
        spectral_tilt_db=round(spectral_tilt, 2),
        transient_ratio=round(transient_ratio, 3),
        band_gains_db=[round(float(g), 3) for g in band_gains],
        active_duration_sec=round(active_dur, 2),
        ltas_freqs_hz=[float(f) for f in eval_freqs],
        ltas_measured_db=[round(float(v), 2) for v in measured_rel],
        ltas_correction_db=[round(float(v), 2) for v in desired_corr_db],
    )


def estimate_corpus_reference_ltas(wav_paths: list[str], sr_expected: int = 48000) -> np.ndarray:
    """Compute empirical median neutral reference LTAS across a multi-guitar DI corpus."""
    import soundfile as sf

    curves = []
    for p in wav_paths:
        audio, sr = sf.read(p, dtype="float32", always_2d=True)
        if sr != sr_expected:
            continue
        active = extract_active_signal(audio, sr, gate_dbfs=-46.0, max_seconds=20.0)
        if len(active) < sr * 1.5:
            continue
        freqs, psd = welch(active, fs=sr, nperseg=4096, window="hann")
        psd_db = 10.0 * np.log10(np.maximum(psd, 1e-18))
        ltas = smooth_third_octave(freqs, psd_db, REFERENCE_LTAS_FREQS)
        anchor = (REFERENCE_LTAS_FREQS >= 230.0) & (REFERENCE_LTAS_FREQS <= 700.0)
        curves.append(ltas - float(np.mean(ltas[anchor])))

    if not curves:
        return REFERENCE_LTAS_DB.copy()
    return np.median(np.vstack(curves), axis=0)


def apply_source_compensation(
    x: np.ndarray,
    sr: float,
    profile: CalibrationProfile,
    source_match: float = 1.0,
    apply_level_norm: bool = True,
) -> np.ndarray:
    """Apply optional source neutralization (Default, Off, or Calibrated) with 0 latency."""
    mono = x.mean(axis=1) if x.ndim == 2 else x
    mono = mono.astype(np.float64, copy=False)

    match = float(np.clip(source_match, 0.0, 1.0))
    if profile.mode == "off" or match <= 1e-5:
        return mono.astype(np.float32)

    sos = compute_neutralizer_sos(profile.band_gains_db, sr, source_match=match)
    y = sosfilt(sos, mono)

    if apply_level_norm and abs(profile.gain_compensation_db) > 1e-4:
        gain_lin = 10.0 ** ((profile.gain_compensation_db * match) / 20.0)
        y = y * gain_lin

    return y.astype(np.float32)
