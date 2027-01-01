#!/usr/bin/env python3
"""
PSP Folder / UMD ISO / CSO (zlib) / ZSO (LZ4) Exporter & Hybrid <1.8 GB Splitter.
Integrated from PSP Converter.app (psp2cso.py) for FNV PSP Builder v0.22.0.

Usage:
  psp_image_export.py INPUT OUTPUT1 [OUTPUT2 ...] [--verify]
                      [--hybrid-umd-limit-mb 1792] [--sidecar-dir DIR]

Supported inputs:
  - PSP Homebrew folder containing EBOOT.PBP (and sibling data/ assets)
  - UMD-layout folder containing PSP_GAME/
  - Existing .iso, .cso, or .zso disc image

Supported outputs:
  - .iso  (Bootable ISO-9660 PSP UMD image with PSP_GAME/SYSDIR/EBOOT.BIN + data/)
  - .cso  (CISO v1 zlib-deflate compressed UMD image)
  - .zso  (ZISO v1 LZ4 compressed UMD image via macOS libcompression / python-lz4 / pure Python)
"""

from __future__ import annotations

import ctypes
import hashlib
import os
import shutil
import struct
import sys
import tempfile
import time
import zlib
from pathlib import Path

SEC = 2048


def emit_progress(pct, msg):
    print(f"[EXPORT] {int(pct)}|{msg}", flush=True)


def scan(path):
    tree = {}
    for p in path.iterdir():
        if p.name == ".DS_Store" or p.name.startswith("._") or p.is_symlink():
            continue
        tree[p.name] = scan(p) if p.is_dir() else p
    return tree


def find_ci(tree, name):
    return next((k for k in tree if k.upper() == name), None)


def read_sfo(data):
    if data[:4] != b"\0PSF":
        return {}
    keys, vals, count = struct.unpack_from("<III", data, 8)
    out = {}
    for i in range(count):
        ko, fmt, length, _, do = struct.unpack_from("<HHIII", data, 20 + i * 16)
        key = data[keys + ko:data.index(b"\0", keys + ko)].decode("utf-8", "replace")
        raw = data[vals + do:vals + do + length]
        if fmt == 0x404 and len(raw) >= 4:
            out[key] = struct.unpack("<I", raw[:4])[0]
        else:
            out[key] = raw.rstrip(b"\0").decode("utf-8", "replace")
    return out


def write_sfo(params):
    keys, vals, index = b"", b"", b""
    for k, v in sorted(params.items()):
        if isinstance(v, int):
            raw, fmt, size = struct.pack("<I", v), 0x404, 4
        else:
            raw, fmt = v.encode("utf-8")[:127] + b"\0", 0x204
            size = 128 if k == "TITLE" else (len(raw) + 3) & ~3
        index += struct.pack("<HHIII", len(keys), fmt, len(raw), size, len(vals))
        keys += k.encode("utf-8") + b"\0"
        vals += raw.ljust(size, b"\0")
    keys += b"\0" * (-len(keys) % 4)
    start = 20 + len(index)
    return struct.pack("<4sIIII", b"\0PSF", 0x101, start, start + len(keys), len(params)) + index + keys + vals


