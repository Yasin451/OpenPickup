#!/usr/bin/env python3
"""OpenPickup — .opm (Open Pickup Model) Schema & Trademark Compliance Validator.

Used by developers and community contributors (see CONTRIBUTING_MODELS.md) to
validate `.opm` model JSON files before sharing or submitting pull requests.
"""

from __future__ import annotations

import argparse
import json
from pathlib import Path
import re
import sys

FORBIDDEN_BRAND_PATTERNS = [
    r"\bfender\b",
    r"\bstratocaster\b",
    r"\btelecaster\b",
    r"\bgibson\b",
    r"\bles\s+paul\b",
    r"\bseymour\s+duncan\b",
    r"\bdimarzio\b",
    r"\bemg\b",
    r"\bblue\s+cat\b",
    r"\bre-guitar\b",
]
FORBIDDEN_RX = re.compile("|".join(FORBIDDEN_BRAND_PATTERNS), re.IGNORECASE)

REQUIRED_PICKUP_KEYS = {
    "inductance_h": (0.1, 20.0),
    "resistance_ohm": (100.0, 50000.0),
    "coil_cap_pf": (10.0, 1000.0),
    "eddy_damping": (0.0, 2.0),
    "default_pot_kohm": (50.0, 2000.0),
    "default_cable_pf": (50.0, 2500.0),
    "low_shelf_hz": (40.0, 600.0),
    "low_shelf_db": (-12.0, 12.0),
    "mid_voicing_hz": (150.0, 4000.0),
    "mid_voicing_q": (0.2, 10.0),
    "mid_voicing_db": (-12.0, 12.0),
    "comb_notch_hz": (200.0, 12000.0),
    "comb_notch_q": (0.3, 12.0),
    "comb_notch_db": (-18.0, 12.0),
    "comb_harmonic_db": (-18.0, 12.0),
    "transient_amount": (-1.0, 1.0),
    "mag_saturation": (0.0, 1.0),
    "even_asymmetry": (-0.25, 0.25),
    "output_level_db": (-18.0, 18.0),
}

ALLOWED_LICENSES = {"CC0-1.0", "CC-BY-4.0", "GPL-3.0-or-later", "MIT"}


def validate_opm_file(path: Path) -> list[str]:
    errors: list[str] = []
    try:
        raw_text = path.read_text(encoding="utf-8")
        data = json.loads(raw_text)
    except Exception as exc:
        return [f"Invalid JSON: {exc}"]

    # Trademark hygiene check
    for match in FORBIDDEN_RX.finditer(raw_text):
        errors.append(f"Trademarked brand term detected: '{match.group(0)}'")

    if data.get("schema_version") != "1.0":
        errors.append(f"Unsupported schema_version: {data.get('schema_version')!r} (expected '1.0')")

    kind = data.get("kind", "pickup_model")
    if kind not in ("pickup_model", "calibration_profile"):
        errors.append(f"Invalid kind: {kind!r}")

    for field in ("id", "name", "family", "author", "license"):
        val = data.get(field)
        if not isinstance(val, str) or not val.strip():
            errors.append(f"Missing or empty metadata field: '{field}'")

    lic = data.get("license", "")
    if lic not in ALLOWED_LICENSES:
        errors.append(f"License '{lic}' is not in permissive allowed set {sorted(ALLOWED_LICENSES)}")

    if kind == "pickup_model":
        pickup = data.get("pickup")
        if not isinstance(pickup, dict):
            errors.append("Missing 'pickup' object")
        else:
            for k, (lo, hi) in REQUIRED_PICKUP_KEYS.items():
                if k not in pickup:
                    errors.append(f"Missing pickup.{k}")
                elif not isinstance(pickup[k], (int, float)):
                    errors.append(f"pickup.{k} must be numeric")
                elif not (lo <= float(pickup[k]) <= hi):
                    errors.append(f"pickup.{k}={pickup[k]} out of safe range [{lo}, {hi}]")

        body = data.get("body")
        if not isinstance(body, dict) or "type" not in body:
            errors.append("Missing 'body' object or 'body.type'")
        else:
            modes = body.get("modes", [])
            if not isinstance(modes, list) or len(modes) > 6:
                errors.append("'body.modes' must be a list of at most 6 resonant modes")

        neural = data.get("neural_residual", {})
        if isinstance(neural, dict) and neural.get("enabled"):
            rt = neural.get("rtneural")
            if not isinstance(rt, dict) or "layers" not in rt or len(rt["layers"]) != 2:
                errors.append("Enabled neural_residual must contain 2 RTNeural layers (GRU + Dense)")

    return errors


def main() -> int:
    parser = argparse.ArgumentParser(description="Validate OpenPickup .opm files.")
    parser.add_argument("paths", nargs="+", type=Path, help="Files or directories to validate")
    args = parser.parse_args()

    files: list[Path] = []
    for p in args.paths:
        if p.is_dir():
            files.extend(sorted(p.glob("*.opm")))
        elif p.is_file():
            files.append(p)

    if not files:
        print("No .opm files found.")
        return 1

    failed = 0
    for f in files:
        errs = validate_opm_file(f)
        if errs:
            failed += 1
            print(f"[FAIL] {f.name}:")
            for e in errs:
                print(f"       - {e}")
        else:
            print(f"[OK]   {f.name}")

    print(f"\nValidated {len(files)} .opm files: {len(files) - failed} passed, {failed} failed.")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
