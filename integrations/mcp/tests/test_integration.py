"""Real stdio client/server and upstream executable integration tests."""
import os
import sys
import tempfile
import unittest
from pathlib import Path

from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client

SERVER = Path(__file__).resolve().parents[1] / "server.py"
sys.path.insert(0, str(SERVER.parent))
from engine_tools import EngineTools


class MCPIntegration(unittest.IsolatedAsyncioTestCase):
    async def test_end_to_end(self):
        binary = Path(os.environ["FIRING_ORDER_BINARY"]).resolve()
        with tempfile.TemporaryDirectory(prefix="firing order test ") as output:
            params = StdioServerParameters(
                command=sys.executable, args=[str(SERVER)],
                env={**os.environ, "FIRING_ORDER_BINARY": str(binary),
                     "FIRING_ORDER_OUTPUT_DIR": output},
            )
            async with stdio_client(params) as (read, write):
                async with ClientSession(read, write) as session:
                    await session.initialize()
                    listing = await session.list_tools()
                    self.assertEqual({tool.name for tool in listing.tools},
                                     {"status", "list_engines", "render_engine", "analyze_render"})
                    async def call(name, args):
                        result = await session.call_tool(name, args)
                        self.assertFalse(result.isError, result.content)
                        return result.structuredContent
                    status = await call("status", {})
                    self.assertTrue(status["version"].startswith("firing-order "))
                    self.assertGreaterEqual(status["engine_count"], 19)
                    engines = (await call("list_engines", {}))["result"]
                    self.assertEqual(engines[0]["name"], "Muscle V8")
                    result = await call("render_engine", {
                        "engine_id": 1, "seconds": 1.0, "microphone": "cabin",
                        "telemetry": True,
                    })
                    self.assertTrue(Path(result["wav_path"]).is_file())
                    self.assertTrue(Path(result["telemetry_path"]).is_file())
                    self.assertGreater(result["telemetry_rows"], 0)
                    self.assertAlmostEqual(result["audio"]["duration_seconds"], 1, places=2)
                    self.assertEqual(result["audio"]["sample_rate_hz"], 48000)
                    self.assertFalse(result["audio"]["silent"])
                    self.assertEqual(Path(result["wav_path"]).parent.parent, Path(output).resolve())
                    analysis = await call("analyze_render", {"render_id": result["render_id"]})
                    self.assertEqual(analysis["rms_dbfs"], result["audio"]["rms_dbfs"])
                    second = await call("render_engine", {
                        "engine_id": 1, "seconds": 0.5, "microphone": "engine_bay",
                        "telemetry": False,
                    })
                    self.assertNotEqual(second["render_id"], result["render_id"])
                    self.assertIsNone(second["telemetry_path"])
                    for invalid in (
                        {"engine_id": 999, "seconds": 1},
                        {"engine_id": 1, "seconds": 61},
                        {"engine_id": 1, "seconds": -1},
                        {"engine_id": 1, "microphone": "invalid"},
                        {"engine_id": "1; echo bad"},
                    ):
                        self.assertTrue((await session.call_tool("render_engine", invalid)).isError)
                    self.assertTrue((await session.call_tool("analyze_render", {"render_id": "../file"})).isError)
                    self.assertEqual(len(list(Path(output).iterdir())), 2)

    async def test_bad_binary(self):
        with tempfile.TemporaryDirectory() as folder:
            with self.assertRaisesRegex(ValueError, "executable"):
                EngineTools(Path(folder) / "missing", Path(folder) / "renders")


if __name__ == "__main__":
    unittest.main()
