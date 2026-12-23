#!/usr/bin/env python3
"""OpenPickup — Open Pickup Model (.opm) Exporter & Parity Fixture Generator (21 Models).

Exports all 21 trademark-clean OpenPickup models (.opm JSON v1.0) into `models/`:
  - 9 Single-Coil & P90 models (Single Vintage, Hot, Modern, Active, T-Bridge, T-Neck,
    Neck+Mid, Bridge+Mid, P90 Soapbar)
  - 9 Humbucker models (Vintage Bucker, Classic Bucker, Modern Bucker, Active Bucker,
    Rails Bucker, Bright Bucker, Wide Bucker, Warm Jazz, Split Bucker)
  - 3 Acoustic & Piezo models (Dreadnought, Studio Acoustic, Piezo Sparkle)

Each model includes acoustically derived 2D Pickup Map coordinates (`map_position`),
clean-room RLC/comb/transient/magnetic physics, and trained Causal RTNeural GRU-16 weights.
"""

from __future__ import annotations

import json
import math
from pathlib import Path
import sys

import numpy as np
from scipy.signal import sosfilt, sosfreqz

RESEARCH_DIR = Path(__file__).resolve().parent
if str(RESEARCH_DIR) not in sys.path:
    sys.path.insert(0, str(RESEARCH_DIR))

from calibration import REFERENCE_LTAS_FREQS, fit_neutralizer_bands
from method_c_hybrid import load_from_rtneural_json
from pickup_physics import (
    CircuitControls,
    PICKUP_ARCHETYPES,
    PickupArchetype,
    apply_magnetic_nonlinearity,
    build_pickup_sos,
)


# ---------------------------------------------------------------------------
# Full 21-Model Library (Clean-Room Physics + Acoustic 2D Map Coordinates)
# ---------------------------------------------------------------------------

