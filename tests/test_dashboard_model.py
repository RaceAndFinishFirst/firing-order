# SPDX-License-Identifier: MIT
"""Headless tests for NB1 variant selection, live mixer and safe profile saves."""
from pathlib import Path
import subprocess
import sys
import tempfile
import wave

ROOT=Path(__file__).resolve().parent.parent
sys.path.insert(0,str(ROOT))
from dashboard_model import (VARIANTS, DEFAULT_VARIANT, NB1_BASE, MIXER, variant_path,
                             engine_rows, parse_sound, read_profile, tuned_profile,
                             write_validated_profile)
binary=Path(sys.argv[1]).resolve()

def run(*args,input=None):
    return subprocess.run([str(binary),*map(str,args)],input=input,capture_output=True,
                          text=True,encoding="utf-8",check=True,timeout=90).stdout

for name in VARIANTS:
    path=variant_path(ROOT,name)
    rows=engine_rows(binary,path)
    assert rows[19][1]==NB1_BASE
    if path:assert len(rows)==23 and read_profile(path)["base"]==NB1_BASE
race=variant_path(ROOT,DEFAULT_VARIANT)
original=read_profile(race)
settings=parse_sound(run("--profile",race,"--sound-settings",23))
assert settings["exterior_cutoff_hz"]==5200 and settings.keys()==MIXER.keys()
out=run("--profile",race,"--control-headless",23,input=(
    "sound-settings\nsound exterior_ground 0.08\nsound exterior_cutoff_hz 3500\n"
    "sound exterior_cutoff_hz 234\nsound exhaust_level nan\nsound bogus 1\n"
    "sound exterior_ground 0.1 extra\nsound-settings\nstep 16\nreset-sound\n"
    "starvation 1\nmisfire 1\noverrev 0.08\nclear-faults\nstep 16\nstatus\nquit\n"))
lines=[parse_sound(line) for line in out.splitlines() if line.startswith("SOUND ")]
assert len(lines)==3 and lines[0]==settings and lines[2]==settings
assert lines[1]["exterior_cutoff_hz"]==3500 and lines[1]["exterior_ground"]==0.08
assert out.count("ERR")==4 and "ERR nonfinite" not in out
assert int(next(x for x in out.splitlines() if x.startswith("STATUS ")).split()[-1])==0

with tempfile.TemporaryDirectory() as folder:
    p=Path(folder)/"test.ini"
    changed={**settings,"exterior_ground":0.08,"exterior_cutoff_hz":3500}
    text=tuned_profile(NB1_BASE,race,changed,{"starvation":0.1,"misfire":0,"overrev":0})
    rows=write_validated_profile(binary,p,text)
    assert len(rows)==23 and rows[-1][1]=="Dashboard tuned variant"
    saved=read_profile(p)
    for key in ("base","mass","breath","ivc","friction","vics_switch_rpm","intake_restrictor_mm",
                "exhaust_diameters","exterior_eq_db","exhaust_loss_hz"):
        assert saved[key]==original[key],key
    assert parse_sound(run("--profile",p,"--sound-settings",23))==changed
    before=p.read_bytes()
    try:write_validated_profile(binary,p,text+"\ninvalid_field=1\n")
    except subprocess.CalledProcessError:pass
    else:raise AssertionError("Invalid profile accepted")
    assert p.read_bytes()==before
    for bad in (" SOUND bogus=1","SOUND exterior_cutoff_hz=nan"):
        try:parse_sound(bad)
        except ValueError:pass
        else:raise AssertionError("Invalid mixer response accepted")

    # The replay remains valid across arbitrary CSV boundaries and fractional
    # final blocks after adding continuous crank-speed interpolation.
    csv=Path(folder)/"short.csv"
    wav=Path(folder)/"short.wav"
    csv.write_text("time,rpm,throttle,gear,speed_kmh\n0,4200,0.4,2,60\n0.251,5000,1,2,75\n0.513,4600,0.5,2,70\n")
    render=run("--profile",race,"--replay",23,csv,wav,0)
    with wave.open(str(wav)) as w:
        assert w.getnframes()==int(.513*48000) and w.getnchannels()==2
    peak=int(render.split("peak_rpm=")[1].split()[0])
    assert abs(peak-5000)<10
print("NB1 variants, live mixer, fault reset, profile preservation, atomic validation and continuous replay passed.")
