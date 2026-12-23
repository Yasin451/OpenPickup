#!/usr/bin/env python3
"""OpenPickup — Clean-Room Electric Guitar Pickup & Circuit Physics Module.

All models are derived strictly from first-principles electrical circuit theory
(RLC pickup inductance/capacitance/load impedance, coil aperture/position
voicing, transient envelope dynamics, and gentle magnetic flux nonlinearity).

No trademarked brand names are used; all archetypes follow generic industry
conventions.
"""

from __future__ import annotations

from dataclasses import dataclass, field
import math
import numpy as np
from scipy.signal import sosfilt, sosfreqz


# ---------------------------------------------------------------------------
# Standard RBJ Biquad Builders (1:1 portable to C++20 dsp_core)
# ---------------------------------------------------------------------------

def _clamp_freq(freq_hz: float, sr: float) -> float:
    return float(np.clip(freq_hz, 15.0, 0.45 * sr))


def biquad_lowpass(freq_hz: float, q: float, sr: float) -> np.ndarray:
    f0 = _clamp_freq(freq_hz, sr)
    q = max(float(q), 0.1)
    w0 = 2.0 * math.pi * f0 / sr
    cos_w0 = math.cos(w0)
    alpha = math.sin(w0) / (2.0 * q)

    b0 = (1.0 - cos_w0) * 0.5
    b1 = 1.0 - cos_w0
    b2 = (1.0 - cos_w0) * 0.5
    a0 = 1.0 + alpha
    a1 = -2.0 * cos_w0
    a2 = 1.0 - alpha
    return np.array([b0 / a0, b1 / a0, b2 / a0, 1.0, a1 / a0, a2 / a0], dtype=np.float64)


def biquad_highpass(freq_hz: float, q: float, sr: float) -> np.ndarray:
    f0 = _clamp_freq(freq_hz, sr)
    q = max(float(q), 0.1)
    w0 = 2.0 * math.pi * f0 / sr
    cos_w0 = math.cos(w0)
    alpha = math.sin(w0) / (2.0 * q)

    b0 = (1.0 + cos_w0) * 0.5
    b1 = -(1.0 + cos_w0)
    b2 = (1.0 + cos_w0) * 0.5
    a0 = 1.0 + alpha
    a1 = -2.0 * cos_w0
    a2 = 1.0 - alpha
    return np.array([b0 / a0, b1 / a0, b2 / a0, 1.0, a1 / a0, a2 / a0], dtype=np.float64)


def biquad_peaking(freq_hz: float, q: float, gain_db: float, sr: float) -> np.ndarray:
    f0 = _clamp_freq(freq_hz, sr)
    q = max(float(q), 0.15)
    a_amp = 10.0 ** (gain_db / 40.0)
    w0 = 2.0 * math.pi * f0 / sr
    cos_w0 = math.cos(w0)
    alpha = math.sin(w0) / (2.0 * q)

    b0 = 1.0 + alpha * a_amp
    b1 = -2.0 * cos_w0
    b2 = 1.0 - alpha * a_amp
    a0 = 1.0 + alpha / a_amp
    a1 = -2.0 * cos_w0
    a2 = 1.0 - alpha / a_amp
    return np.array([b0 / a0, b1 / a0, b2 / a0, 1.0, a1 / a0, a2 / a0], dtype=np.float64)


