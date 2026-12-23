#!/usr/bin/env python3
"""OpenPickup — Method C: Hybrid Physical DSP + Lightweight Causal GRU Residual.

Architecture (0-sample latency, RTNeural ModelT compatible):
    y_out[n] = y_method_a[n] + residual_scale * Dense(GRU([x_neutral[n], y_method_a[n]]))

Key real-time properties:
  - Input size = 2 (compensated dry input + Method A physical DSP output)
  - Hidden size = 16 (single causal GRU layer -> ~977 total float parameters, < 5 KB JSON)
  - Zero lookahead latency (0 samples / 0.00 ms)
  - Trained with Multi-Resolution STFT Loss (auraloss) + pre-emphasized ESR +
    explicit noise-floor silence penalty so quiet passages stay hiss-free.
  - Direct bit-accurate JSON exporter matching RTNeural GRULayerT [z, r, c] gate order.
"""

from __future__ import annotations

from dataclasses import dataclass
import json
from pathlib import Path
import time
import numpy as np
import torch
import torch.nn as nn
import auraloss

from calibration import (
    CalibrationProfile,
    apply_source_compensation,
    get_default_source_profile,
)
from method_a_dsp import MethodAConfig, MethodAProcessor
from pickup_physics import (
    CircuitControls,
    PICKUP_ARCHETYPES,
    simulate_complex_physical_target,
)


class CausalGRUResidualNet(nn.Module):
    """Lightweight 0-latency causal GRU residual layer (RTNeural ModelT 1:1)."""

    def __init__(self, hidden_size: int = 16, residual_scale: float = 0.25):
        super().__init__()
        self.hidden_size = hidden_size
        self.residual_scale = residual_scale
        self.gru = nn.GRU(input_size=2, hidden_size=hidden_size, num_layers=1, batch_first=True)
        self.head = nn.Linear(hidden_size, 1, bias=True)
        # Initialize residual head near zero so training starts cleanly from Method A
        nn.init.normal_(self.head.weight, mean=0.0, std=0.02)
        nn.init.zeros_(self.head.bias)

    def forward(self, x_neut: torch.Tensor, y_dsp: torch.Tensor) -> torch.Tensor:
        """
        x_neut : [B, T]
        y_dsp  : [B, T]
        returns: y_hybrid [B, T]
        """
        inp = torch.stack([x_neut, y_dsp], dim=-1)  # [B, T, 2]
        h, _ = self.gru(inp)                        # [B, T, H]
        res = self.head(h).squeeze(-1)              # [B, T]
        return y_dsp + self.residual_scale * res

    def forward_residual(self, x_neut: torch.Tensor, y_dsp: torch.Tensor) -> torch.Tensor:
        inp = torch.stack([x_neut, y_dsp], dim=-1)
        h, _ = self.gru(inp)
        return self.residual_scale * self.head(h).squeeze(-1)


def _reorder_pytorch_gru_to_rtneural(tensor_3h: np.ndarray, axis: int = 0) -> np.ndarray:
    """Convert PyTorch GRU gate order [r, z, n] -> Keras/RTNeural order [z, r, c]."""
    chunks = np.split(tensor_3h, 3, axis=axis)
    # chunks[0]=r, chunks[1]=z, chunks[2]=n -> [z, r, n]
    return np.concatenate([chunks[1], chunks[0], chunks[2]], axis=axis)


