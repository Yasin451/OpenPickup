<p align="center">
  <img src="assets/openpickup_logo_full.png" alt="OpenPickup Logo" width="220"/>
</p>

# OpenPickup

**Open-source, zero-latency, adaptive electric guitar pickup & body modeling audio plugin (VST3 / CLAP / AU / Standalone).**

Licensed under **GNU GPLv3**. 100% clean-room physics + open-licensed (**CC BY 4.0**) multi-guitar DI research, with zero trademarked brand dependencies.

---

## Key Features

1. **Studio Preset Browser (17 Factory + Unlimited User Presets) & Standalone `Hear Myself` Monitor**
   - **One-Click Presets:** Top OLED preset browser ships with **17 curated Factory Presets** (`HB Neck -> '62 S-Neck Glass`, `HB Neck -> '52 T-Bridge Twang`, `Single Neck -> '59 PAF Neck`, `Electric -> Dreadnought`, etc.), `<` / `>` stepping, DAW host program integration, modified `*` indicator, and 1-click **Save / Overwrite / Delete** User Presets stored cleanly in `Documents/OpenPickup/Presets/*.oppreset`.
   - **Standalone `Hear Myself` Toggle:** In the Standalone app (`OpenPickup.exe`), a dedicated illuminated **`Hear Myself`** speaker toggle smoothly enables or mutes direct monitoring (`0.000`, 10 ms click-free ramp) while live input metering remains active. In DAW (`VST3`/`CLAP`/`AU`) mode, it is hidden automatically for an uncluttered, wider preset bar and safe downstream amp-sim routing.
2. **v2.0 Exact Pole-Zero RLC Substitution + Position Transfer + High-Band Pick Snap + GRU-16**
   - Replaces your input pickup's electrical RLC pole and `-12 dB/oct` roll-off with the target pickup's exact RLC resonance via a minimum-phase bilinear pole-zero filter (`makeRlcTransfer`) — **zero double-lowpassing**, exact unity when `Source == Target`, and a musical ultrasonic hiss guard above `6.4–9.5 kHz`.
   - Models **String-Sampling Position Transfer (`Neck <-> Middle <-> Bridge`)** and **Magnetic Coil Aperture De-Smearing (`Humbucker <-> P90 <-> Single-Coil`)**, paired with a **high-band (`> 1.35 kHz`) causal pick-transient spank & Alnico upper-harmonic bloom** stage plus a **977-parameter causal GRU-16** residual network (`RTNeural` with Eigen SIMD).
   - **0.00 ms latency (0 samples)**, **1.66% single-core CPU** at 48 kHz / 128 samples (**0.50%** with `Neural Mix = 0%`, **0.09%** during Smart Idle Sleep).
3. **Intuitive `FROM (Type + Neck/Mid/Bridge) → TO → MODEL` Workflow, 2D Acoustic Pickup Map & Custom Tone Lab**
   - **FROM → TO Horizontal Routing Bar:** Pick BOTH your input pickup type (`Default`, `Humbucker`, `Single`, or `P90`) **AND** switch position (`NECK` / `MID` / `BRIDGE`) across the top routing strip, then jump straight to **9 flagship S-Style, T-Style & P90 single-coils**, **9 position-aware Humbuckers**, **3 Acoustic & Piezo models**, the **2D Acoustic Pickup Map**, or the **Custom Tone Lab**.
   - **2D Interactive Pickup Map:** All 19 electric & piezo pickups plotted by their real physical resonant brightness ($f_0$) and output/warmth; click any pickup to snap 100% pure or drag the crosshair anywhere to smoothly morph up to 4 neighboring pickups at 0-sample latency.
   - **Custom Tone Lab:** Full virtual guitar electronics (**Volume**, **Tone**, **Potentiometer `250 kΩ` / `500 kΩ` / `1 MΩ`**, **Cable Capacitance `100–1000 pF`**), custom **Low Warmth / Mid Voicing / Resonance** offsets, real-time Frequency Response Analyzer, and `.opm` Import/Export.
4. **Open `.opm` Model Ecosystem (21 Built-In Models Included)**
   - Ships with **21 embedded trademark-clean `.opm` models** trained across **751 CC BY 4.0 multi-guitar DI recordings** (`EGSet12`, `Guitar-TECHS`, `Five Guitar DI`, and 5-position `EGFxSet Clean`).
   - Import and export custom `.opm` pickup models and guitar calibration profiles directly from the Custom Lab (see [CONTRIBUTING_MODELS.md](CONTRIBUTING_MODELS.md)).
5. **Native Windows ASIO Standalone & Modern Analog Studio Interface**
   - Built-in low-latency **ASIO** (plus WASAPI & DirectSound) support in the Standalone app with automatic ASIO detection, automatic input unmute on ASIO guitar interfaces, a dedicated **`AUDIO / ASIO`** setup button, and a live hardware status bar (`driver | sample rate | buffer size / ms`).
   - Distinct **Midnight Emerald & Titanium** studio hardware layout: matte dark graphite chassis with luminous emerald/mint-teal accents, a left-hand **Smoked Charcoal Flame-Maple** hero guitar stage with 6 wound steel strings over upright 3D pickup close-ups, a right-hand 3×3 archetype grid, and a full-width brushed titanium bottom console deck (`VOLUME`, `TONE`, `POT OHMS` | `BRIGHTNESS`, `NEURAL MIX`, `OUTPUT GAIN`).

---

