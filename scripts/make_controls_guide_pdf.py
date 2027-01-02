#!/usr/bin/env python3
"""
Generates docs/FNV_PSP_Controls_Guide.pdf — a 4-page illustrated US Letter
vector PDF player & controls guide for Fallout: New Vegas PSP (v0.23.2).
Pure Python 3 standard library (zero external dependencies).
"""

import math
import os
import zlib
from pathlib import Path

PAGE_W = 612.0
PAGE_H = 792.0

# Color palette (Mojave Amber, Deep Vault Slate, Pip-Boy Green, Clean Print Paper)
C_PAPER   = (0.985, 0.978, 0.960)
C_DARK    = (0.105, 0.118, 0.135)
C_DARK2   = (0.165, 0.180, 0.205)
C_CARD    = (0.955, 0.945, 0.922)
C_WHITE   = (1.000, 1.000, 1.000)
C_AMBER   = (0.880, 0.540, 0.110)
C_AMBER_L = (0.980, 0.720, 0.260)
C_AMBER_P = (0.990, 0.955, 0.885)
C_GREEN   = (0.165, 0.560, 0.285)
C_GREEN_L = (0.340, 0.880, 0.450)
C_GREEN_P = (0.915, 0.972, 0.925)
C_RED     = (0.780, 0.210, 0.180)
C_BLUE    = (0.190, 0.430, 0.680)
C_TEXT    = (0.130, 0.135, 0.145)
C_MUTED   = (0.400, 0.415, 0.440)
C_BORDER  = (0.800, 0.775, 0.725)


def pdf_escape(s: str) -> str:
    # Keep strict WinAnsi ASCII so built-in Type1 Helvetica renders flawlessly
    s = (s.replace("\u2014", "--")
          .replace("\u2013", "-")
          .replace("\u2022", "*")
          .replace("\u2192", "->")
          .replace("\u2194", "<->")
          .replace("\u2019", "'")
          .replace("\u201c", '"')
          .replace("\u201d", '"')
          .replace("\u00d7", "x"))
    return s.replace("\\", "\\\\").replace("(", "\\(").replace(")", "\\)")


class Canvas:
    def __init__(self):
        self.ops = []

    def raw(self, s: str):
        self.ops.append(s)

    def set_fill(self, c):
        self.ops.append(f"{c[0]:.3f} {c[1]:.3f} {c[2]:.3f} rg")

    def set_stroke(self, c):
        self.ops.append(f"{c[0]:.3f} {c[1]:.3f} {c[2]:.3f} RG")

    def set_lw(self, w: float):
        self.ops.append(f"{w:.2f} w")

    def rect(self, x, y, w, h, fill=None, stroke=None, lw=1.0):
        self.ops.append("q")
        if fill is not None:
            self.set_fill(fill)
        if stroke is not None:
            self.set_stroke(stroke)
            self.set_lw(lw)
        self.ops.append(f"{x:.2f} {y:.2f} {w:.2f} {h:.2f} re")
        if fill is not None and stroke is not None:
            self.ops.append("B")
        elif fill is not None:
            self.ops.append("f")
        elif stroke is not None:
            self.ops.append("S")
        self.ops.append("Q")

    def round_rect(self, x, y, w, h, r=6.0, fill=None, stroke=None, lw=1.0):
        r = min(r, w * 0.45, h * 0.45)
        k = r * 0.55228475
        self.ops.append("q")
        if fill is not None:
            self.set_fill(fill)
        if stroke is not None:
            self.set_stroke(stroke)
            self.set_lw(lw)
        p = [
            f"{x + r:.2f} {y:.2f} m",
            f"{x + w - r:.2f} {y:.2f} l",
            f"{x + w - r + k:.2f} {y:.2f} {x + w:.2f} {y + r - k:.2f} {x + w:.2f} {y + r:.2f} c",
            f"{x + w:.2f} {y + h - r:.2f} l",
            f"{x + w:.2f} {y + h - r + k:.2f} {x + w - r + k:.2f} {y + h:.2f} {x + w - r:.2f} {y + h:.2f} c",
            f"{x + r:.2f} {y + h:.2f} l",
            f"{x + r - k:.2f} {y + h:.2f} {x:.2f} {y + h - r + k:.2f} {x:.2f} {y + h - r:.2f} c",
            f"{x:.2f} {y + r:.2f} l",
            f"{x:.2f} {y + r - k:.2f} {x + r - k:.2f} {y:.2f} {x + r:.2f} {y:.2f} c",
            "h",
        ]
        self.ops.extend(p)
        if fill is not None and stroke is not None:
            self.ops.append("B")
        elif fill is not None:
            self.ops.append("f")
        elif stroke is not None:
            self.ops.append("S")
        self.ops.append("Q")

    def circle(self, cx, cy, r, fill=None, stroke=None, lw=1.0):
        k = r * 0.55228475
        self.ops.append("q")
        if fill is not None:
            self.set_fill(fill)
        if stroke is not None:
            self.set_stroke(stroke)
            self.set_lw(lw)
        self.ops.extend([
            f"{cx + r:.2f} {cy:.2f} m",
            f"{cx + r:.2f} {cy + k:.2f} {cx + k:.2f} {cy + r:.2f} {cx:.2f} {cy + r:.2f} c",
            f"{cx - k:.2f} {cy + r:.2f} {cx - r:.2f} {cy + k:.2f} {cx - r:.2f} {cy:.2f} c",
            f"{cx - r:.2f} {cy - k:.2f} {cx - k:.2f} {cy - r:.2f} {cx:.2f} {cy - r:.2f} c",
            f"{cx + k:.2f} {cy - r:.2f} {cx + r:.2f} {cy - k:.2f} {cx + r:.2f} {cy:.2f} c",
            "h",
        ])
        if fill is not None and stroke is not None:
            self.ops.append("B")
        elif fill is not None:
            self.ops.append("f")
        elif stroke is not None:
            self.ops.append("S")
        self.ops.append("Q")

    def line(self, x1, y1, x2, y2, stroke=C_BORDER, lw=1.0):
        self.ops.append("q")
        self.set_stroke(stroke)
        self.set_lw(lw)
        self.ops.append(f"{x1:.2f} {y1:.2f} m {x2:.2f} {y2:.2f} l S")
        self.ops.append("Q")

    def polyline(self, pts, stroke=C_AMBER, lw=1.2, close=False, fill=None):
        if len(pts) < 2:
            return
        self.ops.append("q")
        if fill is not None:
            self.set_fill(fill)
        if stroke is not None:
            self.set_stroke(stroke)
            self.set_lw(lw)
        self.ops.append(f"{pts[0][0]:.2f} {pts[0][1]:.2f} m")
        for px, py in pts[1:]:
            self.ops.append(f"{px:.2f} {py:.2f} l")
        if close:
            self.ops.append("h")
        if fill is not None and stroke is not None:
            self.ops.append("B")
        elif fill is not None:
            self.ops.append("f")
        else:
            self.ops.append("S")
        self.ops.append("Q")

    def text(self, x, y, s, size=10, font="F1", color=C_TEXT, align="left"):
        esc = pdf_escape(s)
        # Approximate Helvetica character width for right/center alignment
        avg = 0.54 if font in ("F1", "F2") else 0.60
        w_est = len(s) * size * avg
        if align == "center":
            x -= w_est * 0.5
        elif align == "right":
            x -= w_est
        self.ops.append("q")
        self.set_fill(color)
        self.ops.append(f"BT /{font} {size:.1f} Tf 1 0 0 1 {x:.2f} {y:.2f} Tm ({esc}) Tj ET")
        self.ops.append("Q")

    def wrapped_text(self, x, y, text, max_chars, size=9.5, leading=13.5, font="F1", color=C_TEXT):
        words = text.split()
        lines = []
        cur = ""
        for w in words:
            if not cur:
                cur = w
            elif len(cur) + 1 + len(w) <= max_chars:
                cur += " " + w
            else:
                lines.append(cur)
                cur = w
        if cur:
            lines.append(cur)
        cy = y
        for ln in lines:
            self.text(x, cy, ln, size=size, font=font, color=color)
            cy -= leading
        return cy

    def pill(self, x, y, w, h, label, bg=C_AMBER, fg=C_WHITE, size=8.5):
        self.round_rect(x, y, w, h, r=h * 0.45, fill=bg)
        self.text(x + w * 0.5, y + (h - size) * 0.5 + 1.2, label, size=size, font="F2", color=fg, align="center")

    def bytes_data(self) -> bytes:
        return ("\n".join(self.ops) + "\n").encode("ascii")