MODEL_LIBRARY: dict[str, dict] = {
    # =======================================================================
    # 0..8 — Single-Coil & P90 Family (Flagship S-Style & T-Style Lineup!)
    # =======================================================================
    "single_vintage_60s": {
        "name": "'62 S-Neck Glass",
        "family": "Single-Coil",
        "description": "Iconic '60s Alnico V glassy neck single-coil with hollow bell scoop, piano lows, and shimmering 4.3 kHz chime.",
        "map_position": {"x": 0.36, "y": 0.89, "enabled": True},
        "archetype": PICKUP_ARCHETYPES["s_style_60s_vintage"],
        "neural_source": "single_vintage_60s",
        "fallback_neural": "s_style_60s_vintage",
        "body": {"type": "solid", "default_mix": 0.0, "modes": []},
    },
    "single_modern": {
        "name": "'54 S-Neck Bell",
        "family": "Single-Coil",
        "description": "Vintage '50s staggered Alnico III/V maple-neck single-coil with airy 4.7 kHz bell sparkle and crisp percussive snap.",
        "map_position": {"x": 0.44, "y": 0.80, "enabled": True},
        "archetype": PickupArchetype(
            id="single_modern",
            display_name="'54 S-Neck Bell",
            family="Single-Coil",
            inductance_h=2.08,
            resistance_ohm=5650.0,
            coil_cap_pf=104.0,
            eddy_damping=0.018,
            default_pot_kohm=250.0,
            default_cable_pf=450.0,
            low_shelf_hz=155.0,
            low_shelf_db=-0.4,
            mid_voicing_hz=640.0,
            mid_voicing_q=0.95,
            mid_voicing_db=-2.8,
            comb_notch_hz=3800.0,
            comb_notch_q=2.5,
            comb_notch_db=0.0,
            transient_amount=0.48,
            mag_saturation=0.048,
            even_asymmetry=0.034,
            output_level_db=-0.8,
            position_norm=0.00,
            aperture_width=0.05,
        ),
        "neural_source": "single_modern",
        "fallback_neural": "s_style_60s_vintage",
        "body": {"type": "solid", "default_mix": 0.0, "modes": []},
    },
    "single_hot": {
        "name": "S-Middle Woody",
        "family": "Single-Coil",
        "description": "Classic Pos 3 middle single-coil calibrated from real 5-way captures: woody 1.05 kHz rhythm punch and tight snap.",
        "map_position": {"x": 0.27, "y": 0.62, "enabled": True},
        "archetype": PickupArchetype(
            id="single_hot",
            display_name="S-Middle Woody",
            family="Single-Coil",
            inductance_h=2.55,
            resistance_ohm=6250.0,
            coil_cap_pf=116.0,
            eddy_damping=0.035,
            default_pot_kohm=250.0,
            default_cable_pf=450.0,
            low_shelf_hz=175.0,
            low_shelf_db=-0.6,
            mid_voicing_hz=1050.0,
            mid_voicing_q=1.05,
            mid_voicing_db=1.4,
            comb_notch_hz=2100.0,
            comb_notch_q=2.1,
            comb_notch_db=-2.2,
            transient_amount=0.40,
            mag_saturation=0.068,
            even_asymmetry=0.028,
            output_level_db=-0.2,
            position_norm=0.50,
            aperture_width=0.05,
        ),
        "neural_source": "single_hot",
        "fallback_neural": "s_style_60s_vintage",
        "body": {"type": "solid", "default_mix": 0.0, "modes": []},
    },
    "single_active": {
        "name": "S-Bridge Bite",
        "family": "Single-Coil",
        "description": "Classic cutting S-Style bridge single-coil with lean tight lows, bold 1.45 kHz punch, and glassy Alnico attack.",
        "map_position": {"x": 0.20, "y": 0.77, "enabled": True},
        "archetype": PickupArchetype(
            id="single_active",
            display_name="S-Bridge Bite",
            family="Single-Coil",
            inductance_h=2.72,
            resistance_ohm=6550.0,
            coil_cap_pf=114.0,
            eddy_damping=0.032,
            default_pot_kohm=250.0,
            default_cable_pf=450.0,
            low_shelf_hz=150.0,
            low_shelf_db=-1.6,
            mid_voicing_hz=1450.0,
            mid_voicing_q=1.02,
            mid_voicing_db=2.2,
            comb_notch_hz=5200.0,
            comb_notch_q=2.0,
            comb_notch_db=0.0,
            transient_amount=0.44,
            mag_saturation=0.075,
            even_asymmetry=0.030,
            output_level_db=0.2,
            position_norm=1.00,
            aperture_width=0.05,
        ),
        "neural_source": "single_active",
        "fallback_neural": "s_style_60s_vintage",
        "body": {"type": "solid", "default_mix": 0.0, "modes": []},
    },
    "single_twang_bridge": {
        "name": "'52 T-Bridge Twang",
        "family": "Single-Coil",
        "description": "Legendary steel-baseplate T-Style bridge single-coil with explosive pick spank, stinging 1.58 kHz twang, and tight bass.",
        "map_position": {"x": 0.58, "y": 0.85, "enabled": True},
        "archetype": PICKUP_ARCHETYPES["t_style_bridge_twang"],
        "neural_source": "single_twang_bridge",
        "fallback_neural": "t_style_bridge_twang",
        "body": {"type": "solid", "default_mix": 0.0, "modes": []},
    },
    "single_twang_neck": {
        "name": "T-Neck Chrome",
        "family": "Single-Coil",
        "description": "Iconic chrome-covered narrow T-Style neck single-coil with warm woody 430 Hz bell chime and silky vocal clarity.",
        "map_position": {"x": 0.13, "y": 0.56, "enabled": True},
        "archetype": PickupArchetype(
            id="single_twang_neck",
            display_name="T-Neck Chrome",
            family="Single-Coil",
            inductance_h=2.55,
            resistance_ohm=7100.0,
            coil_cap_pf=142.0,
            eddy_damping=0.14,
            default_pot_kohm=250.0,
            default_cable_pf=450.0,
            low_shelf_hz=200.0,
            low_shelf_db=1.2,
            mid_voicing_hz=440.0,
            mid_voicing_q=0.88,
            mid_voicing_db=1.2,
            comb_notch_hz=4700.0,
            comb_notch_q=1.8,
            comb_notch_db=-1.8,
            transient_amount=0.28,
            mag_saturation=0.06,
            even_asymmetry=0.028,
            output_level_db=-0.6,
            position_norm=0.00,
            aperture_width=0.08,
        ),
        "neural_source": "single_twang_neck",
        "fallback_neural": "s_style_60s_vintage",
        "body": {"type": "solid", "default_mix": 0.0, "modes": []},
    },
    "single_neck_mid": {
        "name": "S-Pos 4 (N+M)",
        "family": "Single-Coil",
        "description": "Real 5-way calibrated Neck + Middle parallel quack with deep hollow 1.9 kHz comb notch and sparkling 4.8 kHz air.",
        "map_position": {"x": 0.41, "y": 0.14, "enabled": True},
        "archetype": PickupArchetype(
            id="single_neck_mid",
            display_name="S-Pos 4 (N+M)",
            family="Single-Coil",
            inductance_h=1.58,
            resistance_ohm=3150.0,
            coil_cap_pf=190.0,
            eddy_damping=0.055,
            default_pot_kohm=250.0,
            default_cable_pf=450.0,
            low_shelf_hz=185.0,
            low_shelf_db=0.5,
            mid_voicing_hz=760.0,
            mid_voicing_q=1.1,
            mid_voicing_db=-1.6,
            comb_notch_hz=1900.0,
            comb_notch_q=1.65,
            comb_notch_db=-8.5,
            comb_harmonic_db=-4.2,
            transient_amount=0.45,
            mag_saturation=0.045,
            even_asymmetry=0.025,
            output_level_db=-1.5,
            position_norm=0.25,
            aperture_width=0.05,
        ),
        "neural_source": "single_neck_mid",
        "fallback_neural": "s_style_pos2_quack",
        "body": {"type": "solid", "default_mix": 0.0, "modes": []},
    },
    "single_bridge_mid": {
        "name": "S-Pos 2 (B+M)",
        "family": "Single-Coil",
        "description": "Real 5-way calibrated Bridge + Middle funky quack with sharp 2.65 kHz out-of-phase comb notch and crisp chime.",
        "map_position": {"x": 0.23, "y": 0.23, "enabled": True},
        "archetype": PICKUP_ARCHETYPES["s_style_pos2_quack"],
        "neural_source": "single_bridge_mid",
        "fallback_neural": "s_style_pos2_quack",
        "body": {"type": "solid", "default_mix": 0.0, "modes": []},
    },
    "p90_vintage": {
        "name": "P90 Soapbar",
        "family": "Single-Coil",
        "description": "Wide flat single-coil growl with snarly 860 Hz midrange bite and rich pick-driven saturation.",
        "map_position": {"x": 0.28, "y": 0.43, "enabled": True},
        "archetype": PICKUP_ARCHETYPES["p90_soapbar"],
        "neural_source": "p90_vintage",
        "fallback_neural": "p90_soapbar",
        "body": {"type": "solid", "default_mix": 0.0, "modes": []},
    },

    # =======================================================================
    # 9..17 — Humbucker Family (9 Varieties, Position-Aware!)
    # =======================================================================
    "hb_vintage_paf": {
        "name": "'59 PAF Bridge",
        "family": "Humbucker",
        "description": "Classic low-wind '59 dual-coil bridge humbucker with airy 3.15 kHz bloom, vocal mids, and warm aperture roll-off.",
        "map_position": {"x": 0.46, "y": 0.49, "enabled": True},
        "archetype": PICKUP_ARCHETYPES["paf_vintage_humbucker"],
        "neural_source": "hb_vintage_paf",
        "fallback_neural": "paf_vintage_humbucker",
        "body": {"type": "solid", "default_mix": 0.0, "modes": []},
    },
    "hb_classic_rock": {
        "name": "Classic Rock HB",
        "family": "Humbucker",
        "description": "Medium-hot Alnico V open bridge humbucker with tight crunch lows and bold 960 Hz classic rock punch.",
        "map_position": {"x": 0.62, "y": 0.44, "enabled": True},
        "archetype": PickupArchetype(
            id="hb_classic_rock",
            display_name="Classic Rock HB",
            family="Humbucker",
            inductance_h=5.35,
            resistance_ohm=9600.0,
            coil_cap_pf=145.0,
            eddy_damping=0.11,
            default_pot_kohm=500.0,
            default_cable_pf=450.0,
            low_shelf_hz=185.0,
            low_shelf_db=1.2,
            mid_voicing_hz=960.0,
            mid_voicing_q=0.95,
            mid_voicing_db=2.4,
            comb_notch_hz=4500.0,
            comb_notch_q=1.6,
            comb_notch_db=-2.8,
            transient_amount=-0.08,
            mag_saturation=0.13,
            even_asymmetry=0.028,
            output_level_db=2.4,
            position_norm=1.00,
            aperture_width=1.00,
        ),
        "neural_source": "hb_classic_rock",
        "fallback_neural": "paf_vintage_humbucker",
        "body": {"type": "solid", "default_mix": 0.0, "modes": []},
    },
    "hb_modern_high": {
        "name": "Modern High-Out",
        "family": "Humbucker",
        "description": "High-inductance passive zebra bridge humbucker with surgical palm-mute tightness and singing 1.1 kHz lead push.",
        "map_position": {"x": 0.74, "y": 0.25, "enabled": True},
        "archetype": PICKUP_ARCHETYPES["modern_high_output"],
        "neural_source": "hb_modern_high",
        "fallback_neural": "modern_high_output",
        "body": {"type": "solid", "default_mix": 0.0, "modes": []},
    },
    "hb_active_ceramic": {
        "name": "Active Ceramic",
        "family": "Humbucker",
        "description": "Low-impedance active ceramic dual-coil bridge with razor-tight lows, compressed attack, and high-gain clarity.",
        "map_position": {"x": 0.89, "y": 0.20, "enabled": True},
        "archetype": PickupArchetype(
            id="hb_active_ceramic",
            display_name="Active Ceramic",
            family="Humbucker",
            inductance_h=1.90,
            resistance_ohm=2000.0,
            coil_cap_pf=110.0,
            eddy_damping=0.22,
            default_pot_kohm=1000.0,
            default_cable_pf=200.0,
            low_shelf_hz=125.0,
            low_shelf_db=-2.8,
            mid_voicing_hz=1380.0,
            mid_voicing_q=0.92,
            mid_voicing_db=3.0,
            comb_notch_hz=5500.0,
            comb_notch_q=1.8,
            comb_notch_db=-1.5,
            transient_amount=0.18,
            mag_saturation=0.18,
            even_asymmetry=0.008,
            output_level_db=4.2,
            position_norm=1.00,
            aperture_width=0.95,
        ),
        "neural_source": "hb_active_ceramic",
        "fallback_neural": "modern_high_output",
        "body": {"type": "solid", "default_mix": 0.0, "modes": []},
    },
    "hb_dual_rails": {
        "name": "Dual Rails HB",
        "family": "Humbucker",
        "description": "Twin steel-blade rail humbucker with narrow magnetic aperture, even string balance, and tight shred focus.",
        "map_position": {"x": 0.79, "y": 0.42, "enabled": True},
        "archetype": PickupArchetype(
            id="hb_dual_rails",
            display_name="Dual Rails HB",
            family="Humbucker",
            inductance_h=4.75,
            resistance_ohm=11200.0,
            coil_cap_pf=128.0,
            eddy_damping=0.09,
            default_pot_kohm=500.0,
            default_cable_pf=400.0,
            low_shelf_hz=145.0,
            low_shelf_db=-1.6,
            mid_voicing_hz=1280.0,
            mid_voicing_q=1.05,
            mid_voicing_db=2.8,
            comb_notch_hz=5800.0,
            comb_notch_q=2.1,
            comb_notch_db=-1.4,
            transient_amount=0.15,
            mag_saturation=0.14,
            even_asymmetry=0.015,
            output_level_db=2.9,
            position_norm=1.00,
            aperture_width=0.80,
        ),
        "neural_source": "hb_dual_rails",
        "fallback_neural": "modern_high_output",
        "body": {"type": "solid", "default_mix": 0.0, "modes": []},
    },
    "hb_bright_filter": {
        "name": "Bright Filter HB",
        "family": "Humbucker",
        "description": "Low-inductance twin-coil filter humbucker with shimmering 4.45 kHz rockabilly jangle and woody snap.",
        "map_position": {"x": 0.76, "y": 0.79, "enabled": True},
        "archetype": PickupArchetype(
            id="hb_bright_filter",
            display_name="Bright Filter HB",
            family="Humbucker",
            inductance_h=2.55,
            resistance_ohm=4300.0,
            coil_cap_pf=115.0,
            eddy_damping=0.07,
            default_pot_kohm=500.0,
            default_cable_pf=400.0,
            low_shelf_hz=170.0,
            low_shelf_db=-1.4,
            mid_voicing_hz=1650.0,
            mid_voicing_q=0.95,
            mid_voicing_db=1.8,
            comb_notch_hz=4900.0,
            comb_notch_q=1.9,
            comb_notch_db=-1.8,
            transient_amount=0.28,
            mag_saturation=0.07,
            even_asymmetry=0.020,
            output_level_db=0.4,
            position_norm=0.85,
            aperture_width=0.65,
        ),
        "neural_source": "hb_bright_filter",
        "fallback_neural": "t_style_bridge_twang",
        "body": {"type": "solid", "default_mix": 0.0, "modes": []},
    },
    "hb_wide_range": {
        "name": "Wide Range Neck",
        "family": "Humbucker",
        "description": "Expanded staggered-pole neck dual-coil with piano-like chime, broad dynamic clarity, and full low-end weight.",
        "map_position": {"x": 0.73, "y": 0.58, "enabled": True},
        "archetype": PickupArchetype(
            id="hb_wide_range",
            display_name="Wide Range Neck",
            family="Humbucker",
            inductance_h=3.65,
            resistance_ohm=8200.0,
            coil_cap_pf=125.0,
            eddy_damping=0.10,
            default_pot_kohm=500.0,
            default_cable_pf=450.0,
            low_shelf_hz=185.0,
            low_shelf_db=0.8,
            mid_voicing_hz=780.0,
            mid_voicing_q=0.82,
            mid_voicing_db=-0.6,
            comb_notch_hz=4200.0,
            comb_notch_q=1.6,
            comb_notch_db=-2.2,
            transient_amount=0.12,
            mag_saturation=0.085,
            even_asymmetry=0.024,
            output_level_db=1.1,
            position_norm=0.10,
            aperture_width=0.75,
        ),
        "neural_source": "hb_wide_range",
        "fallback_neural": "paf_vintage_humbucker",
        "body": {"type": "solid", "default_mix": 0.0, "modes": []},
    },
    "hb_jazz_warm": {
        "name": "'59 PAF Neck",
        "family": "Humbucker",
        "description": "Covered neck PAF humbucker tuned for smooth velvety highs, full 215 Hz woody body, and liquid blues/jazz sustain.",
        "map_position": {"x": 0.58, "y": 0.22, "enabled": True},
        "archetype": PickupArchetype(
            id="hb_jazz_warm",
            display_name="'59 PAF Neck",
            family="Humbucker",
            inductance_h=4.65,
            resistance_ohm=7700.0,
            coil_cap_pf=158.0,
            eddy_damping=0.19,
            default_pot_kohm=500.0,
            default_cable_pf=500.0,
            low_shelf_hz=210.0,
            low_shelf_db=2.4,
            mid_voicing_hz=440.0,
            mid_voicing_q=0.84,
            mid_voicing_db=1.8,
            comb_notch_hz=3600.0,
            comb_notch_q=1.5,
            comb_notch_db=-4.0,
            transient_amount=-0.24,
            mag_saturation=0.095,
            even_asymmetry=0.025,
            output_level_db=0.9,
            position_norm=0.00,
            aperture_width=1.00,
        ),
        "neural_source": "hb_jazz_warm",
        "fallback_neural": "paf_vintage_humbucker",
        "body": {"type": "solid", "default_mix": 0.0, "modes": []},
    },
    "hb_split_coil": {
        "name": "Coil-Split Hybrid",
        "family": "Humbucker",
        "description": "Asymmetric coil-split hybrid blending single-coil pick snap with hum-cancelling lower-mid warmth.",
        "map_position": {"x": 0.57, "y": 0.64, "enabled": True},
        "archetype": PickupArchetype(
            id="hb_split_coil",
            display_name="Coil-Split Hybrid",
            family="Humbucker",
            inductance_h=2.85,
            resistance_ohm=5100.0,
            coil_cap_pf=118.0,
            eddy_damping=0.06,
            default_pot_kohm=500.0,
            default_cable_pf=450.0,
            low_shelf_hz=180.0,
            low_shelf_db=-0.5,
            mid_voicing_hz=900.0,
            mid_voicing_q=0.90,
            mid_voicing_db=0.4,
            comb_notch_hz=3850.0,
            comb_notch_q=2.0,
            comb_notch_db=-1.4,
            transient_amount=0.28,
            mag_saturation=0.075,
            even_asymmetry=0.024,
            output_level_db=-0.2,
            position_norm=0.25,
            aperture_width=0.35,
        ),
        "neural_source": "hb_split_coil",
        "fallback_neural": "s_style_60s_vintage",
        "body": {"type": "solid", "default_mix": 0.0, "modes": []},
    },

    # =======================================================================
    # 18..20 — Acoustic & Piezo Family (3 Varieties)
    # =======================================================================
    "acoustic_dreadnought": {
        "name": "Dreadnought",
        "family": "Acoustic",
        "description": "Steel-string dreadnought acoustic chamber modeling with 106 Hz Helmholtz air cavity and Sitka spruce shimmer.",
        "map_position": {"x": 0.90, "y": 0.88, "enabled": False},
        "archetype": PickupArchetype(
            id="acoustic_dreadnought",
            display_name="Dreadnought",
            family="Acoustic",
            inductance_h=1.10,
            resistance_ohm=1800.0,
            coil_cap_pf=90.0,
            eddy_damping=0.35,
            default_pot_kohm=1000.0,
            default_cable_pf=250.0,
            low_shelf_hz=150.0,
            low_shelf_db=-0.8,
            mid_voicing_hz=720.0,
            mid_voicing_q=0.75,
            mid_voicing_db=-4.8,
            comb_notch_hz=1450.0,
            comb_notch_q=1.8,
            comb_notch_db=-3.2,
            transient_amount=0.42,
            mag_saturation=0.02,
            even_asymmetry=0.01,
            output_level_db=-0.5,
            position_norm=0.50,
            aperture_width=0.00,
        ),
        "neural_source": None,
        "body": {
            "type": "acoustic_dreadnought",
            "default_mix": 0.85,
            "air_resonance_hz": 106.0,
            "air_resonance_q": 4.8,
            "air_resonance_db": 5.5,
            "modes": [
                {"freq_hz": 208.0, "q": 4.5, "gain_db": 4.8},
                {"freq_hz": 430.0, "q": 3.8, "gain_db": 2.5},
                {"freq_hz": 980.0, "q": 2.4, "gain_db": -4.2},
                {"freq_hz": 3100.0, "q": 1.8, "gain_db": 3.4},
            ],
            "wood_shelf_hz": 5500.0,
            "wood_shelf_db": 4.5,
        },
    },
    "acoustic_studio_mic": {
        "name": "Studio Acoustic",
        "family": "Acoustic",
        "description": "Balanced small-diaphragm condenser mic'd acoustic tone with intimate fingerstyle warmth and open air.",
        "map_position": {"x": 0.88, "y": 0.76, "enabled": False},
        "archetype": PickupArchetype(
            id="acoustic_studio_mic",
            display_name="Studio Acoustic",
            family="Acoustic",
            inductance_h=1.22,
            resistance_ohm=1950.0,
            coil_cap_pf=95.0,
            eddy_damping=0.38,
            default_pot_kohm=1000.0,
            default_cable_pf=250.0,
            low_shelf_hz=165.0,
            low_shelf_db=0.4,
            mid_voicing_hz=680.0,
            mid_voicing_q=0.80,
            mid_voicing_db=-3.4,
            comb_notch_hz=1750.0,
            comb_notch_q=1.7,
            comb_notch_db=-2.2,
            transient_amount=0.32,
            mag_saturation=0.018,
            even_asymmetry=0.01,
            output_level_db=-0.2,
            position_norm=0.50,
            aperture_width=0.00,
        ),
        "neural_source": None,
        "body": {
            "type": "acoustic_dreadnought",
            "default_mix": 0.78,
            "air_resonance_hz": 116.0,
            "air_resonance_q": 4.0,
            "air_resonance_db": 4.2,
            "modes": [
                {"freq_hz": 232.0, "q": 3.9, "gain_db": 3.8},
                {"freq_hz": 490.0, "q": 3.4, "gain_db": 2.0},
                {"freq_hz": 1120.0, "q": 2.3, "gain_db": -2.8},
                {"freq_hz": 3600.0, "q": 1.7, "gain_db": 2.8},
            ],
            "wood_shelf_hz": 5800.0,
            "wood_shelf_db": 3.6,
        },
    },
    "acoustic_piezo": {
        "name": "Piezo Sparkle",
        "family": "Acoustic",
        "description": "Direct under-saddle piezo transducer with immediate percussive attack, scooped mids, and airy top sheen.",
        "map_position": {"x": 0.91, "y": 0.64, "enabled": True},
        "archetype": PickupArchetype(
            id="acoustic_piezo",
            display_name="Piezo Sparkle",
            family="Acoustic",
            inductance_h=0.85,
            resistance_ohm=1200.0,
            coil_cap_pf=75.0,
            eddy_damping=0.45,
            default_pot_kohm=1000.0,
            default_cable_pf=200.0,
            low_shelf_hz=140.0,
            low_shelf_db=-2.5,
            mid_voicing_hz=850.0,
            mid_voicing_q=0.75,
            mid_voicing_db=-5.5,
            comb_notch_hz=2200.0,
            comb_notch_q=2.2,
            comb_notch_db=-2.0,
            transient_amount=0.55,
            mag_saturation=0.015,
            even_asymmetry=0.005,
            output_level_db=0.0,
            position_norm=1.00,
            aperture_width=0.00,
        ),
        "neural_source": None,
        "body": {
            "type": "piezo_sparkle",
            "default_mix": 0.70,
            "air_resonance_hz": 122.0,
            "air_resonance_q": 3.5,
            "air_resonance_db": 2.8,
            "modes": [
                {"freq_hz": 260.0, "q": 3.2, "gain_db": 2.0},
                {"freq_hz": 920.0, "q": 2.0, "gain_db": -3.0},
                {"freq_hz": 4200.0, "q": 1.6, "gain_db": 4.2},
                {"freq_hz": 7400.0, "q": 1.4, "gain_db": 3.8},
            ],
            "wood_shelf_hz": 6200.0,
            "wood_shelf_db": 5.2,
        },
    },
}


