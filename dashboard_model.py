# SPDX-License-Identifier: MIT
"""Pure helpers shared by the Tk dashboard and its headless tests."""
from pathlib import Path
import math
import os
import subprocess
import tempfile

NB1_BASE = "Miata NB1 1.8"
DEFAULT_VARIANT = "NB1 Spec Race · smooth exterior"
VARIANTS = {
    DEFAULT_VARIANT: "miata-nb1-spec-race-smooth-exterior.ini",
    "NB1 Spec Race · original exterior": "miata-nb1-spec-race.ini",
    "NB1 Stock · physics reference": "miata-nb1-stock-physics.ini",
    "NB1 · experimental calibration": "miata-nb1-calibration.ini",
    "NB1 · original stock": None,
    "All built-in engines": None,
}
MIXER = {
    "exhaust_level": ("Exhaust", 0.0, 2.0),
    "intake_level": ("Intake", 0.0, 2.0),
    "mechanical_level": ("Engine mechanical", 0.0, 2.0),
    "exterior_mechanical": ("Outside mechanical", 0.0, 1.5),
    "exterior_ground": ("Outside ground reflection", 0.0, 0.6),
    "exterior_wet": ("Outside ambient reflection", 0.0, 0.4),
    "exterior_cutoff_hz": ("Outside low-pass (Hz)", 0.0, 12000.0),
}
FAULTS = {"starvation": ("fuel_starvation", 1), "misfire": ("misfire", 1), "overrev": ("overrev_headroom", .08)}


def variant_path(root, variant):
    filename = VARIANTS[variant]
    return Path(root) / "profiles" / filename if filename else None


def engine_rows(binary, profile=None):
    cmd = [str(binary)]
    if profile:
        cmd += ["--profile", str(profile)]
    out = subprocess.run(cmd + ["--list-tsv"], capture_output=True, text=True, encoding="utf-8", errors="replace", check=True, timeout=10)
    rows = [line.split("\t") for line in out.stdout.splitlines()]
    if not rows or any(len(row) != 7 for row in rows):
        raise ValueError("Incompatible engine list response.")
    return rows


def parse_sound(line):
    fields = line.strip().split()
    if not fields or fields[0] != "SOUND":
        raise ValueError("Invalid mixer response.")
    values = {k: float(v) for k, v in (entry.split("=", 1) for entry in fields[1:])}
    if values.keys() != MIXER.keys():
        raise ValueError("Incompatible mixer response.")
    for k, v in values.items():
        _, lo, hi = MIXER[k]
        if not math.isfinite(v) or not lo <= v <= hi or (k == "exterior_cutoff_hz" and 0 < v < 500):
            raise ValueError("Invalid mixer value.")
    return values


def read_profile(path):
    values = {}
    if path:
        for raw in Path(path).read_text(encoding="utf-8").splitlines():
            line = raw.strip()
            if not line or line.startswith("#"):
                continue
            key, val = (x.strip() for x in line.split("=", 1))
            if key in values:
                raise ValueError("Duplicate profile key.")
            values[key] = val
    return values


def tuned_profile(base, profile, mixer, faults, name="Dashboard tuned variant"):
    """Keep all physics and EQ of the active profile; replace only live settings."""
    values = read_profile(profile) if profile else {"base": base}
    if not values.get("base"):
        raise ValueError("Profile is missing base engine.")
    values["name"] = name
    for k, v in mixer.items():
        if k not in MIXER:
            raise ValueError("Unknown mixer setting.")
        _, lo, hi = MIXER[k]
        if not math.isfinite(v) or not lo <= v <= hi or (k == "exterior_cutoff_hz" and 0 < v < 500):
            raise ValueError("Invalid mixer setting.")
        values[k] = f"{v:.6g}"
    for k, v in faults.items():
        key, hi = FAULTS[k]
        if not math.isfinite(v) or not 0 <= v <= hi:
            raise ValueError("Invalid fault setting.")
        values[key] = f"{v:.6g}"
    return "# Saved from Firing Order dashboard; tune values are simulation settings.\n" + "\n".join(f"{k}={v}" for k,v in values.items()) + "\n"


def write_validated_profile(binary, destination, text):
    """Validate in a temporary sibling file before atomically replacing a chosen file."""
    destination = Path(destination)
    tmp = None
    try:
        with tempfile.NamedTemporaryFile(mode="w", encoding="utf-8", suffix=".ini", dir=destination.parent, delete=False) as f:
            tmp = Path(f.name)
            f.write(text)
        rows = engine_rows(binary, tmp)
        os.replace(tmp, destination)
        return rows
    finally:
        if tmp is not None and tmp.exists():
            tmp.unlink()
