# SPDX-License-Identifier: MIT
"""Check the actual release archive layout and execute its packaged binary."""
from pathlib import Path
import subprocess
import sys
import tarfile
import tempfile
import wave
import zipfile

archive=Path(sys.argv[1]).resolve()
with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp)
    if archive.suffix==".zip":
        with zipfile.ZipFile(archive) as z:z.extractall(root)
    else:
        with tarfile.open(archive,"r:gz") as t:t.extractall(root,filter="data")
    binary=root/("firing-order.exe" if archive.suffix==".zip" else "firing-order")
    for p in ("LICENSE","README.md","dashboard.py","dashboard_model.py",
              "docs/release-v1.2.md","profiles/miata-nb1-spec-race-smooth-exterior.ini",
              "examples/nb1-spec-synthetic-replay.csv"):
        assert (root/p).is_file(),p
    assert len(list((root/"profiles").glob("*.ini")))==7
    profile=root/"profiles"/"miata-nb1-spec-race-smooth-exterior.ini"
    def run(*args):
        return subprocess.run([str(binary),*map(str,args)],capture_output=True,text=True,
                              encoding="utf-8",check=True,timeout=90,cwd=root).stdout
    assert len(run("--list-tsv").splitlines())==22
    assert "Miata NB1 Spec Race Smooth Exterior" in run("--profile",profile,"--list")
    assert "exterior_cutoff_hz=5200" in run("--profile",profile,"--sound-settings",23)
    output=root/"smoke.wav"
    run("--profile",profile,"--hold",23,5500,1,0,output,0.5)
    with wave.open(str(output)) as w:
        assert w.getnframes()==24000 and w.getnchannels()==2
    # Compile packaged Python modules without launching a display server.
    for path in (root/"dashboard.py",root/"dashboard_model.py"):
        compile(path.read_text(encoding="utf-8"),str(path),"exec")
print("Packaged engine, NB1 preset, mixer metadata, WAV and dashboard files passed.")