def biquad_lowshelf(freq_hz: float, gain_db: float, sr: float, slope: float = 0.707) -> np.ndarray:
    f0 = _clamp_freq(freq_hz, sr)
    a_amp = 10.0 ** (gain_db / 40.0)
    w0 = 2.0 * math.pi * f0 / sr
    cos_w0 = math.cos(w0)
    sin_w0 = math.sin(w0)
    alpha = sin_w0 / 2.0 * math.sqrt(max((a_amp + 1.0 / a_amp) * (1.0 / slope - 1.0) + 2.0, 1e-6))
    two_sqrt_a_alpha = 2.0 * math.sqrt(a_amp) * alpha

    b0 = a_amp * ((a_amp + 1.0) - (a_amp - 1.0) * cos_w0 + two_sqrt_a_alpha)
    b1 = 2.0 * a_amp * ((a_amp - 1.0) - (a_amp + 1.0) * cos_w0)
    b2 = a_amp * ((a_amp + 1.0) - (a_amp - 1.0) * cos_w0 - two_sqrt_a_alpha)
    a0 = (a_amp + 1.0) + (a_amp - 1.0) * cos_w0 + two_sqrt_a_alpha
    a1 = -2.0 * ((a_amp - 1.0) + (a_amp + 1.0) * cos_w0)
    a2 = (a_amp + 1.0) + (a_amp - 1.0) * cos_w0 - two_sqrt_a_alpha
    return np.array([b0 / a0, b1 / a0, b2 / a0, 1.0, a1 / a0, a2 / a0], dtype=np.float64)


def biquad_highshelf(freq_hz: float, gain_db: float, sr: float, slope: float = 0.707) -> np.ndarray:
    f0 = _clamp_freq(freq_hz, sr)
    a_amp = 10.0 ** (gain_db / 40.0)
    w0 = 2.0 * math.pi * f0 / sr
    cos_w0 = math.cos(w0)
    sin_w0 = math.sin(w0)
    alpha = sin_w0 / 2.0 * math.sqrt(max((a_amp + 1.0 / a_amp) * (1.0 / slope - 1.0) + 2.0, 1e-6))
    two_sqrt_a_alpha = 2.0 * math.sqrt(a_amp) * alpha

    b0 = a_amp * ((a_amp + 1.0) + (a_amp - 1.0) * cos_w0 + two_sqrt_a_alpha)
    b1 = -2.0 * a_amp * ((a_amp - 1.0) + (a_amp + 1.0) * cos_w0)
    b2 = a_amp * ((a_amp + 1.0) + (a_amp - 1.0) * cos_w0 - two_sqrt_a_alpha)
    a0 = (a_amp + 1.0) - (a_amp - 1.0) * cos_w0 + two_sqrt_a_alpha
    a1 = 2.0 * ((a_amp - 1.0) - (a_amp + 1.0) * cos_w0)
    a2 = (a_amp + 1.0) - (a_amp - 1.0) * cos_w0 - two_sqrt_a_alpha
    return np.array([b0 / a0, b1 / a0, b2 / a0, 1.0, a1 / a0, a2 / a0], dtype=np.float64)


# ---------------------------------------------------------------------------
# Electrical Circuit & Pickup Archetype Definitions (Trademark-Clean)
# ---------------------------------------------------------------------------

@dataclass(frozen=True)
class PickupArchetype:
    id: str
    display_name: str
    family: str
    # Electrical RLC parameters
    inductance_h: float          # Coil inductance L (Henries)
    resistance_ohm: float        # DC coil resistance Rs (Ohms)
    coil_cap_pf: float           # Internal winding capacitance (pF)
    eddy_damping: float          # Magnetic pole/cover eddy-current damping offset
    default_pot_kohm: float      # 250 / 500 / 1000 kOhm
    default_cable_pf: float      # Typical cable capacitance (pF)
    # Position & aperture voicing (minimum-phase biquad bands)
    low_shelf_hz: float
    low_shelf_db: float
    mid_voicing_hz: float
    mid_voicing_q: float
    mid_voicing_db: float
    # Comb-filter / dual-coil aperture notch (0 dB = disabled)
    comb_notch_hz: float = 2000.0
    comb_notch_q: float = 2.5
    comb_notch_db: float = 0.0
    comb_harmonic_db: float = 0.0
    # Dynamic transient & magnetic nonlinearity character
    transient_amount: float = 0.0   # >0 crisp single-coil snap, <0 smooth humbucker attack
    mag_saturation: float = 0.08    # Subtle flux nonlinearity
    even_asymmetry: float = 0.02    # 2nd-harmonic pole-piece asymmetry
    output_level_db: float = 0.0    # Relative pickup output level
    # Acoustic string-sampling position (0.0=Neck, 0.25=Pos4, 0.50=Mid, 0.75=Pos2, 1.0=Bridge)
    position_norm: float = 0.50
    # Magnetic coil aperture width (0.05=Narrow Single-Coil, 0.48=P90, 1.0=Wide Dual-Coil Humbucker)
    aperture_width: float = 0.05