def exact_per_sample_transient_shaper(
    x: np.ndarray,
    sr: float,
    amount: float,
    fast_attack_ms: float = 2.5,
    fast_release_ms: float = 22.0,
    slow_attack_ms: float = 35.0,
    slow_release_ms: float = 110.0,
) -> np.ndarray:
    """Exact per-sample causal transient shaper matching C++20 PickupPhysicalDSP."""
    if abs(amount) < 1e-6:
        return x.astype(np.float32, copy=True)

    a_fa = math.exp(-1.0 / max(sr * fast_attack_ms * 1e-3, 1.0))
    a_fr = math.exp(-1.0 / max(sr * fast_release_ms * 1e-3, 1.0))
    a_sa = math.exp(-1.0 / max(sr * slow_attack_ms * 1e-3, 1.0))
    a_sr = math.exp(-1.0 / max(sr * slow_release_ms * 1e-3, 1.0))

    ef = 0.0
    es = 0.0
    out = np.empty(len(x), dtype=np.float64)
    for i, sample in enumerate(x.astype(np.float64)):
        v = abs(sample)
        ef = (a_fa * ef + (1.0 - a_fa) * v) if v > ef else (a_fr * ef + (1.0 - a_fr) * v)
        es = (a_sa * es + (1.0 - a_sa) * v) if v > es else (a_sr * es + (1.0 - a_sr) * v)
        gate = min(max((ef - 1.8e-3) / 6.0e-3, 0.0), 1.0)
        ratio = (ef - es) / (es + 4.0e-3)
        delta = min(max(ratio, -0.5), 1.5) * gate
        gain = min(max(1.0 + amount * 0.55 * delta, 0.65), 1.65)
        out[i] = sample * gain
    return out.astype(np.float32)


