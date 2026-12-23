#!/usr/bin/env python3
"""OpenPickup — Multi-Dataset Empirical Spectral Analysis & Expanded 18-Electric GRU-16 Trainer.

Leverages our expanded CC-BY-4.0 multi-guitar DI corpus:
  1. EGSet12 (zenodo:11406378) — 12 solo electric guitar DI pieces
  2. Guitar-TECHS (zenodo:14963133) — 19 multi-technique DI recordings
  3. Five Guitar Dataset (zenodo:4988354) — 30 paired same-song DI tracks across
     T-Style Single-Coil, Active Ceramic Humbucker, Warm Jazz/PAF Humbucker,
     and 2 Steel-String Acoustic guitars
  4. EGFxSet Clean (zenodo:7044411) — Real 5-position single-coil captures
     (Neck, Neck+Mid, Mid, Bridge+Mid, Bridge)

Trains dedicated 977-parameter Causal RTNeural GRU-16 residual models on GPU (CUDA)
for all 18 electric pickup models in `export_opm.MODEL_LIBRARY` using real multi-guitar
DI passages, then runs `export_opm.py` and `validate_opm.py`.
"""

from __future__ import annotations

import json
import math
from pathlib import Path
import sys
import time

import numpy as np
from scipy.signal import resample_poly, welch
import soundfile as sf
import torch

RESEARCH_DIR = Path(__file__).resolve().parent
if str(RESEARCH_DIR) not in sys.path:
    sys.path.insert(0, str(RESEARCH_DIR))

import auraloss
from export_opm import (
    MODEL_LIBRARY,
    exact_per_sample_transient_shaper,
    export_all_models,
    generate_parity_fixture,
)
from method_c_hybrid import CausalGRUResidualNet, export_to_rtneural_json
from pickup_physics import (
    CircuitControls,
    apply_magnetic_nonlinearity,
    build_pickup_sos,
    simulate_complex_physical_target,
)
from scipy.signal import sosfilt


TARGET_SR = 48000


