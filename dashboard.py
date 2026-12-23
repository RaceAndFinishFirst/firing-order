#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Optional local NB1-focused dashboard for the native Firing Order engine."""
import argparse
import math
import os
from pathlib import Path
import queue
import subprocess
import tempfile
import threading
import tkinter as tk
from tkinter import ttk, filedialog, messagebox
from dashboard_model import (NB1_BASE, DEFAULT_VARIANT, VARIANTS, MIXER, FAULTS,
                             variant_path, engine_rows, parse_sound, read_profile,
                             tuned_profile, write_validated_profile)

ROOT = Path(__file__).resolve().parent
BG, PANEL, FG, MUTED, ACCENT, RED = "#111821", "#1b2633", "#ecf4fa", "#92a5b6", "#52d2b3", "#fa715d"


def find_engine(explicit=None):
    if explicit:
        return Path(explicit).resolve()
    ext = ".exe" if os.name == "nt" else ""
    for p in (ROOT / ("firing-order" + ext), ROOT / "build" / "Release" / ("firing-order" + ext), ROOT / "build" / ("firing-order" + ext)):
        if p.is_file():
            return p
    raise FileNotFoundError("Build Firing Order first, or pass --binary PATH.")


class Dashboard:
    def __init__(self, window, binary, initial_profile=None):
        self.w, self.binary = window, str(binary)
        self.process = None
        self.messages = queue.Queue()
        self.generation = 0
        self.profile = None
        self.engines = []
        self.rpm, self.redline = 0, 7000
        self.ready = self.auto = self.updating = False
        self.defaults = {}
        self.cutoff_value = 0
        self.variant_name = DEFAULT_VARIANT

        window.title("Firing Order · NB1 Engine Studio")
        window.geometry("1050x760")
        window.minsize(940, 700)
        window.configure(bg=BG)
        style = ttk.Style(window)
        style.theme_use("clam")
        style.configure(".", background=PANEL, foreground=FG, fieldbackground=PANEL, font=("Segoe UI", 10))
        style.configure("TCombobox", fieldbackground="#273645", selectbackground="#273645", selectforeground=FG)
        style.configure("TButton", padding=7)
        style.configure("TNotebook", background=PANEL, borderwidth=0)
        style.configure("TNotebook.Tab", padding=(10, 8))
        style.map("TButton", background=[("active", "#34485a")])
        style.map("TNotebook.Tab", background=[("selected", "#34485a")])
        head = tk.Frame(window, bg=BG, padx=22, pady=12)
        head.pack(fill="x")
        tk.Label(head, text="FIRING ORDER", font=("Segoe UI", 22, "bold"), fg=FG, bg=BG).pack(side="left")
        tk.Label(head, text="NB1 ENGINE STUDIO", fg=ACCENT, bg=BG, font=("Segoe UI", 11, "bold")).pack(side="right")

        body = tk.Frame(window, bg=BG, padx=22)
        body.pack(fill="both", expand=True)
        body.columnconfigure(0, weight=3)
        body.columnconfigure(1, weight=2)
        body.rowconfigure(0, weight=1)
        left = tk.Frame(body, bg=PANEL, padx=16, pady=14)
        left.grid(row=0, column=0, sticky="nsew", padx=(0, 10))
        right = tk.Frame(body, bg=PANEL, padx=14, pady=14)
        right.grid(row=0, column=1, sticky="nsew")

        self.label(left, "NB1 VARIANT")
        self.variant = ttk.Combobox(left, values=list(VARIANTS), state="readonly")
        self.variant.pack(fill="x", pady=(3, 7))
        self.variant.bind("<<ComboboxSelected>>", self.change_variant)
        self.engine = ttk.Combobox(left, state="readonly")
        self.engine.pack(fill="x", pady=(0, 8))
        self.engine.bind("<<ComboboxSelected>>", self.change_engine)
        self.canvas = tk.Canvas(left, height=245, bg=PANEL, highlightthickness=0)
        self.canvas.pack(fill="both", expand=True)
        self.canvas.bind("<Configure>", lambda _: self.draw())
        self.stats = tk.Label(left, bg=PANEL, fg=FG, font=("Segoe UI", 13, "bold"), text="0 km/h    N    0 kW")
        self.stats.pack(pady=7)
        self.state = tk.Label(left, bg=PANEL, fg=MUTED, text="Ready to start")
        self.state.pack()
        self.notice = tk.Label(left, bg=PANEL, fg=MUTED, wraplength=400, text="")
        self.notice.pack(pady=(4, 0))
        play = tk.Frame(left, bg=PANEL)
        play.pack(fill="x", pady=(8, 0))
        ttk.Button(play, text="Start / restart", command=self.start).pack(side="left", expand=True, fill="x", padx=2)
        ttk.Button(play, text="Stop audio", command=self.stop).pack(side="left", expand=True, fill="x", padx=2)

        notebook = ttk.Notebook(right)
        notebook.pack(fill="both", expand=True)
        drive, sound, effects = [tk.Frame(notebook, bg=PANEL, padx=10, pady=10) for _ in range(3)]
        for panel, name in [(drive,"Drive"),(sound,"Sound"),(effects,"Effects")]:
            notebook.add(panel, text=name)
        for label, cmd, default in [("Throttle", "throttle", 0), ("Brake", "brake", 0), ("Clutch", "clutch", 0)]:
            self.label(drive, label)
            v = tk.DoubleVar(value=default)
            setattr(self, "gas" if cmd=="throttle" else cmd, v)
            ttk.Scale(drive, from_=0, to=100, variable=v, command=lambda value, c=cmd: self.drive_control(c,value)).pack(fill="x", pady=(2, 10))
        row = tk.Frame(drive, bg=PANEL)
        row.pack(fill="x", pady=4)
        for caption, cmd in [("Gear −", "shift -1"), ("Neutral", "neutral"), ("Gear +", "shift 1")]:
            ttk.Button(row, text=caption, command=lambda c=cmd: self.send(c)).pack(side="left", expand=True, fill="x", padx=2)
        row = tk.Frame(drive, bg=PANEL)
        row.pack(fill="x")
        ttk.Button(row, text="Ignition", command=lambda: self.send("ignition")).pack(side="left", expand=True, fill="x", padx=2)
        self.demo_button = ttk.Button(row, text="Auto demo", command=self.demo)
        self.demo_button.pack(side="left", expand=True, fill="x", padx=2)
        self.automatic = tk.BooleanVar(value=False)
        ttk.Checkbutton(drive, text="Automatic gearbox", variable=self.automatic, command=lambda: self.send(f"automatic {int(self.automatic.get())}")).pack(anchor="w", pady=7)

        self.label(sound, "Listening position")
        self.mic = ttk.Combobox(sound, values=["Outside", "Engine bay", "Cabin"], state="readonly")
        self.mic.current(2)
        self.mic.pack(fill="x", pady=(2,7))
        self.mic.bind("<<ComboboxSelected>>", lambda _: self.send(f"mic {self.mic.current()}"))
        self.label(sound, "Volume")
        self.volume = tk.DoubleVar(value=45)
        ttk.Scale(sound, from_=0, to=100, variable=self.volume, command=lambda value:self.send(f"volume {float(value)/100:.3f}")).pack(fill="x", pady=(2,8))
        self.mixer, self.mix_labels = {}, {}
        for k,(label,lo,hi) in MIXER.items():
            if k=="exterior_cutoff_hz":
                continue
            line=tk.Frame(sound,bg=PANEL); line.pack(fill="x")
            self.label(line,label,side="left")
            var=tk.DoubleVar(value=lo)
            value_label=tk.Label(line,bg=PANEL,fg=ACCENT,text=f"{lo:.2f}")
            value_label.pack(side="right")
            self.mixer[k]=var
            self.mix_labels[k]=value_label
            ttk.Scale(sound,from_=lo,to=hi,variable=var,command=lambda value,key=k:self.mix_changed(key,value)).pack(fill="x",pady=(1,5))
        self.label(sound,"Outside low-pass (Hz; 0 = off)")
        cutoff=tk.Frame(sound,bg=PANEL); cutoff.pack(fill="x",pady=(2,4))
        self.cutoff=ttk.Combobox(cutoff,values=["0","3500","5200","7000","9000","12000"])
        self.cutoff.pack(side="left",expand=True,fill="x")
        self.cutoff.bind("<<ComboboxSelected>>",lambda _:self.apply_cutoff())
        self.cutoff.bind("<Return>",lambda _:self.apply_cutoff())
        ttk.Button(cutoff,text="Apply",command=self.apply_cutoff).pack(side="left",padx=(4,0))
        ttk.Button(sound,text="Reset sound to variant",command=self.reset_sound).pack(fill="x",pady=(4,0))

        tk.Label(effects,text="Simulation only. Faults are not real-car limits.",fg=MUTED,bg=PANEL,wraplength=275,justify="left").pack(anchor="w",pady=(0,12))
        self.effects={}
        self.effect_labels={}
        for label,cmd in [("Fuel starvation","starvation"),("Misfire","misfire"),("Over-rev headroom","overrev")]:
            _,limit=FAULTS[cmd]
            line=tk.Frame(effects,bg=PANEL);line.pack(fill="x")
            self.label(line,label,side="left")
            amount=tk.Label(line,bg=PANEL,fg=ACCENT,text="0%");amount.pack(side="right")
            v=tk.DoubleVar(value=0)
            self.effects[cmd]=(v,limit)
            self.effect_labels[cmd]=amount
            ttk.Scale(effects,from_=0,to=100,variable=v,command=lambda value,c=cmd:self.effect_changed(c,value)).pack(fill="x",pady=(2,12))
        ttk.Button(effects,text="Clear all faults",command=self.clear_faults).pack(fill="x",pady=4)

        tools=tk.Frame(window,bg=BG,padx=22,pady=12)
        tools.pack(fill="x")
        for caption,callback in [("Load custom profile",self.load_profile),("Save tuned copy",self.save_profile),("Advanced profile",self.edit_profile),("Export comparison WAV",self.export)]:
            ttk.Button(tools,text=caption,command=callback).pack(side="left",padx=(0,6),expand=True,fill="x")

        window.protocol("WM_DELETE_WINDOW",self.close)
        self.select_profile(Path(initial_profile) if initial_profile else variant_path(ROOT,DEFAULT_VARIANT),
                            "Custom profile" if initial_profile else DEFAULT_VARIANT)
        self.w.after(80,self.tick)

    def label(self,parent,text,side="top"):
        tk.Label(parent,text=text,bg=PANEL,fg=MUTED,font=("Segoe UI",10,"bold")).pack(anchor="w",side=side)

    def command(self,*args,profile=None):
        p=self.profile if profile is None else profile
        return [self.binary]+(["--profile",str(p)] if p else [])+list(args)

    def mixer_defaults(self,profile,engine_id):
        cmd=[self.binary]+(["--profile",str(profile)] if profile else [])+["--sound-settings",engine_id]
        r=subprocess.run(cmd,capture_output=True,text=True,encoding="utf-8",errors="replace",check=True,timeout=10)
        return parse_sound(r.stdout)

    def apply_selection(self,index,settings):
        self.engine.current(index)
        self.selected_index=index
        row=self.engines[index]
        self.redline=float(row[3])
        self.defaults=settings
        self.sync_sound(settings)
        for (cmd,(v,scale)),raw in zip(self.effects.items(),row[4:7]):
            v.set(float(raw)*100/scale)
            self.effect_changed(cmd,v.get(),send=False)
        self.draw()

    def select_profile(self,profile,variant):
        # Validate the next selection before stopping a working engine.
        rows=engine_rows(self.binary,profile)
        index=len(rows)-1 if profile else next((i for i,row in enumerate(rows) if row[1]==NB1_BASE),0)
        settings=self.mixer_defaults(profile,rows[index][0])
        was_running=self.process is not None
        if was_running:self.stop()
        self.profile=profile
        self.engines=rows
        self.variant_name=variant
        self.variant.configure(values=list(VARIANTS)+(["Custom profile"] if variant=="Custom profile" else []))
        self.variant.set(variant)
        self.engine.configure(values=[row[1] for row in rows],state="disabled" if profile or variant!="All built-in engines" else "readonly")
        self.apply_selection(index,settings)
        self.notice.config(text="Ready. Select Start to listen.",fg=MUTED)
        if was_running:self.start()

    def change_variant(self,_=None):
        choice=self.variant.get()
        if choice=="Custom profile":return
        try:self.select_profile(variant_path(ROOT,choice),choice)
        except (OSError,ValueError,subprocess.SubprocessError) as error:
            self.variant.set(self.variant_name)
            messagebox.showerror("Variant error",str(getattr(error,"stderr","") or error))

    def change_engine(self,_=None):
        index=self.engine.current()
        if index<0:return
        try:settings=self.mixer_defaults(self.profile,self.engines[index][0])
        except (OSError,ValueError,subprocess.SubprocessError) as error:
            self.engine.current(self.selected_index)
            messagebox.showerror("Engine error",str(getattr(error,"stderr","") or error));return
        was_running=self.process is not None
        if was_running:self.stop()
        self.apply_selection(index,settings)
        if was_running:self.start()

    def drive_control(self,cmd,value):
        if self.auto:
            self.auto=False; self.demo_button.config(text="Auto demo")
        self.send(f"{cmd} {float(value)/100:.3f}")

    def mix_changed(self,key,value):
        x=float(value)
        self.mix_labels[key].config(text=f"{x:.2f}")
        if not self.updating:self.send(f"sound {key} {x:.5f}")

    def sync_sound(self,values):
        self.updating=True
        try:
            for k,v in self.mixer.items():
                v.set(values[k]);self.mix_labels[k].config(text=f"{values[k]:.2f}")
            self.cutoff_value=values["exterior_cutoff_hz"]
            self.cutoff.set(f"{self.cutoff_value:.6g}")
        finally:self.updating=False

    def apply_cutoff(self):
        try:
            x=float(self.cutoff.get())
            if not math.isfinite(x) or not (x==0 or 500<=x<=12000):raise ValueError()
        except ValueError:
            self.cutoff.set(f"{self.cutoff_value:.6g}")
            self.notice.config(text="Cutoff must be 0 or 500–12000 Hz.",fg=RED)
            return False
        self.cutoff_value=x
        self.send(f"sound exterior_cutoff_hz {x:.6g}")
        return True

    def reset_sound(self):
        self.sync_sound(self.defaults)
        self.send("reset-sound")

    def effect_changed(self,cmd,value,send=True):
        _,limit=self.effects[cmd]
        x=float(value)*limit/100
        self.effect_labels[cmd].config(text=f"{100*x:.1f}%")
        if send:self.send(f"{cmd} {x:.5f}")

    def clear_faults(self):
        for cmd,(v,_) in self.effects.items():
            v.set(0);self.effect_changed(cmd,0,send=False)
        self.send("clear-faults")

    def start(self):
        self.stop()
        fields=self.engines[self.engine.current()]
        self.redline=float(fields[3])
        for v in (self.gas,self.brake,self.clutch):v.set(0)
        self.state.config(text="Starting audio…",fg=MUTED)
        self.notice.config(text="")
        try:
            proc=subprocess.Popen(self.command("--control",fields[0]),stdin=subprocess.PIPE,stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT,text=True,encoding="utf-8",errors="replace",bufsize=1,
                                  creationflags=getattr(subprocess,"CREATE_NO_WINDOW",0))
        except OSError as error:
            self.state.config(text=str(error),fg=RED);return
        self.process=proc
        generation=self.generation
        def reader():
            for line in proc.stdout:self.messages.put((generation,line.strip()))
            self.messages.put((generation,"EXIT"))
        threading.Thread(target=reader,daemon=True).start()

    def send(self,text):
        if self.ready and self.process and self.process.poll() is None:
            try:self.process.stdin.write(text+"\n");self.process.stdin.flush()
            except (OSError,ValueError):self.ready=False

    def stop(self):
        self.generation+=1;self.ready=False;self.auto=False
        self.demo_button.config(text="Auto demo")
        proc,self.process=self.process,None
        if proc:
            try:
                proc.stdin.write("quit\n");proc.stdin.flush();proc.stdin.close()
                proc.wait(timeout=1.5)
            except (OSError,ValueError,subprocess.TimeoutExpired):
                proc.kill();proc.wait()
        self.rpm=0;self.draw()
        self.stats.config(text="0 km/h    N    0 kW")
        self.state.config(text="Audio stopped",fg=MUTED)

    def close(self):
        self.stop();self.w.destroy()

    def demo(self):
        if not self.ready:return
        self.auto=not self.auto
        self.demo_button.config(text="Stop demo" if self.auto else "Auto demo")
        self.send(f"autodrive {int(self.auto)}")

    def sound_values(self):
        return {**{k:v.get() for k,v in self.mixer.items()},"exterior_cutoff_hz":self.cutoff_value}

    def fault_values(self):
        return {k:v.get()*limit/100 for k,(v,limit) in self.effects.items()}

    def tick(self):
        while True:
            try:generation,line=self.messages.get_nowait()
            except queue.Empty:break
            if generation!=self.generation:continue
            if line=="READY 1":
                self.ready=True
                self.send(f"volume {self.volume.get()/100:.3f}")
                self.send(f"mic {self.mic.current()}")
                self.send(f"automatic {int(self.automatic.get())}")
                for key,value in self.sound_values().items():self.send(f"sound {key} {value:.6g}")
                for key,value in self.fault_values().items():self.send(f"{key} {value:.6g}")
            elif line.startswith("SOUND "):
                try:self.sync_sound(parse_sound(line))
                except ValueError as e:self.notice.config(text=str(e),fg=RED)
            elif line.startswith("STATUS "):
                try:
                    _,rpm,kmh,gear,kw,nm,g,_,_,running,limiter,overrev,cuts=line.split()
                    self.rpm=float(rpm)
                    self.stats.config(text=f"{float(kmh):.0f} km/h    {'N' if gear=='0' else gear}    {float(kw):.0f} kW\n{float(nm):.0f} Nm    {float(g):+.2f} g")
                    self.state.config(text=("OVER-REV" if overrev=="1" else "REV LIMIT" if limiter=="1" else "Engine running" if running=="1" else "Ignition / starting")+f"  |  fault cuts: {cuts}",fg=RED if limiter=="1" or overrev=="1" else ACCENT)
                    self.draw()
                except ValueError:self.notice.config(text="Invalid engine telemetry",fg=RED)
            elif line=="EXIT":
                self.ready=False;self.state.config(text="Audio process stopped",fg=MUTED)
            elif line!="OK":self.notice.config(text=line,fg=ACCENT if line.startswith("Saved WAV") else RED)
        self.send("status");self.w.after(80,self.tick)

    def draw(self):
        c=self.canvas;c.delete("all")
        width,height=c.winfo_width(),c.winfo_height()
        r=min(width/2-30,height/2-15)
        if r<20:return
        x,y=width/2,height/2
        c.create_arc(x-r,y-r,x+r,y+r,start=-45,extent=270,style="arc",width=13,outline="#334656")
        c.create_arc(x-r,y-r,x+r,y+r,start=-45,extent=27,style="arc",width=13,outline=RED)
        for f in range(11):
            a=math.radians(225-f*27)
            c.create_line(x+math.cos(a)*(r-12),y-math.sin(a)*(r-12),x+math.cos(a)*(r-24),y-math.sin(a)*(r-24),fill=MUTED,width=2)
        pct=min(1,max(0,self.rpm/(self.redline*1.05)))
        a=math.radians(225-270*pct)
        c.create_line(x,y,x+math.cos(a)*(r-32),y-math.sin(a)*(r-32),fill=ACCENT,width=5)
        c.create_oval(x-6,y-6,x+6,y+6,fill=ACCENT,outline="")
        c.create_text(x,y+38,text=f"{self.rpm:,.0f}",fill=FG,font=("Segoe UI",27,"bold"))
        c.create_text(x,y+67,text=f"RPM · redline {self.redline:,.0f}",fill=MUTED,font=("Segoe UI",10))

    def load_profile(self):
        path=filedialog.askopenfilename(filetypes=[("Engine profile","*.ini"),("All files","*")])
        if not path:return
        try:self.select_profile(Path(path),"Custom profile")
        except (OSError,ValueError,subprocess.SubprocessError) as e:
            messagebox.showerror("Invalid profile",str(getattr(e,"stderr","") or e))

    def snapshot(self):
        if not self.apply_cutoff():raise ValueError("Invalid exterior cutoff.")
        row=self.engines[self.engine.current()]
        return tuned_profile(row[1],self.profile,self.sound_values(),self.fault_values())

    def save_text(self,text,parent=None):
        path=filedialog.asksaveasfilename(defaultextension=".ini",filetypes=[("Engine profile","*.ini")],parent=parent or self.w)
        if not path:return False
        target=Path(path)
        if target.resolve() in {p.resolve() for p in (ROOT/"profiles").glob("*.ini")}:
            messagebox.showerror("Choose a separate file","Built-in profile files are preserved. Save the tuned copy elsewhere.",parent=parent or self.w)
            return False
        try:
            write_validated_profile(self.binary,target,text)
            self.select_profile(target,"Custom profile")
        except (OSError,ValueError,subprocess.SubprocessError) as error:
            messagebox.showerror("Profile error",str(getattr(error,"stderr","") or error),parent=parent or self.w)
            return False
        return True

    def save_profile(self):
        try:self.save_text(self.snapshot())
        except ValueError as e:messagebox.showerror("Profile error",str(e))

    def edit_profile(self):
        try:text=self.snapshot()
        except ValueError as e:messagebox.showerror("Profile error",str(e));return
        dialog=tk.Toplevel(self.w);dialog.title("Advanced profile · save a copy")
        dialog.configure(bg=PANEL,padx=14,pady=14)
        tk.Label(dialog,text="All engine-specific fields are preserved. Native validation runs before saving.",bg=PANEL,fg=MUTED).pack(anchor="w")
        editor=tk.Text(dialog,width=68,height=24,bg=BG,fg=FG,insertbackground=FG,wrap="none")
        editor.insert("1.0",text);editor.pack(fill="both",expand=True,pady=8)
        def save():
            if self.save_text(editor.get("1.0","end-1c"),parent=dialog):dialog.destroy()
        ttk.Button(dialog,text="Validate, save and apply",command=save).pack(fill="x")

    def export(self):
        path=filedialog.asksaveasfilename(defaultextension=".wav",filetypes=[("WAV audio","*.wav")])
        if not path:return
        try:
            text=self.snapshot()
            nb1=read_profile(self.profile).get("base") == NB1_BASE if self.profile else self.engines[self.engine.current()][1]==NB1_BASE
        except (OSError,ValueError) as e:messagebox.showerror("Export error",str(e));return
        generation=self.generation;mic=str(self.mic.current())
        def render():
            try:
                with tempfile.TemporaryDirectory() as folder:
                    profile=Path(folder)/"tuned.ini"
                    rows=write_validated_profile(self.binary,profile,text)
                    args=["--replay",rows[-1][0],str(ROOT/"examples"/"nb1-spec-synthetic-replay.csv"),path,mic] if nb1 else ["--render",rows[-1][0],path,"25",mic]
                    subprocess.run([self.binary,"--profile",str(profile),*args],capture_output=True,text=True,encoding="utf-8",errors="replace",check=True,timeout=180)
                self.messages.put((generation,"Saved WAV: "+path))
            except (OSError,ValueError,subprocess.SubprocessError) as e:self.messages.put((generation,"WAV export failed: "+str(getattr(e,"stderr","") or e)))
        threading.Thread(target=render,daemon=True).start()
        self.notice.config(text="Rendering 25-second WAV…",fg=MUTED)


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("--binary")
    parser.add_argument("--profile")
    args=parser.parse_args()
    window=tk.Tk()
    try:Dashboard(window,find_engine(args.binary),args.profile)
    except (OSError,ValueError,subprocess.SubprocessError) as error:
        messagebox.showerror("Firing Order",str(error));window.destroy();return 1
    window.mainloop()
    return 0


if __name__=="__main__":
    raise SystemExit(main())
