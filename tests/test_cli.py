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
assert len(listing)==22
assert listing[19].split("\t")[1]=="Miata NB1 1.8"
assert listing[20].split("\t")[1]=="Miata NB2 1.8"
assert listing[21].split("\t")[1]=="Miata NA 1.6"
for value in ("nan","inf","1junk","0","23"):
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

# Controlled dyno rendering, physical profile fields and external telemetry replay.
with tempfile.TemporaryDirectory() as folder:
    d=Path(folder)
    output=d/"hold.wav"
    summary=run("--hold","22","6500","1","2",output,"1","fixed")
    values={k:float(v) for k,v in (part.split("=") for part in summary.split() if "=" in part)}
    assert abs(values["rpm"]-6500)<1 and 75<values["power_kw"]<100 and values["rms"]>0
    with wave.open(str(output)) as f:
        assert (f.getnframes(),f.getframerate(),f.getnchannels())==(48000,48000,2)
    run("--hold","22","nan","1","2",output,ok=False)
    run("--hold","22","6500","1.1","2",output,ok=False)
    profile=d/"custom.ini"
    valid="base=Miata NA 1.6\nname=Calibration Test\nbore_mm=78\nstroke_mm=83.6\ngear_ratios=3.136,1.888,1.33,1,0.814\nfinal_drive=4.3\ntyre_radius=0.284\nheader_lengths=0.48,0.51,0.50,0.49\nexhaust_lengths=0.55,1.55,0.38,1.2\ncylinder_trims=1,1,1,1\ncorner_starvation=1\n"
    profile.write_text(valid)
    assert "Calibration Test" in run("--profile",profile,"--list")
    for invalid in ("gear_ratios=1,2", "header_lengths=0.5", "cylinder_trims=0,1,1,1", "exhaust_lengths=1,2,3,9", "bore_mm=78", "bore_mm=78\nstroke_mm=83.6\nlitres=9", "cabin_eq_db=1,2", "cabin_eq_db=0,0,0,0,0,0,0,12"):
        profile.write_text("base=Miata NA 1.6\nname=Invalid\n"+invalid+"\n")
        run("--profile",profile,"--list",ok=False)
    profile.write_text(valid)
    replay=d/"replay.csv"
    header="time,rpm,throttle,gear,speed_kmh,lateral_g,fuel_fraction"
    replay.write_text(header+"\n0,4500,1,3,90,0,0.05\n0.5,5500,1,3,105,1.4,0.05\n1,6000,1,3,120,1.4,0.05\n1.5,5200,0.1,4,125,0,0.05\n2,5500,1,4,130,0,0.05\n")
    output=d/"replay.wav"
    plain=run("--replay","22",replay,output,"2")
    fault=run("--profile",profile,"--replay","23",replay,output,"2")
    assert "fault_cuts=0" in plain and int(fault.split("fault_cuts=")[1])>0
    with wave.open(str(output)) as f:
        assert f.getnframes()==96000
    for bad in ["0,4500,1,3,90,0,0.4\n0,5000,1,3,100,0,0.4", "0,4500,2,3,90,0,0.4\n1,5000,1,3,100,0,0.4","0,4500,1,20,90,0,0.4\n1,5000,1,3,100,0,0.4"]:
        replay.write_text(header+"\n"+bad+"\n")
        run("--replay","22",replay,output,ok=False)
    # Generic opt-in profiles must render without changing built-in IDs.
    for file in ("miata-na-1992-track.ini","miata-na-wot-calibration.ini","miata-nb1-calibration.ini"):
        assert len(run("--profile",root/"profiles"/file,"--list-tsv").splitlines())==23
print("Fixed RPM, geometry/profile overrides, replay validation and corner-starvation checks passed.")