PICKUP_ARCHETYPES: dict[str, PickupArchetype] = {
    "s_style_60s_vintage": PickupArchetype(
        id="s_style_60s_vintage",
        display_name="'62 S-Neck Glass",
        family="Single-Coil",
        inductance_h=2.42,
        resistance_ohm=5950.0,
        coil_cap_pf=118.0,
        eddy_damping=0.02,
        default_pot_kohm=250.0,
        default_cable_pf=450.0,
        low_shelf_hz=155.0,
        low_shelf_db=0.6,
        mid_voicing_hz=580.0,
        mid_voicing_q=0.92,
        mid_voicing_db=-2.6,
        comb_notch_hz=3200.0,
        comb_notch_q=3.0,
        comb_notch_db=0.0,
        transient_amount=0.44,
        mag_saturation=0.055,
        even_asymmetry=0.032,
        output_level_db=-0.6,
        position_norm=0.00,
        aperture_width=0.05,
    ),
    "s_style_pos2_quack": PickupArchetype(
        id="s_style_pos2_quack",
        display_name="S-Pos 2 (B+M)",
        family="Single-Coil",
        inductance_h=1.52,
        resistance_ohm=3100.0,
        coil_cap_pf=185.0,
        eddy_damping=0.05,
        default_pot_kohm=250.0,
        default_cable_pf=450.0,
        low_shelf_hz=165.0,
        low_shelf_db=-1.6,
        mid_voicing_hz=1050.0,
        mid_voicing_q=1.15,
        mid_voicing_db=1.2,
        comb_notch_hz=2650.0,
        comb_notch_q=1.95,
        comb_notch_db=-7.8,
        comb_harmonic_db=-3.2,
        transient_amount=0.46,
        mag_saturation=0.045,
        even_asymmetry=0.024,
        output_level_db=-1.6,
        position_norm=0.75,
        aperture_width=0.05,
    ),
    "t_style_bridge_twang": PickupArchetype(
        id="t_style_bridge_twang",
        display_name="'52 T-Bridge Twang",
        family="Single-Coil",
        inductance_h=2.78,
        resistance_ohm=6950.0,
        coil_cap_pf=102.0,
        eddy_damping=0.025,
        default_pot_kohm=250.0,
        default_cable_pf=400.0,
        low_shelf_hz=145.0,
        low_shelf_db=-2.2,
        mid_voicing_hz=1580.0,
        mid_voicing_q=1.12,
        mid_voicing_db=2.6,
        comb_notch_hz=2600.0,
        comb_notch_q=2.0,
        comb_notch_db=0.0,
        transient_amount=0.54,
        mag_saturation=0.085,
        even_asymmetry=0.038,
        output_level_db=0.4,
        position_norm=1.00,
        aperture_width=0.05,
    ),
    "p90_soapbar": PickupArchetype(
        id="p90_soapbar",
        display_name="P90 Soapbar",
        family="P90",
        inductance_h=5.05,
        resistance_ohm=8200.0,
        coil_cap_pf=135.0,
        eddy_damping=0.07,
        default_pot_kohm=500.0,
        default_cable_pf=450.0,
        low_shelf_hz=200.0,
        low_shelf_db=1.0,
        mid_voicing_hz=860.0,
        mid_voicing_q=0.88,
        mid_voicing_db=2.8,
        comb_notch_hz=2400.0,
        comb_notch_q=2.0,
        comb_notch_db=-1.0,
        transient_amount=0.18,
        mag_saturation=0.12,
        even_asymmetry=0.045,
        output_level_db=1.6,
        position_norm=0.85,
        aperture_width=0.48,
    ),
    "paf_vintage_humbucker": PickupArchetype(
        id="paf_vintage_humbucker",
        display_name="'59 PAF Bridge",
        family="Humbucker",
        inductance_h=4.35,
        resistance_ohm=8100.0,
        coil_cap_pf=145.0,
        eddy_damping=0.13,
        default_pot_kohm=500.0,
        default_cable_pf=450.0,
        low_shelf_hz=205.0,
        low_shelf_db=1.8,
        mid_voicing_hz=640.0,
        mid_voicing_q=0.88,
        mid_voicing_db=1.9,
        comb_notch_hz=4600.0,
        comb_notch_q=1.6,
        comb_notch_db=-3.0,
        transient_amount=-0.16,
        mag_saturation=0.11,
        even_asymmetry=0.022,
        output_level_db=1.9,
        position_norm=1.00,
        aperture_width=1.00,
    ),
    "modern_high_output": PickupArchetype(
        id="modern_high_output",
        display_name="Modern High-Out",
        family="Humbucker",
        inductance_h=6.80,
        resistance_ohm=14800.0,
        coil_cap_pf=160.0,
        eddy_damping=0.12,
        default_pot_kohm=500.0,
        default_cable_pf=450.0,
        low_shelf_hz=140.0,
        low_shelf_db=-1.0,
        mid_voicing_hz=1050.0,
        mid_voicing_q=0.95,
        mid_voicing_db=3.6,
        comb_notch_hz=4100.0,
        comb_notch_q=1.5,
        comb_notch_db=-4.0,
        transient_amount=-0.25,
        mag_saturation=0.16,
        even_asymmetry=0.015,
        output_level_db=3.5,
        position_norm=1.00,
        aperture_width=1.00,
    ),
}


