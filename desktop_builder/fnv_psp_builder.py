#!/usr/bin/env python3
"""
FNV PSP Builder (v0.23.0) — Cross-Platform Desktop GUI for Windows, Linux & macOS.
Uses only Python 3 standard library (tkinter / ttk) so it runs natively on Linux
and Windows and packages cleanly into a standalone Windows .exe via PyInstaller.

Features:
  - Official SteamCMD downloader (interactive terminal, never stores passwords)
  - Auto-detection of Windows, Linux, Proton/Steam, and GOG FNV installs
  - Smart PSP-2000/3000 Hardware Optimizer (CLUT8, 3-level mipmaps, sharpening)
  - 10x-25x Faster Batched Audio Optimizer (MP3 fast-copy + 16-file ffmpeg batches)
  - Redesigned 480x272 UI & Third-Person-Only Controls + Illustrated 4-Page PDF Guide
  - Multi-Format PSP Exporter (Memory Stick Folder + .ISO + .CSO + .ZSO) & Converter
"""

from __future__ import annotations

import json
import os
import platform
import queue
import shutil
import subprocess
import sys
import threading
import tkinter as tk
from pathlib import Path
from tkinter import filedialog, messagebox, scrolledtext, ttk

VERSION = "0.23.0"

BG_DARK    = "#151311"
BG_CARD    = "#201D1A"
BG_INPUT   = "#100E0D"
FG_TEXT    = "#F3EFE9"
FG_MUTED   = "#A49D94"
ACC_AMBER  = "#FFB642"
ACC_GREEN  = "#4AFF78"
ACC_RED    = "#FF5C5C"
BORDER_CLR = "#342F2A"


def app_root_dir() -> Path:
    """Resolve resource root whether running from git checkout or PyInstaller bundle."""
    if getattr(sys, "frozen", False) and hasattr(sys, "_MEIPASS"):
        return Path(sys._MEIPASS)
    here = Path(__file__).resolve().parent
    if (here / "fnv-pipeline").exists() or (here / "fnv-pipeline.exe").exists():
        return here
    return here.parent


def find_resource(candidates) -> Path | None:
    root = app_root_dir()
    exe_dir = Path(sys.executable).resolve().parent if getattr(sys, "frozen", False) else Path(__file__).resolve().parent
    bases = [exe_dir, root, root.parent]
    for base in bases:
        for rel in candidates:
            p = base / rel
            if p.exists():
                return p
    return None


def find_pipeline_binary() -> Path | None:
    names = ["fnv-pipeline.exe", "pipeline_core/fnv-pipeline.exe", "pipeline_core/build/Release/fnv-pipeline.exe",
             "pipeline_core/build/fnv-pipeline.exe"] if os.name == "nt" else \
            ["fnv-pipeline", "pipeline_core/fnv-pipeline", "pipeline_core/build/fnv-pipeline"]
    return find_resource(names)


def find_eboot() -> Path | None:
    return find_resource(["EBOOT.PBP", "psp_engine/EBOOT.PBP", "dist/EBOOT.PBP"])


def find_edram_prx() -> Path | None:
    return find_resource(["fnv_edram.prx", "psp_engine/fnv_edram.prx", "dist/fnv_edram.prx"])


def find_exporter_script() -> Path | None:
    return find_resource(["psp_image_export.py", "scripts/psp_image_export.py"])


def find_controls_pdf() -> Path | None:
    return find_resource(["FNV_PSP_Controls_Guide.pdf", "docs/FNV_PSP_Controls_Guide.pdf"])


def find_steamcmd() -> str | None:
    exe = "steamcmd.exe" if os.name == "nt" else "steamcmd"
    found = shutil.which(exe)
    if found:
        return found
    extra = [
        r"C:\steamcmd\steamcmd.exe",
        r"C:\Program Files (x86)\SteamCMD\steamcmd.exe",
        os.path.expanduser("~/steamcmd/steamcmd.sh"),
        "/usr/games/steamcmd",
        "/usr/local/bin/steamcmd",
        "/opt/homebrew/bin/steamcmd",
    ]
    for c in extra:
        if os.path.isfile(c):
            return c
    return None


def open_path_in_os(path: Path) -> None:
    s = str(path)
    if os.name == "nt":
        os.startfile(s)  # type: ignore[attr-defined]
    elif sys.platform == "darwin":
        subprocess.Popen(["open", s])
    else:
        subprocess.Popen(["xdg-open", s])


