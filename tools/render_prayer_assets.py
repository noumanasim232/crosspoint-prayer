#!/usr/bin/env python3
"""Render the prayer lock screen hero name images (laptop-side kitchen).

Renders the five prayer names (Fajr, Dhuhr, Asr, Maghrib, Isha) as 2-bit
4-gray palette BMPs, the flavor the firmware consumes best:

- lib/GfxRenderer/Bitmap.cpp treats 1/2-bit palette BMPs as "native palette"
  and maps them straight to the panel's 4 gray levels (0, 85, 170, 255) with
  no dithering pass and no row-buffer surprises.
- The sleep screen path (SleepActivity) streams BMPs row by row off the SD
  card, so nothing here is ever held in RAM whole on the device.

All five images share ONE fixed canvas size and ONE baseline so the
firmware's hero layout math is a constant, not a per-image lookup, and the
names sit at the same height no matter which prayer is next.

Usage:
    python3 tools/render_prayer_assets.py

Requires: Pillow (pip install pillow). The font is the repo's own Noto Serif.
"""

import struct
import sys
from pathlib import Path

try:
    from PIL import Image, ImageDraw, ImageFont
except ImportError:
    sys.exit("Pillow is required: pip install pillow")

REPO_ROOT = Path(__file__).resolve().parent.parent
FONT_PATH = REPO_ROOT / "lib/EpdFont/builtinFonts/source/NotoSerif/NotoSerif-Regular.ttf"
OUT_DIR = REPO_ROOT / "assets/prayer"

PRAYER_NAMES = ["Fajr", "Dhuhr", "Asr", "Maghrib", "Isha"]

# One fixed canvas for every image. The 480-wide screen leaves ~440 px for the
# hero once side margins are taken; "Maghrib" at the target letter height is
# 408 px wide, so 440x120 fits every name with margin.
CANVAS_W = 440
CANVAS_H = 120
SIDE_MARGIN = 12  # minimum ink-free border, left and right
V_MARGIN = 6      # minimum ink-free border, top and bottom

# Hero letter height from the design: ~72 px cap height on the 480x800 canvas.
CAP_HEIGHT_PX = 72

# Supersample factor: render large, then downscale for clean antialiasing
# before quantizing to the 4 native gray levels.
SS = 4

# The device's 4 native gray levels (Bitmap.cpp maps palette luminance >> 6).
NATIVE_LEVELS = [0, 85, 170, 255]


def pick_font(target_cap_px: int) -> ImageFont.FreeTypeFont:
    """Largest font size (in supersampled pixels) that satisfies every
    constraint at once: cap height <= target, every name fits the canvas
    width, and the union of all ink boxes fits the canvas height."""
    max_w = (CANVAS_W - 2 * SIDE_MARGIN) * SS
    max_h = (CANVAS_H - 2 * V_MARGIN) * SS

    def fits(size: int) -> bool:
        font = ImageFont.truetype(str(FONT_PATH), size)
        # bbox with a baseline anchor is negative above the baseline, so the
        # cap height of "H" is -top.
        if -font.getbbox("H", anchor="ls")[1] > target_cap_px:
            return False
        top = bottom = 0
        for name in PRAYER_NAMES:
            bbox = font.getbbox(name, anchor="ls")
            if bbox[2] - bbox[0] > max_w:
                return False
            top = min(top, bbox[1])
            bottom = max(bottom, bbox[3])
        return bottom - top <= max_h

    lo, hi, best = 8, 600, None
    while lo <= hi:
        mid = (lo + hi) // 2
        if fits(mid):
            best = mid
            lo = mid + 1
        else:
            hi = mid - 1
    if best is None:
        sys.exit("No font size satisfies the canvas constraints")
    return ImageFont.truetype(str(FONT_PATH), best)


def shared_baseline(font: ImageFont.FreeTypeFont) -> int:
    """Baseline y (supersampled) that vertically centers the union of all
    five names' ink boxes. Shared so every name sits at the same height."""
    top = bottom = 0
    for name in PRAYER_NAMES:
        bbox = font.getbbox(name, anchor="ls")
        top = min(top, bbox[1])
        bottom = max(bottom, bbox[3])
    ink_h = bottom - top
    return (CANVAS_H * SS - ink_h) // 2 - top


