# Language: Python 3.11+, file: launcher.py, target: Windows 10/11
"""Popka Launcher: Minecraft version browser and profile manager."""
from __future__ import annotations

import json
import os
import subprocess
import sys
import threading
import tkinter as tk
from tkinter import ttk, messagebox
from pathlib import Path
from urllib.request import Request, urlopen

APP_NAME = "Popka Launcher"
MANIFEST_URL = "https://piston-meta.mojang.com/mc/game/version_manifest_v2.json"
DATA_DIR = Path(os.getenv("APPDATA", Path.home())) / "PopkaLauncher"
PROFILES_FILE = DATA_DIR / "profiles.json"
COLORS = {"bg": "#10131c", "panel": "#191f2d", "accent": "#8b72ff",
          "text": "#f2f3fa", "muted": "#9ca4b8", "green": "#64dca0"}


def get_json(url: str) -> dict:
    request = Request(url, headers={"User-Agent": "PopkaLauncher/1.0"})
    with urlopen(request, timeout=20) as response:
        return json.loads(response.read().decode("utf-8"))


class PopkaLauncher(tk.Tk):
    def __init__(self):
        super().__init__()
        self.title(APP_NAME)
        self.geometry("940x640")
        self.minsize(760, 520)
        self.configure(bg=COLORS["bg"])
        DATA_DIR.mkdir(parents=True, exist_ok=True)
        self.manifest = []
        self.visible_versions = []
        self.profiles = self.load_profiles()
        self.status = tk.StringVar(value="Ready")
        self.search = tk.StringVar()
        self.selected_type = tk.StringVar(value="release")
        self.build_ui()
        self.load_manifest()

    def load_profiles(self):
        try:
            data = json.loads(PROFILES_FILE.read_text(encoding="utf-8"))
            return data if isinstance(data, dict) else {}
        except (OSError, json.JSONDecodeError):
            return {}

    def save_profiles(self):
        PROFILES_FILE.write_text(json.dumps(self.profiles, indent=2), encoding="utf-8")

    def build_ui(self):
        style = ttk.Style(self)
        style.theme_use("clam")
        style.configure("Treeview", background=COLORS["panel"], foreground=COLORS["text"],
                        fieldbackground=COLORS["panel"], rowheight=30, borderwidth=0)
        style.configure("Treeview.Heading", background="#252d40", foreground=COLORS["text"])
        style.map("Treeview", background=[("selected", "#51418f")])
        style.configure("TCombobox", fieldbackground=COLORS["panel"], foreground=COLORS["text"])

        header = tk.Frame(self, bg=COLORS["bg"])
        header.pack(fill="x", padx=28, pady=(22, 14))
        tk.Label(header, text="POPKA", font=("Segoe UI", 25, "bold"),
                 fg=COLORS["text"], bg=COLORS["bg"]).pack(side="left")
        tk.Label(header, text="  MINECRAFT LAUNCHER", font=("Segoe UI", 10, "bold"),
                 fg=COLORS["accent"], bg=COLORS["bg"]).pack(side="left", pady=(10, 0))
        tk.Label(header, text="JAVA EDITION", font=("Segoe UI", 9, "bold"),
                 fg=COLORS["muted"], bg=COLORS["bg"]).pack(side="right", pady=12)

        body = tk.Frame(self, bg=COLORS["panel"])
        body.pack(fill="both", expand=True, padx=28, pady=8)
        top = tk.Frame(body, bg=COLORS["panel"])
        top.pack(fill="x", padx=18, pady=16)
        tk.Label(top, text="Game versions", font=("Segoe UI", 17, "bold"),
                 fg=COLORS["text"], bg=COLORS["panel"]).pack(side="left")
        self.filter_box = ttk.Combobox(top, textvariable=self.selected_type,
                                       values=["release", "snapshot", "old_beta", "old_alpha"],
                                       state="readonly", width=13)
        self.filter_box.pack(side="right")
        self.filter_box.bind("<<ComboboxSelected>>", lambda _: self.refresh_versions())

        search_row = tk.Frame(body, bg=COLORS["panel"])
        search_row.pack(fill="x", padx=18, pady=(0, 12))
        tk.Label(search_row, text="Search", fg=COLORS["muted"],
                 bg=COLORS["panel"]).pack(side="left")
        entry = tk.Entry(search_row, textvariable=self.search, bg="#252d40",
                         fg=COLORS["text"], insertbackground="white", relief="flat",
                         font=("Segoe UI", 11))
        entry.pack(side="left", fill="x", expand=True, padx=(12, 0), ipady=8)
        self.search.trace_add("write", lambda *_: self.refresh_versions())

        columns = ("version", "type", "released")
        self.table = ttk.Treeview(body, columns=columns, show="headings", selectmode="browse")
        for key, label, width in [("version", "VERSION", 220), ("type", "CHANNEL", 150),
                                  ("released", "RELEASE DATE", 180)]:
            self.table.heading(key, text=label)
            self.table.column(key, width=width, anchor="w")
        self.table.pack(fill="both", expand=True, padx=18, pady=(0, 12))
        self.table.bind("<<TreeviewSelect>>", self.on_select)

        actions = tk.Frame(body, bg=COLORS["panel"])
        actions.pack(fill="x", padx=18, pady=(0, 16))
        self.selected_label = tk.Label(actions, text="Select a version",
                                        fg=COLORS["muted"], bg=COLORS["panel"])
        self.selected_label.pack(side="left")
        tk.Button(actions, text="Save profile", command=self.save_profile,
                  bg="#343d54", fg="white", relief="flat", padx=15, pady=9).pack(side="right", padx=5)
        tk.Button(actions, text="Open Minecraft Launcher", command=self.open_official_launcher,
                  bg=COLORS["accent"], fg="white", relief="flat", padx=15, pady=9).pack(side="right", padx=5)

        footer = tk.Frame(self, bg=COLORS["bg"])
        footer.pack(fill="x", padx=28, pady=(8, 16))
        tk.Label(footer, textvariable=self.status, fg=COLORS["green"],
                 bg=COLORS["bg"], anchor="w").pack(side="left")
        tk.Label(footer, text="Uses Mojang's public version manifest",
                 fg=COLORS["muted"], bg=COLORS["bg"]).pack(side="right")

    def load_manifest(self):
        self.status.set("Fetching official version list…")
        def worker():
            try:
                data = get_json(MANIFEST_URL)
                self.after(0, lambda: self.manifest_loaded(data.get("versions", [])))
            except Exception as exc:
                self.after(0, lambda: self.load_failed(str(exc)))
        threading.Thread(target=worker, daemon=True).start()

    def manifest_loaded(self, versions):
        self.manifest = versions
        self.refresh_versions()
        self.status.set(f"Loaded {len(versions)} versions from Mojang")

    def load_failed(self, error):
        self.status.set("Could not load version manifest")
        messagebox.showerror(APP_NAME, f"Could not contact Mojang's version service.\n\n{error}")

    def refresh_versions(self):
        if not hasattr(self, "table"):
            return
        self.table.delete(*self.table.get_children())
        kind, query = self.selected_type.get(), self.search.get().lower().strip()
        self.visible_versions = [v for v in self.manifest
            if v.get("type") == kind and query in v.get("id", "").lower()]
        for item in self.visible_versions:
            self.table.insert("", "end", iid=item["id"],
                              values=(item["id"], item.get("type", ""), item.get("releaseTime", "")[:10]))

    def on_select(self, _event=None):
        selected = self.table.selection()
        if selected:
            self.selected_label.config(text=f"Selected: {selected[0]}", fg=COLORS["text"])

    def selected_version(self):
        selected = self.table.selection()
        return selected[0] if selected else None

    def save_profile(self):
        version = self.selected_version()
        if not version:
            messagebox.showinfo(APP_NAME, "Select a version first.")
            return
        self.profiles[version] = {"version": version, "loader": "vanilla"}
        self.save_profiles()
        self.status.set(f"Saved profile: {version}")

    def open_official_launcher(self):
        version = self.selected_version()
        if not version:
            messagebox.showinfo(APP_NAME, "Select a version first.")
            return
        try:
            if sys.platform == "win32":
                os.startfile("minecraft://")
            elif sys.platform == "darwin":
                subprocess.Popen(["open", "minecraft://"])
            else:
                subprocess.Popen(["xdg-open", "minecraft://"])
            self.status.set(f"Opened official launcher — choose {version} there")
        except (OSError, subprocess.SubprocessError) as exc:
            messagebox.showerror(APP_NAME, f"Could not open the official launcher.\n{exc}")


if __name__ == "__main__":
    PopkaLauncher().mainloop()