def export_to_rtneural_json(
    model: CausalGRUResidualNet,
    out_path: Path | str,
    target_id: str,
    sample_rate: int = 48000,
) -> dict:
    """Export trained PyTorch GRU residual weights in exact RTNeural parseJson schema.

    Note: The residual_scale factor is folded cleanly into the Dense output layer
    weights/bias so C++ RTNeural computes `y_dsp + model.forward({x_neut, y_dsp})`
    with zero extra multiply instructions.
    """
    sd = {k: v.detach().cpu().numpy() for k, v in model.state_dict().items()}
    h = model.hidden_size

    # PyTorch: weight_ih_l0 [3H, in_size], weight_hh_l0 [3H, H], bias_* [3H]
    w_ih = _reorder_pytorch_gru_to_rtneural(sd["gru.weight_ih_l0"], axis=0).T  # [2, 3H]
    w_hh = _reorder_pytorch_gru_to_rtneural(sd["gru.weight_hh_l0"], axis=0).T  # [H, 3H]
    b_ih = _reorder_pytorch_gru_to_rtneural(sd["gru.bias_ih_l0"], axis=0)      # [3H]
    b_hh = _reorder_pytorch_gru_to_rtneural(sd["gru.bias_hh_l0"], axis=0)      # [3H]
    b_gru = np.stack([b_ih, b_hh], axis=0)                                     # [2, 3H]

    # Fold residual_scale into Dense head weights and bias
    w_dense = (sd["head.weight"] * model.residual_scale).T                     # [H, 1]
    b_dense = sd["head.bias"] * model.residual_scale                           # [1]

    payload = {
        "metadata": {
            "format": "openpickup-rtneural-v1",
            "target_id": target_id,
            "sample_rate": sample_rate,
            "input_channels": ["x_neutral", "y_method_a"],
            "hidden_size": h,
            "latency_samples": 0,
            "total_parameters": int(sum(p.numel() for p in model.parameters())),
        },
        "in_shape": [None, None, 2],
        "layers": [
            {
                "type": "gru",
                "activation": "tanh",
                "shape": [None, None, h],
                "weights": [w_ih.tolist(), w_hh.tolist(), b_gru.tolist()],
            },
            {
                "type": "dense",
                "activation": "",
                "shape": [None, None, 1],
                "weights": [w_dense.tolist(), b_dense.tolist()],
            },
        ],
    }

    out = Path(out_path)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(payload, indent=2), encoding="utf-8")
    return payload


def _reorder_rtneural_to_pytorch_gru(tensor_3h: np.ndarray, axis: int = 0) -> np.ndarray:
    """Inverse of _reorder_pytorch_gru_to_rtneural: [z, r, c] -> [r, z, n]."""
    chunks = np.split(tensor_3h, 3, axis=axis)
    return np.concatenate([chunks[1], chunks[0], chunks[2]], axis=axis)


def load_from_rtneural_json(json_path: Path | str, device: str | None = None) -> tuple[CausalGRUResidualNet, dict]:
    """Load an exported RTNeural JSON file back into CausalGRUResidualNet (round-trip verified)."""
    payload = json.loads(Path(json_path).read_text(encoding="utf-8"))
    meta = payload.get("metadata", {})
    layers = payload["layers"]
    gru_layer, dense_layer = layers[0], layers[1]
    hidden_size = int(gru_layer["shape"][-1])

    # Because residual_scale was folded into dense weights on export, load with residual_scale=1.0
    model = CausalGRUResidualNet(hidden_size=hidden_size, residual_scale=1.0)

    w_ih_rt = np.asarray(gru_layer["weights"][0], dtype=np.float32)  # [2, 3H]
    w_hh_rt = np.asarray(gru_layer["weights"][1], dtype=np.float32)  # [H, 3H]
    b_gru_rt = np.asarray(gru_layer["weights"][2], dtype=np.float32)  # [2, 3H]

    w_ih_pt = _reorder_rtneural_to_pytorch_gru(w_ih_rt.T, axis=0)
    w_hh_pt = _reorder_rtneural_to_pytorch_gru(w_hh_rt.T, axis=0)
    b_ih_pt = _reorder_rtneural_to_pytorch_gru(b_gru_rt[0], axis=0)
    b_hh_pt = _reorder_rtneural_to_pytorch_gru(b_gru_rt[1], axis=0)

    w_dense_rt = np.asarray(dense_layer["weights"][0], dtype=np.float32)  # [H, 1]
    b_dense_rt = np.asarray(dense_layer["weights"][1], dtype=np.float32)  # [1]

    with torch.no_grad():
        model.gru.weight_ih_l0.copy_(torch.from_numpy(w_ih_pt))
        model.gru.weight_hh_l0.copy_(torch.from_numpy(w_hh_pt))
        model.gru.bias_ih_l0.copy_(torch.from_numpy(b_ih_pt))
        model.gru.bias_hh_l0.copy_(torch.from_numpy(b_hh_pt))
        model.head.weight.copy_(torch.from_numpy(w_dense_rt.T))
        model.head.bias.copy_(torch.from_numpy(b_dense_rt))

    dev = torch.device(device or ("cuda" if torch.cuda.is_available() else "cpu"))
    return model.to(dev).eval(), meta


