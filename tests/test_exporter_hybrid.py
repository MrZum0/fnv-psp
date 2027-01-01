#!/usr/bin/env python3
"""TDD Verification for Hybrid <1.8GB UMD ISO/CSO/ZSO Exporter (`scripts/psp_image_export.py`)."""
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
EXPORTER = ROOT / "scripts" / "psp_image_export.py"
EBOOT_CANDIDATES = [
    ROOT / "psp_engine" / "EBOOT.PBP",
    ROOT / "dist" / "EBOOT.PBP",
]
EDRAM_CANDIDATES = [
    ROOT / "psp_engine" / "fnv_edram.prx",
    ROOT / "dist" / "fnv_edram.prx",
]


def make_synthetic_pbp(dest: Path) -> None:
    """Create a minimal valid PBP (PARAM.SFO + ELF stub) when PSPSDK isn't installed (e.g. Linux CI branch push)."""
    # Minimal PARAM.SFO with TITLE="FNV PSP v2 Test"
    k = b"TITLE\x00\x00\x00"
    v = b"FNV PSP v2 Test\x00"
    sfo = (
        struct.pack("<4sIIII", b"\x00PSF", 0x101, 20 + 16, 20 + 16 + len(k), 1)
        + struct.pack("<HHIII", 0, 0x204, len(v), len(v), 0)
        + k
        + v
    )
    elf = b"\x7fELF" + b"\x00" * (260 * 1024)
    hdr_sz = 40
    o0 = hdr_sz
    o1 = o0 + len(sfo)
    offs = [o0, o1, o1, o1, o1, o1, o1, o1 + len(elf)]
    dest.write_bytes(struct.pack("<4sI8I", b"\x00PBP", 0x10000, *offs) + sfo + elf)


def run_cmd(cmd):
    res = subprocess.run(cmd, capture_output=True, text=True)
    if res.returncode != 0:
        raise AssertionError(f"Command failed ({res.returncode}): {cmd}\nSTDOUT:\n{res.stdout}\nSTDERR:\n{res.stderr}")
    return res.stdout


def main():
    eboot = next((p for p in EBOOT_CANDIDATES if p.is_file()), None)
    edram = next((p for p in EDRAM_CANDIDATES if p.is_file()), None)
    with tempfile.TemporaryDirectory(prefix="fnv2_hybrid_test_") as td:
        tmp = Path(td)
        if eboot is None:
            eboot = tmp / "SYNTH_EBOOT.PBP"
            make_synthetic_pbp(eboot)
        # 1. Stage a realistic v2 folder with core world_core.ppak + large voice/DLC packs
        game_dir = tmp / "FNVPSP"
        packs_dir = game_dir / "data" / "packs"
        packs_dir.mkdir(parents=True)
        shutil.copy(eboot, game_dir / "EBOOT.PBP")
        if edram is not None:
            shutil.copy(edram, game_dir / "fnv_edram.prx")
        (game_dir / "fnv_psp.cfg").write_text("edram_4mb_prx=0\n")
        # Small core pack (~64 KB)
        (packs_dir / "world_core.ppak").write_bytes(b"PPAK" + b"\x00" * (64 * 1024 - 4))
        # Simulated large voice + DLC packs (~1.6 MB total) so a 1 MB limit forces Hybrid split!
        (packs_dir / "voices_base.pvpk").write_bytes(b"PVPK" + os.urandom(900 * 1024))
        (packs_dir / "dlc_deadmoney.ppak").write_bytes(b"PPAK" + os.urandom(700 * 1024))

        # 2. Test full round-trip Folder -> ISO + CSO + ZSO with --verify (no split)
        iso_full = tmp / "full.iso"
        cso_full = tmp / "full.cso"
        zso_full = tmp / "full.zso"
        run_cmd([sys.executable, str(EXPORTER), str(game_dir),
                 str(iso_full), str(cso_full), str(zso_full), "--verify"])
        assert iso_full.is_file() and cso_full.is_file() and zso_full.is_file()

        # 3. Test Hybrid UMD split (--hybrid-umd-limit-mb 1) -> core ISO <= 1.2 MB + sidecar ms0 packs!
        hybrid_iso = tmp / "hybrid_core.iso"
        hybrid_cso = tmp / "hybrid_core.cso"
        sidecar_dir = tmp / "ms0_sidecar"
        out = run_cmd([
            sys.executable, str(EXPORTER), str(game_dir),
            str(hybrid_iso), str(hybrid_cso),
            "--hybrid-umd-limit-mb", "1",
            "--sidecar-dir", str(sidecar_dir),
            "--verify",
        ])
        assert hybrid_iso.is_file() and hybrid_cso.is_file()
        assert hybrid_iso.stat().st_size < 1200 * 1024, f"Hybrid core ISO too large: {hybrid_iso.stat().st_size}"
        sidecar_packs = sidecar_dir / "PSP" / "GAME" / "FNVPSP" / "packs"
        assert (sidecar_packs / "voices_base.pvpk").is_file(), "voices_base.pvpk missing from ms0 sidecar"
        assert (sidecar_packs / "dlc_deadmoney.ppak").is_file(), "dlc_deadmoney.ppak missing from ms0 sidecar"
        assert "HYBRID" in out.upper() or "SIDECAR" in out.upper()

        # 4. Critical #10: If core world_core.ppak alone exceeds limit, exporter MUST fail loudly (never silently emit >1.8GB ISO!)
        oversized_dir = tmp / "FNVPSP_OVERSIZE"
        opacks = oversized_dir / "data" / "packs"
        opacks.mkdir(parents=True)
        shutil.copy(eboot, oversized_dir / "EBOOT.PBP")
        (opacks / "world_core.ppak").write_bytes(b"PPAK" + os.urandom(1500 * 1024))
        bad_iso = tmp / "oversize.iso"
        res = subprocess.run([
            sys.executable, str(EXPORTER), str(oversized_dir), str(bad_iso),
            "--hybrid-umd-limit-mb", "1",
        ], capture_output=True, text=True)
        assert res.returncode != 0, "Expected exporter to fail when core UMD still exceeds hybrid limit!"

    print("ALL HYBRID UMD EXPORTER TESTS PASSED (ISO/CSO/ZSO + <1.8GB SIDECAR SPLIT + OVERSIZE GUARD)")


if __name__ == "__main__":
    main()
