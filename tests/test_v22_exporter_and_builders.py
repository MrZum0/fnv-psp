#!/usr/bin/env python3
"""
Task 8 Verification: Hybrid <1.8 GB Loose-File UMD Exporter + Cross-Platform v0.22.0 Builders & CI Contracts.
"""

from __future__ import annotations

import os
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
EXPORTER = ROOT / "scripts" / "psp_image_export.py"


def make_synthetic_pbp(path: Path, exe_size: int = 260_000) -> None:
    """Create a valid minimal PSP EBOOT.PBP (PARAM.SFO + ELF DATA.PSP) for exporter tests."""
    # Build minimal PARAM.SFO with TITLE=Fallout: New Vegas PSP
    key_b = b"TITLE\0"
    val_b = b"Fallout: New Vegas PSP\0".ljust(128, b"\0")
    key_pad = key_b + b"\0" * (-len(key_b) % 4)
    start = 20 + 16
    sfo = (
        struct.pack("<4sIIII", b"\0PSF", 0x101, start, start + len(key_pad), 1)
        + struct.pack("<HHIII", 0, 0x204, 23, 128, 0)
        + key_pad
        + val_b
    )
    exe = b"\x7fELF" + b"\x00" * max(0, exe_size - 4)
    # 8 section offsets: PARAM.SFO, ICON0..SND0 (empty), DATA.PSP, DATA.PSAR (empty)
    hdr_sz = 40
    off_sfo = hdr_sz
    off_exe = off_sfo + len(sfo)
    off_end = off_exe + len(exe)
    offs = [off_sfo, off_exe, off_exe, off_exe, off_exe, off_exe, off_exe, off_end]
    pbp = struct.pack("<4sI8I", b"\0PBP", 0x00010000, *offs) + sfo + exe
    path.write_bytes(pbp)


def test_hybrid_loose_file_exporter() -> None:
    with tempfile.TemporaryDirectory(prefix="fnv22_hybrid_") as td:
        tmp = Path(td)
        game = tmp / "FNVPSP"
        data = game / "data"
        (data / "meshes").mkdir(parents=True)
        (data / "voices").mkdir(parents=True)
        (data / "music").mkdir(parents=True)
        (data / "video").mkdir(parents=True)

        make_synthetic_pbp(game / "EBOOT.PBP", exe_size=260_000)
        (data / "world_index.pidx").write_bytes(b"PIDX" + b"\x02\x00\x00\x00" + b"\x00" * 4096)
        (data / "meshes" / "saloon.pmdl").write_bytes(b"PMDL" + b"\x00" * 16_384)
        # Heavy loose audio/video (> 1 MiB combined) that MUST be offloaded to sidecar!
        (data / "voices" / "doc_001.mp3").write_bytes(b"\xFF\xFB\x90\x00" + b"\x11" * 900_000)
        (data / "music" / "rnv_001.mp3").write_bytes(b"\xFF\xFB\x90\x00" + b"\x22" * 700_000)
        (data / "video" / "fnvintro.mps").write_bytes(b"MPS0" + b"\x33" * 200_000)

        out_dir = tmp / "out"
        sidecar = tmp / "sidecar"
        out_dir.mkdir()
        iso_out = out_dir / "FNV.iso"
        cso_out = out_dir / "FNV.cso"
        zso_out = out_dir / "FNV.zso"

        cmd = [
            sys.executable, str(EXPORTER),
            str(game), str(iso_out), str(cso_out), str(zso_out),
            "--hybrid-umd-limit-mb", "1",
            "--sidecar-dir", str(sidecar),
            "--verify",
        ]
        res = subprocess.run(cmd, capture_output=True, text=True)
        assert res.returncode == 0, f"Hybrid export failed ({res.returncode}):\n{res.stdout}\n{res.stderr}"

        # Core UMD images must fit cleanly under 1.2 MB and exist
        assert iso_out.exists() and iso_out.stat().st_size <= 1_048_576, f"ISO too large: {iso_out.stat().st_size}"
        assert cso_out.exists() and cso_out.stat().st_size < 1_200_000
        assert zso_out.exists() and zso_out.stat().st_size < 1_200_000

        # Voices, music & video must be offloaded into <sidecar>/PSP/GAME/FNVPSP/data/
        sc_data = sidecar / "PSP" / "GAME" / "FNVPSP" / "data"
        assert (sc_data / "voices" / "doc_001.mp3").exists(), "voices/ not copied to Hybrid sidecar!"
        assert (sc_data / "voices" / "doc_001.mp3").stat().st_size == 900_004
        assert (sc_data / "music" / "rnv_001.mp3").exists(), "music/ not copied to Hybrid sidecar!"
        assert (sc_data / "music" / "rnv_001.mp3").stat().st_size == 700_004
        assert (sc_data / "video" / "fnvintro.mps").exists(), "video/ not copied to Hybrid sidecar!"

        # Oversized un-splittable core (e.g. giant core mesh > 1 MiB) MUST fail loudly (non-zero exit!)
        (data / "meshes" / "unsplittable_giant.pmdl").write_bytes(b"PMDL" + os.urandom(1_300_000))
        fail_iso = out_dir / "FNV_fail.iso"
        cmd_fail = [
            sys.executable, str(EXPORTER),
            str(game), str(fail_iso),
            "--hybrid-umd-limit-mb", "1",
            "--sidecar-dir", str(tmp / "sidecar_fail"),
        ]
        res_fail = subprocess.run(cmd_fail, capture_output=True, text=True)
        assert res_fail.returncode != 0, "Oversized un-splittable core MUST fail loudly!"