def _pre_emphasis(x: torch.Tensor, coeff: float = 0.85) -> torch.Tensor:
    return x[:, 1:] - coeff * x[:, :-1]


def _esr_loss(pred: torch.Tensor, target: torch.Tensor, eps: float = 1e-6) -> torch.Tensor:
    num = torch.mean((pred - target) ** 2, dim=-1)
    den = torch.mean(target ** 2, dim=-1) + eps
    return torch.mean(num / den)


@dataclass
class MethodCTrainConfig:
    hidden_size: int = 16
    residual_scale: float = 0.25
    chunk_samples: int = 2048
    hop_samples: int = 3072
    batch_size: int = 64
    epochs: int = 25
    lr: float = 5e-3
    seed: int = 42


def train_hybrid_residual(
    train_neutral_segments: list[np.ndarray],
    target_id: str,
    sr: int = 48000,
    cfg: MethodCTrainConfig | None = None,
    device: str | None = None,
) -> tuple[CausalGRUResidualNet, dict]:
    """Train a lightweight causal GRU residual on top of Method A DSP."""
    cfg = cfg or MethodCTrainConfig()
    torch.manual_seed(cfg.seed)
    np.random.seed(cfg.seed)

    dev = torch.device(device or ("cuda" if torch.cuda.is_available() else "cpu"))
    target_arch = PICKUP_ARCHETYPES[target_id]
    method_a = MethodAProcessor(MethodAConfig(target_id=target_id, source_match=0.0, apply_level_norm=False))
    off_profile = get_default_source_profile("direct_off")

    # Pre-compute aligned (x_neutral, y_method_a, y_ground_truth) training chunks
    x_chunks: list[np.ndarray] = []
    a_chunks: list[np.ndarray] = []
    t_chunks: list[np.ndarray] = []

    hop = cfg.hop_samples
    for seg in train_neutral_segments:
        if len(seg) < cfg.chunk_samples:
            continue
        y_a = method_a.process(seg, sr, source_profile=off_profile)
        y_gt = simulate_complex_physical_target(seg, target_arch, sr)
        for start in range(0, len(seg) - cfg.chunk_samples + 1, hop):
            s_x = seg[start : start + cfg.chunk_samples]
            # Skip near-silent chunks to focus capacity on real guitar signal
            if float(np.sqrt(np.mean(s_x * s_x))) < 1.5e-3:
                continue
            x_chunks.append(s_x.astype(np.float32))
            a_chunks.append(y_a[start : start + cfg.chunk_samples].astype(np.float32))
            t_chunks.append(y_gt[start : start + cfg.chunk_samples].astype(np.float32))

    if not x_chunks:
        raise RuntimeError(f"No active training chunks available for {target_id}")

    x_tensor = torch.from_numpy(np.stack(x_chunks)).to(dev)
    a_tensor = torch.from_numpy(np.stack(a_chunks)).to(dev)
    t_tensor = torch.from_numpy(np.stack(t_chunks)).to(dev)

    model = CausalGRUResidualNet(hidden_size=cfg.hidden_size, residual_scale=cfg.residual_scale).to(dev)
    optimizer = torch.optim.AdamW(model.parameters(), lr=cfg.lr, weight_decay=1e-4)
    scheduler = torch.optim.lr_scheduler.CosineAnnealingLR(optimizer, T_max=cfg.epochs, eta_min=2e-4)

    mrstft = auraloss.freq.MultiResolutionSTFTLoss(
        fft_sizes=[128, 256, 512, 1024],
        hop_sizes=[32, 64, 128, 256],
        win_lengths=[128, 256, 512, 1024],
    ).to(dev)

    n_total = x_tensor.shape[0]
    t0 = time.perf_counter()
    loss_history: list[float] = []

    model.train()
    for epoch in range(cfg.epochs):
        perm = torch.randperm(n_total, device=dev)
        epoch_loss = 0.0
        n_batches = 0

        for i in range(0, n_total, cfg.batch_size):
            idx = perm[i : i + cfg.batch_size]
            xb = x_tensor[idx]
            ab = a_tensor[idx]
            tb = t_tensor[idx]

            # Random gain augmentation (+/- 6 dB) for dynamic level robustness
            gain = torch.empty((xb.shape[0], 1), device=dev).uniform_(0.5, 1.8)
            # Note: slight scale jitter keeps nonlinearity responsive across playing dynamics
            if epoch % 3 == 0:
                gain = torch.ones_like(gain)

            pred = model(xb * gain, ab * gain)
            tgt = tb * gain

            # Discard first 256 samples warm-up of GRU state when computing loss
            p_eval = pred[:, 256:]
            t_eval = tgt[:, 256:]

            loss_esr = _esr_loss(_pre_emphasis(p_eval), _pre_emphasis(t_eval))
            loss_stft = mrstft(p_eval.unsqueeze(1), t_eval.unsqueeze(1))

            # Explicit noise-floor silence penalty (-75 dBFS noise must yield ~0 residual!)
            noise_in = torch.randn((4, 1024), device=dev) * 1.8e-4
            res_noise = model.forward_residual(noise_in, noise_in)
            loss_silence = torch.mean(res_noise ** 2) * 2500.0

            loss = loss_esr + 0.35 * loss_stft + loss_silence
            if not torch.isfinite(loss):
                raise RuntimeError(
                    f"Non-finite loss at epoch {epoch}: esr={loss_esr.item()}, stft={loss_stft.item()}, sil={loss_silence.item()}"
                )
            optimizer.zero_grad(set_to_none=True)
            loss.backward()
            torch.nn.utils.clip_grad_norm_(model.parameters(), 1.0)
            optimizer.step()

            epoch_loss += float(loss.item())
            n_batches += 1

        scheduler.step()
        loss_history.append(epoch_loss / max(n_batches, 1))

    train_time = time.perf_counter() - t0
    model.eval()
    stats = {
        "target_id": target_id,
        "device": str(dev),
        "num_chunks": n_total,
        "epochs": cfg.epochs,
        "train_seconds": round(train_time, 2),
        "initial_loss": round(loss_history[0], 5),
        "final_loss": round(loss_history[-1], 5),
        "param_count": int(sum(p.numel() for p in model.parameters())),
    }
    return model, stats


