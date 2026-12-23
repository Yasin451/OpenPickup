#!/usr/bin/env python3
"""OpenPickup — Open-Licensed Guitar DI Dataset Downloader & Verifier.

Downloads and verifies only permissively licensed (CC BY 4.0 / CC0) Dry/DI
electric guitar datasets from Zenodo:
  - EGSet12 (Zenodo 11406378, CC BY 4.0 / CC0)
  - Guitar-TECHS (Zenodo 14963133, CC BY 4.0)

Also discovers local user-recorded DI files in `<repo>/datasets/user_di/`
(tagged `CC0-User`) and generates a unified `manifest.json` with audio
integrity metrics (sample rate, duration, RMS/peak dBFS, DC offset, clipping).

Non-commercial (CC BY-NC / CC BY-NC-ND) datasets are intentionally excluded.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import os
import re
import sys
import time
import zipfile
from dataclasses import asdict, dataclass
from datetime import datetime, timezone
from pathlib import Path
from typing import Iterable

import numpy as np
import requests
import soundfile as sf
from tqdm import tqdm


ZENODO_API_TEMPLATE = "https://zenodo.org/api/records/{record_id}"
USER_AGENT = "OpenPickup-DatasetFetcher/0.1 (GPLv3 Open-Source Guitar DSP Research)"

DATASET_SPECS = {
    "egset12": {
        "name": "EGSet12",
        "record_id": "11406378",
        "license": "CC-BY-4.0",
        "allow_for_training": True,
        "all_wavs_are_di": True,
        "doi": "10.5281/zenodo.11406378",
    },
    "guitar_techs": {
        "name": "Guitar-TECHS",
        "record_id": "14963133",
        "license": "CC-BY-4.0",
        "allow_for_training": True,
        "all_wavs_are_di": False,
        "doi": "10.5281/zenodo.14963133",
    },
    "five_guitar": {
        "name": "Five Guitar Dataset (DI Tracks)",
        "record_id": "4988354",
        "license": "CC-BY-4.0",
        "allow_for_training": True,
        "all_wavs_are_di": True,
        "doi": "10.5281/zenodo.4988354",
    },
    "egfxset_clean": {
        "name": "EGFxSet Clean (5-Position Single-Coil)",
        "record_id": "7044411",
        "license": "CC-BY-4.0",
        "allow_for_training": True,
        "all_wavs_are_di": True,
        "doi": "10.5281/zenodo.7044411",
    },
}

# Patterns matching Direct Input (DI) tracks inside multi-perspective archives
DI_INCLUDE_REGEX = re.compile(
    r"(direct[\s_\-]*input|(?:^|[\\/_ \-])di(?:[\\/_ \-.]|$)|pickup[\s_\-]*di)",
    re.IGNORECASE,
)
# Exclude non-DI microphone / amplifier / room tracks if ambiguous
DI_EXCLUDE_REGEX = re.compile(
    r"(amp[\s_\-]*mic|room[\s_\-]*mic|ego[\s_\-]*mic|exo[\s_\-]*mic|egocentric|exocentric|mic[_\-]|cabinet|reverb)",
    re.IGNORECASE,
)


@dataclass
class AudioEntry:
    dataset: str
    license: str
    allow_for_training: bool
    source_record: str
    path: str
    filename: str
    sample_rate: int
    channels: int
    subtype: str
    frames: int
    duration_sec: float
    rms_dbfs: float
    peak_dbfs: float
    dc_offset: float
    clipping_samples: int
    is_mono_equivalent: bool
    file_size_bytes: int


def default_data_dir(repo_root: Path) -> Path:
    env_dir = os.environ.get("OPENPICKUP_DATA_DIR")
    if env_dir:
        return Path(env_dir)
    cache_root = Path("C:/Dev/OpenPickupCache")
    if os.name == "nt" and cache_root.exists():
        return cache_root / "datasets"
    return repo_root / "datasets"


def fetch_zenodo_record(record_id: str, timeout: int = 30) -> dict:
    url = ZENODO_API_TEMPLATE.format(record_id=record_id)
    headers = {"User-Agent": USER_AGENT, "Accept": "application/json"}
    last_err: Exception | None = None
    for attempt in range(1, 5):
        try:
            resp = requests.get(url, headers=headers, timeout=timeout)
            if resp.status_code in (429, 500, 502, 503, 504):
                wait_s = 2**attempt
                print(f"[warn] Zenodo HTTP {resp.status_code} for {record_id}, retrying in {wait_s}s...")
                time.sleep(wait_s)
                continue
            resp.raise_for_status()
            return resp.json()
        except requests.RequestException as exc:
            last_err = exc
            wait_s = 2**attempt
            print(f"[warn] Request error ({exc}), retrying in {wait_s}s...")
            time.sleep(wait_s)
    raise RuntimeError(f"Failed to query Zenodo record {record_id}: {last_err}")


def extract_zenodo_files(record_json: dict) -> list[dict]:
    files = []
    for entry in record_json.get("files", []):
        key = entry.get("key") or entry.get("filename")
        size = int(entry.get("size", 0))
        checksum = entry.get("checksum", "")
        md5 = checksum.split("md5:", 1)[1].strip().lower() if checksum.startswith("md5:") else ""
        links = entry.get("links", {})
        download_url = links.get("self") or links.get("download")
        if key and download_url:
            files.append(
                {
                    "key": key,
                    "size": size,
                    "md5": md5,
                    "url": download_url,
                }
            )
    return files


def compute_md5(file_path: Path, chunk_size: int = 1024 * 1024) -> str:
    h = hashlib.md5()
    with file_path.open("rb") as f:
        while True:
            chunk = f.read(chunk_size)
            if not chunk:
                break
            h.update(chunk)
    return h.hexdigest().lower()


def download_file_verified(
    url: str,
    dest_path: Path,
    expected_md5: str = "",
    expected_size: int = 0,
) -> Path:
    dest_path.parent.mkdir(parents=True, exist_ok=True)

    if dest_path.exists():
        if expected_md5:
            actual = compute_md5(dest_path)
            if actual == expected_md5:
                print(f"  [ok] Verified existing: {dest_path.name} (MD5 match)")
                return dest_path
            print(f"  [warn] MD5 mismatch on existing {dest_path.name}; re-downloading...")
        elif expected_size and dest_path.stat().st_size == expected_size:
            print(f"  [ok] Existing file matches size: {dest_path.name}")
            return dest_path

    part_path = dest_path.with_suffix(dest_path.suffix + ".part")
    headers = {"User-Agent": USER_AGENT}

    for attempt in range(1, 5):
        try:
            with requests.get(url, headers=headers, stream=True, timeout=(30, 120)) as resp:
                if resp.status_code in (429, 500, 502, 503, 504):
                    wait_s = 2**attempt
                    print(f"  [warn] HTTP {resp.status_code} downloading {dest_path.name}, retrying in {wait_s}s...")
                    time.sleep(wait_s)
                    continue
                resp.raise_for_status()
                total = int(resp.headers.get("content-length", expected_size or 0))
                md5_hash = hashlib.md5()
                with part_path.open("wb") as out_f, tqdm(
                    total=total if total > 0 else None,
                    unit="B",
                    unit_scale=True,
                    unit_divisor=1024,
                    desc=f"  {dest_path.name}",
                ) as pbar:
                    for chunk in resp.iter_content(chunk_size=1024 * 512):
                        if not chunk:
                            continue
                        out_f.write(chunk)
                        md5_hash.update(chunk)
                        pbar.update(len(chunk))

                actual_md5 = md5_hash.hexdigest().lower()
                if expected_md5 and actual_md5 != expected_md5:
                    raise ValueError(
                        f"MD5 mismatch for {dest_path.name}: expected {expected_md5}, got {actual_md5}"
                    )
                if dest_path.exists():
                    dest_path.unlink()
                part_path.replace(dest_path)
                print(f"  [ok] Downloaded & MD5 verified: {dest_path.name}")
                return dest_path
        except Exception as exc:
            if part_path.exists():
                part_path.unlink(missing_ok=True)
            if attempt == 4:
                raise RuntimeError(f"Failed downloading {dest_path.name}: {exc}") from exc
            wait_s = 2**attempt
            print(f"  [warn] Download error ({exc}), retrying in {wait_s}s...")
            time.sleep(wait_s)

    raise RuntimeError(f"Unexpected download termination for {dest_path.name}")


def is_di_member(member_name: str, all_wavs_are_di: bool) -> bool:
    if not member_name.lower().endswith(".wav"):
        return False
    if "__macosx" in member_name.lower() or Path(member_name).name.startswith("._"):
        return False
    if all_wavs_are_di:
        return True
    if DI_EXCLUDE_REGEX.search(member_name):
        return False
    return bool(DI_INCLUDE_REGEX.search(member_name))


def extract_archive(
    archive_path: Path,
    extract_dir: Path,
    *,
    di_only: bool,
    all_wavs_are_di: bool,
    archive_md5: str = "",
) -> int:
    marker = extract_dir / f".{archive_path.name}.extracted.json"
    if marker.exists():
        try:
            meta = json.loads(marker.read_text(encoding="utf-8"))
            if meta.get("md5") == archive_md5 and meta.get("di_only") == di_only:
                print(f"  [ok] Already extracted: {archive_path.name} ({meta.get('extracted_wavs', 0)} WAVs)")
                return int(meta.get("extracted_wavs", 0))
        except Exception:
            pass

    extract_dir.mkdir(parents=True, exist_ok=True)
    extracted_count = 0

    with zipfile.ZipFile(archive_path, "r") as zf:
        all_wav_members = [
            m for m in zf.namelist()
            if m.lower().endswith(".wav")
            and "__macosx" not in m.lower()
            and not Path(m).name.startswith("._")
        ]

        if di_only and not all_wavs_are_di:
            selected = [m for m in all_wav_members if is_di_member(m, all_wavs_are_di=False)]
            if not selected and all_wav_members:
                sample_paths = all_wav_members[:5]
                print(
                    f"  [warn] No explicit DI filename match in {archive_path.name}; "
                    f"sample paths: {sample_paths}"
                )
        else:
            selected = all_wav_members

        # Also extract small metadata/README/license text files if present
        meta_members = [
            m for m in zf.namelist()
            if m.lower().endswith((".txt", ".md", ".json", ".csv"))
            and "__macosx" not in m.lower()
            and not Path(m).name.startswith("._")
            and zf.getinfo(m).file_size <= 5 * 1024 * 1024
        ]

        for member in selected + meta_members:
            # Prevent zip-slip path traversal
            rel = Path(member)
            if rel.is_absolute() or ".." in rel.parts:
                continue
            target = extract_dir / rel
            target.parent.mkdir(parents=True, exist_ok=True)
            with zf.open(member) as src, target.open("wb") as dst:
                while True:
                    buf = src.read(1024 * 512)
                    if not buf:
                        break
                    dst.write(buf)
            if member.lower().endswith(".wav"):
                extracted_count += 1

    marker.write_text(
        json.dumps(
            {
                "archive": archive_path.name,
                "md5": archive_md5,
                "di_only": di_only,
                "extracted_wavs": extracted_count,
                "timestamp_utc": datetime.now(timezone.utc).isoformat(),
            },
            indent=2,
        ),
        encoding="utf-8",
    )
    print(f"  [ok] Extracted {extracted_count} WAV files from {archive_path.name}")
    return extracted_count


def select_guitar_techs_files(
    files: list[dict],
    *,
    mode: str,
    max_mb: float,
    pattern: str | None,
) -> list[dict]:
    if mode == "full":
        return files

    if pattern:
        rx = re.compile(pattern, re.IGNORECASE)
        return [f for f in files if rx.search(f["key"])]

    # Prefer archives explicitly containing DI or broad musical excerpts/chords/singlenotes
    # while staying within the max_mb budget and getting diversity across performers.
    def priority_score(item: dict) -> tuple[int, int, int]:
        name = item["key"].lower()
        is_zip_or_wav = 0 if name.endswith((".zip", ".wav")) else 2
        # Prefer explicit DI archives or core musical categories (excerpts, chords, single notes, scales)
        di_bonus = 0 if ("di" in re.split(r"[^a-z0-9]+", name) or "direct" in name) else 1
        cat_priority = 5
        if any(k in name for k in ("excerpt", "music", "riff", "solo")):
            cat_priority = 0
        elif any(k in name for k in ("chord", "single", "note")):
            cat_priority = 1
        elif any(k in name for k in ("scale", "tech")):
            cat_priority = 2
        elif name.endswith((".txt", ".md", ".json", ".csv")):
            cat_priority = 0
        return (is_zip_or_wav, di_bonus, cat_priority)

    ordered = sorted(files, key=lambda item: (priority_score(item), item["size"]))

    selected: list[dict] = []
    budget_bytes = int(max_mb * 1024 * 1024)
    used_bytes = 0

    for item in ordered:
        name = item["key"].lower()
        # Always include small metadata files (< 10 MB)
        if not name.endswith((".zip", ".tar", ".gz", ".7z", ".wav")) and item["size"] < 10 * 1024 * 1024:
            selected.append(item)
            continue
        if used_bytes + item["size"] <= budget_bytes or not any(
            s["key"].lower().endswith((".zip", ".wav")) for s in selected
        ):
            selected.append(item)
            used_bytes += item["size"]

    return selected


def inspect_wav_file(
    wav_path: Path,
    *,
    dataset: str,
    license_id: str,
    allow_for_training: bool,
    source_record: str,
) -> AudioEntry:
    info = sf.info(str(wav_path))
    sum_sq = 0.0
    sum_val = 0.0
    total_samples = 0
    peak = 0.0
    clipping = 0
    mono_equiv = info.channels == 1

    with sf.SoundFile(str(wav_path), mode="r") as f:
        while True:
            block = f.read(frames=65536, dtype="float32", always_2d=True)
            if block.shape[0] == 0:
                break
            block64 = block.astype(np.float64, copy=False)
            sum_sq += float(np.sum(block64 * block64))
            sum_val += float(np.sum(block64))
            total_samples += int(block64.size)
            block_peak = float(np.max(np.abs(block64)))
            if block_peak > peak:
                peak = block_peak
            clipping += int(np.sum(np.abs(block64) >= 0.9999))
            if mono_equiv is False and block.shape[1] >= 2:
                pass
            elif info.channels == 2 and mono_equiv:
                pass

    # Check stereo L==R equivalence accurately for 2-channel files
    if info.channels == 2:
        mono_equiv = True
        with sf.SoundFile(str(wav_path), mode="r") as f:
            while True:
                block = f.read(frames=65536, dtype="float32", always_2d=True)
                if block.shape[0] == 0:
                    break
                if float(np.max(np.abs(block[:, 0] - block[:, 1]))) > 1e-6:
                    mono_equiv = False
                    break

    rms = math.sqrt(sum_sq / max(total_samples, 1))
    rms_dbfs = 20.0 * math.log10(max(rms, 1e-12))
    peak_dbfs = 20.0 * math.log10(max(peak, 1e-12))
    dc_offset = sum_val / max(total_samples, 1)

    return AudioEntry(
        dataset=dataset,
        license=license_id,
        allow_for_training=allow_for_training,
        source_record=source_record,
        path=str(wav_path.resolve()),
        filename=wav_path.name,
        sample_rate=int(info.samplerate),
        channels=int(info.channels),
        subtype=str(info.subtype),
        frames=int(info.frames),
        duration_sec=round(float(info.duration), 4),
        rms_dbfs=round(rms_dbfs, 3),
        peak_dbfs=round(peak_dbfs, 3),
        dc_offset=round(dc_offset, 7),
        clipping_samples=clipping,
        is_mono_equivalent=mono_equiv,
        file_size_bytes=int(wav_path.stat().st_size),
    )


def discover_wavs(root_dir: Path) -> Iterable[Path]:
    if not root_dir.exists():
        return []
    return sorted(
        p for p in root_dir.rglob("*")
        if p.is_file()
        and p.suffix.lower() == ".wav"
        and "__macosx" not in str(p).lower()
        and not p.name.startswith("._")
    )


def print_listing(records_files: dict[str, list[dict]]) -> None:
    print("\n=== Open-Licensed Zenodo Dataset Manifest (CC BY 4.0 / CC0 Only) ===")
    for ds_key, files in records_files.items():
        spec = DATASET_SPECS[ds_key]
        total_mb = sum(f["size"] for f in files) / (1024 * 1024)
        print(
            f"\n[{spec['name']}] Zenodo {spec['record_id']} | "
            f"License: {spec['license']} | Files: {len(files)} | Total: {total_mb:.1f} MB"
        )
        for item in files:
            mb = item["size"] / (1024 * 1024)
            print(f"  - {item['key']:<52} {mb:8.2f} MB  md5:{item['md5'][:12]}")


def main() -> int:
    repo_root = Path(__file__).resolve().parent.parent

    parser = argparse.ArgumentParser(
        description="Download and verify open-licensed guitar DI datasets for OpenPickup."
    )
    parser.add_argument(
        "--data-dir",
        type=Path,
        default=default_data_dir(repo_root),
        help="Target directory for downloaded datasets and manifest.json.",
    )
    parser.add_argument(
        "--user-di-dir",
        type=Path,
        default=repo_root / "datasets" / "user_di",
        help="Directory scanned for user-provided reference DI WAV recordings.",
    )
    parser.add_argument(
        "--datasets",
        nargs="+",
        choices=["all", "egset12", "guitar_techs", "five_guitar", "egfxset_clean", "user_di"],
        default=["all"],
        help="Datasets to include.",
    )
    parser.add_argument(
        "--mode",
        choices=["representative", "full"],
        default="representative",
        help="Representative subset (bounded disk usage) or full archive download.",
    )
    parser.add_argument(
        "--max-guitar-techs-mb",
        type=float,
        default=400.0,
        help="Soft download size budget (MB) for Guitar-TECHS in representative mode.",
    )
    parser.add_argument(
        "--guitar-techs-pattern",
        type=str,
        default=None,
        help="Optional regex filter for Guitar-TECHS archive filenames.",
    )
    parser.add_argument(
        "--extract-all",
        action="store_true",
        help="Extract all WAV tracks from multi-mic archives instead of DI-only.",
    )
    parser.add_argument(
        "--list-only",
        action="store_true",
        help="Query Zenodo file lists and sizes without downloading.",
    )
    parser.add_argument(
        "--manifest-only",
        action="store_true",
        help="Skip downloads and regenerate manifest.json from local files.",
    )
    args = parser.parse_args()

    selected_ds = set(args.datasets)
    if "all" in selected_ds:
        selected_ds = {"egset12", "guitar_techs", "five_guitar", "egfxset_clean", "user_di"}

    di_only = not args.extract_all
    data_dir: Path = args.data_dir
    user_di_dir: Path = args.user_di_dir

    print(f"[OpenPickup] Data directory : {data_dir}")
    print(f"[OpenPickup] User DI folder : {user_di_dir}")

    records_files: dict[str, list[dict]] = {}
    if not args.manifest_only:
        for ds_key in ("egset12", "guitar_techs", "five_guitar", "egfxset_clean"):
            if ds_key not in selected_ds:
                continue
            spec = DATASET_SPECS[ds_key]
            print(f"[OpenPickup] Querying Zenodo record {spec['record_id']} ({spec['name']})...")
            record = fetch_zenodo_record(spec["record_id"])
            records_files[ds_key] = extract_zenodo_files(record)

        if args.list_only:
            print_listing(records_files)
            return 0

        data_dir.mkdir(parents=True, exist_ok=True)

        for ds_key, files in records_files.items():
            spec = DATASET_SPECS[ds_key]
            ds_dir = data_dir / ds_key
            archives_dir = ds_dir / "archives"
            extracted_dir = ds_dir / "audio"

            if ds_key == "guitar_techs":
                chosen = select_guitar_techs_files(
                    files,
                    mode=args.mode,
                    max_mb=args.max_guitar_techs_mb,
                    pattern=args.guitar_techs_pattern,
                )
            elif ds_key == "egset12" and args.mode == "representative":
                chosen = [f for f in files if f["key"].lower().endswith(".wav")]
            elif ds_key == "five_guitar":
                chosen = [f for f in files if f["key"].lower().endswith("_di.wav")]
            elif ds_key == "egfxset_clean":
                chosen = [f for f in files if f["key"].lower() in ("clean.zip", "egfxset_metadata.csv")]
            else:
                chosen = files

            total_mb = sum(f["size"] for f in chosen) / (1024 * 1024)
            print(
                f"\n[OpenPickup] Processing {spec['name']} "
                f"({len(chosen)}/{len(files)} files, {total_mb:.1f} MB)..."
            )

            for item in chosen:
                key = item["key"]
                if key.lower().endswith(".wav"):
                    target = extracted_dir / key
                else:
                    target = archives_dir / key

                downloaded = download_file_verified(
                    item["url"],
                    target,
                    expected_md5=item["md5"],
                    expected_size=item["size"],
                )

                if downloaded.suffix.lower() == ".zip":
                    extract_archive(
                        downloaded,
                        extracted_dir / downloaded.stem,
                        di_only=di_only,
                        all_wavs_are_di=spec["all_wavs_are_di"],
                        archive_md5=item["md5"],
                    )

    # Scan all verified local audio files and write manifest.json
    entries: list[AudioEntry] = []

    for ds_key in ("egset12", "guitar_techs", "five_guitar", "egfxset_clean"):
        if ds_key not in selected_ds:
            continue
        spec = DATASET_SPECS[ds_key]
        wavs = list(discover_wavs(data_dir / ds_key / "audio"))
        for wav in tqdm(wavs, desc=f"Inspecting {spec['name']}", disable=len(wavs) == 0):
            entries.append(
                inspect_wav_file(
                    wav,
                    dataset=ds_key,
                    license_id=spec["license"],
                    allow_for_training=spec["allow_for_training"],
                    source_record=f"zenodo:{spec['record_id']}",
                )
            )

    if "user_di" in selected_ds:
        user_wavs = list(discover_wavs(user_di_dir))
        for wav in user_wavs:
            entries.append(
                inspect_wav_file(
                    wav,
                    dataset="user_di",
                    license_id="CC0-User",
                    allow_for_training=True,
                    source_record="local:datasets/user_di",
                )
            )

    data_dir.mkdir(parents=True, exist_ok=True)
    manifest_path = data_dir / "manifest.json"
    summary_by_dataset: dict[str, dict] = {}
    for entry in entries:
        bucket = summary_by_dataset.setdefault(
            entry.dataset,
            {
                "license": entry.license,
                "allow_for_training": entry.allow_for_training,
                "file_count": 0,
                "total_duration_sec": 0.0,
                "sample_rates": set(),
                "total_clipping_samples": 0,
                "rms_values": [],
            },
        )
        bucket["file_count"] += 1
        bucket["total_duration_sec"] += entry.duration_sec
        bucket["sample_rates"].add(entry.sample_rate)
        bucket["total_clipping_samples"] += entry.clipping_samples
        bucket["rms_values"].append(entry.rms_dbfs)

    serialized_summary = {}
    for ds_name, stats in summary_by_dataset.items():
        rms_vals = stats["rms_values"]
        serialized_summary[ds_name] = {
            "license": stats["license"],
            "allow_for_training": stats["allow_for_training"],
            "file_count": stats["file_count"],
            "total_duration_sec": round(stats["total_duration_sec"], 2),
            "sample_rates": sorted(stats["sample_rates"]),
            "total_clipping_samples": stats["total_clipping_samples"],
            "median_rms_dbfs": round(float(np.median(rms_vals)), 2) if rms_vals else None,
        }

    manifest = {
        "schema_version": "1.0",
        "generated_utc": datetime.now(timezone.utc).isoformat(),
        "data_dir": str(data_dir.resolve()),
        "user_di_dir": str(user_di_dir.resolve()),
        "summary": serialized_summary,
        "files": [asdict(e) for e in entries],
    }

    manifest_path.write_text(json.dumps(manifest, indent=2), encoding="utf-8")

    print("\n=== Dataset Integrity Summary ===")
    if not serialized_summary:
        print("  (No WAV files discovered yet.)")
    for ds_name, stats in serialized_summary.items():
        print(
            f"  - {ds_name:<14} | license={stats['license']:<9} | files={stats['file_count']:<4} | "
            f"duration={stats['total_duration_sec']:7.1f}s | sr={stats['sample_rates']} | "
            f"median_rms={stats['median_rms_dbfs']} dBFS | clipped={stats['total_clipping_samples']}"
        )
    print(f"\n[OpenPickup] Wrote manifest: {manifest_path}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