@dataclass
class CircuitControls:
    pot_kohm: float | None = None     # Override 250 / 500 / 1000 kOhm
    cable_pf: float | None = None     # Override 100..1200 pF
    volume: float = 1.0               # 0.0..1.0 virtual guitar volume pot
    tone: float = 1.0                 # 0.0..1.0 virtual guitar tone pot
    amp_input_kohm: float = 1000.0    # Standard 1 MOhm Hi-Z amp input


def compute_rlc_resonance(
    arch: PickupArchetype,
    controls: CircuitControls | None = None,
) -> tuple[float, float]:
    """Compute physical resonant frequency f0 (Hz) and Q from circuit values."""
    ctrl = controls or CircuitControls()
    pot_kohm = ctrl.pot_kohm if ctrl.pot_kohm is not None else arch.default_pot_kohm
    cable_pf = ctrl.cable_pf if ctrl.cable_pf is not None else arch.default_cable_pf

    r_vol = max(pot_kohm, 50.0) * 1000.0
    # Vintage single-coil bridge / standard guitars present ~1x pot + 1 MOhm amp load
    # (Tone pot contributes full load only when rolled down; at 10 it sits behind tone cap)
    tone_load_factor = 0.25 + 0.75 * (1.0 - float(np.clip(ctrl.tone, 0.0, 1.0)))
    r_load = 1.0 / (1.0 / r_vol + tone_load_factor / r_vol + 1.0 / (max(ctrl.amp_input_kohm, 100.0) * 1000.0))

    c_tot = (arch.coil_cap_pf + max(cable_pf, 50.0)) * 1e-12
    l_h = max(arch.inductance_h, 0.3)
    r_s = max(arch.resistance_ohm, 500.0)

    # Volume roll-off adds series impedance slightly damping the resonant peak
    vol_damp = 0.35 * (1.0 - np.clip(ctrl.volume, 0.05, 1.0))

    dc_factor = 1.0 + r_s / r_load
    w0 = math.sqrt(dc_factor / (l_h * c_tot))
    f0 = w0 / (2.0 * math.pi)

    inv_q = (w0 * (r_s * c_tot + l_h / r_load)) / dc_factor + arch.eddy_damping + vol_damp
    q = float(np.clip(1.0 / max(inv_q, 0.12), 0.55, 4.5))
    f0 = float(np.clip(f0, 900.0, 9500.0))
    return f0, q