def draw_page_chrome(cv: Canvas, page_num: int, total_pages: int, subtitle: str):
    cv.rect(0, 0, PAGE_W, PAGE_H, fill=C_PAPER)
    # Top header banner
    cv.rect(0, PAGE_H - 76, PAGE_W, 76, fill=C_DARK)
    cv.rect(0, PAGE_H - 79, PAGE_W, 3, fill=C_AMBER_L)
    cv.text(44, PAGE_H - 36, "FALLOUT: NEW VEGAS  --  SONY PSP EDITION", size=16.5, font="F2", color=C_AMBER_L)
    cv.text(44, PAGE_H - 56, subtitle, size=10.0, font="F1", color=(0.86, 0.87, 0.89))
    cv.pill(PAGE_W - 118, PAGE_H - 54, 74, 20, "v0.23.2 WIP", bg=C_AMBER, fg=C_WHITE, size=8.5)

    # Bottom footer
    cv.line(44, 40, PAGE_W - 44, 40, stroke=C_BORDER, lw=0.8)
    cv.text(44, 24, "fnv-psp (Open Source MIT)  |  PSP-2000/3000 (64 MB RAM, 30 FPS)  |  AI-Assisted Work In Progress",
            size=7.8, font="F1", color=C_MUTED)
    cv.text(PAGE_W - 44, 24, f"Page {page_num} of {total_pages}", size=8.2, font="F2", color=C_DARK, align="right")


