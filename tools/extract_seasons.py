#!/usr/bin/env python3
"""
Extract themed platform tiles from the two season sheets in ~/games.

Both sheets are opaque gradient-background collages, so sprites are sliced
by grid: horizontal bands are found from the Sobel-gradient row profile
(sprites = high-gradient bands, background gaps = valleys), each band is
split into equal columns, and inside each cell the smooth background is
flood-removed (flood through low-gradient pixels from the cell border;
sprite interiors stay enclosed by their high-gradient outlines).

Output: art/src_seasons/<prefix>_<row>_<col>.png + contact sheets.
Usage: python3 tools/extract_seasons.py
"""
import os

import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "art", "src_seasons")

# (path, prefix, x_range, y_range, n_rows, n_cols, row_names)
SHEETS = [
    (os.path.expanduser("~/games/seasonstiles .png"), "st", (100, 1536), (0, 320), 5, 12,
     ["meadow", "winter", "spring", "autumn", "cosmos"]),
    (os.path.expanduser("~/games/seasonparttwo.png"), "p2", (105, 650), (0, 760), 11, 5,
     ["meadow", "winter", "spring", "autumn", "monsoon", "desert", "volcanic", "forest", "ruins", "crystal", "celestial"]),
]


def row_bands(mag, x0, x1, y0, y1, n_rows):
    prof = mag[y0:y1, x0:x1].mean(axis=1)
    prof = ndimage.uniform_filter1d(prof, size=3)
    active = prof > 26.0
    bands = []
    inb = False
    for i, v in enumerate(active):
        if v and not inb:
            s = i
            inb = True
        elif not v and inb:
            bands.append((s + y0, i - 1 + y0))
            inb = False
    if inb:
        bands.append((s + y0, y1 - 1))
    # Merge bands separated by <8px gaps; drop tiny bands.
    merged = []
    for b in bands:
        if merged and b[0] - merged[-1][1] < 8:
            merged[-1] = (merged[-1][0], b[1])
        elif b[1] - b[0] >= 18:
            merged.append(b)
    if len(merged) > n_rows:
        merged = sorted(merged, key=lambda b: -(b[1] - b[0]))[:n_rows]
        merged.sort()
    return merged


def cell_sprite(im_rgba, mag, x0, x1, y0, y1):
    """Crop one cell, flood-remove smooth background, return trimmed RGBA."""
    sub_mag = mag[y0:y1, x0:x1]
    ys, xs = np.where(sub_mag > 55)
    if len(xs) == 0:
        return None
    bx0, bx1 = max(0, xs.min() - 3), min(x1 - x0, xs.max() + 4)
    by0, by1 = max(0, ys.min() - 3), min(y1 - y0, ys.max() + 4)
    cell = im_rgba.crop((x0 + bx0, y0 + by0, x0 + bx1, y0 + by1))
    m = sub_mag[by0:by1, bx0:bx1]
    barrier = ndimage.binary_dilation(m >= 42, iterations=1)
    lab, _ = ndimage.label(~barrier)
    border = np.unique(np.concatenate([lab[0, :], lab[-1, :], lab[:, 0], lab[:, -1]]))
    border = border[border != 0]
    bg = np.isin(lab, border)
    alpha = np.where(bg, 0, 255).astype(np.uint8)
    # Keep only the largest component (the tile), drop specks.
    lab2, n2 = ndimage.label(~bg)
    if n2 > 1:
        counts = ndimage.sum(np.ones_like(lab2), lab2, range(1, n2 + 1))
        keep = 1 + int(np.argmax(counts))
        alpha = np.where(lab2 == keep, 255, 0).astype(np.uint8)
    cell.putalpha(Image.fromarray(alpha))
    a = np.asarray(cell)[:, :, 3]
    ys2, xs2 = np.where(a > 16)
    if len(xs2) == 0:
        return None
    return cell.crop((xs2.min(), ys2.min(), xs2.max() + 1, ys2.max() + 1))


def extract(path, prefix, xrange_, yrange_, n_rows, n_cols, row_names):
    im = Image.open(path).convert("RGBA")
    lum = np.asarray(im.convert("L")).astype(np.float32)
    mag = np.hypot(ndimage.sobel(lum, axis=1), ndimage.sobel(lum, axis=0))
    mag = ndimage.uniform_filter(mag, size=5)
    x0, x1 = xrange_
    bands = row_bands(mag, x0, x1, yrange_[0], yrange_[1], n_rows)
    print(prefix, "bands:", bands)
    os.makedirs(OUT, exist_ok=True)
    cells = []
    for r, (by0, by1) in enumerate(bands[:n_rows]):
        name = row_names[r] if r < len(row_names) else f"r{r}"
        for c in range(n_cols):
            cx0 = x0 + (x1 - x0) * c // n_cols
            cx1 = x0 + (x1 - x0) * (c + 1) // n_cols
            spr = cell_sprite(im, mag, cx0, cx1, by0, by1 + 1)
            if spr is None:
                continue
            fn = f"{prefix}_{name}_{c:02d}.png"
            spr.save(os.path.join(OUT, fn))
            cells.append((fn, spr))
            print(" ", fn, spr.size)
    if cells:
        cols = 8
        cw = 150
        chh = 84
        rows = (len(cells) + cols - 1) // cols
        sheet = Image.new("RGBA", (cols * cw, rows * chh), (238, 238, 242, 255))
        d = ImageDraw.Draw(sheet)
        try:
            font = ImageFont.truetype("/usr/share/fonts/liberation/LiberationSans-Bold.ttf", 13)
        except Exception:
            font = ImageFont.load_default()
        for k, (fn, s) in enumerate(cells):
            cx, cy = (k % cols) * cw, (k // cols) * chh
            t = s.copy()
            t.thumbnail((cw - 8, chh - 22), Image.Resampling.LANCZOS)
            sheet.paste(t, (cx + 4, cy + 20), t)
            d.text((cx + 4, cy + 3), fn, fill=(10, 10, 120, 255), font=font)
        sheet.convert("RGB").save(os.path.join(OUT, f"_contact_{prefix}.png"))
        print(prefix, "total", len(cells))


if __name__ == "__main__":
    for args in SHEETS:
        extract(*args)
