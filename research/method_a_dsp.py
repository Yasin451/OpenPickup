#!/usr/bin/env python3
"""OpenPickup — Method A: Physical RLC + Comb-Filter + Dynamic Transient DSP.

Zero-latency (0 samples), 100% C++20-portable physical modeling chain:
  1. Optional Source Compensation (Default Preset / Off-Direct / Calibrated)
  2. Target Physical Pickup RLC Resonance + Position/Aperture Comb Voicing + Circuit
  3. Zero-Latency Causal Dual-Envelope Transient Shaper (noise-gated)
  4. Subtle Pole-Piece Magnetic Saturation (0 dB noise-floor lift)
  5. Relative Pickup Output Level + Virtual Volume Pot
"""

from __future__ import annotations

from dataclasses import dataclass
import numpy as np
from scipy.signal import sosfilt

from calibration import (
    CalibrationProfile,
    apply_source_compensation,
    get_default_source_profile,
)
from pickup_physics import (
    CircuitControls,
    PICKUP_ARCHETYPES,
    PickupArchetype,
    apply_causal_transient_shaper,
    apply_magnetic_nonlinearity,
    build_pickup_sos,
    morph_archetypes,
)


@dataclass
class MethodAConfig:
    target_id: str = "s_style_60s_vintage"
    morph_target_id: str | None = None
    morph_alpha: float = 0.0
    source_match: float = 1.0
    apply_level_norm: bool = True
    circuit: CircuitControls | None = None


class MethodAProcessor:
    """Pure physical DSP pickup & circuit transformer (0-sample latency)."""

    name = "Method A (Physical RLC + Comb + Transient DSP)"
    latency_samples = 0

    def __init__(self, config: MethodAConfig | None = None):
        self.config = config or MethodAConfig()

    def _resolve_target(self) -> PickupArchetype:
        arch_a = PICKUP_ARCHETYPES[self.config.target_id]
        if self.config.morph_target_id and self.config.morph_alpha > 1e-4:
            arch_b = PICKUP_ARCHETYPES[self.config.morph_target_id]
            return morph_archetypes(arch_a, arch_b, self.config.morph_alpha)
        return arch_a

    def process(
        self,
        di_audio: np.ndarray,
        sr: float,
        source_profile: CalibrationProfile | None = None,
    ) -> np.ndarray:
        profile = source_profile or get_default_source_profile("default_neutral")
        target = self._resolve_target()
        ctrl = self.config.circuit or CircuitControls()

        # 1. Optional Source Compensation (Default / Off / Calibrated)
        x_neut = apply_source_compensation(
            di_audio,
            sr,
            profile=profile,
            source_match=self.config.source_match,
            apply_level_norm=self.config.apply_level_norm,
        )

        # 2. Target Physical RLC + Position/Aperture Comb + Virtual Tone/Circuit
        sos = build_pickup_sos(target, sr, ctrl)
        y = sosfilt(sos, x_neut.astype(np.float64)).astype(np.float32)

        # 3. Dynamic Pick-Attack Transient Shaper (noise-floor gated, 0 latency)
        y = apply_causal_transient_shaper(y, sr, amount=target.transient_amount)

        # 4. Subtle Magnetic Flux Nonlinearity (unity slope at 0 -> 0 dB hiss lift)
        y = apply_magnetic_nonlinearity(
            y,
            saturation=target.mag_saturation,
            even_asymmetry=target.even_asymmetry,
            sr=sr,
        )

        # 5. Relative Pickup Output Level + Virtual Volume Pot
        out_gain = (10.0 ** (target.output_level_db / 20.0)) * float(np.clip(ctrl.volume, 0.0, 1.0))
        return (y * out_gain).astype(np.float32)