def draw_psp_diagram(cv: Canvas, cx: float, cy: float):
    """Draw a clean vector Sony PSP-2000/3000 silhouette with labeled button callouts."""
    # Outer shell dimensions
    bw, bh = 336.0, 146.0
    x0, y0 = cx - bw / 2, cy - bh / 2

    # L & R Triggers protruding from top corners
    cv.round_rect(x0 + 18, y0 + bh - 6, 62, 16, r=6, fill=C_GREEN, stroke=C_DARK, lw=1.2)
    cv.round_rect(x0 + bw - 80, y0 + bh - 6, 62, 16, r=6, fill=C_AMBER, stroke=C_DARK, lw=1.2)
    cv.text(x0 + 49, y0 + bh + 0.5, "L", size=9.5, font="F2", color=C_WHITE, align="center")
    cv.text(x0 + bw - 49, y0 + bh + 0.5, "R", size=9.5, font="F2", color=C_WHITE, align="center")

    # Main PSP rounded oval-ish body
    cv.round_rect(x0, y0, bw, bh, r=52, fill=C_DARK, stroke=(0.35, 0.37, 0.40), lw=2.0)
    cv.round_rect(x0 + 6, y0 + 6, bw - 12, bh - 12, r=46, stroke=(0.24, 0.26, 0.29), lw=1.0)

    # 480x272 LCD Screen Bezel & Mini HUD Mockup
    sw, sh = 176.0, 100.0
    sx, sy = cx - sw / 2, cy - sh / 2 + 6
    cv.rect(sx - 3, sy - 3, sw + 6, sh + 6, fill=(0.05, 0.06, 0.07), stroke=(0.35, 0.37, 0.40), lw=1.0)
    # Mojave twilight sky & sand inside screen
    cv.rect(sx, sy + sh * 0.44, sw, sh * 0.56, fill=(0.48, 0.36, 0.24))
    cv.rect(sx, sy, sw, sh * 0.44, fill=(0.64, 0.50, 0.34))
    # Mini authentic FNV Mojave Amber HUD corners inside screen
    cv.line(sx + 5, sy + 18, sx + 52, sy + 18, stroke=C_AMBER_L, lw=0.7)
    cv.rect(sx + 7, sy + 11, 36, 4, fill=C_AMBER_L)
    cv.rect(sx + 7, sy + 5, 42, 3, fill=(0.55, 0.36, 0.14))
    cv.line(sx + sw - 52, sy + 18, sx + sw - 5, sy + 18, stroke=C_AMBER_L, lw=0.7)
    cv.rect(sx + sw - 46, sy + 11, 38, 4, fill=C_AMBER_L)
    cv.text(cx, sy + sh - 10, "[ HIDDEN ]", size=4.6, font="F2", color=C_AMBER_L, align="center")
    # Over-the-shoulder courier silhouette + crosshair
    cv.rect(sx + sw * 0.34, sy + 18, 12, 24, fill=(0.14, 0.28, 0.56))
    cv.circle(sx + sw * 0.34 + 6, sy + 46, 5, fill=(0.82, 0.68, 0.56))
    cv.line(sx + sw * 0.52 - 5, sy + sh * 0.52, sx + sw * 0.52 + 5, sy + sh * 0.52, stroke=C_AMBER_L, lw=0.8)
    cv.line(sx + sw * 0.52, sy + sh * 0.52 - 5, sx + sw * 0.52, sy + sh * 0.52 + 5, stroke=C_AMBER_L, lw=0.8)
    cv.text(cx, sy + sh * 0.68, "480 x 272 THIRD-PERSON", size=6.8, font="F2", color=C_WHITE, align="center")

    # Left D-Pad
    dx, dy = x0 + 42, cy + 20
    cv.round_rect(dx - 6, dy + 5, 12, 14, r=2, fill=C_DARK2, stroke=C_AMBER_L, lw=0.8)
    cv.round_rect(dx - 6, dy - 19, 12, 14, r=2, fill=C_DARK2, stroke=C_AMBER_L, lw=0.8)
    cv.round_rect(dx - 19, dy - 6, 14, 12, r=2, fill=C_DARK2, stroke=C_AMBER_L, lw=0.8)
    cv.round_rect(dx + 5, dy - 6, 14, 12, r=2, fill=C_DARK2, stroke=C_AMBER_L, lw=0.8)

    # Analog Nub (bottom-left)
    nx, ny = x0 + 45, cy - 32
    cv.circle(nx, ny, 14, fill=(0.24, 0.26, 0.30), stroke=C_AMBER_L, lw=1.2)
    cv.circle(nx, ny, 8, fill=(0.32, 0.34, 0.38))

    # Right Face Buttons (Triangle, Circle, Cross, Square)
    fx, fy = x0 + bw - 42, cy + 8
    # Triangle (top)
    cv.circle(fx, fy + 20, 9.5, fill=C_DARK2, stroke=C_GREEN_L, lw=0.9)
    cv.polyline([(fx, fy + 24.5), (fx - 4.5, fy + 16.5), (fx + 4.5, fy + 16.5)], stroke=C_GREEN_L, lw=1.1, close=True)
    # Circle (right)
    cv.circle(fx + 20, fy, 9.5, fill=C_DARK2, stroke=(0.95, 0.42, 0.40), lw=0.9)
    cv.circle(fx + 20, fy, 4.5, stroke=(0.95, 0.42, 0.40), lw=1.1)
    # Cross (bottom)
    cv.circle(fx, fy - 20, 9.5, fill=C_DARK2, stroke=(0.45, 0.68, 0.96), lw=0.9)
    cv.line(fx - 4, fy - 24, fx + 4, fy - 16, stroke=(0.45, 0.68, 0.96), lw=1.1)
    cv.line(fx - 4, fy - 16, fx + 4, fy - 24, stroke=(0.45, 0.68, 0.96), lw=1.1)
    # Square (left)
    cv.circle(fx - 20, fy, 9.5, fill=C_DARK2, stroke=(0.90, 0.56, 0.82), lw=0.9)
    cv.rect(fx - 24, fy - 4, 8, 8, stroke=(0.90, 0.56, 0.82), lw=1.1)

    # Bottom Bar: SELECT & START
    sel_x, sel_y = cx + 26, y0 + 12
    sta_x, sta_y = cx + 62, y0 + 12
    cv.round_rect(sel_x - 14, sel_y - 4, 28, 9, r=4, fill=C_GREEN, stroke=C_WHITE, lw=0.7)
    cv.round_rect(sta_x - 14, sta_y - 4, 28, 9, r=4, fill=C_AMBER, stroke=C_WHITE, lw=0.7)
    cv.text(sel_x, sel_y - 1.5, "SEL", size=5.8, font="F2", color=C_WHITE, align="center")
    cv.text(sta_x, sta_y - 1.5, "STA", size=5.8, font="F2", color=C_WHITE, align="center")

    # ---- CALLOUT LEADER LINES & LABELS (Generous spacing, zero overlap) ----
    # Top-Left: L-Trigger -> V.A.T.S.
    cv.polyline([(x0 + 49, y0 + bh + 10), (x0 + 49, y0 + bh + 34), (x0 - 20, y0 + bh + 34)], stroke=C_GREEN, lw=1.3)
    cv.round_rect(44, y0 + bh + 20, 178, 30, r=5, fill=C_GREEN_P, stroke=C_GREEN, lw=1.1)
    cv.text(52, y0 + bh + 38, "L-TRIGGER: V.A.T.S. MODE", size=8.8, font="F2", color=C_GREEN)
    cv.text(52, y0 + bh + 26, "Freeze combat, target limbs & queue AP", size=7.5, font="F1", color=C_TEXT)

    # Top-Right: R-Trigger -> FIRE
    cv.polyline([(x0 + bw - 49, y0 + bh + 10), (x0 + bw - 49, y0 + bh + 34), (x0 + bw + 20, y0 + bh + 34)], stroke=C_AMBER, lw=1.3)
    cv.round_rect(PAGE_W - 222, y0 + bh + 20, 178, 30, r=5, fill=C_AMBER_P, stroke=C_AMBER, lw=1.1)
    cv.text(PAGE_W - 214, y0 + bh + 38, "R-TRIGGER: FIRE / CONFIRM", size=8.8, font="F2", color=C_AMBER)
    cv.text(PAGE_W - 214, y0 + bh + 26, "Shoot weapon (No ADS!) / Confirm menus", size=7.5, font="F1", color=C_TEXT)

    # Left Middle: D-Pad
    cv.polyline([(dx - 20, dy), (128, dy)], stroke=C_DARK, lw=1.1)
    cv.round_rect(44, dy - 18, 86, 40, r=5, fill=C_CARD, stroke=C_BORDER, lw=1.0)
    cv.text(50, dy + 10, "D-PAD", size=8.5, font="F2", color=C_DARK)
    cv.text(50, dy - 1, "Actions / Menus", size=7.3, font="F1", color=C_TEXT)
    cv.text(50, dy - 11, "V.A.T.S. Select", size=7.3, font="F1", color=C_MUTED)

    # Left Bottom: Analog Nub (clear of PSP lower-left body curve)
    cv.polyline([(nx - 10, ny - 10), (nx - 26, ny - 44), (170, ny - 44)], stroke=C_DARK, lw=1.1)
    cv.round_rect(44, ny - 62, 146, 34, r=5, fill=C_CARD, stroke=C_AMBER, lw=1.0)
    cv.text(52, ny - 40, "ANALOG NUB: MOVEMENT", size=8.3, font="F2", color=C_DARK)
    cv.text(52, ny - 52, "Full 360-deg walk & strafe", size=7.5, font="F1", color=C_TEXT)

    # Right Middle: Face Buttons
    cv.polyline([(fx + 29, fy), (PAGE_W - 130, fy)], stroke=C_DARK, lw=1.1)
    cv.round_rect(PAGE_W - 130, fy - 24, 86, 52, r=5, fill=C_CARD, stroke=C_BORDER, lw=1.0)
    cv.text(PAGE_W - 124, fy + 16, "FACE BUTTONS", size=8.0, font="F2", color=C_DARK)
    cv.text(PAGE_W - 124, fy + 4, "Peace Walker:", size=7.1, font="F2", color=C_AMBER)
    cv.text(PAGE_W - 124, fy - 6, "Camera Orbit", size=7.1, font="F1", color=C_TEXT)
    cv.text(PAGE_W - 124, fy - 17, "Other: Actions", size=7.1, font="F1", color=C_MUTED)

    # Bottom Center-Left: SELECT -> Pip-Boy 3000
    cv.polyline([(sel_x, sel_y - 5), (sel_x, y0 - 30), (266, y0 - 30)], stroke=C_GREEN, lw=1.2)
    cv.round_rect(206, y0 - 52, 160, 32, r=5, fill=C_GREEN_P, stroke=C_GREEN, lw=1.0)
    cv.text(214, y0 - 32, "SELECT: PIP-BOY 3000", size=8.4, font="F2", color=C_GREEN)
    cv.text(214, y0 - 44, "Stats/Items/Data/Map/Radio & LvlUp", size=7.2, font="F1", color=C_TEXT)

    # Bottom Right: START -> Pause / Save
    cv.polyline([(sta_x, sta_y - 5), (sta_x, y0 - 20), (412, y0 - 20), (412, y0 - 30)], stroke=C_AMBER, lw=1.2)
    cv.round_rect(384, y0 - 52, 184, 32, r=5, fill=C_AMBER_P, stroke=C_AMBER, lw=1.0)
    cv.text(392, y0 - 32, "START: PAUSE / SAVE MENU", size=8.4, font="F2", color=C_AMBER)
    cv.text(392, y0 - 44, "Save Slot 0, Load Game, Return Title", size=7.2, font="F1", color=C_TEXT)


