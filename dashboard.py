#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Optional local dashboard for the Firing Order native C++ engine."""
import argparse
import math
import os
from pathlib import Path
import queue
import subprocess
import threading
import tkinter as tk
from tkinter import ttk, filedialog, messagebox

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
    def __init__(self, window, binary):
        self.w, self.binary = window, str(binary)
        self.process = None
        self.messages = queue.Queue()
        self.generation = 0
        self.profile = None
        self.engines = []
        self.rpm = 0
        self.redline = 7000
        self.ready = False
        window.title("Firing Order · Engine Studio")
        window.geometry("1020x810")
        window.minsize(850, 760)
        window.configure(bg=BG)
        style = ttk.Style(window)
        style.theme_use("clam")
        style.configure(".", background=PANEL, foreground=FG, fieldbackground=PANEL, font=("Segoe UI", 10))
        style.configure("TCombobox", fieldbackground="#273645", selectbackground="#273645", selectforeground=FG)
        style.configure("TButton", padding=7)
        style.configure("TCheckbutton", background=PANEL)
        style.map("TButton", background=[("active", "#34485a")])
        head = tk.Frame(window, bg=BG, padx=24, pady=16)
        head.pack(fill="x")
        tk.Label(head, text="FIRING ORDER", font=("Segoe UI", 23, "bold"), fg=FG, bg=BG).pack(side="left")
        tk.Label(head, text="ENGINE STUDIO", fg=ACCENT, bg=BG, font=("Segoe UI", 11, "bold")).pack(side="right")
        body = tk.Frame(window, bg=BG, padx=24)
        body.pack(fill="both", expand=True)
        body.columnconfigure(0, weight=3)
        body.columnconfigure(1, weight=2)
        body.rowconfigure(0, weight=1)
        left = tk.Frame(body, bg=PANEL, padx=18, pady=16)
        left.grid(row=0, column=0, sticky="nsew", padx=(0, 10), pady=(0, 10))
        right = tk.Frame(body, bg=PANEL, padx=18, pady=16)
        right.grid(row=0, column=1, sticky="nsew", pady=(0, 10))
        self.label(left, "ENGINE")
        self.engine = ttk.Combobox(left, state="readonly")
        self.engine.pack(fill="x", pady=(5, 10))
        self.engine.bind("<<ComboboxSelected>>", lambda _: self.start())
        self.canvas = tk.Canvas(left, height=265, bg=PANEL, highlightthickness=0)
        self.canvas.pack(fill="both", expand=True)
        self.canvas.bind("<Configure>", lambda _: self.draw())
        self.stats = tk.Label(left, bg=PANEL, fg=FG, font=("Segoe UI", 13, "bold"), text="0 km/h    N    0 kW")
        self.stats.pack(pady=10)
        self.notice = tk.Label(left, bg=PANEL, fg=MUTED, wraplength=420, text="")
        self.notice.pack(pady=3)
        self.state = tk.Label(left, bg=PANEL, fg=MUTED, text="Ready to start")
        self.state.pack()
        self.label(right, "DRIVING CONTROLS")
        for label, cmd, default in [("Throttle", "throttle", 0), ("Brake", "brake", 0), ("Clutch", "clutch", 0), ("Volume", "volume", 45)]:
            self.label(right, label, small=True)
            v = tk.DoubleVar(value=default)
            if cmd == "throttle":
                self.gas = v
            if cmd == "brake":
                self.brake = v
            if cmd == "clutch":
                self.clutch = v
            if cmd == "volume":
                self.volume = v
            ttk.Scale(right, from_=0, to=100, variable=v, command=lambda value, c=cmd: self.send(f"{c} {float(value)/100:.3f}")).pack(fill="x", pady=(2, 8))
        row = tk.Frame(right, bg=PANEL)
        row.pack(fill="x", pady=5)
        for caption, cmd in [("Gear −", "shift -1"), ("Neutral", "neutral"), ("Gear +", "shift 1")]:
            ttk.Button(row, text=caption, command=lambda c=cmd: self.send(c)).pack(side="left", expand=True, fill="x", padx=2)
        row = tk.Frame(right, bg=PANEL)
        row.pack(fill="x")
        ttk.Button(row, text="Ignition", command=lambda: self.send("ignition")).pack(side="left", expand=True, fill="x", padx=2)
        ttk.Button(row, text="Auto demo", command=self.demo).pack(side="left", expand=True, fill="x", padx=2)
        self.auto = False
        self.automatic = tk.BooleanVar(value=False)
        ttk.Checkbutton(right, text="Automatic gearbox", variable=self.automatic, command=lambda: self.send(f"automatic {int(self.automatic.get())}")).pack(anchor="w", pady=6)
        self.label(right, "LISTENING POSITION", small=True)
        self.mic = ttk.Combobox(right, values=["Outside", "Engine bay", "Cabin"], state="readonly")
        self.mic.current(0)
        self.mic.pack(fill="x")
        self.mic.bind("<<ComboboxSelected>>", lambda _: self.send(f"mic {self.mic.current()}"))
        self.label(right, "SIMULATED EFFECTS")
        self.effects = {}
        for label, cmd, scale in [("Fuel starvation", "starvation", 1.0), ("Misfire", "misfire", 1.0), ("Over-rev headroom (max 8%)", "overrev", 0.08)]:
            self.label(right, label, small=True)
            v = tk.DoubleVar(value=0)
            self.effects[cmd] = (v, scale)
            ttk.Scale(right, from_=0, to=100, variable=v, command=lambda value, c=cmd, s=scale: self.send(f"{c} {float(value)*s/100:.4f}")).pack(fill="x", pady=(2, 5))
        tools = tk.Frame(window, bg=BG, padx=24, pady=12)
        tools.pack(fill="x")
        for caption, callback in [("Start / restart", self.start), ("Stop audio", self.stop), ("Load profile", self.load_profile), ("Save tuned profile", self.edit_profile), ("Export demo WAV", self.export)]:
            ttk.Button(tools, text=caption, command=callback).pack(side="left", padx=(0, 6), expand=True, fill="x")
        window.protocol("WM_DELETE_WINDOW", self.close)
        self.load_engines()
        self.w.after(80, self.tick)

    def label(self, parent, text, small=False):
        tk.Label(parent, text=text, bg=PANEL, fg=MUTED, font=("Segoe UI", 10 if small else 11, "bold")).pack(anchor="w")

    def command(self, *args):
        return [self.binary] + (["--profile", str(self.profile)] if self.profile else []) + list(args)

    def load_engines(self):
        result = subprocess.run(self.command("--list-tsv"), capture_output=True, text=True, check=True, timeout=10)
        self.engines = [line.split("\t") for line in result.stdout.splitlines()]
        self.engine.configure(values=[p[1] for p in self.engines])
        index = next((i for i,p in enumerate(self.engines) if p[1] == "Miata NB2 1.8"), 0)
        self.engine.current(len(self.engines)-1 if self.profile else index)
        self.redline = float(self.engines[self.engine.current()][3])
        self.draw()

    def start(self):
        self.stop()
        fields = self.engines[self.engine.current()]
        self.redline = float(fields[3])
        self.rpm = 0
        self.auto = False
        for v in (self.gas, self.brake, self.clutch):
            v.set(0)
        for (v, scale), raw in zip(self.effects.values(),fields[4:7]):
            v.set(float(raw)*100/scale)
        self.state.config(text="Starting audio…")
        try:
            proc = subprocess.Popen(self.command("--control", fields[0]), stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                    stderr=subprocess.STDOUT, text=True, bufsize=1,
                                    creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        except OSError as error:
            self.state.config(text=str(error))
            return
        self.process = proc
        generation = self.generation
        def reader():
            for line in proc.stdout:
                self.messages.put((generation, line.strip()))
            self.messages.put((generation, "EXIT"))
        threading.Thread(target=reader, daemon=True).start()

    def send(self, text):
        if self.ready and self.process and self.process.poll() is None:
            try:
                self.process.stdin.write(text + "\n")
                self.process.stdin.flush()
            except (OSError, BrokenPipeError):
                self.ready = False

    def stop(self):
        self.generation += 1
        self.ready = False
        proc, self.process = self.process, None
        if proc:
            try:
                proc.stdin.write("quit\n")
                proc.stdin.flush()
                proc.stdin.close()
                proc.wait(timeout=1.5)
            except (OSError, subprocess.TimeoutExpired):
                proc.kill()
                proc.wait()
        self.rpm = 0
        self.draw()
        self.stats.config(text="0 km/h    N    0 kW")
        self.state.config(text="Audio stopped")

    def close(self):
        self.stop()
        self.w.destroy()

    def demo(self):
        self.auto = not self.auto
        self.send(f"autodrive {int(self.auto)}")

    def tick(self):
        while True:
            try:
                generation, line = self.messages.get_nowait()
            except queue.Empty:
                break
            if generation != self.generation:
                continue
            if line == "READY 1":
                self.ready = True
                self.send(f"volume {self.volume.get()/100:.3f}")
                self.send(f"mic {self.mic.current()}")
                self.send(f"automatic {int(self.automatic.get())}")
            elif line.startswith("STATUS "):
                _, rpm, kmh, gear, kw, nm, g, throttle, brake, running, limiter, overrev, cuts = line.split()
                self.rpm = float(rpm)
                self.stats.config(text=f"{float(kmh):.0f} km/h    {'N' if gear=='0' else gear}    {float(kw):.0f} kW\n{float(nm):.0f} Nm    {float(g):+.2f} g")
                self.state.config(text=("OVER-REV" if overrev=="1" else "REV LIMIT" if limiter=="1" else "Engine running" if running=="1" else "Ignition / starting") + f"  |  fault cuts: {cuts}", fg=RED if limiter=="1" or overrev=="1" else ACCENT)
                self.draw()
            elif line == "EXIT":
                self.ready = False
                self.state.config(text="Audio process stopped")
            elif line != "OK":
                self.notice.config(text=line, fg=ACCENT if line.startswith("Saved WAV") else RED)
        self.send("status")
        self.w.after(80,self.tick)

    def draw(self):
        c = self.canvas
        c.delete("all")
        width, height = c.winfo_width(), c.winfo_height()
        r = min(width/2-30,height/2-15)
        if r < 20:
            return
        x,y=width/2,height/2
        c.create_arc(x-r,y-r,x+r,y+r,start=-45,extent=270,style="arc",width=13,outline="#334656")
        c.create_arc(x-r,y-r,x+r,y+r,start=-45,extent=27,style="arc",width=13,outline=RED)
        for f in range(0,11):
            a=math.radians(225-f*27)
            c.create_line(x+math.cos(a)*(r-12), y-math.sin(a)*(r-12), x+math.cos(a)*(r-24), y-math.sin(a)*(r-24),fill=MUTED,width=2)
        pct=min(1,max(0,self.rpm/(self.redline*1.05)))
        a=math.radians(225-270*pct)
        c.create_line(x,y,x+math.cos(a)*(r-32),y-math.sin(a)*(r-32),fill=ACCENT,width=5)
        c.create_oval(x-6,y-6,x+6,y+6,fill=ACCENT,outline="")
        c.create_text(x,y+38,text=f"{self.rpm:,.0f}",fill=FG,font=("Segoe UI",27,"bold"))
        c.create_text(x,y+67,text=f"RPM · redline {self.redline:,.0f}",fill=MUTED,font=("Segoe UI",10))

    def load_profile(self):
        path = filedialog.askopenfilename(filetypes=[("Engine profile","*.ini"),("All files","*")])
        if not path:
            return
        old=self.profile
        self.profile=Path(path)
        try:
            self.load_engines()
        except (subprocess.SubprocessError,OSError) as error:
            self.profile=old
            messagebox.showerror("Invalid profile", str(getattr(error,"stderr","") or error))
            return
        self.start()

    def edit_profile(self):
        # Profiles can be loaded without changing code; editing uses a built-in base.
        base = self.engines[self.engine.current()][1]
        if self.profile and self.engine.current()==len(self.engines)-1:
            messagebox.showinfo("Select base","Choose a built-in engine as the base first.")
            return
        dialog=tk.Toplevel(self.w)
        dialog.title("Tune engine profile")
        dialog.configure(bg=PANEL,padx=18,pady=18)
        fields={}
        self.label(dialog,"Variant template",small=True)
        variant = ttk.Combobox(dialog,values=["Custom","Street","Track","Worn / intermittent"],state="readonly")
        variant.current(0)
        variant.pack(fill="x",pady=(0,8))
        def preset(_):
            options = {
                "Street": {"exhaust_level":"0.9","intake_level":"0.45","rasp":"0.85","crackle":"0.06","misfire":"0","fuel_starvation":"0"},
                "Track": {"exhaust_level":"1.2","intake_level":"0.55","rasp":"1.1","crackle":"0.15","misfire":"0","fuel_starvation":"0"},
                "Worn / intermittent":{"exhaust_level":"1.0","intake_level":"0.4","rasp":"0.95","crackle":"0.1","misfire":"0.12","fuel_starvation":"0.18"},
            }
            for key,val in options.get(variant.get(),{}).items():
                fields[key].delete(0,"end")
                fields[key].insert(0,val)
        variant.bind("<<ComboboxSelected>>",preset)
        editor=tk.Frame(dialog,bg=PANEL)
        editor.pack(fill="both",expand=True)
        for field_index,(name, default) in enumerate([("name","Custom engine"),("exhaust_level","1.0"),("intake_level","0.4"),("mechanical_level","0.2"),("rasp","0.9"),("crackle","0.08"),("header_length_scale","1.0"),("exhaust_length_scale","1.0"),("fuel_starvation","0"),("misfire","0"),("overrev_headroom","0")]):
            col=tk.Frame(editor,bg=PANEL,padx=6)
            col.grid(row=field_index//2,column=field_index%2,sticky="ew")
            self.label(col,name.replace("_"," ").title(),small=True)
            field=ttk.Entry(col,width=28)
            field.insert(0,default)
            field.pack(fill="x",pady=(0,8))
            fields[name]=field
        def save():
            path=filedialog.asksaveasfilename(defaultextension=".ini",filetypes=[("Engine profile","*.ini")],parent=dialog)
            if not path:
                return
            try:
                Path(path).write_text("base="+base+"\n"+"\n".join(f"{k}={v.get()}" for k,v in fields.items())+"\n",encoding="utf-8")
                subprocess.run([self.binary,"--profile",path,"--list"],capture_output=True,text=True,check=True,timeout=10)
            except (OSError,subprocess.SubprocessError) as error:
                messagebox.showerror("Profile error",str(getattr(error,"stderr","") or error),parent=dialog)
                return
            self.profile=Path(path)
            self.load_engines()
            dialog.destroy()
            self.start()
        ttk.Button(dialog,text="Save and apply",command=save).pack(fill="x")

    def export(self):
        path=filedialog.asksaveasfilename(defaultextension=".wav",filetypes=[("WAV audio","*.wav")])
        if not path:
            return
        cmd=self.command("--render",self.engines[self.engine.current()][0],path,"30",str(self.mic.current()))
        def render():
            try:
                subprocess.run(cmd,capture_output=True,text=True,check=True,timeout=180)
                self.messages.put((self.generation,"Saved WAV: "+path))
            except (OSError,subprocess.SubprocessError) as error:
                self.messages.put((self.generation,"WAV export failed: "+str(error)))
        threading.Thread(target=render,daemon=True).start()
        self.state.config(text="Rendering 30-second WAV…")


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("--binary")
    args=parser.parse_args()
    window=tk.Tk()
    try:
        Dashboard(window,find_engine(args.binary))
    except (OSError,subprocess.SubprocessError) as error:
        messagebox.showerror("Firing Order",str(error))
        window.destroy()
        return 1
    window.mainloop()
    return 0


if __name__=="__main__":
    raise SystemExit(main())