def export_all_models(repo_root: Path) -> list[Path]:
    expanded_weights_dir = repo_root / "research" / "outputs" / "expanded_models" / "rtneural_weights"
    phase1_weights_dir = repo_root / "research" / "outputs" / "phase1_benchmark" / "rtneural_weights"
    models_dir = repo_root / "models"
    models_dir.mkdir(parents=True, exist_ok=True)

    # Remove stale legacy .opm files not in the 21-model canonical catalog
    expected_names = {f"{mid}.opm" for mid in MODEL_LIBRARY}
    for old in models_dir.glob("*.opm"):
        if old.name not in expected_names:
            old.unlink()

    exported: list[Path] = []
    for model_id, spec in MODEL_LIBRARY.items():
        arch: PickupArchetype = spec["archetype"]
        neural_src = spec.get("neural_source")
        fallback_src = spec.get("fallback_neural")
        neural_block: dict = {"enabled": False, "sample_rate": 48000, "rtneural": None}

        w_path = None
        if neural_src:
            cand1 = expanded_weights_dir / f"{neural_src}_gru16.json"
            cand2 = phase1_weights_dir / f"{neural_src}_gru16.json"
            cand3 = phase1_weights_dir / f"{fallback_src}_gru16.json" if fallback_src else None
            for cand in (cand1, cand2, cand3):
                if cand is not None and cand.exists():
                    w_path = cand
                    break

        if w_path is not None:
            w_data = json.loads(w_path.read_text(encoding="utf-8"))
            neural_block = {
                "enabled": True,
                "sample_rate": int(w_data.get("metadata", {}).get("sample_rate", 48000)),
                "hidden_size": int(w_data.get("metadata", {}).get("hidden_size", 16)),
                "rtneural": {
                    "in_shape": w_data["in_shape"],
                    "layers": w_data["layers"],
                },
            }

        opm = {
            "schema_version": "1.0",
            "kind": "pickup_model",
            "id": model_id,
            "name": spec["name"],
            "family": spec["family"],
            "author": "OpenPickup Project",
            "license": "CC0-1.0",
            "description": spec["description"],
            "map_position": spec["map_position"],
            "pickup": {
                "inductance_h": arch.inductance_h,
                "resistance_ohm": arch.resistance_ohm,
                "coil_cap_pf": arch.coil_cap_pf,
                "eddy_damping": arch.eddy_damping,
                "default_pot_kohm": arch.default_pot_kohm,
                "default_cable_pf": arch.default_cable_pf,
                "low_shelf_hz": arch.low_shelf_hz,
                "low_shelf_db": arch.low_shelf_db,
                "mid_voicing_hz": arch.mid_voicing_hz,
                "mid_voicing_q": arch.mid_voicing_q,
                "mid_voicing_db": arch.mid_voicing_db,
                "comb_notch_hz": arch.comb_notch_hz,
                "comb_notch_q": arch.comb_notch_q,
                "comb_notch_db": arch.comb_notch_db,
                "comb_harmonic_db": arch.comb_harmonic_db,
                "transient_amount": arch.transient_amount,
                "mag_saturation": arch.mag_saturation,
                "even_asymmetry": arch.even_asymmetry,
                "output_level_db": arch.output_level_db,
                "position_norm": arch.position_norm,
                "aperture_width": arch.aperture_width,
            },
            "body": spec["body"],
            "neural_residual": neural_block,
        }

        out_path = models_dir / f"{model_id}.opm"
        out_path.write_text(json.dumps(opm, indent=2), encoding="utf-8")
        exported.append(out_path)
    return exported


