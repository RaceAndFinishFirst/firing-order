"""Bounded, local adapter for the unmodified Firing Order CLI."""
from __future__ import annotations

import csv
import math
import os
import re
import shutil
import subprocess
import tempfile
import uuid
import wave
from array import array
from pathlib import Path
from typing import Literal
import sys

MICROPHONES = {"outside": 0, "engine_bay": 1, "cabin": 2}
Microphone = Literal["outside", "engine_bay", "cabin"]
MAX_SECONDS = 60
LIST_LINE = re.compile(r"^\s*(\d+)\s{2,}(.+?)\s{2,}(.+)$")
NUMBER = r"[-+]?(?:\d+(?:\.\d*)?|\.\d+)"
TRACE_LINE = re.compile(
    rf"^\s*({NUMBER}) rpm\s+({NUMBER}) gear\s+(-?\d+) v\s+({NUMBER}) "
    rf"thr\s+({NUMBER}) map\s+({NUMBER}) boost\s+({NUMBER}) kW\s+({NUMBER})\s*$"
)
PEAK_LINE = re.compile(r"\(peak (\d+) rpm, (-?\d+) kW\)\s*$")
TRACE_COLUMNS = ["time_s", "rpm", "gear", "speed_kmh", "throttle", "map_ratio", "boost", "power_kw"]


def wav_metrics(path: Path) -> dict:
    """Inspect generated stereo PCM without loading an entire file into memory."""
    with wave.open(str(path), "rb") as wav:
        channels, width, rate, frames = (
            wav.getnchannels(), wav.getsampwidth(), wav.getframerate(), wav.getnframes()
        )
        if channels != 2 or width != 2 or rate != 48000 or wav.getcomptype() != "NONE":
            raise ValueError("Expected upstream Firing Order 48 kHz stereo 16-bit PCM.")
        if not 0 < frames <= MAX_SECONDS * rate + 256:
            raise ValueError("Unexpected WAV duration.")
        peak = 0
        squares = 0
        count = clipped = 0
        while data := wav.readframes(8192):
            values = array("h", data)
            if sys.byteorder != "little":
                values.byteswap()
            peak = max(peak, max(abs(value) for value in values))
            squares += sum(value * value for value in values)
            count += len(values)
            clipped += sum(abs(value) >= 32767 for value in values)
        if count != frames * channels:
            raise ValueError("Truncated WAV audio.")
    def dbfs(value: float) -> float | None:
        return round(20 * math.log10(value / 32768), 2) if value else None
    return {
        "sample_rate_hz": rate, "channels": channels, "bits_per_sample": width * 8,
        "duration_seconds": round(frames / rate, 6),
        "peak_dbfs": dbfs(peak), "rms_dbfs": dbfs(math.sqrt(squares / count)),
        "full_scale_samples": clipped, "silent": peak == 0,
    }