def disc_tree(folder):
    src = scan(folder)
    game = find_ci(src, "PSP_GAME")
    if game:  # Already laid out like a UMD
        src["PSP_GAME"] = src.pop(game)
        return src
    pbp = find_ci(src, "EBOOT.PBP")
    if not pbp:
        raise ValueError("The folder needs a PSP_GAME folder or an EBOOT.PBP file.")
    data = src.pop(pbp).read_bytes()
    if data[:4] != b"\0PBP":
        raise ValueError("EBOOT.PBP is not a valid PBP file.")
    offs = list(struct.unpack_from("<8I", data, 8)) + [len(data)]
    names = ["PARAM.SFO", "ICON0.PNG", "ICON1.PMF", "PIC0.PNG", "PIC1.PNG", "SND0.AT3", "DATA.PSP", "DATA.PSAR"]
    parts = {n: data[offs[i]:offs[i + 1]] for i, n in enumerate(names)}
    if parts["DATA.PSAR"].startswith((b"PSISOIMG", b"PSTITLE")):
        raise ValueError("This is a PS1 Classic, which cannot become a PSP disc image.")
    exe = parts["DATA.PSP"]
    if exe[:4] not in (b"\x7fELF", b"~PSP"):
        raise ValueError("No PSP executable was found inside EBOOT.PBP.")

    params = read_sfo(parts["PARAM.SFO"])
    title = params.get("TITLE") or folder.name
    if "NEW VEGAS" in title.upper() or "FNV" in title.upper():
        disc_id = "FNVP00001"
    else:
        disc_id = "HBRW%05d" % (int(hashlib.md5(title.encode("utf-8")).hexdigest(), 16) % 100000)
    params.update(
        TITLE=title,
        CATEGORY="UG",
        DISC_ID=disc_id,
        DISC_VERSION="1.00",
        BOOTABLE=1,
        REGION=32768,
        DISC_NUMBER=1,
        DISC_TOTAL=1,
    )
    params.setdefault("PSP_SYSTEM_VER", "1.00")
    params.setdefault("PARENTAL_LEVEL", 1)

    # Game data sits beside EBOOT.BIN so disc0:/PSP_GAME/SYSDIR/data resolves cleanly.
    sysdir = dict(src)
    sysdir.update({"EBOOT.BIN": exe, "BOOT.BIN": exe})
    game_dir = {"PARAM.SFO": write_sfo(params), "SYSDIR": sysdir}
    for n in names[1:6]:
        if parts[n]:
            game_dir[n] = parts[n]
    umd = "%s-%s|0000000000000000|0001|G" % (disc_id[:4], disc_id[4:])
    return {"PSP_GAME": game_dir, "UMD_DATA.BIN": umd.encode("ascii")}


def both32(n):
    return struct.pack("<I", n) + struct.pack(">I", n)


def both16(n):
    return struct.pack("<H", n) + struct.pack(">H", n)


def sectors(n):
    return (n + SEC - 1) // SEC


def iso_record(name, lba, size, is_dir):
    t = time.gmtime()
    date = bytes([t.tm_year - 1900, t.tm_mon, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec, 0])
    body = (
        b"\0" + both32(lba) + both32(size) + date + bytes([2 if is_dir else 0, 0, 0])
        + both16(1) + bytes([len(name)]) + name
    )
    body += b"\0" * ((len(body) + 1) % 2)
    return bytes([len(body) + 1]) + body


