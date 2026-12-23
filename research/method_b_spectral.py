#!/usr/bin/env python3
"""OpenPickup — Method B: Source Compensation + Minimum-Phase Spectral Matching.

Represents pure linear minimum-phase spectral matching (cepstral minimum-phase
FIR filter derived from target vs neutral magnitude response, clamped to +/-12 dB
with high-frequency noise-floor regularization).

Used in Phase 1 benchmarking to quantify the exact limitations of linear EQ
matching vs physical transient/nonlinear DSP (Method A) and hybrid neural
residual processing (Method C).
"""

from __future__ import annotations

from dataclasses import dataclass
import numpy as np
from scipy.signal import lfilter

from calibration import (
    CalibrationProfile,
    apply_source_compensation,
    get_default_source_profile,
)
from pickup_physics import (
    CircuitControls,
    PICKUP_ARCHETYPES,
    PickupArchetype,
    pickup_magnitude_db,
)


def design_minphase_fir_from_mag_db(
    mag_db_half: np.ndarray,
    num_taps: int = 256,
) -> np.ndarray:
    """Construct a causal minimum-phase FIR via the real cepstrum method.

    Parameters
    ----------
    mag_db_half : np.ndarray
        Desired magnitude response in dB on the rFFT grid (0 .. Nyquist, len = N/2 + 1).
    num_taps : int
        Length of truncated minimum-phase FIR kernel (0 algorithmic lookahead).
    """
    n_half = len(mag_db_half)
    n_fft = (n_half - 1) * 2
    mag_lin = 10.0 ** (np.clip(mag_db_half, -36.0, 12.0) / 20.0)
    log_mag = np.log(np.maximum(mag_lin, 1e-6))

    # Full symmetric log-magnitude spectrum
    log_full = np.concatenate([log_mag, log_mag[-2:0:-1]])
    cepstrum = np.real(np.fft.ifft(log_full))

    # Minimum-phase lifter: keep DC & Nyquist at 1x, double positive quefrencies, zero negative
    win = np.zeros(n_fft, dtype=np.float64)
    win[0] = 1.0
    win[1 : n_fft // 2] = 2.0
    win[n_fft // 2] = 1.0
    min_phase_cep = cepstrum * win

    min_phase_spec = np.exp(np.fft.fft(min_phase_cep))
    ir = np.real(np.fft.ifft(min_phase_spec))[:num_taps]

    # Smooth half-Hann tail taper on the final 25% of taps to prevent truncation ripple
    taper_len = max(8, num_taps // 4)
    taper = 0.5 * (1.0 + np.cos(np.linspace(0.0, np.pi, taper_len)))
    ir[-taper_len:] *= taper
    return ir.astype(np.float64)


@dataclass
class MethodBConfig:
    target_id: str = "s_style_60s_vintage"
    source_match: float = 1.0
    apply_level_norm: bool = True
    num_taps: int = 256
    fft_size: int = 2048
    circuit: CircuitControls | None = None


class MethodBProcessor:
    """Linear minimum-phase spectral matching pickup transformer."""

    name = "Method B (Min-Phase Spectral Matching FIR)"
    latency_samples = 0  # Minimum-phase causal FIR has 0 lookahead latency

    def __init__(self, config: MethodBConfig | None = None):
        self.config = config or MethodBConfig()
        self._fir_cache: dict[tuple[str, float, int], np.ndarray] = {}

    def _get_fir(self, target: PickupArchetype, sr: float) -> np.ndarray:
        key = (target.id, float(sr), self.config.num_taps)
        if key not in self._fir_cache:
            freqs = np.fft.rfftfreq(self.config.fft_size, d=1.0 / sr)
            mag_db = pickup_magnitude_db(target, freqs, sr, self.config.circuit)
            # High-frequency noise-floor safety roll-off above 8.5 kHz
            hf_guard = np.where(freqs > 8500.0, -18.0 * np.log2(np.maximum(freqs / 8500.0, 1.0)), 0.0)
            mag_db = np.clip(mag_db + hf_guard, -42.0, 12.0)
            self._fir_cache[key] = design_minphase_fir_from_mag_db(mag_db, num_taps=self.config.num_taps)
        return self._fir_cache[key]

    def process(
        self,
        di_audio: np.ndarray,
        sr: float,
        source_profile: CalibrationProfile | None = None,
    ) -> np.ndarray:
        profile = source_profile or get_default_source_profile("default_neutral")
        target = PICKUP_ARCHETYPES[self.config.target_id]
        ctrl = self.config.circuit or CircuitControls()

        # 1. Optional Source Compensation
        x_neut = apply_source_compensation(
            di_audio,
            sr,
            profile=profile,
            source_match=self.config.source_match,
            apply_level_norm=self.config.apply_level_norm,
        )

        # 2. Causal Minimum-Phase Spectral Matching FIR
        fir = self._get_fir(target, sr)
        y = lfilter(fir, [1.0], x_neut.astype(np.float64))

        # 3. Relative output level
        out_gain = (10.0 ** (target.output_level_db / 20.0)) * float(np.clip(ctrl.volume, 0.0, 1.0))
        return (y * out_gain).astype(np.float32)