class EngineTools:
    def __init__(self, binary: Path, output_dir: Path):
        # Both settings belong to the local operator, not to MCP tool callers.
        self.binary = binary.expanduser().resolve()
        self.output_dir = output_dir.expanduser().resolve()
        if not self.binary.is_file() or not os.access(self.binary, os.X_OK):
            raise ValueError("FIRING_ORDER_BINARY must point to an executable Firing Order binary.")

    @classmethod
    def from_env(cls) -> EngineTools:
        binary = os.environ.get("FIRING_ORDER_BINARY")
        if not binary:
            raise ValueError("Set FIRING_ORDER_BINARY to the absolute path of your Firing Order executable.")
        output = os.environ.get("FIRING_ORDER_OUTPUT_DIR", str(Path.home() / "FiringOrderMCP" / "renders"))
        return cls(Path(binary), Path(output))

    def _run(self, args: list[str], *, timeout: int = 15, cwd: Path | None = None) -> str:
        try:
            result = subprocess.run(
                [str(self.binary), *args], stdin=subprocess.DEVNULL,
                stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                encoding="utf-8", errors="replace", timeout=timeout,
                cwd=cwd or self.binary.parent, check=False,
            )
        except subprocess.TimeoutExpired as exc:
            raise RuntimeError("Firing Order operation timed out.") from exc
        if result.returncode:
            raise RuntimeError(f"Firing Order exited with code {result.returncode}: {result.stderr[-1000:].strip()}")
        return result.stdout

    def status(self) -> dict:
        version = self._run(["--version"]).strip()
        if not version.startswith("firing-order "):
            raise RuntimeError("Unexpected Firing Order --version response.")
        engines = self.list_engines()
        return {"version": version, "engine_count": len(engines),
                "output_directory": str(self.output_dir), "max_render_seconds": MAX_SECONDS,
                "microphones": list(MICROPHONES)}

    def list_engines(self) -> list[dict]:
        text = self._run(["--list"])
        engines = []
        for line in text.splitlines():
            if not line.strip():
                continue
            m = LIST_LINE.fullmatch(line)
            if not m:
                raise RuntimeError("Unrecognized engine list format; verify the upstream binary version.")
            engines.append({"id": int(m[1]), "name": m[2], "description": m[3]})
        if not engines or [e["id"] for e in engines] != list(range(1, len(engines) + 1)):
            raise RuntimeError("Firing Order returned an invalid engine list.")
        return engines

    def render(self, engine_id: int, seconds: float = 10,
               microphone: Microphone = "outside", telemetry: bool = True) -> dict:
        if type(engine_id) is not int:
            raise ValueError("engine_id must be an integer.")
        if isinstance(seconds, bool) or not isinstance(seconds, (int, float)) or not math.isfinite(seconds) or not 0.5 <= seconds <= MAX_SECONDS:
            raise ValueError(f"seconds must be between 0.5 and {MAX_SECONDS}.")
        if microphone not in MICROPHONES or type(telemetry) is not bool:
            raise ValueError("Invalid microphone or telemetry option.")
        engine = next((e for e in self.list_engines() if e["id"] == engine_id), None)
        if engine is None:
            raise ValueError("Unknown engine ID; call list_engines first.")
        self.output_dir.mkdir(parents=True, exist_ok=True)
        render_id = uuid.uuid4().hex
        # An isolated staging directory avoids overwrites and partial results.
        staging = Path(tempfile.mkdtemp(prefix=".render-", dir=self.output_dir))
        destination = self.output_dir / render_id
        try:
            stdout = self._run(
                ["--trace" if telemetry else "--render", str(engine_id),
                 "engine.wav", format(seconds, ".8f"), str(MICROPHONES[microphone])],
                timeout=180, cwd=staging,
            )
            metrics = wav_metrics(staging / "engine.wav")
            if abs(metrics["duration_seconds"] - seconds) > 0.006:
                raise RuntimeError("Firing Order produced an unexpected WAV duration.")
            peak = PEAK_LINE.search(stdout.strip())
            if not peak:
                raise RuntimeError("Firing Order did not report its render summary.")
            result = {"render_id": render_id, "engine": engine, "microphone": microphone,
                      "requested_seconds": seconds, "wav_path": str(destination / "engine.wav"),
                      "audio": metrics, "simulated_peak_rpm": int(peak[1]),
                      "simulated_peak_power_kw": int(peak[2]),
                      "telemetry_path": None, "telemetry_rows": None}
            if telemetry:
                rows = [m.groups() for line in stdout.splitlines() if (m := TRACE_LINE.fullmatch(line))]
                if not rows:
                    raise RuntimeError("Firing Order did not return a recognized telemetry trace.")
                with (staging / "telemetry.csv").open("w", encoding="utf-8", newline="") as file:
                    writer = csv.writer(file)
                    writer.writerow(TRACE_COLUMNS)
                    writer.writerows(rows)
                result.update({"telemetry_path": str(destination / "telemetry.csv"),
                               "telemetry_rows": len(rows)})
            staging.rename(destination)
            return result
        finally:
            if staging.exists():
                shutil.rmtree(staging)

    def analyze(self, render_id: str) -> dict:
        if not isinstance(render_id, str) or not re.fullmatch(r"[0-9a-f]{32}", render_id):
            raise ValueError("Invalid render ID.")
        path = self.output_dir / render_id / "engine.wav"
        if path.resolve() != path or not path.is_file():
            raise ValueError("No generated WAV for that render ID.")
        return {"render_id": render_id, "wav_path": str(path), **wav_metrics(path)}