def build_page_1() -> Canvas:
    cv = Canvas()
    draw_page_chrome(cv, 1, 4, "Official Controls, HUD & Mojave Survival Guide  --  Hardware Overview")

    # Intro callout box
    cv.round_rect(44, 616, PAGE_W - 88, 78, r=7, fill=C_CARD, stroke=C_BORDER, lw=1.0)
    cv.text(58, 675, "DESIGNED FOR THE SONY PSP-2000 / 3000 SINGLE-NUB HARDWARE", size=10.5, font="F2", color=C_DARK)
    cv.wrapped_text(
        58, 658,
        "Fallout: New Vegas PSP reimagines Mojave combat and exploration around the PSP's single analog nub and "
        "480x272 screen. First-person mode and Aim-Down-Sights (ADS) are removed in favor of a tight over-the-shoulder "
        "third-person camera, instant R-Trigger hip-fire with tunable soft aim-assist, and L-Trigger V.A.T.S.",
        106, size=8.6, leading=12.4, color=C_TEXT
    )

    # Center Hardware Diagram
    draw_psp_diagram(cv, PAGE_W / 2, 434)

    # 3 Core Design Cards along bottom
    card_y = 66
    card_h = 198
    card_w = (PAGE_W - 88 - 24) / 3.0
    cards = [
        (
            "1. THIRD-PERSON ONLY",
            C_AMBER,
            C_AMBER_P,
            "No First-Person Mode",
            "Locked over-the-shoulder framing gives clear spatial awareness around Goodsprings, Primm, Novac, Boulder City, and The Strip while keeping frame pacing at a smooth 30 FPS."
        ),
        (
            "2. R = FIRE (NO ADS)",
            C_DARK,
            C_CARD,
            "Soft Aim-Assist Combat",
            "Aim-Down-Sights zoom is removed so you never fight a second stick. Hold or tap R-Trigger to fire; soft aim-assist (0-100%, default 65%) gently locks center-screen targets."
        ),
        (
            "3. L = INSTANT V.A.T.S.",
            C_GREEN,
            C_GREEN_P,
            "Tactical Body-Part Queue",
            "Tap L-Trigger anytime in combat to freeze time, inspect 3D-projected hit percentages for Head, Torso, Arms, and Legs, check Cover Line-of-Sight, and queue AP shots."
        ),
    ]
    for i, (title, accent, bg, sub, body) in enumerate(cards):
        cx = 44 + i * (card_w + 12)
        cv.round_rect(cx, card_y, card_w, card_h, r=7, fill=bg, stroke=accent, lw=1.2)
        cv.round_rect(cx, card_y + card_h - 28, card_w, 28, r=7, fill=accent)
        cv.rect(cx, card_y + card_h - 28, card_w, 10, fill=accent)
        cv.text(cx + 10, card_y + card_h - 18, title, size=9.2, font="F2", color=C_WHITE)
        cv.text(cx + 10, card_y + card_h - 46, sub, size=9.0, font="F2", color=C_DARK)
        cv.wrapped_text(cx + 10, card_y + card_h - 62, body, 29, size=8.4, leading=12.4, color=C_TEXT)

    return cv


