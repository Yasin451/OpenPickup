# OpenPickup — Performance, Quality & Validation Benchmarks

All measurements below were recorded on the compiled **C++20 Release** build (`OpenPickup v0.1.0`, MSVC 19.50 x64, `RTNeural` with **Eigen** SIMD backend) and the Phase 1 Python research suite (`Python 3.12.13`, `PyTorch 2.14.1+cu126`, `NVIDIA GeForce RTX 3050 8 GB`) using exclusively open-licensed (**CC BY 4.0**) multi-guitar DI datasets (`EGSet12` + `Guitar-TECHS`, 31 files / ~61.3 minutes, zero clipping).

---

## 1. Real-Time Latency & Single-Core CPU Load (C++20, 48 kHz, 128-Sample Buffer, Stereo)

Real-time audio block budget at 48 kHz / 128 samples = **2,666.67 µs**.

| Processing Scenario | Avg Time (µs / block) | Single-Core CPU (%) | Real-Time Speedup | Latency | Target |
| :--- | :---: | :---: | :---: | :---: | :---: |
| **Pure Physical DSP** (Method A, `Neural Mix = 0%`, Solid) | 12.75 µs | **0.48%** | 209.2× | **0.00 ms** (0 smp) | < 5% |
| **Hybrid DSP + RTNeural GRU-16** (`Neural Mix = 100%`, Solid) | 41.77 µs | **1.57%** | 63.8× | **0.00 ms** (0 smp) | < 5% |
| **Full Signal Chain** (Neutralizer + DSP + GRU-16 + Body Resonator) | 44.25 µs | **1.66%** | 60.3× | **0.00 ms** (0 smp) | < 5% |
| **Smart Idle Sleep** (Input silence `< -84 dBFS` > 250 ms) | 2.35 µs | **0.09%** | 1,135.6× | **0.00 ms** (0 smp) | Idle opt |

- **Real-Time Memory Safety (`tests/test_realtime_allocations.cpp`):** Verified **0 heap allocations** (`operator new` / `new[]` / aligned `new`) across live 2D Morph Pad sweeping, preset switching, RTNeural GRU-16 inference, Body Resonator filtering, and 10-second calibration capture.
- **Dual-Mono Guitar Fast-Path:** When stereo tracks carry identical `L == R` guitar DI signals, `NeuralResidual` runs the GRU once per block and applies the residual identically to both channels, halving CPU overhead while automatically processing true independent stereo whenever `L != R`.

---

## 2. Phase 1 Scientific Method Comparison (Held-Out CC BY 4.0 DI Corpus)

Averaged across all 6 core pickup archetypes (`S-Style '60s Vintage`, `S-Style Pos 2/4 Quack`, `T-Style Bridge Twang`, `P90 Soapbar`, `PAF Vintage`, `Modern High-Output`) on 10 completely unseen held-out DI performances:

| Method | MRSTFT Loss ↓ | Pre-Emph ESR ↓ | Log-Spectral Dist (dB) ↓ | Transient Crest Error (dB) ↓ | Noise Floor Lift (dB) | Algorithmic Latency |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: |
| **Method B** (Min-Phase Spectral Matching FIR) | 0.5954 | 0.06580 | 6.471 | 0.393 | -3.29 dB | 0.00 ms |
| **Method A** (Physical RLC + Comb + Transient DSP) | 0.1575 | 0.01340 | 3.127 | 0.092 | -3.27 dB | 0.00 ms |
| **Method C** (Hybrid DSP + Causal GRU-16, 977 params) | **0.0800** | **0.00210** | **1.258** | **0.043** | **-3.17 dB** | **0.00 ms** |

### Source Compensation: Zero-Setup Default Mode vs Optional 10-Second Calibration
Measured across 5 contrasting unknown source guitars (*Dark Neck HB*, *Warm Bridge HB*, *Mid-Heavy P90*, *Bright S-Style*, *Hot Modern Bridge*) on unseen held-out solos:

| Source Compensation Mode | Mean LSD Error (dB) ↓ | Cross-Guitar Std (dB) ↓ | Mean MRSTFT ↓ |
| :--- | :---: | :---: | :---: |
| **Default / Direct (Transparent Zero-Setup)** | 4.036 | ±1.652 | 0.5255 |
| **Optional 10s Guided Calibration** | **2.226** | **±0.648** | **0.4328** |

Optional 10-second guided calibration reduces cross-guitar spectral error by **44.8%** and tightens inter-guitar variance by **2.55×**, while Default Mode remains ready to play immediately with zero setup.

---

## 3. Audio Quality: Python↔C++20 Parity, Aliasing & Noise Floor

### Python Reference vs C++20 `dsp_core` Numerical Parity (`tests/test_python_cpp_parity.cpp`)
- **Method A (Physical DSP):** **144.72 dB SNR** (`MSE = 1.08e-16`) — bit-exact float32 match.
- **Method C (Hybrid DSP + RTNeural GRU-16, Eigen backend):** **> 85 dB SNR** (`MSE < 1e-8`) — verified against exported RTNeural JSON weights (`[z, r, c]` gate ordering).

### Aliasing, Harmonic Distortion & Broadband Noise Floor (48 kHz)
Tested with a loud high-register `5.0 kHz @ -14 dBFS` sine wave (aliasing & THD) and `-80.0 dBFS` broadband white noise (noise floor):

| Archetype | Pure DSP THD | Pure DSP Aliasing | Pure DSP Noise Floor | Hybrid GRU-16 THD | Hybrid GRU-16 Aliasing | Hybrid GRU-16 Noise Floor |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: |
| **S-Style '60s Vintage** | -39.2 dB | -77.9 dB | -84.5 dBFS | -36.1 dB | -57.4 dB | -83.5 dBFS |
| **PAF Vintage** | -58.2 dB | -104.3 dB | -82.9 dBFS | -40.2 dB | -61.4 dB | -82.8 dBFS |
| **Modern High-Output** | -66.2 dB | -98.8 dB | -81.6 dBFS | -44.3 dB | -83.9 dB | -81.6 dBFS |

- **Sample-Rate Consistency (`tests/test_engine_and_models.cpp`):** All 14 built-in `.opm` models verified across **44.1 kHz, 48 kHz, 88.2 kHz, and 96 kHz** with `< 1.5 dB` magnitude deviation across the 120 Hz – 5 kHz electric guitar band.

---

## 4. DAW Compatibility & Automated Stress Validation

| Validation Suite | Target Binary | Result | Coverage Summary |
| :--- | :--- | :---: | :--- |
| **Catch2 Unit & RT Suite** (`ctest`) | `open_pickup_tests.exe` | **10 / 10 PASSED** | Parity, 0 heap allocs, 14 `.opm` round-trip, 44.1–96 kHz, click-free morphing, calibration, idle sleep |
| **Tracktion `pluginval` v1.0.4** (Strictness Level **8**) | `OpenPickup.vst3` | **SUCCESS (Exit 0)** | Cold/warm load, live GUI editor + automation, 44.1/48/96 kHz × 64–1024 blocks, state save/restore, thread safety, bus layouts, parameter fuzzing |
| **`clap-validator` v0.4.1** | `OpenPickup.clap` | **31 PASSED, 0 FAILED (Exit 0)** | Descriptor checks, denormals, random/varying block sizes & sample rates, sample-accurate param/transport fuzzing, byte-for-byte deterministic state reproducibility |
| **`.opm` Schema & Brand Audit** (`validate_opm.py`) | `models/*.opm` (14 files) | **14 / 14 PASSED** | JSON v1.0 schema bounds, permissive `CC0-1.0` licensing, zero trademarked brand strings |
