# Contributing Open Pickup Models (`.opm`)

OpenPickup features an open, human-readable **`.opm` (Open Pickup Model)** JSON format so guitarists, luthiers, and DSP researchers can freely share pickup models and source guitar calibration profiles with the community.

---

## 1. Licensing & Clean-Room Rules (Mandatory)

To keep OpenPickup 100% free, open-source, and legally safe for everyone:

1. **Permissive Open License Required:** All submitted `.opm` files (and any DI recordings used to derive neural weights) must be released under **`CC0-1.0` (Public Domain)** or **`CC-BY-4.0`**. Non-commercial (`CC BY-NC`) or no-derivatives (`CC BY-NC-ND`) training sources are not accepted.
2. **Clean-Room Policy:** Models must be derived solely from real physical guitar recordings, first-principles RLC electrical measurements, or open-licensed datasets. **Never** capture impulse responses, training audio, or reverse-engineered parameters from closed-source commercial plugins.
3. **Generic, Trademark-Free Naming:** Do **not** include trademarked instrument, pickup, or software brand names in file names, `id`, `name`, or `description` fields. Use clear generic industry terminology instead (e.g., *S-Style '60s Vintage*, *T-Style Bridge Twang*, *P90 Soapbar*, *PAF Vintage*, *Modern High-Output*, *Jazz Hollowbody*, *Dreadnought Acoustic*).

---

## 2. Standard 60-Second Dry DI Recording Protocol

If you want to capture your own guitar or pickup to share a calibrated profile or train a custom GRU-16 residual model:

- **Audio Format:** Uncompressed `.wav`, **48 kHz**, **24-bit PCM** or **32-bit float**, **mono**.
- **Signal Chain:** Guitar directly into an audio interface **Hi-Z / Instrument** input (zero amp sims, pedals, EQ, or compression).
- **Gain Staging:** Peak between **`-12 dBFS` and `-6 dBFS`** with strictly **`0` clipped samples**.
- **Guitar Controls:** Volume = `10`, Tone = `10`. Document your pickup position (bridge/middle/neck), pot value (250k/500k), and string gauge in `description`.

### Recommended 60-Second Capture Sequence
1. **Open Strings (10 s):** Pluck each open string (low E to high E) individually at medium pick attack and let each ring cleanly.
2. **12th-Fret Single Notes (15 s):** Play single notes across frets 10–15 on both wound and plain strings, including natural vibrato and bends.
3. **Full Chords & Dynamics (15 s):** Strum open and barre chords from soft finger/pick touch to medium-hard rhythm strums.
4. **Representative Musical Phrase (20 s):** Play a realistic clean/crunch riff including palm mutes and articulate picking for perceptual A/B verification.

---

## 3. `.opm` JSON Schema v1.0 Reference

An `.opm` file is UTF-8 JSON with `"schema_version": "1.0"` and `"kind"` set to either `"pickup_model"` or `"calibration_profile"`.

### Example A: Target Pickup Model (`"kind": "pickup_model"`)
```json
{
  "schema_version": "1.0",
  "kind": "pickup_model",
  "id": "vintage_s_style_neck_example",
  "name": "Vintage S-Style Neck (Example)",
  "family": "Single-Coil",
  "author": "Your Name / Handle",
  "license": "CC0-1.0",
  "description": "Warm neck single-coil voicing with ~4.2 kHz RLC resonance and gentle 2nd-harmonic bloom.",
  "pickup": {
    "inductance_h": 2.4,
    "resistance_ohm": 5800.0,
    "coil_cap_pf": 115.0,
    "eddy_damping": 0.06,
    "default_pot_kohm": 250.0,
    "default_cable_pf": 450.0,
    "low_shelf_hz": 200.0,
    "low_shelf_db": 0.8,
    "mid_voicing_hz": 620.0,
    "mid_voicing_q": 0.9,
    "mid_voicing_db": -1.4,
    "comb_notch_hz": 3200.0,
    "comb_notch_q": 2.5,
    "comb_notch_db": 0.0,
    "comb_harmonic_db": 0.0,
    "transient_amount": 0.3,
    "mag_saturation": 0.05,
    "even_asymmetry": 0.025,
    "output_level_db": -1.5
  },
  "body": {
    "type": "solid",
    "default_mix": 0.0,
    "modes": []
  },
  "neural_residual": {
    "enabled": false,
    "sample_rate": 48000,
    "rtneural": null
  }
}
```

### Example B: Source Guitar Calibration Profile (`"kind": "calibration_profile"`)
You can export your calibrated guitar directly from OpenPickup's optional **Calibrate (10s)** wizard using **Export Profile (.opm)**:
```json
{
  "schema_version": "1.0",
  "kind": "calibration_profile",
  "id": "my_mahogany_hb_bridge",
  "name": "Mahogany Bridge Humbucker",
  "family": "Source Calibration",
  "author": "Your Name / Handle",
  "license": "CC0-1.0",
  "description": "Calibrated source neutralizer profile for a passive bridge humbucker.",
  "calibration": {
    "name": "Mahogany Bridge Humbucker",
    "rms_dbfs": -20.5,
    "gain_compensation_db": -1.5,
    "estimated_f0_hz": 2550.0,
    "estimated_q": 1.7,
    "spectral_tilt_db": -3.2,
    "band_gains_db": [-1.2, -0.5, -0.9, -2.1, -0.8, 4.2]
  }
}
```

---

## 4. Automated Validation Before Submitting a PR

Run the included validator script on your `.opm` file(s) before opening a pull request:

```bash
python research/validate_opm.py path/to/your_model.opm
```

The validator checks:
- Valid JSON & `"schema_version": "1.0"`
- Safe numerical bounds for all RLC, comb-filter, body mode, and level parameters
- Permissive open license (`CC0-1.0`, `CC-BY-4.0`, `GPL-3.0-or-later`, or `MIT`)
- Zero trademarked brand names

### CC0 Public Domain Contribution Declaration
When submitting a pull request adding new `.opm` models to `models/`, include this line in your PR description:

> *I confirm that this `.opm` model was created using clean-room physical measurements or my own/open-licensed recordings (no commercial plugin captures), contains no trademarked brand names, and is contributed under `CC0-1.0`.*