def build_page_2() -> Canvas:
    cv = Canvas()
    draw_page_chrome(cv, 2, 4, "Control Presets Comparison  --  Peace Walker, Resistance & Classic TPS")

    cv.text(44, 686, "CHOOSE YOUR PSP CONTROL PRESET", size=12.5, font="F2", color=C_DARK)
    cv.wrapped_text(
        44, 668,
        "Select your preferred control preset in FNV PSP Builder.app (UI & Controls tab) before exporting, "
        "or edit data/psp_controls.cfg on your Memory Stick at any time. All 3 presets keep Analog Nub = Move, "
        "R-Trigger = Fire, L-Trigger = V.A.T.S., SELECT = Pip-Boy 3000, and START = Pause/Save.",
        98, size=8.8, leading=12.5, color=C_TEXT
    )

    # Preset comparison table
    tx = 44.0
    tw = PAGE_W - 88.0
    cols = [118.0, 136.0, 136.0, 134.0]
    headers = ["ACTION", "PEACE WALKER (DEFAULT)", "RESISTANCE: RETRIBUTION", "CLASSIC TPS (D-PAD CAM)"]
    rows = [
        ("Move / Strafe",       "Analog Nub",              "Analog Nub",              "Analog Nub"),
        ("Camera Look / Orbit", "Face Buttons (Sq/Ci/Tr/X)","D-Pad Left / Right",     "D-Pad Up/Down/Left/Right"),
        ("Fire Weapon",         "R-Trigger (Hold / Tap)",  "R-Trigger (Hold / Tap)",  "R-Trigger (Hold / Tap)"),
        ("V.A.T.S. Toggle",     "L-Trigger",               "L-Trigger",               "L-Trigger"),
        ("Reload Weapon",       "D-Pad Left",              "Square Button",           "Square Button"),
        ("Interact / Talk/Door","D-Pad Right",             "Cross (X) Button",        "Cross (X) near prompt"),
        ("Use Stimpak",         "D-Pad Up",                "D-Pad Up",                "Pip-Boy ITEMS -> Up"),
        ("Crouch / Sneak",      "D-Pad Down",              "Pip-Boy / Cover",         "Circle Button"),
        ("Jump",                "Auto-step / Cover",       "Circle Button",           "Cross (X) when open"),
        ("Swap Weapon",         "Pip-Boy ITEMS -> Down",   "Triangle Button",         "Triangle Button"),
        ("Pip-Boy / Level-Up",  "SELECT Button",           "SELECT Button",           "SELECT Button"),
        ("Pause / Save / Load", "START Button",            "START Button",            "START Button"),
    ]

    ty = 612.0
    rh = 24.0
    # Header row
    cv.round_rect(tx, ty, tw, 26, r=5, fill=C_DARK)
    cx = tx
    for i, h in enumerate(headers):
        col_c = C_AMBER_L if i == 1 else C_WHITE
        cv.text(cx + 8, ty + 9, h, size=8.2, font="F2", color=col_c)
        cx += cols[i]

    for r_idx, row in enumerate(rows):
        ry = ty - (r_idx + 1) * rh
        bg = C_CARD if (r_idx % 2 == 0) else C_WHITE
        cv.rect(tx, ry, tw, rh, fill=bg, stroke=C_BORDER, lw=0.5)
        cx = tx
        for c_idx, val in enumerate(row):
            font = "F2" if c_idx == 0 else "F1"
            col = C_DARK if c_idx == 0 else C_TEXT
            if c_idx == 1 and r_idx in (1, 2, 3):
                col = C_AMBER
                font = "F2"
            cv.text(cx + 8, ry + 8, val, size=8.2, font=font, color=col)
            cx += cols[c_idx]
            if c_idx < len(cols) - 1:
                cv.line(cx, ry, cx, ry + rh, stroke=C_BORDER, lw=0.4)

    # Preset Recommendation & Tuning section
    by = 292.0
    cv.text(44, by, "TUNING & PRESET RECOMMENDATIONS", size=11.0, font="F2", color=C_DARK)

    tips = [
        ("Peace Walker (Recommended for Most Players)", C_AMBER,
         "Inspired by Metal Gear Solid: Peace Walker and Syphon Filter on PSP. Your left thumb stays on the Analog Nub "
         "to strafe while your right thumb smoothly orbits the camera with Square/Circle/Triangle/Cross."),
        ("Resistance: Retribution (Fast Action / Soft Lock)", C_BLUE,
         "Great if you prefer standard PlayStation face buttons for Reload (Square), Interact (Cross), Swap (Triangle), "
         "and Jump (Circle). Pair with 75-85% Soft Aim Assist so D-Pad turning feels effortless."),
        ("Classic TPS & Customizing data/psp_controls.cfg", C_GREEN,
         "Full 4-way D-Pad camera orbit with face-button actions. You can edit data/psp_controls.cfg directly on your "
         "Memory Stick to tune camera_sensitivity (0.5-2.5), aim_assist (0-100), invert_y (0/1), or hud_theme (amber/green/white)."),
    ]
    cy_box = by - 70
    for title, acc, desc in tips:
        cv.round_rect(44, cy_box, PAGE_W - 88, 60, r=6, fill=C_CARD, stroke=acc, lw=1.0)
        cv.rect(44, cy_box, 5, 60, fill=acc)
        cv.text(58, cy_box + 42, title, size=9.2, font="F2", color=acc)
        cv.wrapped_text(58, cy_box + 27, desc, 108, size=8.2, leading=11.8, color=C_TEXT)
        cy_box -= 68

    return cv