def morph_archetypes(
    arch_a: PickupArchetype,
    arch_b: PickupArchetype,
    alpha: float,
) -> PickupArchetype:
    """Continuously morph physical circuit & voicing parameters between two pickups."""
    t = float(np.clip(alpha, 0.0, 1.0))
    u = 1.0 - t
    return PickupArchetype(
        id=f"morph_{arch_a.id}_{arch_b.id}_{int(round(t * 100))}",
        display_name=f"{arch_a.display_name} ({int(round(u*100))}%) + {arch_b.display_name} ({int(round(t*100))}%)",
        family="Morph",
        inductance_h=u * arch_a.inductance_h + t * arch_b.inductance_h,
        resistance_ohm=u * arch_a.resistance_ohm + t * arch_b.resistance_ohm,
        coil_cap_pf=u * arch_a.coil_cap_pf + t * arch_b.coil_cap_pf,
        eddy_damping=u * arch_a.eddy_damping + t * arch_b.eddy_damping,
        default_pot_kohm=u * arch_a.default_pot_kohm + t * arch_b.default_pot_kohm,
        default_cable_pf=u * arch_a.default_cable_pf + t * arch_b.default_cable_pf,
        low_shelf_hz=u * arch_a.low_shelf_hz + t * arch_b.low_shelf_hz,
        low_shelf_db=u * arch_a.low_shelf_db + t * arch_b.low_shelf_db,
        mid_voicing_hz=u * arch_a.mid_voicing_hz + t * arch_b.mid_voicing_hz,
        mid_voicing_q=u * arch_a.mid_voicing_q + t * arch_b.mid_voicing_q,
        mid_voicing_db=u * arch_a.mid_voicing_db + t * arch_b.mid_voicing_db,
        comb_notch_hz=u * arch_a.comb_notch_hz + t * arch_b.comb_notch_hz,
        comb_notch_q=u * arch_a.comb_notch_q + t * arch_b.comb_notch_q,
        comb_notch_db=u * arch_a.comb_notch_db + t * arch_b.comb_notch_db,
        comb_harmonic_db=u * arch_a.comb_harmonic_db + t * arch_b.comb_harmonic_db,
        transient_amount=u * arch_a.transient_amount + t * arch_b.transient_amount,
        mag_saturation=u * arch_a.mag_saturation + t * arch_b.mag_saturation,
        even_asymmetry=u * arch_a.even_asymmetry + t * arch_b.even_asymmetry,
        output_level_db=u * arch_a.output_level_db + t * arch_b.output_level_db,
    )


def build_pickup_sos(
    arch: PickupArchetype,
    sr: float,
    controls: CircuitControls | None = None,
) -> np.ndarray:
    """Build the minimum-phase biquad cascade (SOS) for a pickup + circuit."""
    ctrl = controls or CircuitControls()
    f0, q = compute_rlc_resonance(arch, ctrl)

    sections = [
        biquad_highpass(35.0, 0.707, sr),  # Sub-sonic / DC protection
        biquad_lowshelf(arch.low_shelf_hz, arch.low_shelf_db, sr, slope=0.75),
        biquad_peaking(arch.mid_voicing_hz, arch.mid_voicing_q, arch.mid_voicing_db, sr),
        biquad_lowpass(f0, q, sr),
    ]

    if abs(arch.comb_notch_db) > 0.05:
        sections.append(biquad_peaking(arch.comb_notch_hz, arch.comb_notch_q, arch.comb_notch_db, sr))
        if abs(arch.comb_harmonic_db) > 0.05 and arch.comb_notch_hz * 2.0 < 0.42 * sr:
            sections.append(
                biquad_peaking(arch.comb_notch_hz * 2.0, arch.comb_notch_q * 1.15, arch.comb_harmonic_db, sr)
            )

    # Virtual guitar tone control (RC low-pass sweep when tone < 0.99)
    tone = float(np.clip(ctrl.tone, 0.0, 1.0))
    if tone < 0.99:
        tone_fc = 420.0 * ((12000.0 / 420.0) ** tone)
        sections.append(biquad_lowpass(tone_fc, 0.65, sr))

    return np.vstack(sections)