def generate_parity_fixture(repo_root: Path) -> Path:
    """Create deterministic 512-sample Python reference output for C++20 Gate 2 parity test."""
    import torch

    sr = 48000.0
    n = 512
    t = np.arange(n, dtype=np.float64) / sr
    env = np.exp(-t * 18.0) * (1.0 - np.exp(-t * 900.0))
    x = (
        0.25 * env * (
            np.sin(2 * math.pi * 110.0 * t)
            + 0.60 * np.sin(2 * math.pi * 220.0 * t + 0.3)
            + 0.45 * np.sin(2 * math.pi * 440.0 * t + 0.7)
            + 0.35 * np.sin(2 * math.pi * 1320.0 * t + 1.1)
            + 0.25 * np.sin(2 * math.pi * 3520.0 * t + 0.2)
            + 0.15 * np.sin(2 * math.pi * 5280.0 * t)
        )
    ).astype(np.float32)

    opm_path = repo_root / "models" / "single_vintage_60s.opm"
    opm = json.loads(opm_path.read_text(encoding="utf-8"))
    arch = MODEL_LIBRARY["single_vintage_60s"]["archetype"]
    ctrl = CircuitControls()

    sos = build_pickup_sos(arch, sr, ctrl)
    y_sos = sosfilt(sos, x.astype(np.float64)).astype(np.float32)
    y_trans = exact_per_sample_transient_shaper(y_sos, sr, arch.transient_amount)
    y_mag = apply_magnetic_nonlinearity(y_trans, arch.mag_saturation, arch.even_asymmetry, sr)
    y_method_a = (y_mag * (10.0 ** (arch.output_level_db / 20.0))).astype(np.float32)

    # Load exact weights embedded inside single_vintage_60s.opm
    rt_tmp = repo_root / "research" / "outputs" / "expanded_models" / "_parity_tmp_gru16.json"
    rt_tmp.parent.mkdir(parents=True, exist_ok=True)
    rt_tmp.write_text(json.dumps(opm["neural_residual"]["rtneural"]), encoding="utf-8")
    model, _ = load_from_rtneural_json(rt_tmp, device="cpu")
    rt_tmp.unlink(missing_ok=True)

    with torch.no_grad():
        xt = torch.from_numpy(x).unsqueeze(0)
        at = torch.from_numpy(y_method_a).unsqueeze(0)
        y_method_c = model(xt, at).squeeze(0).numpy().astype(np.float32)

    fixture = {
        "sample_rate": int(sr),
        "num_samples": n,
        "model_id": "single_vintage_60s",
        "input": [float(v) for v in x],
        "expected_method_a": [float(v) for v in y_method_a],
        "expected_method_c": [float(v) for v in y_method_c],
    }
    out_path = repo_root / "tests" / "fixtures" / "parity_reference.json"
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text(json.dumps(fixture, indent=2), encoding="utf-8")
    return out_path


def main() -> int:
    repo_root = RESEARCH_DIR.parent
    exported = export_all_models(repo_root)
    print(f"[OpenPickup] Exported {len(exported)} .opm models to {repo_root / 'models'}:")
    for p in exported:
        print(f"  - {p.name:<30} ({p.stat().st_size / 1024:.1f} KB)")

    fixture = generate_parity_fixture(repo_root)
    print(f"\n[OpenPickup] Generated Python->C++ parity fixture: {fixture}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
