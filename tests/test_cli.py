# SPDX-License-Identifier: MIT
"""Cross-platform CLI regression checks; no physical audio device required."""
import math
from pathlib import Path
import subprocess
import sys
import tempfile
import wave

binary = str(Path(sys.argv[1]).resolve())
root = Path(__file__).resolve().parent.parent


def run(*args, ok=True, input=None):
    p = subprocess.run([binary, *map(str,args)], input=input, capture_output=True, text=True, timeout=90)
    assert (p.returncode==0)==ok, (args,p.stdout,p.stderr)
    return p.stdout


listing=run("--list-tsv").splitlines()
assert len(listing)==21
assert listing[19].split("\t")[1]=="Miata NB1 1.8"
assert listing[20].split("\t")[1]=="Miata NB2 1.8"
for value in ("nan","inf","1junk","0","22"):
    run("--test",value,ok=False)
with tempfile.TemporaryDirectory() as folder:
    path=Path(folder)/"test.wav"
    run("--render","21",path,"0.53","2")
    with wave.open(str(path)) as f:
        assert (f.getnchannels(),f.getsampwidth(),f.getframerate(),f.getnframes())==(2,2,48000,25440)
    run("--render","21",path,"nan",ok=False)
    run("--render","21",path,"1","1.5",ok=False)
    profile=root/"profiles"/"miata-nb-track.ini"
    assert "Miata NB Track Prototype" in run("--profile",profile,"--list")
    invalid=Path(folder)/"invalid.ini"
    for content in ("base=bad\n", "base=Miata NB2 1.8\nredline=nan\n", "base=Miata NB2 1.8\nname=../../bad\n", "base=Miata NB2 1.8\nidle=800\nidle=900\n"):
        invalid.write_text(content)
        run("--profile",invalid,"--list",ok=False)
    out=run("--control-headless","21",input="volume 0.4\nstep 64\nstatus\nthrottle 1\nstep 128\nstatus\nshift 1\nstep 128\nstatus\nthrottle nan\nquit\n")
    status=[line.split()[1:] for line in out.splitlines() if line.startswith("STATUS ")]
    assert len(status)==3 and "READY 1" in out and "ERR invalid" in out
    assert all(math.isfinite(float(x)) for values in status for x in values)
    assert float(status[1][0])>float(status[0][0]),status
print("CLI, profile validation, WAV frame count, and dashboard protocol checks passed.")

out=run("--control-headless","21",input="step 128\nthrottle 1\nstep 128\nstatus\nstarvation 1\nstep 128\nstatus\nmisfire 1\nstep 128\nstatus\nquit\n")
values=[line.split()[1:] for line in out.splitlines() if line.startswith("STATUS ")]
assert len(values)==3
assert float(values[1][0]) < float(values[0][0]) and int(values[1][-1]) > 0
assert int(values[2][-1])>int(values[1][-1])
out=run("--control-headless","21",input="step 128\nthrottle 1\noverrev 0.08\nstep 128\nstatus\nstep 128\nstatus\noverrev 0.2\nquit\n")
values=[line.split()[1:] for line in out.splitlines() if line.startswith("STATUS ")]
assert any(row[-2]=="1" for row in values)
assert all(float(row[0]) < 7000*1.12 for row in values)
assert "ERR invalid" in out
print("Fuel starvation, misfire and bounded over-rev effects passed.")
