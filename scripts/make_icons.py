#!/usr/bin/env python3
"""
Generates crisp vector-style icons purely with Python stdlib (zlib + struct):
  1. psp_engine/assets/ICON0.PNG (144x80 PSP XMB icon)
  2. macos_app/Resources/AppIcon.icns (built via macOS iconutil from PNG iconset)
"""
import math
import os
import shutil
import struct
import subprocess
import zlib


def write_png(path, width, height, rgba_bytes):
    def chunk(ctype, data):
        c = ctype + data
        return struct.pack(">I", len(data)) + c + struct.pack(">I", zlib.crc32(c) & 0xFFFFFFFF)

    raw = bytearray()
    stride = width * 4
    for y in range(height):
        raw.append(0)
        raw.extend(rgba_bytes[y * stride : (y + 1) * stride])

    ihdr = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    idat = zlib.compress(bytes(raw), 9)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", ihdr))
        f.write(chunk(b"IDAT", idat))
        f.write(chunk(b"IEND", b""))


def clamp(v):
    return 0 if v < 0 else (255 if v > 255 else int(v))


def render_app_icon(size):
    buf = bytearray(size * size * 4)
    cx = size * 0.5
    cy = size * 0.5
    rad = size * 0.22
    pad = size * 0.06
    half = size * 0.5 - pad
    for y in range(size):
        ny = (y + 0.5) / size
        for x in range(size):
            nx = (x + 0.5) / size
            # Rounded square SDF
            dx = max(abs(x + 0.5 - cx) - (half - rad), 0.0)
            dy = max(abs(y + 0.5 - cy) - (half - rad), 0.0)
            sdf = math.hypot(dx, dy) - rad
            if sdf > 1.0:
                continue
            alpha = 1.0 if sdf < -1.0 else max(0.0, min(1.0, (1.0 - sdf) * 0.5))

            # Dark Mojave obsidian gradient
            r = 18 + (1.0 - ny) * 20
            g = 15 + (1.0 - ny) * 14
            b = 12 + (1.0 - ny) * 10

            # Warm desert sunset band near lower half
            if ny > 0.56 and ny < 0.78:
                t = 1.0 - abs(ny - 0.67) / 0.11
                r += 48 * t * 0.55
                g += 26 * t * 0.55
                b += 6 * t * 0.4

            # Subtle amber border ring
            if -0.028 * size < sdf < -0.008 * size:
                r, g, b = 255, 182, 66

            # Retro CRT scanline texture inside
            if (y % max(2, size // 128)) == 0:
                r *= 0.90
                g *= 0.90
                b *= 0.90

            # PSP handheld silhouette (center)
            px = (nx - 0.5) / 0.36
            py = (ny - 0.52) / 0.165
            psp_d = math.hypot(max(abs(px) - 0.62, 0.0), py) - 0.38
            if psp_d < 0:
                # Glossy graphite shell
                r, g, b = 34, 34, 38
                if psp_d > -0.06:
                    r, g, b = 255, 182, 66
                # Center 16:9 screen glowing Pip-Boy green/amber
                if abs(nx - 0.5) < 0.165 and abs(ny - 0.52) < 0.098:
                    r, g, b = 24, 56, 30
                    # Horizon line + reticle
                    if abs(ny - 0.535) < 0.006:
                        r, g, b = 255, 182, 66
                    cd = math.hypot((nx - 0.5) * 1.0, (ny - 0.52) * 1.0)
                    if 0.036 < cd < 0.044:
                        r, g, b = 74, 255, 120
                    if abs(nx - 0.5) < 0.005 and 0.015 < abs(ny - 0.52) < 0.056:
                        r, g, b = 74, 255, 120
                    if abs(ny - 0.52) < 0.005 and 0.015 < abs(nx - 0.5) < 0.056:
                        r, g, b = 74, 255, 120
                # Left D-pad
                if abs(nx - 0.255) < 0.030 and abs(ny - 0.495) < 0.009:
                    r, g, b = 215, 195, 160
                if abs(nx - 0.255) < 0.009 and abs(ny - 0.495) < 0.030:
                    r, g, b = 215, 195, 160
                # Analog nub
                if math.hypot(nx - 0.255, ny - 0.580) < 0.022:
                    r, g, b = 110, 110, 115
                # Right face buttons
                for bx, by in [(0.745, 0.468), (0.745, 0.528), (0.715, 0.498), (0.775, 0.498)]:
                    if math.hypot(nx - bx, ny - by) < 0.012:
                        r, g, b = 255, 182, 66

            # Top Vault/Mojave starburst badge
            star_d = math.hypot(nx - 0.5, ny - 0.23)
            if star_d < 0.055 and abs(nx - 0.5) < 0.07:
                if 0.036 < star_d < 0.052:
                    r, g, b = 255, 182, 66
                elif star_d < 0.022:
                    r, g, b = 74, 255, 120

            # Bottom "L / R" trigger pill accents
            if 0.14 < ny < 0.365:
                pass
            if 0.34 < ny < 0.368 and (0.20 < nx < 0.32 or 0.68 < nx < 0.80):
                r, g, b = 255, 182, 66 if nx > 0.5 else 120
                if nx < 0.5:
                    r, g, b = 74, 255, 120

            idx = (y * size + x) * 4
            buf[idx + 0] = clamp(r)
            buf[idx + 1] = clamp(g)
            buf[idx + 2] = clamp(b)
            buf[idx + 3] = clamp(alpha * 255)
    return bytes(buf)


def render_psp_icon0(w=144, h=80):
    buf = bytearray(w * h * 4)
    for y in range(h):
        ny = y / float(h)
        for x in range(w):
            nx = x / float(w)
            r = 22 + ny * 40
            g = 18 + ny * 22
            b = 14 + ny * 10
            if ny > 0.60:
                r += 70 * (ny - 0.60) / 0.40
                g += 38 * (ny - 0.60) / 0.40
            # Border
            if x < 2 or x >= w - 2 or y < 2 or y >= h - 2:
                r, g, b = 255, 182, 66
            # Center radar/VATS reticle
            dx = (nx - 0.5) * (w / h)
            dy = ny - 0.48
            d = math.hypot(dx, dy)
            if 0.24 < d < 0.275:
                r, g, b = 74, 255, 120
            if 0.08 < d < 0.105:
                r, g, b = 255, 182, 66
            if abs(dx) < 0.015 and 0.14 < abs(dy) < 0.34:
                r, g, b = 74, 255, 120
            if abs(dy) < 0.015 and 0.14 < abs(dx) < 0.34:
                r, g, b = 74, 255, 120
            # Scanlines
            if y % 2 == 0:
                r *= 0.88
                g *= 0.88
                b *= 0.88
            idx = (y * w + x) * 4
            buf[idx + 0] = clamp(r)
            buf[idx + 1] = clamp(g)
            buf[idx + 2] = clamp(b)
            buf[idx + 3] = 255
    return bytes(buf)


def main():
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    icon0_path = os.path.join(root, "psp_engine", "assets", "ICON0.PNG")
    write_png(icon0_path, 144, 80, render_psp_icon0(144, 80))
    print(f"Wrote {icon0_path}")

    iconset_dir = os.path.join(root, "macos_app", "Resources", "AppIcon.iconset")
    if os.path.isdir(iconset_dir):
        shutil.rmtree(iconset_dir)
    os.makedirs(iconset_dir, exist_ok=True)

    # Render master once at 512 and downsample quickly for smaller sizes
    sizes = [16, 32, 128, 256, 512]
    for sz in sizes:
        px = render_app_icon(sz)
        write_png(os.path.join(iconset_dir, f"icon_{sz}x{sz}.png"), sz, sz, px)
        px2 = render_app_icon(sz * 2)
        write_png(os.path.join(iconset_dir, f"icon_{sz}x{sz}@2x.png"), sz * 2, sz * 2, px2)

    icns_path = os.path.join(root, "macos_app", "Resources", "AppIcon.icns")
    # Write standard Apple PNG-backed ICNS directly (ic10=1024, ic09=512, ic08=256, ic07=128, icp6=64, icp5=32, icp4=16)
    entries = [
        (b"icp4", "icon_16x16.png"),
        (b"icp5", "icon_32x32.png"),
        (b"ic11", "icon_16x16@2x.png"),
        (b"ic12", "icon_32x32@2x.png"),
        (b"ic07", "icon_128x128.png"),
        (b"ic13", "icon_128x128@2x.png"),
        (b"ic08", "icon_256x256.png"),
        (b"ic14", "icon_256x256@2x.png"),
        (b"ic09", "icon_512x512.png"),
        (b"ic10", "icon_512x512@2x.png"),
    ]
    body = bytearray()
    for tag, fname in entries:
        with open(os.path.join(iconset_dir, fname), "rb") as pf:
            pdata = pf.read()
        body.extend(tag)
        body.extend(struct.pack(">I", 8 + len(pdata)))
        body.extend(pdata)
    with open(icns_path, "wb") as out:
        out.write(b"icns")
        out.write(struct.pack(">I", 8 + len(body)))
        out.write(body)
    shutil.rmtree(iconset_dir)
    print(f"Wrote {icns_path} ({8 + len(body)} bytes)")


if __name__ == "__main__":
    main()