def build_page_3() -> Canvas:
    cv = Canvas()
    draw_page_chrome(cv, 3, 4, "V.A.T.S. Combat, Pip-Boy 3000, Dialogue, Barter & Level-Up Controls")

    col_w = (PAGE_W - 88 - 16) / 2.0
    lx = 44.0
    rx = 44.0 + col_w + 16.0

    def draw_box(x, y, w, h, title, accent, bg, items):
        cv.round_rect(x, y, w, h, r=7, fill=bg, stroke=accent, lw=1.1)
        cv.round_rect(x, y + h - 24, w, 24, r=7, fill=accent)
        cv.rect(x, y + h - 24, w, 9, fill=accent)
        cv.text(x + 10, y + h - 15.5, title, size=9.0, font="F2", color=C_WHITE)
        cy = y + h - 40
        for key, desc in items:
            cv.pill(x + 10, cy - 3, 74, 15, key, bg=C_DARK, fg=C_AMBER_L, size=7.1)
            cy_next = cv.wrapped_text(x + 92, cy + 1.5, desc, 34, size=7.9, leading=10.6, color=C_TEXT)
            cy = min(cy - 19, cy_next - 5.5)

    # Top-Left: V.A.T.S. & Enemy Limb Crippling
    draw_box(lx, 456, col_w, 236, "V.A.T.S., LIMB CRIPPLING & STEALTH", C_GREEN, C_GREEN_P, [
        ("L-TRIGGER",   "Open or cancel V.A.T.S. time-freeze (auto-locks nearest hostile)."),
        ("D-PAD L / R", "Cycle active hostiles; [U/D] picks Head, Torso, L/R Arm, L/R Leg."),
        ("R-TRIGGER",   "Queue shots (up to 6). Green brackets = Clear; Red = Cover blocked."),
        ("CRIPPLE",     "Leg 0 = 0.5x speed; Arm 0 = 0.5x accuracy; Head 0 = 1.35x dmg!"),
        ("STEALTH",     "Scored by time of day, nearby LIGH lamps, flashlight & Stealth Boy."),
        ("COMP WHEEL",  "Talk to Companion -> Wheel: press [L] for Trade Gear (auto-equips!)."),
    ])

    # Top-Right: Dialogue, CTDA Skill Checks & Barter
    draw_box(rx, 456, col_w, 236, "DIALOGUE, CTDA CHECKS & BARTER", C_AMBER, C_AMBER_P, [
        ("INTERACT",    "Talk to NPCs, loot CONT/LVLI containers, enter doors, disarm mines."),
        ("D-PAD U / D", "Scroll up to 8 CTDA-filtered dialogue options or Barter vendor stock."),
        ("R / INTERACT","Choose line, run 13-skill check, buy gear, or place/disarm landmine."),
        ("L / SELECT",  "Exit Dialogue or Barter; [L] inside Companion Wheel toggles Trade."),
        ("CHEMS/FIX",   "8 Chems (Jet/Turbo slow-mo, Stealth Boy, Psycho) + Fixer & Doc cure."),
        ("DOC CARE",    "Doc Mitchell heals 100% HP, cures crippled limbs, rads & addictions."),
    ])

    # Middle-Full: 5-Tab Pip-Boy 3000 Reference
    py = 224.0
    ph = 216.0
    cv.round_rect(44, py, PAGE_W - 88, ph, r=7, fill=C_CARD, stroke=C_DARK, lw=1.2)
    cv.round_rect(44, py + ph - 25, PAGE_W - 88, 25, r=7, fill=C_DARK)
    cv.rect(44, py + ph - 25, PAGE_W - 88, 9, fill=C_DARK)
    cv.text(54, py + ph - 16.5, "PIP-BOY 3000  (PRESS [SELECT] TO OPEN / CLOSE  |  [D-PAD LEFT/RIGHT] TO SWITCH TABS)",
            size=8.6, font="F2", color=C_AMBER_L)

    tabs = [
        ("1. STATS",  C_GREEN, "3 Subtabs ([D-Pad Up/Down]): (a) CND / 6 Limbs / Weather / Hardcore H2O/FOD/SLP/HoT ([Up]=Stimpak, [Act]=Wait, [L]=Light), (b) S.P.E.C.I.A.L. & 13 Skills, (c) Factions & Perks."),
        ("2. ITEMS",  C_AMBER, "Up to 96 Items, 48 Weapons & 28 Armors! [U/D] scroll, [R] Use Chem/Mine/Food/Equip, [Tri] Mod, [L] Armor, [Reload] Repair. Crouch near mines to Disarm!"),
        ("3. DATA",   C_BLUE,  "View Star Caps, Caravan Wins, Notes Codex & up to 64 Quests (Act I-III, Vaults, all 5 DLCs & GRA). [Up/Down] scroll & [R/Act] track active quest."),
        ("4. MAP",    C_AMBER, "Interactive 2D 2.4km Mojave tactical map (32 hubs, I-15/US-95 routes, [Q] target) + Sierra Madre, Zion, Big MT & Divide Fast Travel. [Up/Down] pick, [R] Travel."),
        ("5. RADIO",  C_DARK,  "6 Stations: Dynamic Base+5 DLC Score, Radio New Vegas (+Mr. New Vegas DJ), Mojave Music, Black Mountain (+Tabitha DJ), Mysterious Broadcast (OWB) & Sierra Madre (DM)! [Triangle] skips; full Base+DLC voices via 333 MHz ME."),
    ]
    ty_p = py + ph - 44
    for tname, tcol, tdesc in tabs:
        cv.pill(54, ty_p - 2, 68, 16, tname, bg=tcol, fg=C_WHITE, size=7.8)
        cv.wrapped_text(132, ty_p + 3, tdesc, 88, size=7.8, leading=10.6, color=C_TEXT)
        ty_p -= 34

    # Bottom: Level-Up & Pause/Save cards
    draw_box(lx, 56, col_w, 152, "LEVEL-UP (SKILLS & 48 PERKS)", C_GREEN, C_WHITE, [
        ("SELECT",      "When 'LEVEL UP READY!' appears on HUD, press SELECT to open Level-Up."),
        ("SKILLS",      "Spend (10 + INT/2) points (+2 Educated) across 13 FNV skills."),
        ("48 PERKS",    "Every 2 levels, scroll & pick from 48 live Perks (Sniper, Chemist...)."),
    ])
    draw_box(rx, 56, col_w, 152, "PAUSE, HW PERF MONITOR & SAVE V12", C_DARK, C_WHITE, [
        ("L+R+SELECT",  "3-Pipeline HW Perf: HW-SKIN draws, LIGH count, LOD chunks & VFPU4-7."),
        ("RUNTIME CFG", "START -> Graphics, FOV, Weather, CPU 333/222 MHz (fnv_psp.cfg)."),
        ("SAVE V12",    "START -> Save/Load (AutoSave + Slots 1-3) on ms0:/PSP/SAVEDATA/."),
    ])

    return cv