def test_builders_docs_and_ci_contracts() -> None:
    readme = (ROOT / "README.md").read_text(encoding="utf-8")
    # Preserve user's personal note verbatim!
    assert "Thanks to everyone who's been taking a look at this project" in readme
    assert "I don't think this project will be completed before March/April, at the earliest." in readme
    assert "v0.23.2" in readme
    for ver in ("v0.23.0", "v0.24.0", "v0.25.0", "v1.0.0"):
        assert ver in readme, f"README.md missing hardware-ceiling roadmap entry {ver}"

    roadmap = (ROOT / "docs" / "ROADMAP.md").read_text(encoding="utf-8")
    for ver in ("v0.23.0", "v0.24.0", "v0.25.0", "v1.0.0"):
        assert ver in roadmap, f"docs/ROADMAP.md missing hardware-ceiling roadmap entry {ver}"

    # SwiftUI macOS builder contracts
    swift_src = "\n".join(
        p.read_text(encoding="utf-8") for p in sorted((ROOT / "macos_app" / "Sources").glob("*.swift"))
    )
    assert "v0.23.2" in swift_src, "macOS SwiftUI app must display v0.23.2"
    assert "Next (v0.22.0)" not in swift_src, "macOS SwiftUI app has stale Next (v0.22.0) roadmap row!"
    for ver in ("v0.23.0", "v0.24.0", "v0.25.0", "v1.0.0"):
        assert ver in swift_src, f"ContentView.swift missing synced roadmap entry {ver}"
    assert "enableEdramPrx: Bool = false" in swift_src, "edram_4mb_prx must default OFF in macOS app"
    assert "PLUGINS.TXT" in swift_src, "macOS app must document ms0:/seplugins/PLUGINS.TXT"
    assert "--hybrid-umd-limit-mb" in swift_src, "macOS app must wire Hybrid UMD limit flag"

    # Cross-platform Tkinter builder contracts (Windows + Linux)
    tk_src = (ROOT / "desktop_builder" / "fnv_psp_builder.py").read_text(encoding="utf-8")
    assert 'VERSION = "0.23.2"' in tk_src
    assert "[v0.22.0] Retail FaceGen" not in tk_src, "Tkinter app has stale [v0.22.0] Retail FaceGen roadmap row!"
    for ver in ("v0.23.0", "v0.24.0", "v0.25.0", "v1.0.0"):
        assert ver in tk_src, f"fnv_psp_builder.py missing synced roadmap entry {ver}"
    assert "var_edram_prx = tk.BooleanVar(value=False)" in tk_src, "edram_4mb_prx must default OFF in Tkinter app"
    assert "PLUGINS.TXT" in tk_src, "Tkinter app must document ms0:/seplugins/PLUGINS.TXT"
    assert "--hybrid-umd-limit-mb" in tk_src, "Tkinter app must wire Hybrid UMD limit flag"

    # Build scripts & PDF version bump
    for rel in [
        "scripts/build_app.sh",
        "scripts/build_linux.sh",
        "scripts/build_windows.ps1",
        "scripts/export_release.sh",
        "scripts/make_controls_guide_pdf.py",
    ]:
        txt = (ROOT / rel).read_text(encoding="utf-8")
        assert "0.23.2" in txt, f"{rel} still missing 0.23.2 version bump"

    pdf_bytes = (ROOT / "docs" / "FNV_PSP_Controls_Guide.pdf").read_bytes()
    assert b"v0.23.2" in pdf_bytes, "docs/FNV_PSP_Controls_Guide.pdf must be regenerated for v0.23.2"

    # CI workflow wires all v0.22.0 & v0.23.0 C, Rust & Python test suites
    ci = (ROOT / ".github" / "workflows" / "build-cross-platform.yml").read_text(encoding="utf-8")
    for test_name in [
        "test_v22_formats.c",
        "test_v22_boot_vfs.c",
        "test_v22_esm_tex.c",
        "test_v22_nif_pipeline.c",
        "test_v22_world_save.c",
        "test_v22_gfx_retail.c",
        "test_v22_ui_sprites.c",
        "test_v23_formats.c",
        "test_v23_pipeline_esm.c",
        "test_v23_hw_gfx.c",
        "test_v23_loot_chems_mines.c",
        "test_v23_combat_comp_ctda.c",
        "test_v23_boot_perf.c",
        "test_v22_exporter_and_builders.py",
        "test_engine_and_pipeline.c",
    ]:
        assert test_name in ci, f"CI workflow missing {test_name}"


if __name__ == "__main__":
    test_hybrid_loose_file_exporter()
    test_builders_docs_and_ci_contracts()
    print("ALL V22 EXPORTER & BUILDER CONTRACT TESTS PASSED")