# NB1 intake: only opt-in profiles change the original engine. Compare identical
# combustion settings with and without the restrictor at matching RPM and load.
with tempfile.TemporaryDirectory() as folder:
    d=Path(folder)
    stock=root/"profiles"/"miata-nb1-stock-physics.ini"
    race=root/"profiles"/"miata-nb1-spec-race.ini"
    def hold(profile,rpm,throttle=1):
        summary=run("--profile",profile,"--hold",23,rpm,throttle,2,d/"nb1.wav","0.5")
        return {k:float(v) for k,v in (part.split("=") for part in summary.split() if "=" in part)}
    low=hold(stock,5000)
    high=hold(stock,6500)
    restricted=hold(race,6500)
    assert low["vics_fraction"]<0.01 and high["vics_fraction"]>0.99
    assert restricted["vics_fraction"]>0.99
    assert 95<high["power_kw"]<110  # simulation envelope, not measured dyno
    assert 0.7<restricted["map_ratio"]<high["map_ratio"]-0.03
    assert 0.75*high["power_kw"]<restricted["power_kw"]<0.98*high["power_kw"]
    # Isolate the restrictor from the race exhaust settings for part-load check.
    restrict=d/"restrict-only.ini"
    restrict.write_text(stock.read_text()+"\nintake_restrictor_mm=38\n")
    low1,low2=hold(stock,3500,0.15),hold(restrict,3500,0.15)
    assert abs(low1["map_ratio"]-low2["map_ratio"])<0.02
    for bad in ("intake_restrictor_mm=1","intake_restrictor_mm=90","restrictor_cd=0.1",
                "vics_switch_rpm=5250","vics_extra_litres=0.6",
                "vics_switch_rpm=8000\nvics_extra_litres=0.6"):
        invalid=d/"bad.ini"
        invalid.write_text("base=Miata NB1 1.8\nname=Invalid\n"+bad+"\n")
        run("--profile",invalid,"--list",ok=False)
    output=d/"nb1-replay.wav"
    run("--profile",race,"--replay",23,root/"examples"/"nb1-spec-synthetic-replay.csv",output,2)
    with wave.open(str(output)) as f:
        assert f.getnframes()==25*48000 and f.getnchannels()==2
print("NB1 intake restriction, VICS switching and synthetic race replay passed.")

# The optional smoother exterior voicing must not change the underlying
# engine, the existing profile, or the engine-bay/cabin microphone paths.
with tempfile.TemporaryDirectory() as folder:
    d=Path(folder)
    original=root/"profiles"/"miata-nb1-spec-race.ini"
    smooth=root/"profiles"/"miata-nb1-spec-race-smooth-exterior.ini"
    def hold_pcm(profile,mic):
        path=d/"hold.wav"
        result=run("--profile",profile,"--hold",23,5500,1,mic,path,"0.5")
        with wave.open(str(path)) as f:
            pcm=f.readframes(f.getnframes())
        metrics={k:float(v) for k,v in (x.split("=") for x in result.split() if "=" in x)}
        return pcm,metrics
    for mic in (0,1,2):
        a,am=hold_pcm(original,mic)
        b,bm=hold_pcm(smooth,mic)
        assert (a!=b)==(mic==0)
        for key in ("rpm","torque_nm","power_kw","map_ratio","vics_fraction","fault_cuts"):
            assert am[key]==bm[key],key
        assert bm["rms"]>0
        if mic==0:
            # Normalized first-difference energy approximates upper-frequency
            # content without introducing external test dependencies.
            import struct
            def roughness(pcm):
                samples=struct.unpack("<"+"h"*(len(pcm)//2),pcm)[::2]
                return sum((x-y)**2 for x,y in zip(samples,samples[1:]))/sum(x*x for x in samples)
            assert roughness(b)<roughness(a)
    for bad in ("exterior_mechanical=-1","exterior_ground=0.9","exterior_wet=1","exterior_cutoff_hz=200","exterior_eq_db=0,1"):
        invalid=d/"bad.ini"
        invalid.write_text("base=Miata NB1 1.8\nname=Invalid\n"+bad+"\n")
        run("--profile",invalid,"--list",ok=False)
print("Exterior-only voicing, unchanged physics and unchanged cabin/engine-bay PCM passed.")
