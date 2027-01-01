#!/usr/bin/env python3
"""
Audit & package the compiled `no_std` Rust `mipsel-sony-psp` object (`libfnv_psp_rs.a`)
for safe linking behind `psp_engine/src/rust_o32_trampoline.S` in `EBOOT.PBP`.

Hard safety checks (any violation aborts the build!):
  1. Zero undefined external symbols (`psp-nm -u` must be empty).
  2. All 13 expected `__fnv_rs_o32_*` symbols present.
  3. Only static non-PIC MIPS relocations (`R_MIPS_26`, `R_MIPS_32`, `R_MIPS_HI16`, `R_MIPS_LO16`).
  4. Zero double-precision FPU instructions (`.d`, `ldc1`, `sdc1`, `dmfc1`, `dmtc1`).
  5. Strips LLVM's broken `.MIPS.abiflags` (just like `mipsel-sony-psp`'s built-in linker script)
     and tags `e_flags` as MIPS2/Allegrex EABI32 so `psp-ld` links the audited code behind the
     EABI32 <-> O32 trampoline.
"""
import glob
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile

ALLOWED_RELOCS = {"R_MIPS_26", "R_MIPS_32", "R_MIPS_HI16", "R_MIPS_LO16"}
REQUIRED_SYMS = {
    "__fnv_rs_o32_backend_flags",
    "__fnv_rs_o32_backend_name",
    "__fnv_rs_o32_ammo_name",
    "__fnv_rs_o32_calc_combat_damage",
    "__fnv_rs_o32_calc_vats_hit_req",
    "__fnv_rs_o32_cull_spheres_batch",
    "__fnv_rs_o32_cull_aabbs_frustum_batch",
    "__fnv_rs_o32_skin_pmdl_verts",
    "__fnv_rs_o32_eval_point_req",
    "__fnv_rs_o32_eval_terrain_grid_req",
    "__fnv_rs_o32_hub_count",
    "__fnv_rs_o32_get_hub_meta",
    "__fnv_rs_o32_plan_stream_req",
}
DOUBLE_FPU_RE = re.compile(r"\b([a-z0-9_]+\.d|ldc1|sdc1|dmfc1|dmtc1)\b")

# Matches psp-gcc's ELF32 e_flags: EF_MIPS_NOREORDER | EF_MIPS_ABI_EABI32 | EF_MIPS_MACH_ALLEGREX | EF_MIPS_ARCH_2
PSP_EABI32_ALLEGREX_FLAGS = 0x10A23001


def run_cmd(cmd, cwd=None):
    res = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True)
    if res.returncode != 0:
        sys.stderr.write(f"ERROR running {' '.join(cmd)}:\n{res.stderr}\n")
        sys.exit(1)
    return res.stdout


def main():
    if len(sys.argv) != 3:
        sys.stderr.write(f"Usage: {sys.argv[0]} <libfnv_psp_rs.a> <output.o>\n")
        sys.exit(2)

    archive_path = os.path.abspath(sys.argv[1])
    out_obj = os.path.abspath(sys.argv[2])

    if not os.path.isfile(archive_path):
        sys.stderr.write(f"ERROR: Rust PSP archive not found: {archive_path}\n")
        sys.exit(1)

    with tempfile.TemporaryDirectory(prefix="fnv_rs_psp_") as tmp:
        run_cmd(["psp-ar", "x", archive_path], cwd=tmp)
        objs = sorted(glob.glob(os.path.join(tmp, "fnv_psp_rs-*.o")))
        if len(objs) != 1:
            sys.stderr.write(f"ERROR: Expected 1 fnv_psp_rs-*.o in archive, found {len(objs)}: {objs}\n")
            sys.exit(1)
        src_obj = objs[0]

        # 1. Zero undefined symbols
        undef = run_cmd(["psp-nm", "-u", src_obj]).strip()
        if undef:
            sys.stderr.write(f"ABORT: Rust PSP object has undefined symbols:\n{undef}\n")
            sys.exit(1)

        # 2. All required __fnv_rs_o32_* symbols present
        defined_out = run_cmd(["psp-nm", "--defined-only", src_obj])
        defined_syms = set()
        for line in defined_out.splitlines():
            parts = line.split()
            if len(parts) >= 3 and parts[1] == "T":
                defined_syms.add(parts[2])
        missing = REQUIRED_SYMS - defined_syms
        if missing:
            sys.stderr.write(f"ABORT: Missing exported Rust O32 symbols: {sorted(missing)}\n")
            sys.exit(1)

        # 3. Audit relocations (must be pure static non-PIC MIPS relocs)
        rel_out = run_cmd(["psp-readelf", "-r", src_obj])
        bad_relocs = set()
        reloc_count = 0
        for line in rel_out.splitlines():
            for tok in line.split():
                if tok.startswith("R_MIPS_"):
                    reloc_count += 1
                    if tok not in ALLOWED_RELOCS:
                        bad_relocs.add(tok)
        if bad_relocs:
            sys.stderr.write(f"ABORT: Unsupported/PIC MIPS relocations in Rust object: {sorted(bad_relocs)}\n")
            sys.exit(1)

        # 4. Audit disassembly for zero double-precision FPU instructions
        dis_out = run_cmd(["psp-objdump", "-d", src_obj])
        for line in dis_out.splitlines():
            if "\t" not in line:
                continue
            cols = line.split("\t")
            if len(cols) >= 3:
                mnem = cols[2].strip()
                if DOUBLE_FPU_RE.search(mnem):
                    sys.stderr.write(f"ABORT: Double-precision FPU instruction detected: {line}\n")
                    sys.exit(1)

        # 5. Strip LLVM metadata & broken .MIPS.abiflags, then tag ELF e_flags for psp-ld
        stripped = os.path.join(tmp, "stripped.o")
        run_cmd([
            "psp-objcopy",
            "-R", ".MIPS.abiflags",
            "-R", ".reginfo",
            "-R", ".mdebug.abi32",
            "-R", ".llvmbc",
            "-R", ".llvmcmd",
            src_obj,
            stripped,
        ])

        data = bytearray(open(stripped, "rb").read())
        if data[:4] != b"\x7fELF" or data[4] != 1 or data[5] != 1:
            sys.stderr.write("ABORT: Output is not a 32-bit little-endian ELF object.\n")
            sys.exit(1)
        old_flags = struct.unpack_from("<I", data, 0x24)[0]
        struct.pack_into("<I", data, 0x24, PSP_EABI32_ALLEGREX_FLAGS)

        os.makedirs(os.path.dirname(out_obj), exist_ok=True)
        with open(out_obj, "wb") as f:
            f.write(data)

        print(
            f"[fnv_psp_rs audit PASS] {len(REQUIRED_SYMS)}/{len(REQUIRED_SYMS)} Rust O32 symbols, 0 undefs, 0 double-FPU ops, "
            f"{reloc_count} static MIPS relocs, e_flags 0x{old_flags:08x} -> 0x{PSP_EABI32_ALLEGREX_FLAGS:08x} "
            f"-> {os.path.basename(out_obj)} ({len(data)} bytes)"
        )


if __name__ == "__main__":
    main()