def pickup_magnitude_db(
    arch: PickupArchetype,
    freqs_hz: np.ndarray,
    sr: float,
    controls: CircuitControls | None = None,
) -> np.ndarray:
    sos = build_pickup_sos(arch, sr, controls)
    _, h = sosfreqz(sos, worN=freqs_hz, fs=sr)
    return 20.0 * np.log10(np.maximum(np.abs(h), 1e-9))


def apply_causal_transient_shaper(
    x: np.ndarray,
    sr: float,
    amount: float,
    fast_attack_ms: float = 2.5,
    fast_release_ms: float = 22.0,
    slow_attack_ms: float = 35.0,
    slow_release_ms: float = 110.0,
) -> np.ndarray:
    """Zero-latency causal dual-envelope transient shaper (C++ portable)."""
    if abs(amount) < 1e-4:
        return x.astype(np.float32, copy=True)

    abs_x = np.abs(x.astype(np.float64, copy=False))
    # Vectorized causal IIR envelope approximation via single-pole smoothing
    # (exact sample-by-sample attack/release is identical in C++ dsp_core)
    a_fast_a = math.exp(-1.0 / max(sr * fast_attack_ms * 1e-3, 1.0))
    a_fast_r = math.exp(-1.0 / max(sr * fast_release_ms * 1e-3, 1.0))
    a_slow_a = math.exp(-1.0 / max(sr * slow_attack_ms * 1e-3, 1.0))
    a_slow_r = math.exp(-1.0 / max(sr * slow_release_ms * 1e-3, 1.0))

    # Downsample envelope update by 8 samples for fast Python research speed
    # (at 48 kHz -> 6 kHz envelope control rate, still <0.17 ms resolution)
    stride = 8
    n = len(abs_x)
    n_ds = (n + stride - 1) // stride
    padded = np.zeros(n_ds * stride, dtype=np.float64)
    padded[:n] = abs_x
    peaks = padded.reshape(n_ds, stride).max(axis=1)

    af_a = a_fast_a ** stride
    af_r = a_fast_r ** stride
    as_a = a_slow_a ** stride
    as_r = a_slow_r ** stride

    env_fast = np.empty(n_ds, dtype=np.float64)
    env_slow = np.empty(n_ds, dtype=np.float64)
    ef = 0.0
    es = 0.0
    for i in range(n_ds):
        v = peaks[i]
        ef = (af_a * ef + (1.0 - af_a) * v) if v > ef else (af_r * ef + (1.0 - af_r) * v)
        es = (as_a * es + (1.0 - as_a) * v) if v > es else (as_r * es + (1.0 - as_r) * v)
        env_fast[i] = ef
        env_slow[i] = es

    # Noise-floor gate: do not modulate quiet silence below -55 dBFS
    gate = np.clip((env_fast - 1.8e-3) / 6.0e-3, 0.0, 1.0)
    ratio = (env_fast - env_slow) / (env_slow + 4e-3)
    transient_delta = np.clip(ratio, -0.5, 1.5) * gate
    gain_ds = np.clip(1.0 + amount * 0.55 * transient_delta, 0.65, 1.65)
    gain = np.repeat(gain_ds, stride)[:n]
    return (x * gain).astype(np.float32)


def apply_magnetic_nonlinearity(
    x: np.ndarray,
    saturation: float,
    even_asymmetry: float = 0.02,
    sr: float = 48000.0,
) -> np.ndarray:
    """Subtle level-dependent pole-piece magnetic saturation (zero noise-floor lift)."""
    if saturation <= 1e-5 and abs(even_asymmetry) <= 1e-5:
        return x.astype(np.float32, copy=True)

    xf = x.astype(np.float64, copy=False)
    drive = 1.0 + 3.2 * saturation
    # Pure odd soft compression normalized to unity small-signal slope -> 0 dB noise lift
    y = np.tanh(drive * xf) / drive
    if abs(even_asymmetry) > 1e-5:
        # Gentle 2nd-harmonic magnetic asymmetry + DC block
        y = y + even_asymmetry * (xf * xf)
        hp = biquad_highpass(20.0, 0.707, sr).reshape(1, 6)
        y = sosfilt(hp, y)
    return y.astype(np.float32)