def build_page_4() -> Canvas:
    cv = Canvas()
    draw_page_chrome(cv, 4, 4, "480x272 HUD Breakdown, Act I Mojave Trail & PSP Installation")

    # Annotated 480x272 HUD Diagram
    cv.text(44, 688, "ANNOTATED 480 x 272 PSP HUD LAYOUT", size=11.5, font="F2", color=C_DARK)
    hx, hy, hw, hh = 64.0, 494.0, 326.0, 184.0
    cv.round_rect(hx - 4, hy - 4, hw + 8, hh + 8, r=8, fill=C_DARK)
    cv.rect(hx, hy + hh * 0.45, hw, hh * 0.55, fill=(0.45, 0.34, 0.23))
    cv.rect(hx, hy, hw, hh * 0.45, fill=(0.58, 0.44, 0.30))

    # Top-left borderless location + quest objective (1)
    cv.text(hx + 8, hy + hh - 13, "GOODSPRINGS", size=6.6, font="F2", color=C_AMBER_L)
    cv.text(hx + 8, hy + hh - 21, "ASK VICTOR IN GOODSPRINGS", size=5.1, font="F1", color=C_WHITE)

    # Top-center stealth & target enemy HP bar (2)
    cv.text(hx + hw / 2, hy + hh - 12, "[ HIDDEN ]", size=6.0, font="F2", color=C_AMBER_L, align="center")
    cv.rect(hx + hw / 2 - 44, hy + hh - 21, 88, 5, fill=(0.15, 0.11, 0.07), stroke=C_AMBER_L, lw=0.6)
    cv.rect(hx + hw / 2 - 42, hy + hh - 20, 62, 3, fill=C_AMBER_L)

    # Top-right compact telemetry (3)
    cv.text(hx + hw - 8, hy + hh - 13, "30 FPS  LVL 2", size=6.0, font="F2", color=C_AMBER_L, align="right")
    cv.text(hx + hw - 8, hy + hh - 21, "XP:250 CAPS:185", size=5.2, font="F1", color=C_WHITE, align="right")

    # Rep toast (4)
    cv.line(hx + 8, hy + hh - 30, hx + 96, hy + hh - 30, stroke=C_AMBER_L, lw=0.7)
    cv.text(hx + 8, hy + hh - 37, "GOODSPRINGS: LIKED", size=5.4, font="F2", color=C_AMBER_L)

    # Crosshair + Interact Prompt (5)
    cv.line(hx + hw / 2 - 7, hy + hh / 2, hx + hw / 2 + 7, hy + hh / 2, stroke=C_AMBER_L, lw=1.0)
    cv.line(hx + hw / 2, hy + hh / 2 - 7, hx + hw / 2, hy + hh / 2 + 7, stroke=C_AMBER_L, lw=1.0)
    cv.text(hx + hw / 2, hy + 49, "[D-RIGHT] ENTER: PROSPECTOR SALOON", size=5.4, font="F2", color=C_AMBER_L, align="center")

    # Bottom-Left authentic FNV open amber bracket: HP tick bar + integrated Compass (6)
    cv.polyline([(hx + 6, hy + 40), (hx + 6, hy + 6), (hx + 106, hy + 6)], stroke=C_AMBER_L, lw=1.0)
    cv.text(hx + 10, hy + 33, "HP  180/220  STIM:3", size=5.5, font="F2", color=C_AMBER_L)
    for ti in range(16):
        cv.rect(hx + 10 + ti * 5.2, hy + 23, 3.6, 6, fill=C_AMBER_L if ti < 13 else (0.28, 0.20, 0.12))
    cv.text(hx + 10, hy + 11, "W    NW   N   NE   E", size=5.4, font="F2", color=C_AMBER_L)
    cv.rect(hx + 70, hy + 17, 3.5, 3.5, fill=C_RED)
    cv.rect(hx + 44, hy + 17, 3.5, 3.5, fill=C_AMBER_L)

    # Bottom-Right authentic FNV open amber bracket: Unified Amber AP tick bar + Ammo/CND (7)
    cv.polyline([(hx + hw - 106, hy + 6), (hx + hw - 6, hy + 6), (hx + hw - 6, hy + 40)], stroke=C_AMBER_L, lw=1.0)
    cv.text(hx + hw - 10, hy + 33, "AP [L]VATS  13/60", size=5.5, font="F2", color=C_AMBER_L, align="right")
    for ti in range(16):
        cv.rect(hx + hw - 94 + ti * 5.2, hy + 23, 3.6, 6, fill=C_AMBER_L if ti < 14 else (0.28, 0.20, 0.12))
    cv.text(hx + hw - 10, hy + 11, "9MM PISTOL  CND 92%", size=5.4, font="F1", color=C_WHITE, align="right")

    # Numbered badges next to HUD elements
    badges = [
        (hx + 2, hy + hh - 10, "1"),
        (hx + hw / 2, hy + hh - 3, "2"),
        (hx + hw - 2, hy + hh - 10, "3"),
        (hx + 104, hy + hh - 34, "4"),
        (hx + hw / 2 + 80, hy + 51, "5"),
        (hx + 2, hy + 22, "6"),
        (hx + hw - 2, hy + 22, "7"),
    ]
    for bx, by, num in badges:
        cv.circle(bx, by, 7.5, fill=C_AMBER, stroke=C_WHITE, lw=0.9)
        cv.text(bx, by - 2.8, num, size=7.8, font="F2", color=C_WHITE, align="center")

    # Legend to right of HUD diagram
    leg_x = hx + hw + 20
    leg_y = hy + hh - 6
    legend = [
        ("1", "Active Cell & Tracked Quest Objective"),
        ("2", "Sneak [HIDDEN/DANGER] & Target HP Bar"),
        ("3", "Live FPS, Level, XP & Bottle Caps"),
        ("4", "Faction Reputation & Level-Up Toast"),
        ("5", "Context Prompt (Doors, NPCs, Loot)"),
        ("6", "Amber HP Ticks, Stims & Integrated Compass"),
        ("7", "Amber AP Ticks, Clip/Ammo & Weapon CND"),
    ]
    for num, txt in legend:
        cv.circle(leg_x + 6, leg_y - 2, 6.5, fill=C_DARK)
        cv.text(leg_x + 6, leg_y - 4.8, num, size=7.2, font="F2", color=C_AMBER_L, align="center")
        cv.wrapped_text(leg_x + 17, leg_y, txt, 24, size=7.8, leading=10.0, color=C_TEXT)
        leg_y -= 25.5

    # Act I Mojave Storyline Route Banner
    sy = 330.0
    cv.round_rect(44, sy, PAGE_W - 88, 142, r=7, fill=C_CARD, stroke=C_AMBER, lw=1.1)
    cv.text(56, sy + 122, "OPEN-WORLD MOJAVE TRAIL  (WALK I-15 / US-95 FREELY OR FAST TRAVEL VIA [SELECT] MAP)", size=9.2, font="F2", color=C_DARK)

    stops = [
        ("1. DOC MITCHELL", "Wake up, heal, step outside into Goodsprings."),
        ("2. GOODSPRINGS",  "Talk to Victor & Sunny; fight Joe Cobb's Powder Gangers."),
        ("3. PRIMM (I-15)", "Ask Johnson Nash; reprogram Primm Slimm in Vikki & Vance."),
        ("4. NOVAC",        "Beneath Dinky the T-Rex: ask Manny; buy That Gun from Cliff."),
        ("5. BOULDER CITY", "Negotiate Speech 35 truce with Jessup (or clear Khan ruins)."),
        ("6. THE STRIP",    "Tops (Benny -> Platinum Chip) -> Lucky 38 (Mr. House / Yes Man)!"),
    ]
    for i, (st_t, st_d) in enumerate(stops):
        col = i % 2
        row = i // 2
        sx = 56 + col * 260
        ry = sy + 96 - row * 34
        cv.pill(sx, ry - 2, 94, 15, st_t, bg=C_DARK if i < 5 else C_GREEN, fg=C_AMBER_L if i < 5 else C_WHITE, size=7.2)
        cv.wrapped_text(sx + 100, ry + 3, st_d, 28, size=7.7, leading=10.2, color=C_TEXT)

    # Bottom Box: PSP Export Formats & Memory Stick Copy Paths
    iy = 62.0
    cv.round_rect(44, iy, PAGE_W - 88, 250, r=7, fill=C_DARK, stroke=C_AMBER_L, lw=1.2)
    cv.text(58, iy + 228, "INSTALLING ON SONY PSP-2000 / 3000 & PPSSPP  (FOLDER, .ISO, .CSO & .ZSO)", size=10.0, font="F2", color=C_AMBER_L)

    install_rows = [
        ("Memory Stick Folder",    "ms0:/PSP/GAME/FNVPSP/",
         "Copy the exported FNVPSP folder (containing EBOOT.PBP + data/) here. Launch directly from XMB -> Game -> Memory Stick."),
        ("UMD .CSO / .ZSO / .ISO", "ms0:/ISO/FalloutNewVegas_PSP.{cso,zso,iso}",
         "Export .CSO (smallest, zlib), .ZSO (fastest, LZ4), or .ISO on macOS, Windows, or Linux. Preserves DISC_ID FNVP00001 & MEMSIZE=1!"),
        ("Persistent Save Files",  "ms0:/PSP/SAVEDATA/FNVPSP000/slot0.fnvsav",
         "Created automatically by Pause -> Save Game. Works identically whether you boot from a Folder or a read-only .ISO/.CSO/.ZSO image."),
        ("Best Texture Settings",  "CLUT8 (GU_PSM_T8) + 128px + 3-Level Mips + Sharpen",
         "Recommended in FNV PSP Builder.app: 32-bit palette color precision at HALF the VRAM of 16-bit textures, with crisp Mitchell-Netravali scaling."),
    ]
    ry = iy + 196
    for lbl, path_s, desc in install_rows:
        cv.text(58, ry, lbl, size=8.6, font="F2", color=C_WHITE)
        cv.text(184, ry, path_s, size=8.0, font="F3", color=C_GREEN_L)
        cv.wrapped_text(58, ry - 14, desc, 96, size=7.8, leading=10.8, color=(0.82, 0.84, 0.87))
        ry -= 46

    return cv


