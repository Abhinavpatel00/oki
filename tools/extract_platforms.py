#!/usr/bin/env python3
"""
Extract individual platform sprites from the two art sheets in ~/games.

- platformparttwo.png : RGBA with real alpha -> connected components on alpha.
- platform.png        : RGB with baked checkerboard -> flood-fill the
                        border-connected light-checker background away.

Output: art/src_platforms/<sheet>_<NNN>.png (trimmed, RGBA) plus a contact
sheet art/src_platforms/_contact_<sheet>.png and bbox sizes printed to stdout
(sorted top-to-bottom, left-to-right) so designs can be picked by index.

Usage: python3 tools/extract_platforms.py [sheetparttwo|sheetone|all]
"""
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "art", "src_platforms")
SHEETS = {
    "sheetone": os.path.expanduser("~/games/platform.png"),
    "sheetparttwo": os.path.expanduser("~/games/platformparttwo.png"),
}
MIN_AREA = 900  # px; drops stray sparkles/dust


def key_checkerboard(im: Image.Image) -> Image.Image:
    """Remove the light checkerboard baked into platform.png.

    Background-like = bright + low saturation. Only the border-connected
    component is removed, so white snow/cloud interiors (enclosed by the
    dark outline) survive.
    """
    arr = np.asarray(im.convert("RGB")).astype(np.int16)
    mx = arr.max(axis=2)
    mn = arr.min(axis=2)
    bg_like = (mx > 205) & ((mx - mn) < 38)
    lab, _ = ndimage.label(bg_like)
    border = np.unique(np.concatenate([
        lab[0, :], lab[-1, :], lab[:, 0], lab[:, -1]]))
    border = border[border != 0]
    bg = np.isin(lab, border)
    # Feather: pixels adjacent to bg get partial alpha via erosion of fg.
    fg = ~bg
    alpha = (fg * 255).astype(np.uint8)
    out = np.dstack([np.asarray(im.convert("RGB")), alpha])
    return Image.fromarray(out, "RGBA")


def components(im_rgba: Image.Image):
    """Yield (bbox, cropped RGBA) per sizeable alpha component, row-major.

    Components whose bboxes overlap heavily (split details: sparkles,
    hanging lanterns) are merged by union-find on bbox overlap.
    """
    a = np.asarray(im_rgba)[:, :, 3]
    mask = a > 24
    lab, n = ndimage.label(mask)
    objs = ndimage.find_objects(lab)
    boxes = []
    for i, sl in enumerate(objs, start=1):
        if sl is None:
            continue
        area = int(np.count_nonzero(lab[sl] == i))
        if area < MIN_AREA:
            continue
        y0, y1 = sl[0].start, sl[0].stop
        x0, x1 = sl[1].start, sl[1].stop
        boxes.append([x0, y0, x1, y1])
    # Union-find merge of overlapping/close boxes (details of one design).
    parent = list(range(len(boxes)))

    def find(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i

    for i in range(len(boxes)):
        for j in range(i + 1, len(boxes)):
            a_, b_ = boxes[i], boxes[j]
            overlap_x = min(a_[2], b_[2]) - max(a_[0], b_[0])
            overlap_y = min(a_[3], b_[3]) - max(a_[1], b_[1])
            gap_x = max(b_[0] - a_[2], a_[0] - b_[2])
            gap_y = max(b_[1] - a_[3], a_[1] - b_[3])
            if (overlap_x > -14 and overlap_y > 0) or (overlap_y > -14 and overlap_x > 0) \
                    or (gap_x < 18 and gap_y < 18 and overlap_x > -40 and overlap_y > -18):
                ri, rj = find(i), find(j)
                if ri != rj:
                    parent[rj] = ri
    groups = {}
    for i, b in enumerate(boxes):
        groups.setdefault(find(i), []).append(b)
    merged = []
    for bs in groups.values():
        merged.append([min(b[0] for b in bs), min(b[1] for b in bs),
                       max(b[2] for b in bs), max(b[3] for b in bs)])
    merged.sort(key=lambda b: (((b[1] + b[3]) // 2) // 40, b[0]))
    return merged


def extract(name: str, path: str):
    im = Image.open(path)
    if name == "sheetone":
        im = key_checkerboard(im)
    else:
        im = im.convert("RGBA")
    boxes = components(im)
    os.makedirs(OUT, exist_ok=True)
    cells = []
    for idx, (x0, y0, x1, y1) in enumerate(boxes):
        crop = im.crop((x0, y0, x1, y1))
        crop.save(os.path.join(OUT, f"{name}_{idx:02d}.png"))
        print(f"{name}_{idx:02d}  bbox=({x0},{y0},{x1},{y1})  size={crop.size[0]}x{crop.size[1]}")
        cells.append((idx, crop))
    # Contact sheet with indices.
    cols = 4
    cw = max(c.size[0] for _, c in cells) // 2 + 12
    ch = max(c.size[1] for _, c in cells) // 2 + 26
    rows = (len(cells) + cols - 1) // cols
    sheet = Image.new("RGBA", (cols * cw, rows * ch), (235, 235, 240, 255))
    d = ImageDraw.Draw(sheet)
    try:
        font = ImageFont.truetype("/usr/share/fonts/liberation/LiberationSans-Bold.ttf", 20)
    except Exception:
        font = ImageFont.load_default()
    for k, (idx, c) in enumerate(cells):
        cx, cy = (k % cols) * cw, (k // cols) * ch
        small = c.resize((c.size[0] // 2, c.size[1] // 2), Image.Resampling.LANCZOS)
        sheet.paste(small, (cx + 6, cy + 22), small)
        d.text((cx + 6, cy + 3), f"{idx:02d}", fill=(10, 10, 120, 255), font=font)
    contact = os.path.join(OUT, f"_contact_{name}.png")
    sheet.convert("RGB").save(contact)
    print(f"contact: {contact}  ({len(cells)} sprites)")


if __name__ == "__main__":
    which = sys.argv[1] if len(sys.argv) > 1 else "all"
    for name, path in SHEETS.items():
        if which == "all" or which == name:
            extract(name, path)