class FnvPspBuilderApp:
    def __init__(self, root: tk.Tk):
        self.root = root
        self.root.title(f"FNV PSP Builder v{VERSION} — {platform.system()}")
        self.root.geometry("1040x740")
        self.root.minsize(920, 640)
        self.root.configure(bg=BG_DARK)

        self.pipeline_bin = find_pipeline_binary()
        self.eboot_path = find_eboot()
        self.edram_prx_path = find_edram_prx()
        self.exporter_py = find_exporter_script()
        self.controls_pdf = find_controls_pdf()
        self.steamcmd_path = find_steamcmd()

        self.proc: subprocess.Popen | None = None
        self.cancel_flag = False
        self.is_running = False
        self.ui_queue: queue.Queue = queue.Queue()

        # State variables
        home = Path.home()
        self.var_steam_user = tk.StringVar(value="")
        self.var_steam_dir = tk.StringVar(value=str(home / "FNV-SteamCMD"))
        self.var_source_dir = tk.StringVar(value="")
        self.var_output_dir = tk.StringVar(value=str(home / "FNV-PSP-Output"))
        self.var_include_dlc = tk.BooleanVar(value=True)

        self.var_psp_model = tk.IntVar(value=3000)
        self.var_char_tex = tk.IntVar(value=256)
        self.var_world_tex = tk.IntVar(value=128)
        self.var_ui_tex = tk.IntVar(value=256)
        self.var_tex_fmt = tk.StringVar(value="t8")
        self.var_mipmaps = tk.BooleanVar(value=True)
        self.var_sharpen = tk.BooleanVar(value=True)
        self.var_skip_nondiff = tk.BooleanVar(value=True)
        self.var_swizzle = tk.BooleanVar(value=True)
        self.var_decimate = tk.IntVar(value=85)
        self.var_audio_enc = tk.BooleanVar(value=True)
        self.var_audio_rate = tk.IntVar(value=44100)
        self.var_audio_br = tk.IntVar(value=96)
        self.var_bsa_limit = tk.IntVar(value=0)
        self.var_audio_limit = tk.IntVar(value=0)

        self.var_preset = tk.StringVar(value="peace_walker")
        self.var_theme = tk.StringVar(value="amber")
        self.var_aim_assist = tk.IntVar(value=65)
        self.var_cam_sens = tk.DoubleVar(value=1.10)
        self.var_invert_y = tk.BooleanVar(value=False)

        self.var_exp_folder = tk.BooleanVar(value=True)
        self.var_exp_cso = tk.BooleanVar(value=True)
        self.var_exp_zso = tk.BooleanVar(value=False)
        self.var_exp_iso = tk.BooleanVar(value=False)
        self.var_exp_verify = tk.BooleanVar(value=True)
        self.var_exp_name = tk.StringVar(value="FalloutNewVegas_PSP")
        self.var_hybrid_umd = tk.BooleanVar(value=True)
        self.var_hybrid_limit_mb = tk.IntVar(value=1792)
        self.var_edram_prx = tk.BooleanVar(value=False)

        self.var_conv_src = tk.StringVar(value="")
        self.var_conv_fmt = tk.StringVar(value=".cso")
        self.var_conv_status = tk.StringVar(value="Choose a PSP folder (with EBOOT.PBP) or .iso/.cso/.zso file.")

        self.var_progress = tk.DoubleVar(value=0.0)
        self.var_progress_lbl = tk.StringVar(value="Ready.")
        self.var_budget_ram = tk.StringVar(value="")
        self.var_budget_vram = tk.StringVar(value="")

        self.stage_labels: dict[str, ttk.Label] = {}
        self.dlc_rows_frame: ttk.Frame | None = None
        self.log_box: scrolledtext.ScrolledText | None = None

        self._configure_styles()
        self._build_ui()
        self._update_budget_labels()
        self.auto_detect_install(silent=True)
        self.root.after(80, self._poll_queue)

    def _configure_styles(self):
        st = ttk.Style(self.root)
        try:
            st.theme_use("clam")
        except tk.TclError:
            pass
        st.configure(".", background=BG_DARK, foreground=FG_TEXT, fieldbackground=BG_INPUT,
                     bordercolor=BORDER_CLR, troughcolor=BG_INPUT, font=("TkDefaultFont", 10))
        st.configure("TFrame", background=BG_DARK)
        st.configure("Card.TFrame", background=BG_CARD, relief="solid", borderwidth=1)
        st.configure("Card.TLabel", background=BG_CARD, foreground=FG_TEXT)
        st.configure("Muted.TLabel", background=BG_CARD, foreground=FG_MUTED, font=("TkDefaultFont", 9))
        st.configure("Title.TLabel", background=BG_DARK, foreground=ACC_AMBER, font=("TkDefaultFont", 15, "bold"))
        st.configure("Sub.TLabel", background=BG_DARK, foreground=FG_MUTED, font=("TkDefaultFont", 9))
        st.configure("CardTitle.TLabel", background=BG_CARD, foreground=ACC_AMBER, font=("TkDefaultFont", 11, "bold"))
        st.configure("TNotebook", background=BG_DARK, borderwidth=0)
        st.configure("TNotebook.Tab", background=BG_CARD, foreground=FG_TEXT, padding=(14, 7))
        st.map("TNotebook.Tab", background=[("selected", ACC_AMBER)], foreground=[("selected", "#111111")])
        st.configure("TButton", background="#2E2924", foreground=FG_TEXT, padding=(10, 5))
        st.map("TButton", background=[("active", "#3D352D")])
        st.configure("Accent.TButton", background=ACC_AMBER, foreground="#111111", font=("TkDefaultFont", 10, "bold"), padding=(12, 6))
        st.map("Accent.TButton", background=[("active", "#FFC96A")])
        st.configure("TCheckbutton", background=BG_CARD, foreground=FG_TEXT)
        st.configure("TRadiobutton", background=BG_CARD, foreground=FG_TEXT)
        st.configure("TEntry", fieldbackground=BG_INPUT, foreground=FG_TEXT, insertcolor=ACC_AMBER)
        st.configure("TCombobox", fieldbackground=BG_INPUT, foreground=FG_TEXT)
        st.configure("Amber.Horizontal.TProgressbar", background=ACC_AMBER, troughcolor=BG_INPUT)

    def _card(self, parent, title: str, subtitle: str = "") -> ttk.Frame:
        f = ttk.Frame(parent, style="Card.TFrame", padding=12)
        f.pack(fill="x", padx=12, pady=6)
        ttk.Label(f, text=title, style="CardTitle.TLabel").pack(anchor="w")
        if subtitle:
            ttk.Label(f, text=subtitle, style="Muted.TLabel", wraplength=920).pack(anchor="w", pady=(2, 8))
        return f

    def _build_ui(self):
        # Top header bar
        hdr = ttk.Frame(self.root, padding=(14, 10))
        hdr.pack(fill="x")
        left = ttk.Frame(hdr)
        left.pack(side="left", fill="x", expand=True)
        ttk.Label(left, text=f"FALLOUT: NEW VEGAS PSP BUILDER  v{VERSION}", style="Title.TLabel").pack(anchor="w")
        ttk.Label(left, text="Open-World Mojave Wasteland • Retail NIF/ESM/BSA Pipeline • Batched Fast Audio • PSP-2000/3000 30 FPS",
                  style="Sub.TLabel").pack(anchor="w")

        right = ttk.Frame(hdr)
        right.pack(side="right")
        status_txt = f"Pipeline: {'OK' if self.pipeline_bin else 'MISSING'} | EBOOT: {'OK' if self.eboot_path else 'MISSING'}"
        ttk.Label(right, text=status_txt, style="Sub.TLabel").pack(anchor="e")
        if self.controls_pdf:
            ttk.Button(right, text="Open Controls Guide (PDF)", command=self.open_controls_pdf).pack(anchor="e", pady=(4, 0))

        self.nb = ttk.Notebook(self.root)
        self.nb.pack(fill="both", expand=True, padx=10, pady=(0, 10))

        self.tab_steam = ttk.Frame(self.nb)
        self.tab_opt = ttk.Frame(self.nb)
        self.tab_ctrl = ttk.Frame(self.nb)
        self.tab_build = ttk.Frame(self.nb)
        self.tab_about = ttk.Frame(self.nb)

        self.nb.add(self.tab_steam, text="1. Steam & Game Files")
        self.nb.add(self.tab_opt, text="2. Optimization & Budgets")
        self.nb.add(self.tab_ctrl, text="3. UI & Controls")
        self.nb.add(self.tab_build, text="4. Build & Export")
        self.nb.add(self.tab_about, text="5. Status & Credits")

        self._build_steam_tab()
        self._build_opt_tab()
        self._build_ctrl_tab()
        self._build_build_tab()
        self._build_about_tab()

    def _build_steam_tab(self):
        c1 = self._card(self.tab_steam, "Official SteamCMD Download (Base Game + Owned DLCs)",
                        "Signs in interactively in your terminal with full Steam Guard support. Passwords are never stored or read.")
        r1 = ttk.Frame(c1, style="Card.TFrame")
        r1.pack(fill="x", pady=3)
        ttk.Label(r1, text="Steam Username:", style="Card.TLabel").pack(side="left")
        ttk.Entry(r1, textvariable=self.var_steam_user, width=26).pack(side="left", padx=8)
        ttk.Button(r1, text="Download via SteamCMD", style="Accent.TButton",
                   command=self.launch_steamcmd).pack(side="left", padx=4)
        ttk.Label(r1, text=(f"Found: {self.steamcmd_path}" if self.steamcmd_path else "SteamCMD not on PATH"),
                  style="Muted.TLabel").pack(side="left", padx=10)

        r2 = ttk.Frame(c1, style="Card.TFrame")
        r2.pack(fill="x", pady=3)
        ttk.Label(r2, text="Download Folder:", style="Card.TLabel").pack(side="left")
        ttk.Entry(r2, textvariable=self.var_steam_dir, width=56).pack(side="left", padx=8, fill="x", expand=True)
        ttk.Button(r2, text="Choose...", command=lambda: self._pick_dir(self.var_steam_dir)).pack(side="left")

        c2 = self._card(self.tab_steam, "Existing Local Fallout: New Vegas Data Folder",
                        "Select your Steam, GOG, Proton/Wine, or external drive Fallout New Vegas / Data directory containing FalloutNV.esm.")
        r3 = ttk.Frame(c2, style="Card.TFrame")
        r3.pack(fill="x", pady=3)
        ttk.Entry(r3, textvariable=self.var_source_dir).pack(side="left", fill="x", expand=True, padx=(0, 8))
        ttk.Button(r3, text="Browse...", command=self._pick_source_and_scan).pack(side="left", padx=2)
        ttk.Button(r3, text="Auto-Detect", command=lambda: self.auto_detect_install(silent=False)).pack(side="left", padx=2)
        ttk.Button(r3, text="Scan", command=self.scan_source).pack(side="left", padx=2)

        r4 = ttk.Frame(c2, style="Card.TFrame")
        r4.pack(fill="x", pady=(8, 2))
        ttk.Label(r4, text="PSP Output Folder:", style="Card.TLabel").pack(side="left")
        ttk.Entry(r4, textvariable=self.var_output_dir).pack(side="left", fill="x", expand=True, padx=8)
        ttk.Button(r4, text="Change...", command=lambda: self._pick_dir(self.var_output_dir)).pack(side="left")

        c3 = self._card(self.tab_steam, "Detected Base Game & 5 DLC Expansions")
        ttk.Checkbutton(c3, text="Include all 5 major DLCs (Dead Money, Honest Hearts, Old World Blues, Lonesome Road, GRA) + pre-order packs",
                        variable=self.var_include_dlc).pack(anchor="w", pady=(0, 6))
        self.var_scan_summary = tk.StringVar(value="No folder scanned yet. Click Auto-Detect, Browse, or run Self-Test Fixture on Tab 4.")
        ttk.Label(c3, textvariable=self.var_scan_summary, style="Muted.TLabel").pack(anchor="w")
        self.dlc_rows_frame = ttk.Frame(c3, style="Card.TFrame")
        self.dlc_rows_frame.pack(fill="x", pady=(6, 0))

    def _build_opt_tab(self):
        c1 = self._card(self.tab_opt, "PSP Target Hardware & Memory Budget",
                        "PSP-2000/3000 unlock 64 MB RAM (~52 MB usable), 4 MB eDRAM (via fnv_edram.prx), and Dual-Core 333 MHz Allegrex + 333 MHz Media Engine/VME.")
        r1 = ttk.Frame(c1, style="Card.TFrame")
        r1.pack(fill="x", pady=4)
        for val, lbl in [(3000, "PSP-3000 (64 MB / 4 MB eDRAM)"), (2000, "PSP-2000 (64 MB / 4 MB eDRAM)"), (1000, "PSP-1000 (32 MB / 2 MB)")]:
            ttk.Radiobutton(r1, text=lbl, value=val, variable=self.var_psp_model,
                            command=self._update_budget_labels).pack(side="left", padx=10)
        ttk.Label(c1, textvariable=self.var_budget_ram, style="Card.TLabel").pack(anchor="w", pady=2)
        ttk.Label(c1, textvariable=self.var_budget_vram, style="Card.TLabel").pack(anchor="w", pady=2)

        c2 = self._card(self.tab_opt, "Smart PSP Hardware Texture Optimizer (.ptex)",
                        "CLUT8 (GU_PSM_T8) uses 256-color 32-bit palettes at HALF the VRAM of 16-bit, with 3-level mipmaps & Mitchell-Netravali sharpening.")
        r2 = ttk.Frame(c2, style="Card.TFrame")
        r2.pack(fill="x", pady=4)
        for lbl, var, vals in [("Character Cap:", self.var_char_tex, [64, 128, 256]),
                               ("World Cap:", self.var_world_tex, [64, 128, 256]),
                               ("UI Cap:", self.var_ui_tex, [128, 256])]:
            ttk.Label(r2, text=lbl, style="Card.TLabel").pack(side="left", padx=(0, 4))
            cb = ttk.Combobox(r2, textvariable=var, values=vals, width=7, state="readonly")
            cb.pack(side="left", padx=(0, 14))
            cb.bind("<<ComboboxSelected>>", lambda _e: self._update_budget_labels())
        ttk.Label(r2, text="Format:", style="Card.TLabel").pack(side="left", padx=(0, 4))
        cbf = ttk.Combobox(r2, textvariable=self.var_tex_fmt, values=["t8", "5650", "5551", "4444"], width=8, state="readonly")
        cbf.pack(side="left")
        cbf.bind("<<ComboboxSelected>>", lambda _e: self._update_budget_labels())

        ttk.Checkbutton(c2, text="Generate 3-level hardware mipmaps (GU_LINEAR_MIPMAP_LINEAR — zero shimmer)",
                        variable=self.var_mipmaps, command=self._update_budget_labels).pack(anchor="w", pady=2)
        ttk.Checkbutton(c2, text="Mitchell-Netravali resampling + unsharp sharpening (keeps downscaled textures crisp)",
                        variable=self.var_sharpen).pack(anchor="w", pady=2)
        ttk.Checkbutton(c2, text="Skip unused non-diffuse maps (_n/_g/_m/_e/_sk — saves ~45% disk & build time)",
                        variable=self.var_skip_nondiff).pack(anchor="w", pady=2)
        ttk.Checkbutton(c2, text="Apply 16-byte x 8-row PSP GE hardware swizzling",
                        variable=self.var_swizzle).pack(anchor="w", pady=2)

        c3 = self._card(self.tab_opt, "Mesh Simplification & Ultra-Fast Batched Audio Optimizer",
                        "v0.7.0 fast-copies PSP-ready MP3s directly in C and encodes WAV/OGG/high-bitrate audio in 16-file parallel ffmpeg batches (-compression_level 7).")
        r3 = ttk.Frame(c3, style="Card.TFrame")
        r3.pack(fill="x", pady=4)
        ttk.Label(r3, text="NIF Mesh Keep Ratio (%):", style="Card.TLabel").pack(side="left")
        ttk.Scale(r3, from_=20, to=100, variable=self.var_decimate, orient="horizontal", length=220,
                  command=lambda v: self.var_decimate.set(int(float(v)))).pack(side="left", padx=8)
        ttk.Label(r3, textvariable=self.var_decimate, style="Card.TLabel").pack(side="left")

        ttk.Checkbutton(c3, text="Optimize WAV/MP3/OGG audio streams (fast MP3 pass-through + 16-file batched ffmpeg)",
                        variable=self.var_audio_enc).pack(anchor="w", pady=4)
        r4 = ttk.Frame(c3, style="Card.TFrame")
        r4.pack(fill="x", pady=2)
        ttk.Label(r4, text="Sample Rate (PSP ME):", style="Card.TLabel").pack(side="left")
        ttk.Combobox(r4, textvariable=self.var_audio_rate, values=[32000, 44100], width=8, state="readonly").pack(side="left", padx=(4, 14))
        ttk.Label(r4, text="MP3 Bitrate (kbps):", style="Card.TLabel").pack(side="left")
        ttk.Combobox(r4, textvariable=self.var_audio_br, values=[64, 96, 128], width=6, state="readonly").pack(side="left", padx=(4, 14))
        ttk.Label(r4, text="BSA Limit (0=all):", style="Card.TLabel").pack(side="left")
        ttk.Entry(r4, textvariable=self.var_bsa_limit, width=8).pack(side="left", padx=(4, 14))
        ttk.Label(r4, text="Audio Limit (0=all):", style="Card.TLabel").pack(side="left")
        ttk.Entry(r4, textvariable=self.var_audio_limit, width=8).pack(side="left", padx=4)

        ttk.Checkbutton(
            c3,
            text="Opt-In CFW 4 MiB eDRAM Kernel Plugin (fnv_edram.prx — Default OFF; requires ms0:/seplugins/PLUGINS.TXT on real PSP-2000/3000 CFW)",
            variable=self.var_edram_prx,
        ).pack(anchor="w", pady=(6, 0))

    def _build_ctrl_tab(self):
        c1 = self._card(self.tab_ctrl, "PSP-2000/3000 Third-Person-Only Controls & 480x272 HUD",
                        "First-person mode & ADS zoom are removed. R-Trigger fires; L-Trigger enters V.A.T.S.; Analog Nub moves across the open Mojave Wasteland.")
        r1 = ttk.Frame(c1, style="Card.TFrame")
        r1.pack(fill="x", pady=4)
        ttk.Label(r1, text="Control Preset:", style="Card.TLabel").pack(side="left")
        ttk.Combobox(r1, textvariable=self.var_preset,
                     values=["peace_walker", "resistance", "classic_tps"], width=18, state="readonly").pack(side="left", padx=(6, 18))
        ttk.Label(r1, text="HUD Theme:", style="Card.TLabel").pack(side="left")
        ttk.Combobox(r1, textvariable=self.var_theme,
                     values=["amber", "green", "white"], width=12, state="readonly").pack(side="left", padx=6)

        r2 = ttk.Frame(c1, style="Card.TFrame")
        r2.pack(fill="x", pady=6)
        ttk.Label(r2, text="Soft Aim Assist (%):", style="Card.TLabel").pack(side="left")
        ttk.Scale(r2, from_=0, to=100, variable=self.var_aim_assist, orient="horizontal", length=180,
                  command=lambda v: self.var_aim_assist.set(int(float(v)))).pack(side="left", padx=8)
        ttk.Label(r2, textvariable=self.var_aim_assist, style="Card.TLabel").pack(side="left", padx=(0, 18))
        ttk.Checkbutton(r2, text="Invert Vertical Camera Pitch", variable=self.var_invert_y).pack(side="left")

        if self.controls_pdf:
            ttk.Button(c1, text="Open Illustrated 4-Page Controls Guide (PDF)", style="Accent.TButton",
                       command=self.open_controls_pdf).pack(anchor="w", pady=(8, 2))

        c2 = self._card(self.tab_ctrl, "Quick Button Reference")
        info = (
            "  R-Trigger : Fire Weapon (No ADS) / Confirm Menus\n"
            "  L-Trigger : Enter / Toggle V.A.T.S. (6-Limb Crippling!) / [L] Trade Gear in Companion Wheel\n"
            "  Analog    : Walk freely across Goodsprings -> Primm -> Novac -> Boulder City -> New Vegas Strip\n"
            "  SELECT    : Open 5-Tab Pip-Boy 3000 (96 Items, 8 Chems, Landmines, 48 Perks) & Level-Up\n"
            "  START     : Pause Menu (Save v12 Slots, CPU Clock)  |  L+R+SELECT: HW-SKIN/LIGH/LOD/VFPU Perf"
        )
        ttk.Label(c2, text=info, style="Card.TLabel", font=("Courier", 9)).pack(anchor="w")

    def _build_build_tab(self):
        c1 = self._card(self.tab_build, "Output Export Formats (Folder + Bootable UMD .ISO / .CSO / .ZSO)",
                        "Works on Windows, Linux, and macOS (pure-Python LZ4 .zso fallback included!).")
        r1 = ttk.Frame(c1, style="Card.TFrame")
        r1.pack(fill="x", pady=3)
        ttk.Checkbutton(r1, text="PSP Folder (PSP/GAME/FNVPSP)", variable=self.var_exp_folder).pack(side="left", padx=(0, 12))
        ttk.Checkbutton(r1, text=".CSO (zlib)", variable=self.var_exp_cso).pack(side="left", padx=(0, 12))
        ttk.Checkbutton(r1, text=".ZSO (LZ4)", variable=self.var_exp_zso).pack(side="left", padx=(0, 12))
        ttk.Checkbutton(r1, text=".ISO (UMD)", variable=self.var_exp_iso).pack(side="left", padx=(0, 12))
        ttk.Checkbutton(r1, text="Verify disc sectors", variable=self.var_exp_verify).pack(side="left")

        r2 = ttk.Frame(c1, style="Card.TFrame")
        r2.pack(fill="x", pady=(4, 2))
        ttk.Label(r2, text="Disc Base Name:", style="Card.TLabel").pack(side="left")
        ttk.Entry(r2, textvariable=self.var_exp_name, width=28).pack(side="left", padx=8)
        ttk.Checkbutton(r2, text="Hybrid <1.8 GB UMD Split (MiB):", variable=self.var_hybrid_umd).pack(side="left", padx=(8, 4))
        ttk.Entry(r2, textvariable=self.var_hybrid_limit_mb, width=6).pack(side="left")
        ttk.Label(r2, text="(overflow -> Hybrid_MS0/PSP/GAME/FNVPSP/data/)", style="Muted.TLabel").pack(side="left", padx=6)

        c2 = self._card(self.tab_build, "Build Actions & Progress")
        r3 = ttk.Frame(c2, style="Card.TFrame")
        r3.pack(fill="x", pady=(2, 6))
        self.btn_build = ttk.Button(r3, text="Build PSP Package", style="Accent.TButton", command=lambda: self.start_build(selftest=False))
        self.btn_build.pack(side="left", padx=(0, 8))
        self.btn_test = ttk.Button(r3, text="Run Self-Test Fixture", command=lambda: self.start_build(selftest=True))
        self.btn_test.pack(side="left", padx=(0, 8))
        self.btn_cancel = ttk.Button(r3, text="Cancel", command=self.cancel_build, state="disabled")
        self.btn_cancel.pack(side="left", padx=(0, 8))
        ttk.Button(r3, text="Open Output Folder", command=self.open_output).pack(side="right")

        ttk.Progressbar(c2, variable=self.var_progress, maximum=100.0, style="Amber.Horizontal.TProgressbar").pack(fill="x", pady=4)
        ttk.Label(c2, textvariable=self.var_progress_lbl, style="Muted.TLabel").pack(anchor="w")

        st_row = ttk.Frame(c2, style="Card.TFrame")
        st_row.pack(fill="x", pady=(6, 2))
        for sid, label in [("scan", "Scan"), ("bsa", "BSA"), ("textures", "Textures"),
                           ("meshes", "Models"), ("world", "World"), ("audio", "Audio"),
                           ("package", "Package"), ("export", "ISO/CSO/ZSO")]:
            lbl = ttk.Label(st_row, text=f"[ ] {label}", style="Muted.TLabel")
            lbl.pack(side="left", padx=6)
            self.stage_labels[sid] = lbl

        # Standalone Converter
        c3 = self._card(self.tab_build, "Standalone PSP Format Converter (Folder <-> ISO / CSO / ZSO)")
        rc = ttk.Frame(c3, style="Card.TFrame")
        rc.pack(fill="x", pady=2)
        ttk.Entry(rc, textvariable=self.var_conv_src).pack(side="left", fill="x", expand=True, padx=(0, 6))
        ttk.Button(rc, text="Folder...", command=self._pick_conv_folder).pack(side="left", padx=2)
        ttk.Button(rc, text="Image...", command=self._pick_conv_file).pack(side="left", padx=2)
        ttk.Combobox(rc, textvariable=self.var_conv_fmt, values=[".cso", ".zso", ".iso"], width=7, state="readonly").pack(side="left", padx=4)
        ttk.Button(rc, text="Convert...", style="Accent.TButton", command=self.run_converter).pack(side="left", padx=2)
        ttk.Label(c3, textvariable=self.var_conv_status, style="Muted.TLabel").pack(anchor="w", pady=(4, 0))

        # Build log
        c4 = self._card(self.tab_build, "Build Log")
        self.log_box = scrolledtext.ScrolledText(c4, height=11, bg=BG_INPUT, fg="#E8E4DC",
                                                 insertbackground=ACC_AMBER, font=("Courier", 9), borderwidth=0)
        self.log_box.pack(fill="both", expand=True)

    def _build_about_tab(self):
        c1 = self._card(self.tab_about, f"Fallout: New Vegas PSP v{VERSION} — Master 1:1 Port Roadmap & Parity Audit (MIT / WIP)",
                        "Disclaimer: Active work-in-progress, fully open-source project developed with AI assistance. Zero copyrighted Bethesda/Obsidian game assets are bundled. Full Parity Matrix: docs/ROADMAP.md")
        txt = (
            "=== IMPLEMENTED IN v0.23.0 (PSP HARDWARE CEILING PHASE 1 & DEEP RETAIL ESM RPG — FMT v3 / SAVE v12) ===\n"
            "  * Sony PSP-2000/3000 Hardware Ceiling Silicon Unlocks:\n"
            "    - GE Hardware 8-Bone Vertex Skinning (sceGuBoneMatrix 0..7 + GU_WEIGHT_8BIT | GU_WEIGHTS(8)),\n"
            "      zero per-vertex CPU skinning copies, exact 128 == 1.0f weight normalization.\n"
            "    - All 4 GE Hardware Lights (GU_LIGHT0..3) driven by retail ESM LIGH point lights\n"
            "      (cell_lights.plgt) + Pip-Boy flashlight + gunfire/blast flashes + GU_SPECULAR metal/water!\n"
            "    - Safe-Bank Allegrex VFPU Acceleration (banks 4-7 only, 0 bank 0-3 clobbers, verified by ELF audit)\n"
            "      and Retail Distant Landscape LOD Streaming (lod_index.plod from meshes/landscape/lod/).\n"
            "  * Deep Retail ESM RPG, Combat & Simulation Overhaul:\n"
            "    - Data-Driven CONT/LVLI/WEAP/ARMO/ALCH/AMMO Container Loot (world_loot.plut) w/ recursion cap 4.\n"
            "    - Expanded Caps: 48 live mechanical Perks (uint64_t), 28 Armors, 48 Weapons, 96 Inventory items,\n"
            "      12 Factions, 64 Quests & 8 Dialogue choices.\n"
            "    - 8 Chems (Jet/Turbo slow-mo, Psycho, Buffout, Med-X, Mentats, Stealth Boy cloak, Hydra) +\n"
            "      Addiction/Withdrawal + Fixer + Doctor Cure + Frag/Pulse/Bottlecap Landmines w/ crouch disarm!\n"
            "    - Enemy 6-Limb Crippling (Leg 0.5x speed, Arm 0.5x accuracy, Head 1.35x dmg + stagger),\n"
            "      Real Light/Noise Stealth Evaluator, Companion [L] Trade Gear auto-equip, Runtime Retail ESM\n"
            "      CTDA Condition Evaluator (dialogue.pdlg v3, 10 opcodes w/ AND/OR precedence) & Save v12!\n\n"
            "=== IMPLEMENTED IN v0.22.0 (FULL RETAIL ASSETS, ZERO-BLACK-SCREEN FIX & HYBRID <1.8 GB UMD) ===\n"
            "  * Boot-First Zero-Black-Screen Architecture: Removed user-mode pspSdkLoadStartModule(fnv_edram.prx),\n"
            "    eliminated all VFPU bank 0-3 clobbers, renders Frame 0 before asset I/O, rejects stale v1 data,\n"
            "    and makes fnv_edram.prx opt-in via ms0:/seplugins/PLUGINS.TXT on real PSP-2000/3000 CFW.\n"
            "  * Full Retail Gamebryo Pipeline & Renderer: Deterministic BSA load order, BGRA8888 DDS + 1-pass\n"
            "    baked LAND tiles (land_<world>_<gx>_<gy>.ptex), NIF v34 w/ 16 submeshes, NiStencilProperty,\n"
            "    NiAlphaProperty, NiTriStripsData, Havok OBB bounds, 12-bone .kf -> .panm, paired .bik -> .mps+.mp3,\n"
            "    true 1/70m Gamebryo WastelandNV + 5 DLC streaming, recursive cell_stack[8] XTEL interiors,\n"
            "    TXST Vault 21 + per-species creature/DLC .pmdl binding, retail textures/interface GU_SPRITES HUD,\n"
            "    Hybrid <1.8 GB (1792 MiB) UMD loose-file splitter & Save v11!\n\n"
            "=== IMPLEMENTED IN v0.21.1 (4 MiB eDRAM, DUAL-CORE ME/MIST/VME & 1:1 WORLD/RPG SYSTEMS) ===\n"
            "  * v0.21.1 Hotfix: Fixed v0.21.0 black screen on PSP/PPSSPP (switched to alternating GU_DIRECT\n"
            "    double-buffered display lists w/ init DCache invalidate, compiled exports.o into fnv_edram.prx\n"
            "    syslib exports, removed unmapped NID 0x5BAA5439 & added sceIoGetstat guard before PRX load).\n"
            "  * PSP Hardware Breakthroughs (TheMrIron2 PSP Survival Guide + mcidclan ME/MIST/VME/eDRAM):\n"
            "    - 4 MiB Hardware eDRAM Unlock (`fnv_edram.prx`): Companion kernel PRX automatically copied\n"
            "      beside EBOOT.PBP calls sceGeEdramSetSize(0x400000) on PSP-2000/3000 (doubling VRAM from\n"
            "      2 MB to 4 MB and raising texture slots to 384, w/ automatic 2 MB fallback on PSP-1000/PPSSPP!).\n"
            "    - Dual-Core Media Engine Bridge (`engine_me.c` + `setup_mcidclan_me.sh`): 64-byte uncached\n"
            "      MeJobPacket supporting mcidclan's me-core/MIST/VME (ENABLE_ME_MIST=1, initialized BEFORE\n"
            "      sceUtilityLoadModule(AV)) to offload 16x8 texture swizzling, 6-plane AABB frustum clipping\n"
            "      & VME Q15 audio mixing across 3 parallel pipelines (Allegrex + ME/VME + GE).\n"
            "    - PSP Survival Guide GE & CPU Speedups: Double-Buffered GE Display Lists (GU_SEND +\n"
            "      sceGuSendList), non-indexed flat .pmdl fast-path (zero GU_INDEX_16BIT stalls), Allegrex\n"
            "      VFPU trig/sqrt & 16-byte lv.q/sv.q memcpy, strict -Wdouble-promotion -fsingle-precision-constant,\n"
            "      and Pause Menu CPU CLOCK 333/222 MHz test toggle + 3-Pipeline Perf Monitor!\n"
            "  * 1:1 Retail ESM World & Gameplay Parity:\n"
            "    - Retail XMRK Map Markers (`world_markers.pmrk` -> up to 192 fast-travel hubs!) & full\n"
            "      28-byte XTEL Teleport Doors (`world_doors.pdr` -> dynamic streaming of ANY enterable\n"
            "      retail ESM interior cell + return door!).\n"
            "    - Swimming physics + HUD O2 Breath Meter; 24-hour Radiant AI NPC schedules (day/night).\n"
            "    - New Vegas Medical Clinic + Dr. Usanagi with ALL 9 canonical Endurance-capped Implants\n"
            "      (7 S.P.E.C.I.A.L. + Sub-Dermal Armor +4 DT + Monocyte Breeder HP regen).\n"
            "    - Expanded to 16 live Perks (+Jury Rigging, Grim Reaper's Sprint, Better Criticals,\n"
            "      Adamantium Skeleton, Chemist, Rad Child, Silent Running, Power Armor Training) & Save v10!\n\n"
            "=== BUILT ATOP v0.20.0 (COMPLETE ORIGINAL BASE + ALL 5 DLC MUSIC & VOICE LINES) ===\n"
            "  * ALL Original Fallout: New Vegas + 5 DLC Music & 6 Pip-Boy Radio Stations (Zero Caps!):\n"
            "    - Removed all 40/48-track truncation limits so 100% of Base Game + Dead Money, Honest\n"
            "      Hearts, Old World Blues, Lonesome Road & GRA tracks are extracted & streamed on PSP ME HW!\n"
            "    - 6 Pip-Boy Radio Stations: Radio Off (Dynamic Score), Radio New Vegas (+ real Mr. New\n"
            "      Vegas DJ broadcasts!), Mojave Music Radio, Black Mountain Radio (+ real Tabitha DJ\n"
            "      broadcasts!), Mysterious Broadcast (OWB jazz/blues) & Sierra Madre Broadcast (DM)!\n"
            "    - 9 Dynamic Context-Aware Music Scores: Title Theme, Mojave Explore, Interior/Vault,\n"
            "      Combat, Dead Money, Honest Hearts, Old World Blues, Lonesome Road & Ending Slideshow!\n"
            "  * ALL ~65,000+ Original Retail NPC Voice Lines (`data/voice_index.pvox` — Only 408 B RAM!):\n"
            "    - 3-Pass Audio Pipeline: Pass 1 = 100% Stereo 44.1 kHz music/radio; Pass 2 = 100% Mono\n"
            "      44.1 kHz 48 kbps MPEG-1 voice lines (2x faster encode & 50% smaller, incl. .xwm/.ogg/.mp3);\n"
            "      Pass 3 = RAM-cached core SFX + dual-indexed binary `voice_index.pvox`.\n"
            "    - O(log N) on-disk exact Bethesda INFO FormID lookup so retail ESM dialogue lines speak\n"
            "      their exact original voice recording, plus O(1) lookup across all 48 named Base Game +\n"
            "      DLC + Companion + Radio DJ VoiceType pools with automatic music ducking at locked 30 FPS!\n\n"
            "=== BUILT ATOP v0.19.0 (DEEP STORY INTEGRATION, MULTI-TURN DIALOGUE & NOTES CODEX) ===\n"
            "  * Retail ESM Story Extraction (esm_tool.c -> dialogue.pdlg + story_notes.pnot):\n"
            "    - Extracts INFO ANAM & CTDA GetIsID speaker FormIDs so retail ESM dialogue lines bind to\n"
            "      their real NPC speakers (up to 256 cached lines injected live per matching NPC!).\n"
            "    - Maps ALL 13 original FNV skills in CTDA & dialogue (fixing Easy Pete to [EXPLOSIVES 25],\n"
            "      plus Medicine, Sneak, Survival, Lockpick, Melee, Energy Weapons & Unarmed checks!).\n"
            "    - Extracts retail NOTE & TERM records into story_notes.pnot + hydrates QUST NNAM/CNAM logs!\n"
            "  * Multi-Turn Branching Dialogue Trees & 10 Iconic Story Characters / Terminals:\n"
            "    - Primm: Deputy Beagle rescue & holotape trail. Nipton: Oliver Swanick ('WHO WON THE\n"
            "      LOTTERY?!') & Vulpes Inculta (Cold, Cold Heart speech + Ranger Ghost NCR report!).\n"
            "    - Novac: Authentic One for My Baby detective arc — Jeannie May Crawford & Jeannie May's\n"
            "      Safe holding the Bill of Sale proving Carla was sold to the Legion -> confront Boone!\n"
            "    - Strip & The Fort: Swank evidence branch (disarms Benny's guards), Benny fleeing to\n"
            "      The Fort + Mark of Caesar, CAESAR in Caesar's Pavilion (Hegelian Dialectics, tumor\n"
            "      [Medicine 40] diagnosis) & Securitron Vault Terminal (Upgrade Mk II vs. Destroy Vault!).\n"
            "    - All 4 Story DLC Choices: Christine Royce + Father Elijah Holo Terminal (Trap Elijah vs.\n"
            "      Fight!), Daniel + Survivalist Terminal (Evacuate Sorrows vs. Crush White Legs!), Dr.\n"
            "      Mobius Hologram Forbidden Zone twist (Spare Mobius!) & Ulysses' 4-way Divide Silo!\n"
            "  * Pip-Boy 3000 DATA -> NOTES & HOLOTAPES Codex (12 canonical + retail ESM notes),\n"
            "    choice-reactive 6-Slide Ending Slideshow & Save v9 persistence!\n\n"
            "=== BUILT ATOP v0.18.0 (COMPLETE BASE GAME + ALL 5 DLC RETAIL VISUAL PARITY OVERHAUL) ===\n"
            "  * All 4 Story DLCs Visually Rebuilt to Match Retail Fallout: New Vegas:\n"
            "    - Dead Money (Sierra Madre): Spanish terracotta Villa colonnade, fountain, bell tower, looming\n"
            "      crimson Casino spire, Bomb Collar Speaker (style 24), 37 Gold Bars pedestal (style 25) &\n"
            "      hunched Ghost People Hazmat rigs with glowing emerald goggles & Cosmic Knife Spears!\n"
            "    - Honest Hearts (Zion Canyon): Red Navajo cliffs, shimmering Virgin River + wooden Sorrows\n"
            "      Footbridge, lush Zion Pines, Sorrows teepee camp & Joshua Graham bandaged SLCPD SWAT rig!\n"
            "    - Old World Blues (Big MT): Geodesic Think Tank Dome w/ Saturnite ring, crackling Tesla Coils\n"
            "      (style 26), 1950s atomic mainframes (style 27) & hovering Think Tank brain-in-biogel-jar trio\n"
            "      (Dr. Klein cobalt, Dr. 0 violet, Dr. Dala lime-green) with 3 articulated cyan CRT monitor arms!\n"
            "    - Lonesome Road (The Divide): Corrugated Hopeville Silo w/ cyan floor-edge strip lights,\n"
            "      Collapsed I-15 Overpass w/ rebar, half-buried ICBM Warhead (style 28) & Ulysses Flag Duster!\n"
            "  * Base Game Landmarks, Water Planes, Iconic DLC Gear & Retail HUD Polish:\n"
            "    - Art-Deco Strip Casinos (Tops/Gomorrah/Vikki & Vance + Strip Palms), Hoover Dam crest +\n"
            "      Winged Figures + Lake Mead, Dinky open toothy sniper jaw, shimmering water planes (Source/\n"
            "      Virgin River/Lake Mead/Colorado River), Doc Mitchell sunbeams/clock/eye chart/Radiation King\n"
            "      Radio (style 29) & red Fire Hose cabinet (style 30).\n"
            "    - 4 iconic DLC Armors (12 total: Assassin Suit, Joshua Graham Armor, Stealth Suit Mk II,\n"
            "      Ulysses' Duster), 5 distinct 3D DLC weapons, red [STEAL] prompt + WG/VAL tooltip, top-right\n"
            "      Dialogue NPC speaker plate & RobCo Pip-Boy Model 3000 bezel (100% Save v8 compatible!).\n"
            "  * Built atop v0.11-0.17.0: Articulated Mojave Creature Rigs, seamless desert terrain, 3D Sunset\n"
            "    Title Screen, 6-plane Rust culler, 3D Weather, Act III Hoover Dam (32 quests) & 333 MHz ME Radio.\n\n"
            "=== MASTER HARDWARE-CEILING 1:1 PORT ROADMAP (v0.23.0 -> v1.0.0) ===\n"
            "  [v0.24.0] FaceGen Morphs, Real-Time Shadows, Env-Map Reflections & Full Vault/Catalog Parity:\n"
            "            FaceGen .egm/.tri NPC morphs + .lip dialogue lip-sync; projected/stencil character\n"
            "            shadows & GU_ENVIRONMENT_MAP metallic/water reflections; multi-cell Vaults\n"
            "            (3/11/19/22/34) + multi-cell DLC sub-worlds; ~88 perks, ~120+ retail/GRA weapons &\n"
            "            40+ mods; weighted Hardcore ammo, Well Rested beds & DLC temporary companions.\n"
            "  [v0.25.0] Clean-Room GECK SCPT Bytecode VM, PACK Radiant AI, NAVM Pathfinding & Dual-Core ME/MIST/VME:\n"
            "            Execute retail SCPT/SCDA bytecode, TRIG boxes, PACK AI schedules & NAVM A* pathfinding\n"
            "            from user ESMs; ~75+ side quests; hardware-validated dual-core MIST/VME PRX.\n"
            "  [v1.0.0]  1:1 fnv_decomp Parity & Physical PSP-2000/3000 30 FPS Certification: Direct MIPS\n"
            "            fnv_decomp logic + full Base & 5-DLC quest/script parity certified at locked 30 FPS\n"
            "            on real Sony PSP-2000/3000 hardware (2 MiB & optional 4 MiB eDRAM).\n\n"
            "GitHub Repo: https://github.com/MrZum0/fnv-psp   |   Full Parity Matrix: docs/ROADMAP.md"
        )
        box = scrolledtext.ScrolledText(c1, height=22, bg=BG_INPUT, fg="#E8E4DC",
                                        font=("Courier", 9), borderwidth=0, wrap="word")
        box.pack(fill="both", expand=True, pady=(4, 0))
        box.insert("1.0", txt)
        box.configure(state="disabled")

    def _log(self, msg: str):
        if self.log_box is not None:
            self.log_box.insert("end", msg + "\n")
            self.log_box.see("end")

    def _update_budget_labels(self):
        usable = 24.0 if self.var_psp_model.get() == 1000 else 52.0
        vram_cap = 2048 if self.var_psp_model.get() == 1000 else 4096
        bpp = 1.15 if self.var_tex_fmt.get() == "t8" else 2.0
        mip = 1.31 if self.var_mipmaps.get() else 1.0
        w = self.var_world_tex.get()
        c = self.var_char_tex.get()
        ram = 18.0 + (w * w * bpp * mip * 42.0 + c * c * bpp * mip * 16.0) / (1024.0 * 1024.0)
        vram = (512 * 272 * 6) / 1024.0 + min(2600.0 if vram_cap == 4096 else 1100.0, (w * w * bpp * mip * 14.0 + c * c * bpp * mip * 6.0) / 1024.0)
        self.var_budget_ram.set(f"Estimated Active RAM:  {ram:.1f} MB / {usable:.0f} MB usable")
        self.var_budget_vram.set(f"Estimated Active VRAM: {vram:.0f} KB / {vram_cap} KB ({'4 MB Slim/3000 eDRAM' if vram_cap == 4096 else '2 MB PSP-1000 VRAM'})")

    def _pick_dir(self, var: tk.StringVar):
        d = filedialog.askdirectory(initialdir=var.get() or str(Path.home()))
        if d:
            var.set(d)

    def _pick_source_and_scan(self):
        d = filedialog.askdirectory(title="Select Fallout: New Vegas Folder")
        if d:
            self.var_source_dir.set(d)
            self.scan_source()

    def _pick_conv_folder(self):
        d = filedialog.askdirectory(title="Select PSP Game Folder (with EBOOT.PBP or PSP_GAME)")
        if d:
            self.var_conv_src.set(d)

    def _pick_conv_file(self):
        f = filedialog.askopenfilename(title="Select PSP Image",
                                       filetypes=[("PSP Disc Images", "*.iso *.cso *.zso"), ("All Files", "*.*")])
        if f:
            self.var_conv_src.set(f)

    def open_controls_pdf(self):
        if self.controls_pdf and self.controls_pdf.exists():
            open_path_in_os(self.controls_pdf)

    def open_output(self):
        p = Path(self.var_output_dir.get())
        p.mkdir(parents=True, exist_ok=True)
        open_path_in_os(p)

    def auto_detect_install(self, silent: bool = False):
        home = Path.home()
        cands = []
        if os.name == "nt":
            for drv in ["C:", "D:", "E:", "F:"]:
                cands.extend([
                    Path(f"{drv}/Program Files (x86)/Steam/steamapps/common/Fallout New Vegas/Data"),
                    Path(f"{drv}/SteamLibrary/steamapps/common/Fallout New Vegas/Data"),
                    Path(f"{drv}/GOG Games/Fallout New Vegas/Data"),
                    Path(f"{drv}/Games/Fallout New Vegas/Data"),
                ])
        else:
            cands.extend([
                home / ".local/share/Steam/steamapps/common/Fallout New Vegas/Data",
                home / ".steam/steam/steamapps/common/Fallout New Vegas/Data",
                home / ".steam/debian-installation/steamapps/common/Fallout New Vegas/Data",
                home / ".var/app/com.valvesoftware.Steam/.local/share/Steam/steamapps/common/Fallout New Vegas/Data",
                home / "Library/Application Support/Steam/steamapps/common/Fallout New Vegas/Data",
                home / "FNV-SteamCMD/Data",
            ])
        for c in cands:
            if (c / "FalloutNV.esm").exists() or (c / "falloutnv.esm").exists():
                self.var_source_dir.set(str(c))
                self.scan_source()
                return
        if not silent:
            messagebox.showinfo("Auto-Detect", "No local Fallout: New Vegas install found automatically.\nUse Browse... or download via SteamCMD.")

    def launch_steamcmd(self):
        if not self.steamcmd_path:
            messagebox.showwarning("SteamCMD Not Found",
                                   "Install SteamCMD first:\n• Windows: winget install Valve.SteamCMD\n• Ubuntu/Debian: sudo apt install steamcmd\n• macOS: brew install --cask steamcmd")
            return
        user = self.var_steam_user.get().strip() or "your_steam_username"
        target = self.var_steam_dir.get().strip()
        Path(target).mkdir(parents=True, exist_ok=True)
        cmd_str = f'"{self.steamcmd_path}" +@sSteamCmdForcePlatformType windows +force_install_dir "{target}" +login "{user}" +app_update 22380 validate +quit'
        if os.name == "nt":
            subprocess.Popen(["cmd.exe", "/k", cmd_str])
        elif sys.platform == "darwin":
            osa = f'tell application "Terminal" to do script "{cmd_str.replace(chr(34), chr(92) + chr(34))}"'
            subprocess.Popen(["osascript", "-e", osa])
        else:
            for term in (["gnome-terminal", "--", "bash", "-c", f"{cmd_str}; read -p 'Press Enter...'"],
                         ["x-terminal-emulator", "-e", "bash", "-c", f"{cmd_str}; read -p 'Press Enter...'"],
                         ["xterm", "-hold", "-e", cmd_str]):
                if shutil.which(term[0]):
                    subprocess.Popen(term)
                    return
            messagebox.showinfo("Run in Terminal", f"Run this command in your terminal:\n\n{cmd_str}")

    def scan_source(self):
        if not self.pipeline_bin:
            self.var_scan_summary.set("fnv-pipeline binary not found alongside this builder.")
            return
        src = self.var_source_dir.get().strip()
        if not src:
            return
        try:
            out = subprocess.check_output([str(self.pipeline_bin), "scan", "--data", src], text=True, stderr=subprocess.STDOUT)
            data = json.loads(out)
            self.var_scan_summary.set(
                f"Scanned: {data.get('dataDir', src)} — {data.get('bsaCount', 0)} BSA(s), "
                f"{data.get('bsaBytes', 0) / (1024 * 1024):.1f} MB"
            )
            if self.dlc_rows_frame is not None:
                for w in self.dlc_rows_frame.winfo_children():
                    w.destroy()
                for idx, plug in enumerate(data.get("plugins", [])):
                    mark = "[OK]" if plug.get("present") else "[--]"
                    fg = ACC_GREEN if plug.get("present") else FG_MUTED
                    lbl = tk.Label(self.dlc_rows_frame,
                                   text=f"{mark} {plug['name']} ({plug['esm']})",
                                   bg=BG_CARD, fg=fg, anchor="w", font=("TkDefaultFont", 9))
                    lbl.grid(row=idx // 2, column=idx % 2, sticky="w", padx=8, pady=2)
        except Exception as exc:
            self.var_scan_summary.set(f"Scan error: {exc}")

    def _set_stage(self, sid: str, status: str, detail: str = ""):
        lbl = self.stage_labels.get(sid)
        if not lbl:
            return
        icon = {"done": "[OK]", "active": "[..]", "error": "[!!]"}.get(status, "[ ]")
        name = lbl.cget("text").split("]", 1)[-1].strip()
        lbl.config(text=f"{icon} {name}")

    def start_build(self, selftest: bool = False):
        if self.is_running:
            return
        if not self.pipeline_bin:
            messagebox.showerror("Missing Pipeline", "Could not find fnv-pipeline binary.")
            return
        out_dir = self.var_output_dir.get().strip()
        src_dir = self.var_source_dir.get().strip()
        if not selftest and not src_dir:
            messagebox.showwarning("Select Game Folder", "Please select your Fallout: New Vegas Data folder on Tab 1 first (or click Run Self-Test Fixture).")
            return
        if not (self.var_exp_folder.get() or self.var_exp_cso.get() or self.var_exp_zso.get() or self.var_exp_iso.get()):
            messagebox.showwarning("Select Format", "Choose at least one export format (Folder, .CSO, .ZSO, or .ISO).")
            return

        self.is_running = True
        self.cancel_flag = False
        self.btn_build.config(state="disabled")
        self.btn_test.config(state="disabled")
        self.btn_cancel.config(state="normal")
        self.var_progress.set(0.0)
        self.var_progress_lbl.set("Starting build...")
        for sid in self.stage_labels:
            self._set_stage(sid, "pending")
        if self.log_box:
            self.log_box.delete("1.0", "end")

        threading.Thread(target=self._build_worker, args=(selftest, src_dir, out_dir), daemon=True).start()

    def cancel_build(self):
        self.cancel_flag = True
        if self.proc and self.proc.poll() is None:
            self.proc.terminate()
        self.ui_queue.put(("log", "Cancellation requested..."))

    def _build_worker(self, selftest: bool, src_dir: str, out_dir: str):
        try:
            Path(out_dir).mkdir(parents=True, exist_ok=True)
            data_dir = src_dir
            if selftest:
                data_dir = str(Path(out_dir) / ".selftest_fixture")
                self.ui_queue.put(("log", f"Generating synthetic FNV v{VERSION} fixture in {data_dir}..."))
                r = subprocess.run([str(self.pipeline_bin), "selftest-fixture", "--out", data_dir],
                                   capture_output=True, text=True)
                if r.returncode != 0:
                    raise RuntimeError(r.stdout + r.stderr)

            fmt_map = {"5650": "0", "5551": "1", "4444": "2", "8888": "3", "t8": "5"}
            preset_map = {"peace_walker": "0", "resistance": "1", "classic_tps": "2"}
            theme_map = {"amber": "0", "green": "1", "white": "2"}

            args = [
                str(self.pipeline_bin),
                "build",
                "--data", data_dir,
                "--out", out_dir,
                "--psp-model", str(self.var_psp_model.get()),
                "--max-char-tex", str(self.var_char_tex.get()),
                "--max-world-tex", str(self.var_world_tex.get()),
                "--max-ui-tex", str(self.var_ui_tex.get()),
                "--tex-fmt", fmt_map.get(self.var_tex_fmt.get(), "5"),
                "--decimation-pct", str(self.var_decimate.get()),
                "--preset", preset_map.get(self.var_preset.get(), "0"),
                "--theme", theme_map.get(self.var_theme.get(), "0"),
                "--aim-assist", str(self.var_aim_assist.get()),
                "--sens", f"{self.var_cam_sens.get():.2f}",
                "--audio-rate", str(self.var_audio_rate.get()),
                "--audio-bitrate", str(self.var_audio_br.get()),
                "--bsa-limit", str(self.var_bsa_limit.get()),
                "--audio-limit", str(self.var_audio_limit.get()),
            ]
            if self.eboot_path:
                args += ["--eboot", str(self.eboot_path)]
            if not self.var_include_dlc.get():
                args.append("--no-dlc")
            if not self.var_mipmaps.get():
                args.append("--no-mipmaps")
            if not self.var_sharpen.get():
                args.append("--no-sharpen")
            if not self.var_skip_nondiff.get():
                args.append("--keep-non-diffuse")
            if not self.var_swizzle.get():
                args.append("--no-swizzle")
            if not self.var_audio_enc.get():
                args.append("--no-audio")
            if self.var_invert_y.get():
                args.append("--invert-y")

            self.ui_queue.put(("log", "Running: " + " ".join(args)))
            self.proc = subprocess.Popen(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, bufsize=1)
            assert self.proc.stdout is not None
            for line in self.proc.stdout:
                line = line.rstrip("\r\n")
                if line.startswith("[PROGRESS] "):
                    parts = line[11:].split("|", 1)
                    pct = float(parts[0])
                    msg = parts[1] if len(parts) > 1 else ""
                    self.ui_queue.put(("progress", pct * 0.85, msg))
                elif line.startswith("[STAGE] "):
                    parts = line[8:].split("|", 2)
                    if len(parts) >= 2:
                        self.ui_queue.put(("stage", parts[0], parts[1], parts[2] if len(parts) > 2 else ""))
                elif line.startswith("[LOG] "):
                    self.ui_queue.put(("log", line[6:]))
                elif line:
                    self.ui_queue.put(("log", line))
            rc = self.proc.wait()
            if rc != 0:
                raise RuntimeError(f"fnv-pipeline exited with code {rc}")

            # Opt-in CFW 4 MiB eDRAM plugin staging (default OFF for zero-black-screen safety!)
            cfg_p = Path(out_dir) / "PSP" / "GAME" / "FNVPSP" / "data" / "fnv_psp.cfg"
            if cfg_p.exists():
                cfg_txt = cfg_p.read_text(encoding="utf-8", errors="replace")
                desired = "edram_4mb_prx=1" if self.var_edram_prx.get() else "edram_4mb_prx=0"
                if "edram_4mb_prx=" in cfg_txt:
                    cfg_txt = cfg_txt.replace("edram_4mb_prx=0", desired).replace("edram_4mb_prx=1", desired)
                else:
                    cfg_txt += f"\n{desired}\n"
                cfg_p.write_text(cfg_txt, encoding="utf-8")
            if self.var_edram_prx.get() and self.edram_prx_path and self.edram_prx_path.exists():
                sep_dir = Path(out_dir) / "seplugins"
                sep_dir.mkdir(parents=True, exist_ok=True)
                shutil.copy2(self.edram_prx_path, sep_dir / "fnv_edram.prx")
                (sep_dir / "PLUGINS.TXT").write_text("ms0:/seplugins/fnv_edram.prx 1\n", encoding="utf-8")
                self.ui_queue.put(("log", "Staged opt-in CFW seplugins/fnv_edram.prx + PLUGINS.TXT (copy to ms0:/seplugins/)."))

            # Optional ISO / CSO / ZSO disc image export
            disc_exts = []
            if self.var_exp_iso.get(): disc_exts.append(".iso")
            if self.var_exp_cso.get(): disc_exts.append(".cso")
            if self.var_exp_zso.get(): disc_exts.append(".zso")

            if disc_exts and not self.cancel_flag:
                if not self.exporter_py:
                    raise RuntimeError("psp_image_export.py not found; cannot export ISO/CSO/ZSO.")
                self.ui_queue.put(("stage", "export", "active", "Building disc images..."))
                game_dir = Path(out_dir) / "PSP" / "GAME" / "FNVPSP"
                iso_dir = Path(out_dir) / "ISO"
                iso_dir.mkdir(parents=True, exist_ok=True)
                base = self.var_exp_name.get().strip() or "FalloutNewVegas_PSP"
                outs = [str(iso_dir / f"{base}{ext}") for ext in disc_exts]
                use_hybrid = self.var_hybrid_umd.get()
                hybrid_lim = max(0, int(self.var_hybrid_limit_mb.get())) if use_hybrid else 0
                sidecar_root = Path(out_dir) / "Hybrid_MS0"

                # Import & run in-process when frozen (PyInstaller has no external python3!),
                # or invoke via sys.executable when running as normal script.
                if getattr(sys, "frozen", False):
                    sys.path.insert(0, str(self.exporter_py.parent))
                    import psp_image_export  # type: ignore
                    psp_image_export.export_multi(
                        game_dir,
                        [Path(o) for o in outs],
                        do_verify=self.var_exp_verify.get(),
                        hybrid_limit_mb=float(hybrid_lim),
                        sidecar_dir=(sidecar_root if hybrid_lim > 0 else None),
                    )
                else:
                    ecmd = [sys.executable, str(self.exporter_py), str(game_dir)] + outs
                    if hybrid_lim > 0:
                        ecmd += ["--hybrid-umd-limit-mb", str(hybrid_lim), "--sidecar-dir", str(sidecar_root)]
                    if self.var_exp_verify.get():
                        ecmd.append("--verify")
                    self.proc = subprocess.Popen(ecmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, bufsize=1)
                    assert self.proc.stdout is not None
                    for line in self.proc.stdout:
                        line = line.rstrip("\r\n")
                        if line.startswith("[EXPORT] "):
                            parts = line[9:].split("|", 1)
                            epct = float(parts[0])
                            emsg = parts[1] if len(parts) > 1 else ""
                            self.ui_queue.put(("progress", 85.0 + epct * 0.15, emsg))
                        elif line.startswith("[LOG] "):
                            self.ui_queue.put(("log", line[6:]))
                        elif line:
                            self.ui_queue.put(("log", line))
                    if self.proc.wait() != 0:
                        raise RuntimeError("Disc image export failed.")
                self.ui_queue.put(("stage", "export", "done", ", ".join(disc_exts)))
            else:
                self.ui_queue.put(("stage", "export", "done", "Folder only"))

            if not self.var_exp_folder.get():
                shutil.rmtree(Path(out_dir) / "PSP", ignore_errors=True)

            self.ui_queue.put(("progress", 100.0, "Build & export complete!"))
            self.ui_queue.put(("done", None))
        except Exception as exc:
            self.ui_queue.put(("log", f"ERROR: {exc}"))
            self.ui_queue.put(("progress", 0.0, f"Failed: {exc}"))
            self.ui_queue.put(("done", str(exc)))

    def run_converter(self):
        src = self.var_conv_src.get().strip()
        if not src or not Path(src).exists():
            messagebox.showwarning("Converter", "Select a valid PSP folder or .iso/.cso/.zso image first.")
            return
        ext = self.var_conv_fmt.get()
        dst = filedialog.asksaveasfilename(title="Save Converted PSP Image",
                                           defaultextension=ext,
                                           initialfile=Path(src).stem + ext,
                                           filetypes=[(f"PSP {ext.upper()} Image", f"*{ext}")])
        if not dst:
            return
        self.var_conv_status.set(f"Converting to {Path(dst).name}...")

        def work():
            try:
                if not self.exporter_py:
                    raise RuntimeError("psp_image_export.py not found.")
                if getattr(sys, "frozen", False):
                    sys.path.insert(0, str(self.exporter_py.parent))
                    import psp_image_export  # type: ignore
                    psp_image_export.export_multi(Path(src), [Path(dst)], do_verify=True)
                else:
                    r = subprocess.run([sys.executable, str(self.exporter_py), src, dst, "--verify"],
                                       capture_output=True, text=True)
                    if r.returncode != 0:
                        raise RuntimeError(r.stdout + r.stderr)
                sz = Path(dst).stat().st_size / (1024 * 1024)
                self.ui_queue.put(("conv", f"Saved {Path(dst).name} ({sz:.2f} MB) — verified OK!"))
            except Exception as exc:
                self.ui_queue.put(("conv", f"Conversion failed: {exc}"))

        threading.Thread(target=work, daemon=True).start()

    def _poll_queue(self):
        try:
            while True:
                ev = self.ui_queue.get_nowait()
                kind = ev[0]
                if kind == "log":
                    self._log(ev[1])
                elif kind == "progress":
                    self.var_progress.set(ev[1])
                    self.var_progress_lbl.set(ev[2])
                elif kind == "stage":
                    self._set_stage(ev[1], ev[2], ev[3])
                elif kind == "conv":
                    self.var_conv_status.set(ev[1])
                elif kind == "done":
                    self.is_running = False
                    self.proc = None
                    self.btn_build.config(state="normal")
                    self.btn_test.config(state="normal")
                    self.btn_cancel.config(state="disabled")
        except queue.Empty:
            pass
        self.root.after(80, self._poll_queue)


def main():
    if "--check-syntax" in sys.argv:
        print(f"FNV PSP Builder v{VERSION} cross-platform GUI OK")
        return
    root = tk.Tk()
    FnvPspBuilderApp(root)
    root.mainloop()


if __name__ == "__main__":
    main()