def write_pdf(pages, out_path: Path):
    objs = []

    def add_obj(data: bytes) -> int:
        objs.append(data)
        return len(objs)

    # Fonts (Built-in Type1 standard PDF fonts: Helvetica, Helvetica-Bold, Courier)
    f1 = add_obj(b"<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>")
    f2 = add_obj(b"<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Bold /Encoding /WinAnsiEncoding >>")
    f3 = add_obj(b"<< /Type /Font /Subtype /Type1 /BaseFont /Courier-Bold /Encoding /WinAnsiEncoding >>")

    pages_placeholder_idx = add_obj(b"")  # Will be replaced with /Pages dict
    page_ids = []

    for cv in pages:
        raw = cv.bytes_data()
        comp = zlib.compress(raw, 9)
        stream_obj = (
            f"<< /Length {len(comp)} /Filter /FlateDecode >>\nstream\n".encode("ascii")
            + comp
            + b"\nendstream"
        )
        cid = add_obj(stream_obj)
        pid = add_obj(
            f"<< /Type /Page /Parent {pages_placeholder_idx} 0 R "
            f"/MediaBox [0 0 {PAGE_W:.0f} {PAGE_H:.0f}] "
            f"/Resources << /Font << /F1 {f1} 0 R /F2 {f2} 0 R /F3 {f3} 0 R >> >> "
            f"/Contents {cid} 0 R >>".encode("ascii")
        )
        page_ids.append(pid)

    kids = " ".join(f"{pid} 0 R" for pid in page_ids)
    objs[pages_placeholder_idx - 1] = (
        f"<< /Type /Pages /Kids [{kids}] /Count {len(page_ids)} >>".encode("ascii")
    )
    catalog_id = add_obj(f"<< /Type /Catalog /Pages {pages_placeholder_idx} 0 R >>".encode("ascii"))
    info_id = add_obj(
        b"<< /Title (Fallout: New Vegas PSP - Controls & Survival Guide v0.23.2) "
        b"/Author (fnv-psp Open Source Project) "
        b"/Creator (make_controls_guide_pdf.py) >>"
    )

    out_path.parent.mkdir(parents=True, exist_ok=True)
    with open(out_path, "wb") as fp:
        fp.write(b"%PDF-1.4\n%\xe2\xe3\xcf\xd3\n")
        offsets = [0]
        for idx, body in enumerate(objs, start=1):
            offsets.append(fp.tell())
            fp.write(f"{idx} 0 obj\n".encode("ascii"))
            fp.write(body)
            fp.write(b"\nendobj\n")
        xref_pos = fp.tell()
        fp.write(f"xref\n0 {len(objs) + 1}\n".encode("ascii"))
        fp.write(b"0000000000 65535 f \n")
        for off in offsets[1:]:
            fp.write(f"{off:010d} 00000 n \n".encode("ascii"))
        fp.write(
            f"trailer\n<< /Size {len(objs) + 1} /Root {catalog_id} 0 R /Info {info_id} 0 R >>\n"
            f"startxref\n{xref_pos}\n%%EOF\n".encode("ascii")
        )
    print(f"Wrote {out_path} ({os.path.getsize(out_path):,} bytes, {len(pages)} pages)")


def main():
    root = Path(__file__).resolve().parent.parent
    out = root / "docs" / "FNV_PSP_Controls_Guide.pdf"
    pages = [build_page_1(), build_page_2(), build_page_3(), build_page_4()]
    write_pdf(pages, out)


if __name__ == "__main__":
    main()
