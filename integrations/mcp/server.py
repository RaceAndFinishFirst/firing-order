"""Local stdio MCP server; the C++ application stays independent of Python."""
from typing import Annotated

import anyio
from mcp.server.fastmcp import FastMCP
from mcp.types import ToolAnnotations
from pydantic import Field
from typing_extensions import TypedDict

from engine_tools import EngineTools, Microphone, MAX_SECONDS

class Status(TypedDict):
    version: str
    engine_count: int
    output_directory: str
    max_render_seconds: int
    microphones: list[str]


class Engine(TypedDict):
    id: int
    name: str
    description: str


class AudioMetrics(TypedDict):
    sample_rate_hz: int
    channels: int
    bits_per_sample: int
    duration_seconds: float
    peak_dbfs: float | None
    rms_dbfs: float | None
    full_scale_samples: int
    silent: bool


class Render(TypedDict):
    render_id: str
    engine: Engine
    microphone: Microphone
    requested_seconds: float
    wav_path: str
    audio: AudioMetrics
    simulated_peak_rpm: int
    simulated_peak_power_kw: int
    telemetry_path: str | None
    telemetry_rows: int | None


class Analysis(AudioMetrics):
    render_id: str
    wav_path: str


mcp = FastMCP("Firing Order")
read_only = ToolAnnotations(readOnlyHint=True, openWorldHint=False)
# One operation at a time prevents overlapping CPU-heavy simulations.
limit = anyio.CapacityLimiter(1)


async def call(method: str, *args):
    def invoke():
        return getattr(EngineTools.from_env(), method)(*args)
    return await anyio.to_thread.run_sync(invoke, limiter=limit)


@mcp.tool(annotations=read_only)
async def status() -> Status:
    """Check configured Firing Order executable, version and output directory."""
    return await call("status")


@mcp.tool(annotations=read_only)
async def list_engines() -> list[Engine]:
    """List available engines, IDs and descriptions from the actual executable."""
    return await call("list_engines")


@mcp.tool(annotations=ToolAnnotations(readOnlyHint=False, destructiveHint=False, openWorldHint=False))
async def render_engine(
    engine_id: Annotated[int, Field(strict=True, ge=1)],
    seconds: Annotated[float, Field(ge=0.5, le=MAX_SECONDS, allow_inf_nan=False)] = 10,
    microphone: Microphone = "outside",
    telemetry: bool = True,
) -> Render:
    """Render an automatic-drive demo to a new local WAV. Optionally save simulated telemetry CSV.
    Returns its absolute path for import into a local DAW and basic audio measurements.
    Does not set fixed RPM, edit profiles, play sound, or modify existing files.
    """
    return await call("render", engine_id, seconds, microphone, telemetry)


@mcp.tool(annotations=read_only)
async def analyze_render(render_id: str) -> Analysis:
    """Measure peak, unweighted RMS, full-scale samples and format of a previously generated WAV."""
    return await call("analyze", render_id)


if __name__ == "__main__":
    mcp.run(transport="stdio")