## Interface Preview

<p align="center">
  <img src="docs/screenshots/openpickup_single_coil.png" alt="OpenPickup Single-Coil View" width="820"/>
</p>
<p align="center">
  <img src="docs/screenshots/openpickup_pickup_map.png" alt="OpenPickup 2D Acoustic Pickup Map" width="820"/>
</p>

---

## Audio Demos (`demos/`)

All audio demos are rendered directly through the compiled C++20 `OpenPickupEngine` (`48 kHz / 24-bit WAV`) using real **CC BY 4.0** Humbucker DI guitar recordings (`FROM: Humbucker | NECK`):

| File | Description | Timeline (`A → B → C`) |
| :--- | :--- | :--- |
| [`demos/01_rhythm_DI_humbucker_vs_62_s_neck_glass.wav`](demos/01_rhythm_DI_humbucker_vs_62_s_neck_glass.wav) | **Raw DI (mono)** — drop straight into your own DAW / amp sim | `0:00` Original Humbucker DI → `0:09` **`'62 S-Neck Glass`** → `0:18` **`'52 T-Bridge Twang`** |
| [`demos/02_rhythm_AMPED_humbucker_vs_62_s_neck_glass.wav`](demos/02_rhythm_AMPED_humbucker_vs_62_s_neck_glass.wav) | **Clean Vintage Tube Combo (stereo)** — same rhythm passage amped | `0:00` Original Humbucker → `0:09` **`'62 S-Neck Glass`** → `0:18` **`'52 T-Bridge Twang`** |
| [`demos/03_solo_lick_AMPED_humbucker_vs_62_s_neck_glass.wav`](demos/03_solo_lick_AMPED_humbucker_vs_62_s_neck_glass.wav) | **Expressive Chord-Melody Riff (stereo)** — dynamic pick attack & sparkle | `0:00` Original Humbucker → `0:09` **`'62 S-Neck Glass`** → `0:18` **`'52 T-Bridge Twang`** |

*Source DI recordings licensed under CC BY 4.0 (see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)).*

---

## Signal Chain (Real-Time Audio Thread — 0 Allocations, 0 Locks, 0 Latency)

```text
[Dry Guitar DI Input]
        │
        ▼
[1. Input Trim, Soft Noise Gate & Smart Idle Sleep]
        │
        ▼
[2. Source Compensation (FROM: Default / Humbucker / Single / P90 + NECK / MID / BRIDGE)]
        │
        ▼
[3. Exact Pole-Zero RLC Substitution, Position Transfer, Aperture De-Smear & High-Band Pick Snap]
        │
        ▼
[4. Causal RTNeural GRU-16 Residual] ──► Upper-Harmonic & Attack Texture (Neural Mix 0–100%)
        │
        ▼
[5. Body Resonator] ──► Hollowbody / Semi-Hollow / Dreadnought Acoustic / Piezo Modes
        │
        ▼
[6. Virtual Guitar Circuit & Output Stage] ──► Volume, Tone, Pot Ω, Cable pF, Click-Free Bypass
        │
        ▼
[Output to Amp Sim / DAW]
```

---

## Built-In `.opm` Library (21 Models)

- **Single-Coil & P90 (9 — Flagship S-Style & T-Style):** `'62 S-Neck Glass`, `'54 S-Neck Bell`, `S-Bridge Bite`, `S-Middle Woody`, `S-Pos 4 (N+M)`, `S-Pos 2 (B+M)`, `'52 T-Bridge Twang`, `T-Neck Chrome`, `P90 Soapbar`
- **Humbucker (9 — Position-Aware):** `'59 PAF Bridge`, `'59 PAF Neck`, `Classic Rock HB`, `Modern High-Out`, `Active Ceramic`, `Dual Rails HB`, `Bright Filter HB`, `Wide Range Neck`, `Coil-Split Hybrid`
- **Acoustic & Piezo (3):** `Dreadnought`, `Studio Acoustic`, `Piezo Sparkle`

---

## Building from Source

### Prerequisites
- C++20 compiler (Visual Studio 2022/2026 MSVC on Windows, Xcode on macOS, GCC 12+/Clang 15+ on Linux)
- CMake 3.24+ and Ninja
- Git (dependencies — JUCE 8, `clap-juce-extensions`, RTNeural, Catch2 — are fetched automatically via `FetchContent`)

### Windows (PowerShell)
```powershell
powershell -ExecutionPolicy Bypass -File scripts/build.ps1 -Preset windows-release
```

### Cross-Platform CMake
```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_POLICY_VERSION_MINIMUM=3.5
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Compiled plugin bundles are written under `build/plugin/OpenPickup_artefacts/Release/` (`VST3/`, `CLAP/`, `AU/`, `Standalone/`).

---

## Benchmarks & Validation

See [docs/BENCHMARKS.md](docs/BENCHMARKS.md) for full Phase 1 scientific metrics (Method A vs B vs C), C++20 single-core CPU measurements (`1.66%` full chain), aliasing/noise floor sweeps, Catch2 test results (`12/12`), `pluginval` Strictness Level 8 (`SUCCESS`), and `clap-validator` (`31 passed, 0 failed`).

---

## License & Attribution

- **Code:** [GNU General Public License v3.0 (GPLv3)](LICENSE)
- **Built-in `.opm` Models:** `CC0-1.0` (Public Domain)
- **Third-Party Libraries & CC BY 4.0 Research Datasets:** See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)
