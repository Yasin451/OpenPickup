# Third-Party Notices and Attribution

OpenPickup is licensed under the **GNU General Public License v3.0 (GPLv3)**. See [LICENSE](LICENSE) for full terms.

This project incorporates or interfaces with the following open-source libraries and open-licensed audio datasets. All trademarks belong to their respective owners.

---

## C++ Libraries and Frameworks

### 1. JUCE 8
- **Repository:** https://github.com/juce-framework/JUCE
- **License:** GNU General Public License v3.0 (GPLv3) (open-source license mode)
- **Usage:** Audio plugin host wrappers (VST3, AU, Standalone), cross-platform audio I/O, and vector GUI framework.

### 2. clap-juce-extensions (including `clap` and `clap-helpers`)
- **Repository:** https://github.com/free-audio/clap-juce-extensions
- **License:** MIT License
- **Usage:** CLAP (CLever Audio Plugin) target generation and parameter/extension bridge for JUCE.

### 3. RTNeural & Bundled Eigen / nlohmann::json
- **Repository:** https://github.com/jatinchowdhury18/RTNeural
- **Licenses:** RTNeural (BSD 3-Clause), Eigen (MPL-2.0, GPLv3-compatible), nlohmann::json (MIT)
- **Usage:** Zero-allocation, real-time SIMD neural network inference (`GRULayerT` + `DenseT`) and `.opm` JSON serialization.

### 4. Catch2
- **Repository:** https://github.com/catchorg/Catch2
- **License:** Boost Software License 1.0 (BSL-1.0)
- **Usage:** C++ unit testing, numerical verification, and real-time audio-thread allocation tests (test targets only).

---

## Open-Licensed Audio Datasets (Research & Training Pipeline)

Only datasets released under permissive open licenses (**CC BY 4.0**, **CC0**, or original author recordings) are permitted for training, calibration reference curves, or redistributed model weights.

### 1. Guitar-TECHS (2025)
- **Authors:** Hegel Emmanuel Pedroza Villalobos, Termeh Taheri, Wallace Abreu, Ryan Corey, Irán R. Román
- **Source:** https://zenodo.org/records/14963133 (DOI: `10.5281/zenodo.14963133`)
- **License:** Creative Commons Attribution 4.0 International (**CC BY 4.0**)
- **Role:** Primary open Direct Input (DI) training, calibration, and validation dataset.

### 2. EGSet12 (2024)
- **Source:** https://zenodo.org/records/11406378 (DOI: `10.5281/zenodo.11406378`)
- **License:** Creative Commons Attribution 4.0 International (**CC BY 4.0**) / **CC0**
- **Role:** Real solo electric guitar DI performances for perceptual and A/B evaluation.

### 3. Five Guitar Dataset (2021)
- **Source:** https://zenodo.org/records/4988354 (DOI: `10.5281/zenodo.4988354`)
- **License:** Creative Commons Attribution 4.0 International (**CC BY 4.0**)
- **Role:** Paired multi-guitar DI recordings across single-coil, active humbucker, jazz humbucker, and steel-string acoustic instruments for spectral analysis and GRU-16 residual training.

### 4. EGFxSet — Clean Subset (2022)
- **Source:** https://zenodo.org/records/7044411 (DOI: `10.5281/zenodo.7044411`)
- **License:** Creative Commons Attribution 4.0 International (**CC BY 4.0**)
- **Role:** Clean multi-position single-coil captures across all 5 pickup switch positions for pickup-variety modeling and GRU-16 training.

---

## Non-Commercial Datasets Policy

Academic datasets licensed under non-commercial or no-derivatives terms (such as CC BY-NC or CC BY-NC-ND) are **strictly excluded** from this repository, from automated downloaders targeting training data, and from any distributed `.opm` models or neural weights.