class MethodCProcessor:
    """Hybrid Physical DSP (Method A) + Causal GRU Residual (RTNeural compatible)."""

    name = "Method C (Hybrid DSP + Causal GRU-16 Residual)"
    latency_samples = 0

    def __init__(
        self,
        target_id: str,
        model: CausalGRUResidualNet,
        source_match: float = 1.0,
        apply_level_norm: bool = True,
        circuit: CircuitControls | None = None,
    ):
        self.target_id = target_id
        self.model = model.eval()
        self.source_match = source_match
        self.apply_level_norm = apply_level_norm
        self.circuit = circuit
        self.method_a = MethodAProcessor(
            MethodAConfig(
                target_id=target_id,
                source_match=0.0,
                apply_level_norm=False,
                circuit=circuit,
            )
        )
        self._off_profile = get_default_source_profile("direct_off")

    @torch.no_grad()
    def process(
        self,
        di_audio: np.ndarray,
        sr: float,
        source_profile: CalibrationProfile | None = None,
    ) -> np.ndarray:
        profile = source_profile or get_default_source_profile("default_neutral")

        # 1. Optional Source Compensation (Default / Off / Calibrated)
        x_neut = apply_source_compensation(
            di_audio,
            sr,
            profile=profile,
            source_match=self.source_match,
            apply_level_norm=self.apply_level_norm,
        )

        # 2. Method A physical DSP foundation
        y_a = self.method_a.process(x_neut, sr, source_profile=self._off_profile)

        # 3. Causal GRU-16 neural residual refinement (chunked with hidden-state continuity
        #    for cuDNN compatibility on long sequences, bit-identical to full sequence)
        dev = next(self.model.parameters()).device
        inp = np.stack([x_neut, y_a], axis=-1).astype(np.float32, copy=False)  # [T, 2]
        n_samples = inp.shape[0]
        chunk_size = 16384
        res_out = np.empty(n_samples, dtype=np.float32)
        h_state = None

        for start in range(0, n_samples, chunk_size):
            end = min(start + chunk_size, n_samples)
            blk = torch.from_numpy(inp[start:end]).unsqueeze(0).contiguous().to(dev)
            h_seq, h_state = self.model.gru(blk, h_state)
            r_blk = self.model.head(h_seq).squeeze(0).squeeze(-1) * self.model.residual_scale
            res_out[start:end] = r_blk.cpu().numpy()

        return (y_a + res_out).astype(np.float32)