def build_iso(tree, out, vol_id="FNV_PSP"):
    dirs = [{"tree": tree, "name": b"\0", "parent": 0}]
    files = []
    for i, d in enumerate(dirs):
        d["kids"] = []
        for name in sorted(d["tree"], key=lambda s: s.encode("utf-8")):
            raw, node = name.encode("utf-8"), d["tree"][name]
            if len(raw) > 200:
                raise ValueError("File name too long: " + name)
            if isinstance(node, dict):
                kid = {"tree": node, "name": raw, "parent": i}
                dirs.append(kid)
            else:
                size = len(node) if isinstance(node, bytes) else node.stat().st_size
                if size >= 2**32:
                    raise ValueError("File is 4 GB or larger: " + name)
                kid = {"data": node, "name": raw, "size": size}
                files.append(kid)
            d["kids"].append(kid)

    def extent(d):
        recs = [(b"\0", d), (b"\1", dirs[d["parent"]])] + [(k["name"], k) for k in d["kids"]]
        buf = bytearray()
        for name, k in recs:
            r = iso_record(name, k.get("lba", 0), k.get("size", 0), "kids" in k)
            if len(buf) % SEC + len(r) > SEC:
                buf += b"\0" * (-len(buf) % SEC)
            buf += r
        return bytes(buf) + b"\0" * (-len(buf) % SEC)

    def path_table(order):
        t = b""
        for d in dirs:
            n = d["name"]
            t += (
                bytes([len(n), 0]) + struct.pack(order + "IH", d.get("lba", 0), d["parent"] + 1)
                + n + b"\0" * (len(n) % 2)
            )
        return t

    pt_size = len(path_table("<"))
    l_lba = 18
    m_lba = l_lba + sectors(pt_size)
    lba = m_lba + sectors(pt_size)
    for d in dirs:
        d["size"] = len(extent(d))
        d["lba"] = lba
        lba += sectors(d["size"])
    for f in files:
        f["lba"] = lba
        lba += sectors(f["size"])

    pvd = bytearray(SEC)
    def put(off, b):
        pvd[off:off + len(b)] = b

    vol_bytes = vol_id.encode("ascii", "ignore")[:32].ljust(32, b" ")
    put(0, b"\1CD001\1")
    put(8, b"PSP GAME".ljust(32))
    put(40, vol_bytes)
    put(80, both32(lba))
    put(120, both16(1))
    put(124, both16(1))
    put(128, both16(SEC))
    put(132, both32(pt_size))
    put(140, struct.pack("<I", l_lba))
    put(148, struct.pack(">I", m_lba))
    put(156, iso_record(b"\0", dirs[0]["lba"], dirs[0]["size"], True))
    put(190, b" " * 623)
    put(813, (b"0" * 16 + b"\0") * 4)
    put(881, b"\1")
    put(883, b"PSP GAME".ljust(32))

    with open(out, "wb") as o:
        def write_at(sector, data):
            o.seek(sector * SEC)
            o.write(data)
        write_at(16, pvd)
        write_at(17, b"\xffCD001\1")
        write_at(l_lba, path_table("<"))
        write_at(m_lba, path_table(">"))
        for d in dirs:
            write_at(d["lba"], extent(d))
        for f in files:
            src = f["data"]
            write_at(f["lba"], src if isinstance(src, bytes) else b"")
            if not isinstance(src, bytes):
                with open(src, "rb") as i:
                    for chunk in iter(lambda: i.read(1 << 20), b""):
                        o.write(chunk)
        o.truncate(lba * SEC)


def lz4_encode_pure(src: bytes) -> bytes:
    """
    Pure-Python LZ4 raw-block encoder (compatible with PSP ZISO v1 / PPSSPP / lz4_decode).
    Used automatically on Windows & Linux when native libcompression / python-lz4 are absent.
    """
    n = len(src)
    if n < 13:
        out = bytearray()
        if n >= 15:
            out.append(0xF0)
            rem = n - 15
            while rem >= 255:
                out.append(255)
                rem -= 255
            out.append(rem)
        else:
            out.append(n << 4)
        out.extend(src)
        return bytes(out)

    out = bytearray()
    ht = {}
    anchor = 0
    pos = 0
    limit = n - 12
    mflimit = n - 5

    while pos <= limit:
        key = src[pos:pos + 4]
        ref = ht.get(key)
        ht[key] = pos
        if ref is not None and pos - ref <= 65535 and src[ref:ref + 4] == key:
            # Extend match length
            ml = 4
            while pos + ml < mflimit and src[ref + ml] == src[pos + ml]:
                ml += 1

            lit_len = pos - anchor
            match_extra = ml - 4
            tok_lit = 15 if lit_len >= 15 else lit_len
            tok_mat = 15 if match_extra >= 15 else match_extra
            out.append((tok_lit << 4) | tok_mat)
            if lit_len >= 15:
                rem = lit_len - 15
                while rem >= 255:
                    out.append(255)
                    rem -= 255
                out.append(rem)
            if lit_len:
                out.extend(src[anchor:pos])

            dist = pos - ref
            out.append(dist & 0xFF)
            out.append((dist >> 8) & 0xFF)
            if match_extra >= 15:
                rem = match_extra - 15
                while rem >= 255:
                    out.append(255)
                    rem -= 255
                out.append(rem)

            pos += ml
            anchor = pos
            if pos <= limit:
                ht[src[pos - 2:pos + 2]] = pos - 2
        else:
            pos += 1

    # Emit final literals sequence (LZ4 spec: ends with literals only)
    lit_len = n - anchor
    tok_lit = 15 if lit_len >= 15 else lit_len
    out.append(tok_lit << 4)
    if lit_len >= 15:
        rem = lit_len - 15
        while rem >= 255:
            out.append(255)
            rem -= 255
        out.append(rem)
    if lit_len:
        out.extend(src[anchor:n])
    return bytes(out)