def simulate_complex_physical_target(
    neutral_di: np.ndarray,
    target: PickupArchetype,
    sr: float,
    controls: CircuitControls | None = None,
) -> np.ndarray:
    """Higher-order physical ground-truth simulator for Phase 1 benchmarking.

    Includes phenomena beyond a static linear biquad chain:
    - True RLC + position voicing
    - Frequency-dependent magnetic hysteresis / eddy-current upper-harmonic bloom
    - Dynamic pick-transient attack nonlinearities (string-to-pole proximity)
    - Slight output level scaling
    """
    ctrl = controls or CircuitControls()
    x = neutral_di.astype(np.float64, copy=False)

    # 1. String-to-pole proximity nonlinearity (happens BEFORE coil inductance!)
    # Loud transients experience slightly stronger flux compression and even/odd harmonics
    prox_drive = 1.2 + 4.0 * target.mag_saturation
    x_prox = np.tanh(prox_drive * x) / prox_drive + (1.35 * target.even_asymmetry) * (x * x)

    # 2. High-frequency pick-attack harmonic exciter (simulates pole eddy/string scrape)
    # Only activates on active loud attack bursts (> -38 dBFS) so silence stays noiseless
    hp_exc = biquad_highpass(1600.0, 0.707, sr).reshape(1, 6)
    hi_band = sosfilt(hp_exc, x_prox)
    hi_env = np.abs(hi_band)
    exc_gate = np.clip((hi_env - 0.008) / 0.04, 0.0, 1.0)
    # Single coils produce brighter upper harmonic chime; humbuckers slightly warmer 2nd/3rd
    chime_amt = 0.14 if target.family == "Single-Coil" else (0.10 if target.family == "P90" else 0.06)
    hi_harmonics = chime_amt * exc_gate * (np.tanh(5.0 * hi_band) - 3.5 * hi_band / 5.0)

    # 3. Core RLC + Position + Aperture + Tone filter
    sos = build_pickup_sos(target, sr, ctrl)
    y = sosfilt(sos, x_prox + hi_harmonics)

    # 4. Transient envelope shaping (coil inductance & aperture attack response)
    y = apply_causal_transient_shaper(y, sr, amount=target.transient_amount * 1.15)

    # 5. Subtle post-coil dynamic warmth + volume/level scaling
    y = apply_magnetic_nonlinearity(y, saturation=target.mag_saturation * 0.6, even_asymmetry=target.even_asymmetry * 0.5, sr=sr)
    level = (10.0 ** (target.output_level_db / 20.0)) * float(np.clip(ctrl.volume, 0.0, 1.0))
    return (y * level).astype(np.float32)


def simulate_unknown_source_guitar(
    raw_di: np.ndarray,
    sr: float,
    rng: np.random.Generator,
) -> tuple[np.ndarray, dict]:
    """Apply randomized realistic source-pickup coloration for cross-guitar tests."""
    source_f0 = float(rng.uniform(1950.0, 4900.0))
    source_q = float(rng.uniform(1.05, 2.75))
    low_tilt = float(rng.uniform(-3.0, 3.0))
    mid_bump = float(rng.uniform(-2.5, 2.5))
    mid_hz = float(rng.uniform(450.0, 1300.0))
    gain_db = float(rng.uniform(-5.0, 5.0))

    sos = np.vstack([
        biquad_highpass(35.0, 0.707, sr),
        biquad_lowshelf(200.0, low_tilt, sr, slope=0.75),
        biquad_peaking(mid_hz, 0.9, mid_bump, sr),
        biquad_lowpass(source_f0, source_q, sr),
    ])
    colored = sosfilt(sos, raw_di.astype(np.float64)) * (10.0 ** (gain_db / 20.0))
    meta = {
        "source_f0_hz": round(source_f0, 1),
        "source_q": round(source_q, 2),
        "low_tilt_db": round(low_tilt, 2),
        "mid_bump_db": round(mid_bump, 2),
        "mid_hz": round(mid_hz, 1),
        "gain_db": round(gain_db, 2),
    }
    return colored.astype(np.float32), meta