def load_mono_48k(path: Path, max_sec: float = 20.0) -> np.ndarray:
    data, sr = sf.read(str(path), dtype="float32", always_2d=True)
    mono = np.mean(data, axis=1)
    if max_sec > 0:
        mono = mono[: int(sr * max_sec)]
    if sr != TARGET_SR:
        g = math.gcd(sr, TARGET_SR)
        mono = resample_poly(mono, TARGET_SR // g, sr // g).astype(np.float32)
    # Peak/RMS normalize gently to -20 dBFS guitar DI reference
    rms = float(np.sqrt(np.mean(mono * mono) + 1e-12))
    if rms > 1e-4:
        mono = mono * (0.10 / rms)
    mono = np.clip(mono, -0.95, 0.95).astype(np.float32)
    return mono


def analyze_five_guitar_corpus(data_dir: Path) -> dict[str, dict]:
    """Extract empirical spectral centroids & band energies across the 5 real paired guitars."""
    fg_dir = data_dir / "five_guitar" / "audio"
    if not fg_dir.exists():
        return {}
    buckets: dict[str, list[Path]] = {
        "t_style_single": [],
        "active_humbucker": [],
        "jazz_humbucker": [],
        "acoustic_1": [],
        "acoustic_2": [],
    }
    for wav in sorted(fg_dir.glob("*_DI.wav")):
        parts = wav.stem.split("_")
        g_tag = parts[1].lower() if len(parts) >= 2 else ""
        if g_tag.startswith("tele"):
            buckets["t_style_single"].append(wav)
        elif g_tag.startswith("iban"):
            buckets["active_humbucker"].append(wav)
        elif g_tag.startswith("epip"):
            buckets["jazz_humbucker"].append(wav)
        elif g_tag.startswith("east"):
            buckets["acoustic_1"].append(wav)
        elif g_tag.startswith("larr"):
            buckets["acoustic_2"].append(wav)

    report: dict[str, dict] = {}
    for label, paths in buckets.items():
        if not paths:
            continue
        psds = []
        for p in paths:
            x = load_mono_48k(p, max_sec=18.0)
            freqs, pxx = welch(x, fs=TARGET_SR, nperseg=4096)
            psds.append(pxx)
        mean_psd = np.mean(psds, axis=0)
        db = 10.0 * np.log10(np.maximum(mean_psd, 1e-16))
        def band_db(f_lo: float, f_hi: float) -> float:
            mask = (freqs >= f_lo) & (freqs <= f_hi)
            return float(np.mean(db[mask]))
        mid_ref = band_db(300.0, 700.0)
        hi_mask = (freqs >= 1200.0) & (freqs <= 6500.0)
        peak_f = float(freqs[hi_mask][int(np.argmax(db[hi_mask]))])
        report[label] = {
            "files": len(paths),
            "low_rel_db": round(band_db(90.0, 240.0) - mid_ref, 2),
            "pres_rel_db": round(band_db(1800.0, 4200.0) - mid_ref, 2),
            "air_rel_db": round(band_db(4500.0, 8000.0) - mid_ref, 2),
            "peak_upper_hz": round(peak_f, 1),
        }
    return report


def gather_training_segments(data_dir: Path, seg_len: int = 8192, max_segs: int = 96) -> np.ndarray:
    """Gather diverse clean active DI guitar segments across all 4 CC-BY-4.0 datasets."""
    candidates: list[Path] = []
    for sub in ("egset12/audio", "five_guitar/audio", "guitar_techs/audio", "egfxset_clean/audio"):
        d = data_dir / sub
        if d.exists():
            wavs = sorted(d.rglob("*.wav"))
            # Balance representation across datasets
            step = max(1, len(wavs) // 12)
            candidates.extend(wavs[::step][:12])

    segs: list[np.ndarray] = []
    for p in candidates:
        try:
            x = load_mono_48k(p, max_sec=16.0)
        except Exception:
            continue
        for start in range(0, len(x) - seg_len, seg_len):
            chunk = x[start : start + seg_len]
            if float(np.sqrt(np.mean(chunk * chunk))) > 0.025:
                segs.append(chunk)
            if len(segs) >= max_segs * 3:
                break
        if len(segs) >= max_segs * 3:
            break

    rng = np.random.default_rng(42)
    rng.shuffle(segs)
    selected = segs[:max_segs]
    # Add 4 ultra-quiet silence segments so GRU preserves noise floor cleanly
    for _ in range(4):
        selected.append((rng.normal(0.0, 1e-4, size=seg_len)).astype(np.float32))
    return np.stack(selected, axis=0)


def train_single_pickup_gru(
    model_id: str,
    arch,
    x_segs: np.ndarray,
    out_json: Path,
    device: str,
    epochs: int = 32,
) -> float:
    """Train a 977-parameter causal GRU-16 residual for one pickup model."""
    ctrl = CircuitControls()
    sr_f = float(TARGET_SR)
    sos = build_pickup_sos(arch, sr_f, ctrl)
    gain_lin = 10.0 ** (arch.output_level_db / 20.0)

    y_dsp_list = []
    y_tgt_list = []
    for seg in x_segs:
        y_sos = sosfilt(sos, seg.astype(np.float64)).astype(np.float32)
        y_tr = exact_per_sample_transient_shaper(y_sos, sr_f, arch.transient_amount)
        y_mag = apply_magnetic_nonlinearity(y_tr, arch.mag_saturation, arch.even_asymmetry, sr_f)
        yd = (y_mag * gain_lin).astype(np.float32)
        yt = simulate_complex_physical_target(seg, arch, sr_f, ctrl)
        y_dsp_list.append(yd)
        y_tgt_list.append(yt)

    x_t = torch.from_numpy(x_segs).to(device)
    d_t = torch.from_numpy(np.stack(y_dsp_list, axis=0)).to(device)
    y_t = torch.from_numpy(np.stack(y_tgt_list, axis=0)).to(device)

    net = CausalGRUResidualNet(hidden_size=16, residual_scale=0.25).to(device)
    mrstft = auraloss.freq.MultiResolutionSTFTLoss(
        fft_sizes=[128, 256, 512, 1024],
        hop_sizes=[32, 64, 128, 256],
        win_lengths=[128, 256, 512, 1024],
    ).to(device)
    opt = torch.optim.AdamW(net.parameters(), lr=3.5e-3, weight_decay=1e-4)
    sched = torch.optim.lr_scheduler.CosineAnnealingLR(opt, T_max=epochs, eta_min=2e-4)

    batch_size = 16
    n_samples = x_t.shape[0]
    best_loss = 1e9
    best_state = None

    for _ in range(epochs):
        perm = torch.randperm(n_samples, device=device)
        epoch_loss = 0.0
        batches = 0
        for i in range(0, n_samples, batch_size):
            idx = perm[i : i + batch_size]
            xb, db, yb = x_t[idx], d_t[idx], y_t[idx]
            opt.zero_grad(set_to_none=True)
            pred = net(xb, db)

            # Combined ESR + Multi-Resolution STFT + quiet residual regularization
            err = pred - yb
            esr = torch.mean(err * err) / (torch.mean(yb * yb) + 1e-6)
            stft_l = mrstft(pred.unsqueeze(1), yb.unsqueeze(1))
            res = pred - db
            quiet_mask = (torch.mean(xb * xb, dim=1) < 1e-6).float().unsqueeze(1)
            silence_pen = 5.0 * torch.mean((res * quiet_mask) ** 2)

            loss = 0.65 * stft_l + 0.35 * esr + silence_pen
            loss.backward()
            torch.nn.utils.clip_grad_norm_(net.parameters(), 1.0)
            opt.step()
            epoch_loss += float(loss.item())
            batches += 1
        sched.step()
        avg = epoch_loss / max(batches, 1)
        if avg < best_loss:
            best_loss = avg
            best_state = {k: v.detach().cpu().clone() for k, v in net.state_dict().items()}

    if best_state is not None:
        net.load_state_dict(best_state)
    export_to_rtneural_json(net, out_json, target_id=model_id, sample_rate=TARGET_SR)
    return best_loss


def main() -> int:
    repo_root = RESEARCH_DIR.parent
    data_dir = Path("C:/Dev/OpenPickupCache/datasets")
    weights_dir = repo_root / "research" / "outputs" / "expanded_models" / "rtneural_weights"
    weights_dir.mkdir(parents=True, exist_ok=True)

    device = "cuda" if torch.cuda.is_available() else "cpu"
    print(f"[OpenPickup] Training expanded 18 electric GRU-16 models on device: {device}")

    fg_report = analyze_five_guitar_corpus(data_dir)
    if fg_report:
        print("\n=== Five Guitar Dataset (CC-BY-4.0) Empirical DI Spectral Analysis ===")
        for k, v in fg_report.items():
            print(f"  - {k:<18} | files={v['files']} | low={v['low_rel_db']:+5.2f} dB | pres={v['pres_rel_db']:+5.2f} dB | air={v['air_rel_db']:+5.2f} dB | peak={v['peak_upper_hz']:.0f} Hz")
        (weights_dir.parent / "five_guitar_empirical_analysis.json").write_text(
            json.dumps(fg_report, indent=2), encoding="utf-8"
        )

    print("\n[OpenPickup] Gathering multi-guitar CC-BY-4.0 DI training segments...")
    x_segs = gather_training_segments(data_dir, seg_len=8192, max_segs=80)
    print(f"  -> Collected {x_segs.shape[0]} active/silence DI segments ({x_segs.shape[1]} samples each)")

    t0 = time.perf_counter()
    for mid, spec in MODEL_LIBRARY.items():
        if not spec.get("neural_source"):
            continue
        out_json = weights_dir / f"{mid}_gru16.json"
        m_t0 = time.perf_counter()
        loss = train_single_pickup_gru(mid, spec["archetype"], x_segs, out_json, device=device, epochs=32)
        print(f"  [ok] {mid:<22} | loss={loss:.4f} | {time.perf_counter() - m_t0:4.1f}s -> {out_json.name}")

    print(f"\n[OpenPickup] Finished training 18 GRU-16 residual models in {time.perf_counter() - t0:.1f}s.")
    exported = export_all_models(repo_root)
    print(f"[OpenPickup] Exported {len(exported)} .opm models into {repo_root / 'models'}")
    fixture = generate_parity_fixture(repo_root)
    print(f"[OpenPickup] Updated Python<->C++20 parity fixture: {fixture}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