def lz4_encoder():
    # 1. macOS built-in native libcompression (fastest)
    if sys.platform == "darwin" and os.path.exists("/usr/lib/libcompression.dylib"):
        try:
            lib = ctypes.CDLL("/usr/lib/libcompression.dylib")
            fn = lib.compression_encode_buffer
            fn.restype = ctypes.c_size_t
            fn.argtypes = [
                ctypes.c_char_p, ctypes.c_size_t,
                ctypes.c_char_p, ctypes.c_size_t,
                ctypes.c_void_p, ctypes.c_int,
            ]
            def encode(block):
                buf = ctypes.create_string_buffer(len(block) * 2 + 64)
                n = fn(buf, len(buf), block, len(block), None, 0x101)  # COMPRESSION_LZ4_RAW
                return buf.raw[:n] if n else block
            return encode
        except OSError:
            pass

    # 2. Optional native python-lz4 package (Windows / Linux fast path)
    try:
        import lz4.block as _lz4b  # type: ignore
        def encode_pylz4(block):
            return _lz4b.compress(block, store_size=False)
        return encode_pylz4
    except ImportError:
        pass

    # 3. Portable pure-Python LZ4 raw-block encoder (works everywhere with zero deps!)
    return lz4_encode_pure


def lz4_decode(src, size):
    out, i = bytearray(), 0
    def length(n):
        nonlocal i
        if n == 15:
            while True:
                b = src[i]
                i += 1
                n += b
                if b != 255:
                    break
        return n
    while len(out) < size:
        token = src[i]
        i += 1
        n = length(token >> 4)
        out += src[i:i + n]
        i += n
        if len(out) >= size:
            break
        dist = src[i] | (src[i + 1] << 8)
        i += 2
        n = length(token & 15) + 4
        if not 0 < dist <= len(out):
            raise ValueError("Corrupt ZSO data.")
        start = len(out) - dist
        if dist >= n:
            out += out[start:start + n]
        else:
            out += (out[start:] * (n // dist + 1))[:n]
    return bytes(out[:size])


def deflate_sector(block):
    c = zlib.compressobj(9, zlib.DEFLATED, -15)
    return c.compress(block) + c.flush()


def compress_image(iso, out, kind, pct_base=40, pct_span=55, display_name=None):
    label = display_name or out.name
    magic = b"CISO" if kind == ".cso" else b"ZISO"
    encode = deflate_sector if kind == ".cso" else lz4_encoder()
    total = os.path.getsize(iso)
    blocks = (total + SEC - 1) // SEC
    align = 0
    while (total + blocks * 8 + 4096) >> align >= 0x80000000:
        align += 1
    index = []
    step = max(1, blocks // 10)
    with open(iso, "rb") as i, open(out, "wb") as o:
        o.write(struct.pack("<4sIQIBB2x", magic, 24, total, SEC, 1, align))
        o.write(b"\0" * (4 * (blocks + 1)))
        def pad():
            o.write(b"\0" * (-o.tell() % (1 << align)))
            return o.tell() >> align
        for b_idx in range(blocks):
            block = i.read(SEC)
            packed = encode(block)
            pos = pad()
            if len(packed) < len(block):
                index.append(pos)
                o.write(packed)
            else:
                index.append(pos | 0x80000000)
                o.write(block)
            if b_idx % step == 0 and blocks > 16:
                pct = pct_base + (pct_span * b_idx) // blocks
                emit_progress(pct, f"Compressing {label} ({b_idx}/{blocks} sectors)...")
        index.append(pad())
        o.seek(24)
        o.write(struct.pack("<%dI" % len(index), *index))


def decompress_image(src, iso):
    with open(src, "rb") as i, open(iso, "wb") as o:
        magic, _, total, bs, ver, align = struct.unpack("<4sIQIBB2x", i.read(24))
        if magic not in (b"CISO", b"ZISO") or ver > 1 or not bs:
            raise ValueError("Not a supported CSO/ZSO file (CSO v2 is not supported).")
        blocks = (total + bs - 1) // bs
        index = struct.unpack("<%dI" % (blocks + 1), i.read(4 * (blocks + 1)))
        for n in range(blocks):
            start = (index[n] & 0x7FFFFFFF) << align
            end = (index[n + 1] & 0x7FFFFFFF) << align
            want = min(bs, total - n * bs)
            i.seek(start)
            if index[n] & 0x80000000:
                data = i.read(want)
            elif magic == b"CISO":
                data = zlib.decompressobj(-15).decompress(i.read(end - start), want)
            else:
                data = lz4_decode(i.read(end - start), want)
            if len(data) != want:
                raise ValueError("The file is truncated or corrupt.")
            o.write(data)


def verify_image(path):
    ext = path.suffix.lower()
    if ext == ".iso":
        with open(path, "rb") as fp:
            fp.seek(16 * SEC)
            pvd = fp.read(SEC)
            if pvd[:7] != b"\1CD001\1" or b"PSP GAME" not in pvd[:64]:
                raise ValueError(f"ISO verification failed on {path.name}")
    elif ext in (".cso", ".zso"):
        with tempfile.TemporaryDirectory(dir=path.parent) as tmp:
            check_iso = Path(tmp, "verify.iso")
            decompress_image(path, check_iso)
            verify_image(check_iso)


def _tree_payload_bytes(node):
    if isinstance(node, dict):
        return sum(_tree_payload_bytes(v) for v in node.values())
    if isinstance(node, bytes):
        return sectors(len(node)) * SEC
    return sectors(node.stat().st_size) * SEC


def _copy_tree_to_dir(node, dst_dir: Path) -> int:
    """Recursively copy a scanned node (Path or dict) into dst_dir, returning bytes copied."""
    copied = 0
    if isinstance(node, dict):
        dst_dir.mkdir(parents=True, exist_ok=True)
        for name, child in node.items():
            copied += _copy_tree_to_dir(child, dst_dir / name)
    elif isinstance(node, bytes):
        dst_dir.parent.mkdir(parents=True, exist_ok=True)
        dst_dir.write_bytes(node)
        copied += len(node)
    else:
        src_p = Path(node)
        dst_dir.parent.mkdir(parents=True, exist_ok=True)
        try:
            same = dst_dir.exists() and src_p.resolve() == dst_dir.resolve()
        except OSError:
            same = False
        if not same:
            shutil.copy2(src_p, dst_dir)
        copied += src_p.stat().st_size
    return copied


def partition_hybrid_loose_files(tree, limit_bytes: int, sidecar_dir: Path | None):
    """
    Hybrid <1.8 GB UMD Splitter (v0.22.0):
    When the UMD ISO tree exceeds limit_bytes, offloads loose streaming media
    (voices/, music/, video/, movies/) and then largest excess DLC directories
    into <sidecar_dir>/PSP/GAME/FNVPSP/data/ so the PSP engine's dual-root VFS
    (`disc0:/` -> `ms0:/PSP/GAME/FNVPSP/data/`) resolves them transparently.
    """
    if limit_bytes <= 0:
        return tree
    est_bytes = _tree_payload_bytes(tree) + 64 * 1024
    if est_bytes <= limit_bytes:
        return tree
    if sidecar_dir is None:
        raise ValueError("UMD exceeds --hybrid-umd-limit-mb and no --sidecar-dir was provided.")

    psp_game_key = find_ci(tree, "PSP_GAME")
    if not psp_game_key or not isinstance(tree[psp_game_key], dict):
        return tree
    sysdir_key = find_ci(tree[psp_game_key], "SYSDIR")
    if not sysdir_key or not isinstance(tree[psp_game_key][sysdir_key], dict):
        return tree
    sysdir = tree[psp_game_key][sysdir_key]
    data_key = find_ci(sysdir, "DATA")
    if not data_key or not isinstance(sysdir[data_key], dict):
        return tree
    data_tree = sysdir[data_key]
    sc_data_root = Path(sidecar_dir) / "PSP" / "GAME" / "FNVPSP" / "data"

    offloaded_names = []
    # Phase 1: Offload streaming audio/video folders first (better streaming from ms0:/ too!)
    for media_name in ("VOICES", "MUSIC", "VIDEO", "MOVIES"):
        mk = find_ci(data_tree, media_name)
        if mk:
            node = data_tree.pop(mk)
            moved = _copy_tree_to_dir(node, sc_data_root / mk)
            offloaded_names.append(f"{mk}/ ({moved // 1024} KB)")

    # Also handle sound/voice or sound/songs if present
    snd_key = find_ci(data_tree, "SOUND")
    if snd_key and isinstance(data_tree[snd_key], dict):
        for sub in ("VOICE", "SONGS"):
            sk = find_ci(data_tree[snd_key], sub)
            if sk:
                node = data_tree[snd_key].pop(sk)
                moved = _copy_tree_to_dir(node, sc_data_root / snd_key / sk)
                offloaded_names.append(f"{snd_key}/{sk}/ ({moved // 1024} KB)")

    # Phase 2: If still above limit, peel off DLC subdirectories largest-first
    est_bytes = _tree_payload_bytes(tree) + 64 * 1024
    if est_bytes > limit_bytes:
        dlc_candidates = []
        dlc_tokens = ("nvdlc", "dlc0", "deadmoney", "honesthearts", "oldworldblues", "lonesomeroad")
        for parent_key in list(data_tree.keys()):
            val = data_tree[parent_key]
            if not isinstance(val, dict):
                continue
            low_p = parent_key.lower()
            if any(tok in low_p for tok in dlc_tokens):
                dlc_candidates.append((_tree_payload_bytes(val), data_tree, parent_key, Path(parent_key)))
            elif low_p in ("meshes", "textures", "land_tiles"):
                for sub_key, sub_val in list(val.items()):
                    if any(tok in sub_key.lower() for tok in dlc_tokens):
                        dlc_candidates.append((_tree_payload_bytes(sub_val), val, sub_key, Path(parent_key) / sub_key))
        dlc_candidates.sort(key=lambda item: item[0], reverse=True)
        for sz, container, key, rel in dlc_candidates:
            if est_bytes <= limit_bytes:
                break
            node = container.pop(key)
            moved = _copy_tree_to_dir(node, sc_data_root / rel)
            offloaded_names.append(f"{rel.as_posix()} ({moved // 1024} KB)")
            est_bytes = _tree_payload_bytes(tree) + 64 * 1024

    if offloaded_names:
        print(
            f"[LOG] Hybrid UMD split -> {sc_data_root}: offloaded {', '.join(offloaded_names)}",
            flush=True,
        )
    return tree


def export_multi(source, outputs, do_verify=False, hybrid_limit_mb=0.0, sidecar_dir=None):
    ext = source.suffix.lower()
    for out in outputs:
        if out.suffix.lower() not in (".iso", ".cso", ".zso"):
            raise ValueError(f"Unsupported output extension: {out.name} (use .iso, .cso, or .zso)")
        if out == source:
            raise ValueError("Choose a different output path from the input.")
        if source.is_dir() and source in out.parents:
            raise ValueError("Save the image outside the game folder.")
        out.parent.mkdir(parents=True, exist_ok=True)

    limit_bytes = int(hybrid_limit_mb * 1024 * 1024) if hybrid_limit_mb and hybrid_limit_mb > 0 else 0
    work_dir = outputs[0].parent
    with tempfile.TemporaryDirectory(dir=work_dir) as tmp:
        iso_tmp = Path(tmp, "base.iso")
        if source.is_dir():
            emit_progress(15, f"Building PSP UMD ISO-9660 image from {source.name}...")
            tree = disc_tree(source)
            if limit_bytes > 0:
                sc_root = Path(sidecar_dir).resolve() if sidecar_dir else (work_dir / "Hybrid_MS0")
                tree = partition_hybrid_loose_files(tree, limit_bytes, sc_root)
            build_iso(tree, iso_tmp)
        elif ext in (".cso", ".zso"):
            emit_progress(15, f"Decompressing {source.name} to temporary ISO...")
            decompress_image(source, iso_tmp)
        elif ext == ".iso":
            iso_tmp = source
        else:
            raise ValueError("Input must be a PSP folder, .iso, .cso, or .zso")

        iso_size = os.path.getsize(iso_tmp)
        if limit_bytes > 0 and iso_size > limit_bytes:
            raise ValueError(
                f"Core UMD ISO ({iso_size:,} bytes) exceeds --hybrid-umd-limit-mb "
                f"({hybrid_limit_mb:g} MiB / {limit_bytes:,} bytes) even after offloading loose media & DLC. "
                f"Lower texture resolution caps or export in PSP Folder format."
            )
        n_out = len(outputs)
        for idx, out in enumerate(outputs):
            kind = out.suffix.lower()
            base_pct = 25 + (idx * 70) // n_out
            span_pct = max(10, 70 // n_out)
            if kind == ".iso":
                if iso_tmp == source:
                    raise ValueError("The input is already an ISO.")
                emit_progress(base_pct, f"Writing {out.name} ({iso_size // 1024} KB)...")
                out_tmp = Path(tmp, f"out_{idx}.iso")
                with open(iso_tmp, "rb") as src_f, open(out_tmp, "wb") as dst_f:
                    for chunk in iter(lambda: src_f.read(1 << 20), b""):
                        dst_f.write(chunk)
                os.replace(out_tmp, out)
            else:
                emit_progress(base_pct, f"Compressing {out.name} ({kind.upper()[1:]})...")
                out_tmp = Path(tmp, f"out_{idx}{kind}")
                compress_image(iso_tmp, out_tmp, kind, base_pct, span_pct, display_name=out.name)
                os.replace(out_tmp, out)

            if do_verify:
                verify_image(out)
            final_sz = os.path.getsize(out)
            ratio = (100.0 * final_sz / iso_size) if iso_size > 0 else 100.0
            print(f"[LOG] Exported {out.name}: {final_sz:,} bytes ({ratio:.1f}% of UMD ISO)", flush=True)

    emit_progress(100, "Export complete.")


def main():
    raw = sys.argv[1:]
    do_verify = False
    hybrid_limit_mb = 0.0
    sidecar_dir = None
    positional = []
    i = 0
    while i < len(raw):
        a = raw[i]
        if a == "--verify":
            do_verify = True
            i += 1
        elif a == "--hybrid-umd-limit-mb" and i + 1 < len(raw):
            try:
                hybrid_limit_mb = float(raw[i + 1])
            except ValueError:
                sys.exit(f"Error: invalid --hybrid-umd-limit-mb value: {raw[i + 1]}")
            i += 2
        elif a == "--sidecar-dir" and i + 1 < len(raw):
            sidecar_dir = Path(raw[i + 1]).resolve()
            i += 2
        else:
            positional.append(a)
            i += 1

    if len(positional) < 2:
        sys.exit(__doc__)
    source = Path(positional[0]).resolve()
    outputs = [Path(p).resolve() for p in positional[1:]]
    try:
        export_multi(
            source,
            outputs,
            do_verify=do_verify,
            hybrid_limit_mb=hybrid_limit_mb,
            sidecar_dir=sidecar_dir,
        )
    except (ValueError, OSError, struct.error, IndexError, zlib.error) as e:
        sys.exit(f"Error: {e}")


if __name__ == "__main__":
    main()