def render_name(name: str, font: ImageFont.FreeTypeFont, baseline: int) -> Image.Image:
    """Render one name, horizontally centered on the shared baseline."""
    w, h = CANVAS_W * SS, CANVAS_H * SS
    img = Image.new("L", (w, h), 255)
    draw = ImageDraw.Draw(img)
    draw.text((w // 2, baseline), name, font=font, fill=0, anchor="ms")
    img = img.resize((CANVAS_W, CANVAS_H), Image.LANCZOS)
    bbox = img.getbbox()
    if bbox is None:
        sys.exit(f"'{name}' rendered blank")
    return img


def quantize_to_4_gray(img: Image.Image) -> list[list[int]]:
    """Map each pixel to the nearest native gray level index (0..3)."""
    px = img.load()
    rows = []
    for y in range(img.height):
        row = []
        for x in range(img.width):
            lum = px[x, y]
            row.append(min(range(4), key=lambda i: abs(NATIVE_LEVELS[i] - lum)))
        rows.append(row)
    return rows


def write_bmp_2bpp(path: Path, index_rows: list[list[int]]) -> int:
    """Write a bottom-up 2-bit palette BMP whose palette is the 4 native grays."""
    height = len(index_rows)
    width = len(index_rows[0])
    row_bytes = (width * 2 + 31) // 32 * 4  # BMP rows pad to 4 bytes

    pixel_data = bytearray()
    for row in reversed(index_rows):  # bottom-up storage
        packed = bytearray(row_bytes)
        for x, idx in enumerate(row):
            packed[x // 4] |= idx << (6 - (x % 4) * 2)
        pixel_data += packed

    palette = b"".join(struct.pack("<BBBB", g, g, g, 0) for g in NATIVE_LEVELS)
    off_bits = 14 + 40 + len(palette)
    file_size = off_bits + len(pixel_data)

    header = struct.pack("<2sIHHI", b"BM", file_size, 0, 0, off_bits)
    info = struct.pack(
        "<IiiHHIIiiII",
        40, width, height, 1, 2,  # BITMAPINFOHEADER, planes=1, bpp=2
        0,  # BI_RGB, uncompressed
        len(pixel_data), 2835, 2835, 4, 4,  # 4 palette colors used
    )
    path.write_bytes(header + info + palette + pixel_data)
    return file_size


def main() -> None:
    if not FONT_PATH.exists():
        sys.exit(f"Font not found: {FONT_PATH}")
    OUT_DIR.mkdir(parents=True, exist_ok=True)

    font = pick_font(CAP_HEIGHT_PX * SS)
    baseline = shared_baseline(font)
    cap = -font.getbbox("H", anchor="ls")[1] / SS
    print(f"Font: {FONT_PATH.name}, cap height {cap:.1f}px "
          f"(target {CAP_HEIGHT_PX}px), shared baseline y={baseline / SS:.1f}")
    print(f"Canvas: {CANVAS_W}x{CANVAS_H}, 2-bit 4-gray palette BMP\n")

    for name in PRAYER_NAMES:
        img = render_name(name, font, baseline)
        out = OUT_DIR / f"{name.lower()}.bmp"
        size = write_bmp_2bpp(out, quantize_to_4_gray(img))
        print(f"  {out.relative_to(REPO_ROOT)}  ({size} bytes)")

    print(f"""
Done. To install on the device:

  1. Mount the e-reader's SD card on this computer.
  2. Create the folder  /.crosspoint/prayer/assets/  on the card
     (the leading dot matters).
  3. Copy all five files from  assets/prayer/  into it:
       fajr.bmp  dhuhr.bmp  asr.bmp  maghrib.bmp  isha.bmp
  4. Eject the card and put it back in the reader.

The Prayer sleep screen streams these from the SD card at sleep time; if any
are missing it falls back to the Custom sleep screen and logs one [PRAYER]
line explaining why.""")


if __name__ == "__main__":
    main()
