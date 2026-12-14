#!/usr/bin/env python3
"""
Sunlit Storybook Valley SVG -> premultiplied RGBA atlas + paper tooth + AdwaitaSans ExtraBold font
for Bounce Up Mobile.
"""
import os
import subprocess
import tempfile
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

OUT_DIR = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "art")
os.makedirs(OUT_DIR, exist_ok=True)

INK = "#261C38"

# Row 6 (wearables) of the Mochi Adventure sheet: scarf, goggles, wizard hat,
# flower crown, earmuffs, halo, right wing, left wing, butterfly wings,
# backpack, straw hat, beanie, cape. Sliced automatically from its alpha row.
SHEET_PATH = os.environ.get(
    "BOUNCE_SPRITESHEET",
    os.path.expanduser("~/games/Bounce Up Mochi Adventure Spritesheet.png"),
)
COSMETIC_NAMES = [
    "cos_scarf", "cos_goggles", "cos_wizhat", "cos_flower", "cos_earmuffs",
    "cos_halo", "cos_wing_r", "cos_wing_l", "cos_bfly", "cos_backpack",
    "cos_strawhat", "cos_beanie", "cos_cape",
]


def svg_to_pil(svg_body: str, w: int, h: int, scale: int = 3) -> Image.Image:
    svg = (
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{w * scale}" height="{h * scale}" '
        f'viewBox="0 0 {w} {h}">{svg_body}</svg>'
    )
    with tempfile.NamedTemporaryFile("w", suffix=".svg", delete=False) as tf:
        tf.write(svg)
        svg_path = tf.name
    png_path = svg_path + ".png"
    try:
        subprocess.run(
            ["rsvg-convert", "-w", str(w * scale), "-h", str(h * scale), svg_path, "-o", png_path],
            check=True,
        )
        im = Image.open(png_path).convert("RGBA")
        if scale > 1:
            im = im.resize((w, h), Image.Resampling.LANCZOS)
        return im
    finally:
        if os.path.exists(svg_path):
            os.remove(svg_path)
        if os.path.exists(png_path):
            os.remove(png_path)


def lin_grad(gid: str, x1: str, y1: str, x2: str, y2: str, stops):
    s = "".join(f'<stop offset="{o}" stop-color="{c}" stop-opacity="{a}"/>' for o, c, a in stops)
    return f'<linearGradient id="{gid}" x1="{x1}" y1="{y1}" x2="{x2}" y2="{y2}">{s}</linearGradient>'


def rad_grad(gid: str, cx: str, cy: str, r: str, stops):
    s = "".join(f'<stop offset="{o}" stop-color="{c}" stop-opacity="{a}"/>' for o, c, a in stops)
    return f'<radialGradient id="{gid}" cx="{cx}" cy="{cy}" r="{r}">{s}</radialGradient>'


def build_sprites():
    sprites = {}

    # 1a. Organic Floating Moss Island A (168x58) — anchor y=0.22 aligns top grass surface with p->y
    sprites["plat_solid_a"] = (
        svg_to_pil(
            f"""<defs>
            {lin_grad("rockA", "0%", "0%", "0%", "100%", [(0, "#8B6F5C", 1), (0.55, "#6E5446", 1), (1, "#4E3A33", 1)])}
            {lin_grad("grassA", "0%", "0%", "0%", "100%", [(0, "#97EB86", 1), (0.45, "#5AC76E", 1), (1, "#339958", 1)])}
            </defs>
            <!-- soft air shadow -->
            <ellipse cx="84" cy="44" rx="68" ry="10" fill="{INK}" opacity="0.16"/>
            <!-- dangling rootlet -->
            <path d="M56 38 C53 45, 58 49, 55 54" fill="none" stroke="#5A4236" stroke-width="2.4" stroke-linecap="round"/>
            <path d="M114 36 C117 42, 113 46, 116 50" fill="none" stroke="#5A4236" stroke-width="2" stroke-linecap="round"/>
            <!-- asymmetric faceted rocky belly -->
            <path d="M14 19 L154 19 C152 28, 140 37, 124 41 C106 46, 94 49, 76 46 C54 42, 42 44, 28 36 C18 30, 15 24, 14 19 Z"
                  fill="url(#rockA)" stroke="{INK}" stroke-width="2.6" stroke-linejoin="round"/>
            <!-- warm underside rock facet highlights -->
            <path d="M30 27 L52 38 L78 34 L106 41 L132 31" fill="none" stroke="#45332C" stroke-width="1.8" stroke-linecap="round" opacity="0.55"/>
            <ellipse cx="44" cy="31" rx="5.5" ry="3.2" fill="#A58873" opacity="0.5"/>
            <ellipse cx="118" cy="33" rx="6.5" ry="3.4" fill="#A58873" opacity="0.45"/>
            <!-- overhanging grassy turf with soft scallops -->
            <path d="M8 17 C8 10, 18 7, 36 7 L132 7 C150 7, 160 10, 160 17
                     C159 23, 150 25, 143 22 C136 19, 131 27, 121 25 C112 23, 107 20, 99 24
                     C90 28, 81 24, 73 21 C65 18, 57 27, 46 25 C36 23, 32 19, 24 22 C15 25, 8 22, 8 17 Z"
                  fill="url(#grassA)" stroke="{INK}" stroke-width="2.6" stroke-linejoin="round"/>
            <!-- sunlit meadow top rim -->
            <path d="M18 11.5 C52 10, 116 10, 150 11.5" fill="none" stroke="#EAFFCC" stroke-width="2.6" stroke-linecap="round" opacity="0.88"/>
            <!-- tiny grass blade & clover accents -->
            <path d="M26 7 L23 2 M30 7 L31 3" fill="none" stroke="#5AC76E" stroke-width="2.2" stroke-linecap="round"/>
            <circle cx="42" cy="14" r="2.2" fill="#FFF4B8"/>
            <circle cx="128" cy="15" r="2.0" fill="#FFB8C9"/>
            <circle cx="133" cy="13" r="1.6" fill="#FFF4B8"/>
            """,
            168, 58,
        ),
        0.5, 0.22,
    )

    # 1b. Organic Floating Moss Island B (168x58) — distinct silhouette & pebbles
    sprites["plat_solid_b"] = (
        svg_to_pil(
            f"""<defs>
            {lin_grad("rockB", "0%", "0%", "0%", "100%", [(0, "#947763", 1), (0.6, "#725748", 1), (1, "#4E3A33", 1)])}
            {lin_grad("grassB", "0%", "0%", "0%", "100%", [(0, "#A4EE8A", 1), (0.48, "#5ECC72", 1), (1, "#32995A", 1)])}
            </defs>
            <ellipse cx="84" cy="44" rx="66" ry="9.5" fill="{INK}" opacity="0.16"/>
            <path d="M84 44 C82 49, 86 52, 83 56" fill="none" stroke="#5A4236" stroke-width="2.4" stroke-linecap="round"/>
            <path d="M16 19 L152 19 C150 27, 143 34, 130 37 C116 40, 108 47, 88 47 C68 47, 56 40, 40 39 C26 38, 17 29, 16 19 Z"
                  fill="url(#rockB)" stroke="{INK}" stroke-width="2.6" stroke-linejoin="round"/>
            <path d="M34 29 L64 36 L92 31 L122 36" fill="none" stroke="#45332C" stroke-width="1.8" stroke-linecap="round" opacity="0.5"/>
            <circle cx="90" cy="38" r="3.4" fill="#AA8E79" opacity="0.5"/>
            <path d="M9 17 C9 10, 19 7, 36 7 L132 7 C149 7, 159 10, 159 17
                     C159 23, 148 24, 140 21 C132 18, 124 25, 114 23 C104 21, 98 27, 86 25
                     C75 23, 69 19, 60 23 C50 27, 40 24, 32 21 C22 18, 11 24, 9 17 Z"
                  fill="url(#grassB)" stroke="{INK}" stroke-width="2.6" stroke-linejoin="round"/>
            <path d="M20 11.5 C58 10, 112 10, 148 11.5" fill="none" stroke="#EAFFCC" stroke-width="2.6" stroke-linecap="round" opacity="0.88"/>
            <path d="M138 7 L141 2.5" fill="none" stroke="#5ECC72" stroke-width="2.2" stroke-linecap="round"/>
            <circle cx="64" cy="14" r="2.2" fill="#FFF4B8"/>
            <circle cx="96" cy="13.5" r="2.0" fill="#B5E8FF"/>
            """,
            168, 58,
        ),
        0.5, 0.22,
    )

    # 2. Moving Platform (168x52) — Sculpted Cloud-Raft with warm golden wind-ribbons
    sprites["plat_moving"] = (
        svg_to_pil(
            f"""<defs>
            {lin_grad("cloud", "0%", "0%", "0%", "100%", [(0, "#FFFFFF", 1), (0.58, "#E6F3FF", 1), (1, "#B2D5F8", 1)])}
            </defs>
            <ellipse cx="84" cy="39" rx="68" ry="9" fill="#2A4A7A" opacity="0.18"/>
            <!-- golden breeze pennants on left and right -->
            <path d="M18 19 L4 15 L9 21 L3 25 L18 25 Z" fill="#FFD166" stroke="{INK}" stroke-width="2.0" stroke-linejoin="round"/>
            <path d="M150 19 L164 15 L159 21 L165 25 L150 25 Z" fill="#FFD166" stroke="{INK}" stroke-width="2.0" stroke-linejoin="round"/>
            <!-- fluffy sculpted cloud body -->
            <path d="M16 24 C10 22, 10 13, 19 11 C24 6, 36 6, 44 10 C54 4, 72 4, 84 9 C96 4, 114 4, 124 10 C132 6, 144 6, 149 11 C158 13, 158 22, 152 24
                     C155 31, 146 37, 134 35 C124 39, 108 38, 98 35 C89 39, 79 39, 70 35 C60 38, 44 39, 34 35 C22 37, 13 31, 16 24 Z"
                  fill="url(#cloud)" stroke="{INK}" stroke-width="2.5" stroke-linejoin="round"/>
            <!-- soft top crest highlights -->
            <path d="M26 13 C42 9, 64 9, 80 12" fill="none" stroke="#FFFFFF" stroke-width="2.6" stroke-linecap="round"/>
            <path d="M92 12 C110 9, 132 9, 144 13" fill="none" stroke="#FFFFFF" stroke-width="2.6" stroke-linecap="round"/>
            <!-- subtle sky-blue directional chevron dots -->
            <path d="M52 22 L47 25.5 L52 29" fill="none" stroke="#5590D9" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round"/>
            <path d="M116 22 L121 25.5 L116 29" fill="none" stroke="#5590D9" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round"/>
            <circle cx="84" cy="25.5" r="2.6" fill="#FFD166" stroke="{INK}" stroke-width="1.3"/>
            """,
            168, 52,
        ),
        0.5, 0.22,
    )

    # 3. Crumble Platform (168x54) — Fissured Terracotta Sandstone Ledge
    sprites["plat_crumble"] = (
        svg_to_pil(
            f"""<defs>
            {lin_grad("terra", "0%", "0%", "0%", "100%", [(0, "#F7C39B", 1), (0.48, "#DE8763", 1), (1, "#9B4E3C", 1)])}
            </defs>
            <ellipse cx="84" cy="42" rx="64" ry="8.5" fill="{INK}" opacity="0.16"/>
            <!-- falling tiny pebble accents below -->
            <circle cx="52" cy="44" r="2.8" fill="#C46B50" stroke="{INK}" stroke-width="1.6"/>
            <circle cx="114" cy="46" r="2.2" fill="#DE8763" stroke="{INK}" stroke-width="1.5"/>
            <!-- jagged weathered sandstone slab -->
            <path d="M10 15 C11 9, 20 7, 34 7 L79 7 L75 15 L84 19 L89 7 L134 7 C148 7, 157 9, 158 15
                     C159 23, 152 31, 140 34 C126 37, 114 40, 96 38 L86 35 L78 40 C60 40, 44 37, 28 34 C16 31, 9 23, 10 15 Z"
                  fill="url(#terra)" stroke="{INK}" stroke-width="2.6" stroke-linejoin="round"/>
            <!-- sunlit sandstone top edge broken at fault -->
            <path d="M18 11 L70 11 M93 11 L150 11" fill="none" stroke="#FFE9D6" stroke-width="2.4" stroke-linecap="round" opacity="0.86"/>
            <!-- deep jagged central fault crack -->
            <path d="M81 7 L75 16 L85 21 L78 30 L82 37" fill="none" stroke="{INK}" stroke-width="2.8" stroke-linecap="round" stroke-linejoin="round"/>
            <path d="M44 8 L47 16 L41 22" fill="none" stroke="{INK}" stroke-width="1.8" stroke-linecap="round" opacity="0.65"/>
            <path d="M124 35 L120 26 L127 21" fill="none" stroke="{INK}" stroke-width="1.8" stroke-linecap="round" opacity="0.65"/>
            """,
            168, 54,
        ),
        0.5, 0.22,
    )

    # 4. Spring Base Platform (168x54) — Warm Hand-Carved Timber & Brass Deck
    sprites["plat_spring"] = (
        svg_to_pil(
            f"""<defs>
            {lin_grad("wood", "0%", "0%", "0%", "100%", [(0, "#F0B46B", 1), (0.48, "#C77D3E", 1), (1, "#824926", 1)])}
            </defs>
            <ellipse cx="84" cy="42" rx="66" ry="8.5" fill="{INK}" opacity="0.16"/>
            <!-- timber plank island -->
            <path d="M11 16 C11 9, 20 7, 36 7 L132 7 C148 7, 157 9, 157 16
                     C157 25, 148 34, 130 36 C106 39, 62 39, 38 36 C20 34, 11 25, 11 16 Z"
                  fill="url(#wood)" stroke="{INK}" stroke-width="2.6" stroke-linejoin="round"/>
            <!-- sunlit wood rim & grain -->
            <path d="M20 11.5 L148 11.5" fill="none" stroke="#FFF0C4" stroke-width="2.4" stroke-linecap="round" opacity="0.82"/>
            <path d="M28 21 C54 19, 88 22, 118 20" fill="none" stroke="#8F5129" stroke-width="1.6" stroke-linecap="round" opacity="0.55"/>
            <path d="M42 29 C72 31, 108 28, 136 30" fill="none" stroke="#8F5129" stroke-width="1.6" stroke-linecap="round" opacity="0.55"/>
            <!-- brass corner rivets -->
            <circle cx="24" cy="21" r="3" fill="#FFD166" stroke="{INK}" stroke-width="1.6"/>
            <circle cx="144" cy="21" r="3" fill="#FFD166" stroke="{INK}" stroke-width="1.6"/>
            """,
            168, 54,
        ),
        0.5, 0.22,
    )

    # 5. Spring Coil & Cozy Coral-Gold Bounce Cushion
    sprites["spring_coil"] = (
        svg_to_pil(
            f"""<path d="M14 29 L42 24 L14 19 L42 14 L14 9 L42 4" fill="none" stroke="{INK}" stroke-width="7.8" stroke-linecap="round" stroke-linejoin="round"/>
            <path d="M14 29 L42 24 L14 19 L42 14 L14 9 L42 4" fill="none" stroke="#F4D37E" stroke-width="3.8" stroke-linecap="round" stroke-linejoin="round"/>
            """,
            56, 32,
        ),
        0.5, 1.0,
    )

    sprites["spring_cap"] = (
        svg_to_pil(
            f"""<defs>
            {lin_grad("scap", "0%", "0%", "0%", "100%", [(0, "#FF9B82", 1), (0.55, "#EA5F52", 1), (1, "#B03936", 1)])}
            </defs>
            <rect x="3" y="3" width="70" height="17" rx="8.5" fill="url(#scap)" stroke="{INK}" stroke-width="2.5"/>
            <path d="M12 7.2 L64 7.2" stroke="#FFE9DF" stroke-width="2.5" stroke-linecap="round" opacity="0.9"/>
            <circle cx="22" cy="13" r="2.2" fill="#FFE6B8" opacity="0.75"/>
            <circle cx="54" cy="13" r="2.2" fill="#FFE6B8" opacity="0.75"/>
            """,
            76, 23,
        ),
        0.5, 0.85,
    )

    # 6. Crumble Shards
    sprites["shard_a"] = (
        svg_to_pil(
            f"""<path d="M4 9 L23 4 L29 17 L15 25 L5 19 Z" fill="#DE8763" stroke="{INK}" stroke-width="2.2" stroke-linejoin="round"/>
            <path d="M8 10 L21 7" stroke="#FFE9D6" stroke-width="2" stroke-linecap="round" opacity="0.8"/>
            """,
            32, 28,
        ),
        0.5, 0.5,
    )
    sprites["shard_b"] = (
        svg_to_pil(
            f"""<path d="M6 6 L27 9 L23 24 L8 21 Z" fill="#9B4E3C" stroke="{INK}" stroke-width="2.2" stroke-linejoin="round"/>
            <path d="M10 9 L22 11" stroke="#F7C39B" stroke-width="1.8" stroke-linecap="round" opacity="0.75"/>
            """,
            32, 28,
        ),
        0.5, 0.5,
    )

    # 7. Collectible Sunstone Star-Drop Gem (52x52)
    sprites["gem"] = (
        svg_to_pil(
            f"""<defs>
            {lin_grad("g1", "0%", "0%", "100%", "100%", [(0, "#FFF9CE", 1), (0.45, "#FFD046", 1), (1, "#E87A24", 1)])}
            </defs>
            <path d="M26 4 C29 13, 39 23, 48 26 C39 29, 29 39, 26 48 C23 39, 13 29, 4 26 C13 23, 23 13, 26 4 Z"
                  fill="url(#g1)" stroke="{INK}" stroke-width="2.6" stroke-linejoin="round"/>
            <polygon points="26,11 33,26 26,41 19,26" fill="#FFFBE0" opacity="0.62"/>
            <circle cx="22" cy="19" r="2.6" fill="#FFFFFF" opacity="0.92"/>
            """,
            52, 52,
        ),
        0.5, 0.5,
    )

    # 8. Hero Sprout Leaf Crown (60x48) — anchor at bottom center (0.5, 0.92) so it springs from head!
    sprites["sprout_leaf"] = (
        svg_to_pil(
            f"""<defs>
            {lin_grad("lf1", "0%", "100%", "100%", "0%", [(0, "#3AA65B", 1), (1, "#9BF07F", 1)])}
            {lin_grad("lf2", "100%", "100%", "0%", "0%", [(0, "#2D8A4E", 1), (1, "#82E06E", 1)])}
            </defs>
            <!-- curved stem -->
            <path d="M30 44 C30 34, 29 26, 30 20" fill="none" stroke="{INK}" stroke-width="5.2" stroke-linecap="round"/>
            <path d="M30 44 C30 34, 29 26, 30 20" fill="none" stroke="#62CC6A" stroke-width="2.4" stroke-linecap="round"/>
            <!-- left leaf -->
            <path d="M29 24 C18 23, 8 16, 7 8 C17 8, 26 14, 29 24 Z" fill="url(#lf2)" stroke="{INK}" stroke-width="2.4" stroke-linejoin="round"/>
            <path d="M12 11 C18 14, 23 17, 27 21" fill="none" stroke="#D7FFBF" stroke-width="1.5" stroke-linecap="round" opacity="0.75"/>
            <!-- right larger leaf -->
            <path d="M30 23 C33 11, 44 5, 54 6 C52 16, 42 24, 30 23 Z" fill="url(#lf1)" stroke="{INK}" stroke-width="2.4" stroke-linejoin="round"/>
            <path d="M33 20 C39 14, 45 10, 50 9" fill="none" stroke="#E5FFCF" stroke-width="1.6" stroke-linecap="round" opacity="0.82"/>
            """,
            60, 48,
        ),
        0.5, 0.90,
    )

    # 9. Cute Mochi Expressions
    sprites["eye_open"] = (
        svg_to_pil(
            f"""<ellipse cx="14" cy="14" rx="5.5" ry="6.6" fill="{INK}"/>
            <circle cx="12.0" cy="11.2" r="2.3" fill="#FFFDF7"/>
            <circle cx="15.8" cy="16.2" r="1.1" fill="#FFFDF7" opacity="0.7"/>
            """,
            28, 28,
        ),
        0.5, 0.5,
    )
    sprites["eye_happy"] = (
        svg_to_pil(
            f"""<path d="M6 17 C10 9, 18 9, 22 17" fill="none" stroke="{INK}" stroke-width="3.6" stroke-linecap="round"/>""",
            28, 28,
        ),
        0.5, 0.5,
    )
    sprites["eye_effort"] = (
        svg_to_pil(
            f"""<ellipse cx="14" cy="14" rx="6.0" ry="4.5" fill="{INK}"/>
            <circle cx="12.0" cy="12.5" r="1.8" fill="#FFFDF7"/>
            """,
            28, 28,
        ),
        0.5, 0.5,
    )
    sprites["eye_blink"] = (
        svg_to_pil(
            f"""<path d="M6 14 C10 17, 18 17, 22 14" fill="none" stroke="{INK}" stroke-width="3.4" stroke-linecap="round"/>""",
            28, 28,
        ),
        0.5, 0.5,
    )
    sprites["eye_angry"] = (
        svg_to_pil(
            f"""<path d="M5 11 L23 11 A9 9 0 0 1 5 11 Z" fill="{INK}"/>
            <path d="M4 9.5 L24 9.5" stroke="{INK}" stroke-width="3.4" stroke-linecap="round"/>
            <circle cx="12.2" cy="14.2" r="2.0" fill="#FFFDF7"/>""",
            28, 28,
        ),
        0.5, 0.5,
    )
    sprites["pickup_chili"] = (
        svg_to_pil(
            f"""<defs>
            {lin_grad("ch1", "0%", "0%", "100%", "100%", [(0, "#FF8A3D", 1), (0.55, "#F24438", 1), (1, "#B8252A", 1)])}
            </defs>
            <path d="M29 12 C33 7, 39 8, 41 12" fill="none" stroke="{INK}" stroke-width="4.2" stroke-linecap="round"/>
            <path d="M29 12 C33 7, 39 8, 41 12" fill="none" stroke="#52C462" stroke-width="2.2" stroke-linecap="round"/>
            <path d="M22 14 C31 11, 39 18, 36 29 C32 40, 18 46, 9 43 C15 39, 19 32, 18 24 C17 19, 18 15, 22 14 Z"
                  fill="url(#ch1)" stroke="{INK}" stroke-width="2.6" stroke-linejoin="round"/>
            <path d="M25 18 C29 20, 31 26, 28 32" fill="none" stroke="#FFD699" stroke-width="2.2" stroke-linecap="round" opacity="0.82"/>
            <ellipse cx="27" cy="14" rx="5.5" ry="3.2" fill="#52C462" stroke="{INK}" stroke-width="2.0"/>""",
            52, 52,
        ),
        0.5, 0.5,
    )
    sprites["pickup_shield"] = (
        svg_to_pil(
            f"""<defs>
            {lin_grad("sh1", "0%", "0%", "100%", "100%", [(0, "#FFF4A8", 1), (0.55, "#F9B83C", 1), (1, "#D87A1F", 1)])}
            </defs>
            <path d="M26 7 L42 13 L41 27 C40 37, 33 43, 26 46 C19 43, 12 37, 11 27 L10 13 Z"
                  fill="url(#sh1)" stroke="{INK}" stroke-width="2.6" stroke-linejoin="round"/>
            <path d="M26 13 L36 17 L35 26 C34 33, 30 37, 26 39 C22 37, 18 33, 17 26 L16 17 Z"
                  fill="#FFF9DC" opacity="0.48"/>
            <path d="M18 19 C22 15, 29 14, 34 17" fill="none" stroke="#FFFFFF" stroke-width="2.2" stroke-linecap="round" opacity="0.85"/>""",
            52, 52,
        ),
        0.5, 0.5,
    )
    sprites["shield_bubble"] = (
        svg_to_pil(
            f"""<defs>
            {rad_grad("sb1", "50%", "50%", "50%", [(0, "#FFFCE8", 0.06), (0.72, "#FFE98A", 0.16), (0.94, "#FFD24C", 0.52), (1, "#FFFDF5", 0.0)])}
            </defs>
            <circle cx="42" cy="42" r="37" fill="url(#sb1)" stroke="#FFE57F" stroke-width="2.6" opacity="0.95"/>
            <circle cx="42" cy="42" r="38" fill="none" stroke="{INK}" stroke-width="1.6" opacity="0.32"/>
            <path d="M21 26 C26 17, 36 13, 45 14" fill="none" stroke="#FFFFFF" stroke-width="3.2" stroke-linecap="round" opacity="0.82"/>
            <circle cx="17" cy="33" r="2.2" fill="#FFFFFF" opacity="0.72"/>""",
            84, 84,
        ),
        0.5, 0.5,
    )
    sprites["ico_heart"] = (
        svg_to_pil(
            f"""<defs>
            {lin_grad("ht1", "0%", "0%", "0%", "100%", [(0, "#FF857D", 1), (0.55, "#F24B4B", 1), (1, "#C62B34", 1)])}
            </defs>
            <path d="M18 31 C11 26, 5 20, 5 13.5 C5 9.2, 8.4 6, 12.6 6 C15.2 6, 17 7.4, 18 9.2 C19 7.4, 20.8 6, 23.4 6 C27.6 6, 31 9.2, 31 13.5 C31 20, 25 26, 18 31 Z"
                  fill="url(#ht1)" stroke="{INK}" stroke-width="2.4" stroke-linejoin="round"/>
            <path d="M10 12.5 C10.8 10, 13.2 9, 15 10.2" fill="none" stroke="#FFF4F2" stroke-width="2.0" stroke-linecap="round" opacity="0.85"/>""",
            36, 36,
        ),
        0.5, 0.5,
    )
    sprites["ico_heart_empty"] = (
        svg_to_pil(
            f"""<path d="M18 31 C11 26, 5 20, 5 13.5 C5 9.2, 8.4 6, 12.6 6 C15.2 6, 17 7.4, 18 9.2 C19 7.4, 20.8 6, 23.4 6 C27.6 6, 31 9.2, 31 13.5 C31 20, 25 26, 18 31 Z"
                  fill="#3A2D54" fill-opacity="0.55" stroke="{INK}" stroke-width="2.2" stroke-linejoin="round" opacity="0.68"/>""",
            36, 36,
        ),
        0.5, 0.5,
    )
    sprites["cheek"] = (
        svg_to_pil(
            f"""<ellipse cx="14" cy="14" rx="8.5" ry="5.0" fill="#FF7D73" opacity="0.62"/>""",
            28, 28,
        ),
        0.5, 0.5,
    )
    sprites["mouth_smile"] = (
        svg_to_pil(
            f"""<path d="M8 12 C11 17, 17 17, 20 12" fill="none" stroke="{INK}" stroke-width="2.8" stroke-linecap="round"/>""",
            28, 28,
        ),
        0.5, 0.5,
    )
    sprites["mouth_o"] = (
        svg_to_pil(
            f"""<ellipse cx="14" cy="14" rx="3.4" ry="4.2" fill="#EA5F52" stroke="{INK}" stroke-width="2.2"/>""",
            28, 28,
        ),
        0.5, 0.5,
    )

    # 10. Soft Particles, Ambient Pollen & Glows
    sprites["soft_glow"] = (
        svg_to_pil(
            f"""<defs>{rad_grad("rg", "50%", "50%", "50%", [(0, "#FFFFFF", 1), (0.35, "#FFFFFF", 0.55), (1, "#FFFFFF", 0)])}</defs>
            <circle cx="48" cy="48" r="46" fill="url(#rg)"/>""",
            96, 96,
        ),
        0.5, 0.5,
    )
    sprites["puff"] = (
        svg_to_pil(
            f"""<defs>{rad_grad("pf", "50%", "50%", "50%", [(0, "#FFFFFF", 0.94), (0.62, "#FFFFFF", 0.65), (1, "#FFFFFF", 0)])}</defs>
            <circle cx="24" cy="24" r="20" fill="url(#pf)"/>""",
            48, 48,
        ),
        0.5, 0.5,
    )
    sprites["spark"] = (
        svg_to_pil(
            f"""<path d="M18 2 L21.5 14.5 L34 18 L21.5 21.5 L18 34 L14.5 21.5 L2 18 L14.5 14.5 Z" fill="#FFFFFF"/>""",
            36, 36,
        ),
        0.5, 0.5,
    )
    sprites["ring"] = (
        svg_to_pil(
            f"""<circle cx="48" cy="48" r="40" fill="none" stroke="#FFFFFF" stroke-width="5.5" opacity="0.9"/>""",
            96, 96,
        ),
        0.5, 0.5,
    )

    # 11. Crisp UI Icons
    sprites["ico_pause"] = (
        svg_to_pil(
            f"""<rect x="13" y="10" width="8" height="28" rx="3.5" fill="#FFFFFF"/>
            <rect x="27" y="10" width="8" height="28" rx="3.5" fill="#FFFFFF"/>""",
            48, 48,
        ),
        0.5, 0.5,
    )
    sprites["ico_play"] = (
        svg_to_pil(
            f"""<path d="M15 11 C15 9.5, 16.6 8.8, 17.8 9.6 L36 22.4 C37.2 23.2, 37.2 24.8, 36 25.6 L17.8 38.4 C16.6 39.2, 15 38.5, 15 37 Z" fill="#FFFFFF"/>""",
            48, 48,
        ),
        0.5, 0.5,
    )
    sprites["ico_sound_on"] = (
        svg_to_pil(
            f"""<path d="M9 19 L17 19 L26 11 L26 37 L17 29 L9 29 Z" fill="#FFFFFF" stroke="#FFFFFF" stroke-width="2" stroke-linejoin="round"/>
            <path d="M31 18 C34.5 21, 34.5 27, 31 30" fill="none" stroke="#FFFFFF" stroke-width="3" stroke-linecap="round"/>
            <path d="M35.5 13.5 C41 19, 41 29, 35.5 34.5" fill="none" stroke="#FFFFFF" stroke-width="3" stroke-linecap="round"/>""",
            48, 48,
        ),
        0.5, 0.5,
    )
    sprites["ico_sound_off"] = (
        svg_to_pil(
            f"""<path d="M9 19 L17 19 L26 11 L26 37 L17 29 L9 29 Z" fill="#FFFFFF" stroke="#FFFFFF" stroke-width="2" stroke-linejoin="round" opacity="0.65"/>
            <line x1="31" y1="18" x2="40" y2="30" stroke="#FFFFFF" stroke-width="3.2" stroke-linecap="round"/>
            <line x1="40" y1="18" x2="31" y2="30" stroke="#FFFFFF" stroke-width="3.2" stroke-linecap="round"/>""",
            48, 48,
        ),
        0.5, 0.5,
    )
    sprites["ico_btn_l"] = (
        svg_to_pil(
            f"""<path d="M31 10 L15 24 L31 38" fill="none" stroke="#FFFFFF" stroke-width="5.5" stroke-linecap="round" stroke-linejoin="round"/>""",
            48, 48,
        ),
        0.5, 0.5,
    )
    sprites["ico_btn_r"] = (
        svg_to_pil(
            f"""<path d="M17 10 L33 24 L17 38" fill="none" stroke="#FFFFFF" stroke-width="5.5" stroke-linecap="round" stroke-linejoin="round"/>""",
            48, 48,
        ),
        0.5, 0.5,
    )

    # 12. Cohesive Seasonal Platforms (168x58, anchor y=0.22)
    def make_plat(gid, top1, top2, top3, bot1, bot2, trim_svg=""):
        return (
            svg_to_pil(
                f"""<defs>
                {lin_grad(gid+"b", "0%", "0%", "0%", "100%", [(0, bot1, 1), (1, bot2, 1)])}
                {lin_grad(gid+"t", "0%", "0%", "0%", "100%", [(0, top1, 1), (0.5, top2, 1), (1, top3, 1)])}
                </defs>
                <ellipse cx="84" cy="45" rx="68" ry="9" fill="{INK}" opacity="0.16"/>
                <path d="M16 17 Q84 12 152 17 C156 29, 142 41, 120 43 C96 46, 70 46, 48 43 C26 40, 12 29, 16 17 Z" fill="url(#{gid}b)" stroke="{INK}" stroke-width="2.6" stroke-linejoin="round"/>
                <path d="M10 15 C12 7, 28 5, 48 6 C72 4, 98 4, 122 6 C142 6, 156 9, 158 16 C158 22, 147 26, 134 24 C122 28, 108 26, 94 23 C80 28, 64 27, 50 23 C36 27, 20 26, 10 15 Z" fill="url(#{gid}t)" stroke="{INK}" stroke-width="2.6" stroke-linejoin="round"/>
                <path d="M22 10 Q84 7 146 10" fill="none" stroke="#FFFFFF" stroke-width="2.2" stroke-linecap="round" opacity="0.45"/>
                {trim_svg}""",
                168, 58,
            ),
            0.5, 0.22,
        )

    # 0: Spring Blossom
    sprites["plat_blossom"] = make_plat("s0a", "#FFB7D5", "#FF8AB8", "#E65C94", "#7D564A", "#563832",
        '<circle cx="32" cy="14" r="4.5" fill="#FFE6F2"/><circle cx="32" cy="14" r="1.8" fill="#FFD166"/>'
        '<circle cx="132" cy="15" r="4.5" fill="#FFE6F2"/><circle cx="132" cy="15" r="1.8" fill="#FFD166"/>'
        '<circle cx="84" cy="12" r="3.5" fill="#FFF2F8"/>')
    sprites["plat_blossom_b"] = make_plat("s0b", "#FFCBE0", "#F79BC1", "#D86A98", "#8A6254", "#5F4038",
        '<ellipse cx="52" cy="14" rx="5" ry="3" fill="#FFF0F6"/><ellipse cx="114" cy="14" rx="5" ry="3" fill="#FFF0F6"/>')

    # 2: Tropical Monsoon
    sprites["plat_monsoon"] = make_plat("s2a", "#7FE3C3", "#3EC49B", "#229172", "#47606E", "#2D3F4B",
        '<path d="M36 26 Q34 34 38 38" fill="none" stroke="#99F6D8" stroke-width="2.4" stroke-linecap="round"/>'
        '<path d="M130 25 Q132 33 128 37" fill="none" stroke="#99F6D8" stroke-width="2.4" stroke-linecap="round"/>')
    sprites["plat_canopy"] = make_plat("s2b", "#9AE68A", "#54BD68", "#2E8A49", "#5C4B3E", "#3B2F27",
        '<circle cx="44" cy="13" r="3.2" fill="#E3FFBA"/><circle cx="122" cy="13" r="3.2" fill="#E3FFBA"/>')

    # 3: Sunlit Desert
    sprites["plat_desert"] = make_plat("s3a", "#FFD38A", "#F2A950", "#C97A2E", "#A65A38", "#733923",
        '<path d="M40 16 L54 16 L47 22 Z" fill="#46D6C8" opacity="0.85"/><path d="M114 16 L128 16 L121 22 Z" fill="#46D6C8" opacity="0.85"/>')
    sprites["plat_desert_b"] = make_plat("s3b", "#FFE0A8", "#EB9F4C", "#BE6E29", "#945034", "#633222",
        '<rect x="68" y="13" width="32" height="5" rx="2.5" fill="#52E0D2" opacity="0.85"/>')

    # 4: Autumn Harvest
    sprites["plat_autumn"] = make_plat("s4a", "#FFB35C", "#E87A35", "#B84C20", "#6B4232", "#472A20",
        '<ellipse cx="38" cy="14" rx="5.5" ry="3.2" fill="#FFE07D"/><ellipse cx="128" cy="14" rx="5.5" ry="3.2" fill="#FF6B4A"/>')
    sprites["plat_autumn_b"] = make_plat("s4b", "#FFC970", "#E38B3A", "#AD5824", "#754A38", "#4D2F24",
        '<circle cx="84" cy="13" r="4" fill="#FFE48F"/><circle cx="54" cy="16" r="3" fill="#FF7657"/>')

    # 5: Winter Frost
    sprites["plat_snow"] = make_plat("s5a", "#FFFFFF", "#DCF0FF", "#A8D4F5", "#5C7394", "#3E506B",
        '<path d="M44 25 L48 34 L52 25" fill="#DCF0FF" stroke="{INK}" stroke-width="1.6"/>'
        '<path d="M116 25 L120 34 L124 25" fill="#DCF0FF" stroke="{INK}" stroke-width="1.6"/>')
    sprites["plat_frost"] = (
        svg_to_pil(
            f"""<defs>
            {lin_grad("iceT", "0%", "0%", "0%", "100%", [(0, "#E8FBFF", 1), (0.45, "#9EEBFF", 1), (1, "#55C4F2", 1)])}
            </defs>
            <ellipse cx="84" cy="43" rx="68" ry="8" fill="{INK}" opacity="0.14"/>
            <path d="M14 13 C16 6, 36 5, 84 5 C132 5, 152 6, 154 13 L148 30 C142 36, 126 37, 84 37 C42 37, 26 36, 20 30 Z" fill="url(#iceT)" stroke="{INK}" stroke-width="2.6" stroke-linejoin="round"/>
            <path d="M28 11 L48 11 L38 22 Z" fill="#FFFFFF" opacity="0.55"/>
            <path d="M98 10 L118 10 L108 21 Z" fill="#FFFFFF" opacity="0.45"/>
            <path d="M24 9 Q84 6 144 9" fill="none" stroke="#FFFFFF" stroke-width="2.4" stroke-linecap="round" opacity="0.8"/>""",
            168, 54,
        ),
        0.5, 0.22,
    )

    # 6: Aurora Cosmos
    sprites["plat_celestial"] = make_plat("s6a", "#9CE8FF", "#68A8FF", "#4868D8", "#352A63", "#1E1740",
        '<polygon points="44,9 46,14 51,15 46,16 44,21 42,16 37,15 42,14" fill="#FFF6B3"/>'
        '<polygon points="124,9 126,14 131,15 126,16 124,21 122,16 117,15 122,14" fill="#FFF6B3"/>')
    sprites["plat_crystal"] = make_plat("s6b", "#E0B3FF", "#A970FF", "#7342CC", "#3A2866", "#231742",
        '<polygon points="84,7 89,14 84,21 79,14" fill="#7CF7FF" stroke="{INK}" stroke-width="1.5"/>')

    # 13. Mechanical Platforms (Elevator & Phase)
    sprites["plat_elev"] = (
        svg_to_pil(
            f"""<defs>
            {lin_grad("elB", "0%", "0%", "0%", "100%", [(0, "#FFE082", 1), (0.5, "#F2B649", 1), (1, "#C47D27", 1)])}
            </defs>
            <ellipse cx="84" cy="43" rx="64" ry="8" fill="{INK}" opacity="0.16"/>
            <rect x="14" y="9" width="140" height="24" rx="11" fill="url(#elB)" stroke="{INK}" stroke-width="2.6"/>
            <path d="M74 22 L84 13 L94 22" fill="none" stroke="#FFFFFF" stroke-width="3" stroke-linecap="round" stroke-linejoin="round"/>
            <path d="M26 14 L52 14" stroke="#FFF4C2" stroke-width="2.2" stroke-linecap="round" opacity="0.7"/>
            <path d="M116 14 L142 14" stroke="#FFF4C2" stroke-width="2.2" stroke-linecap="round" opacity="0.7"/>""",
            168, 54,
        ),
        0.5, 0.25,
    )
    sprites["plat_phase"] = (
        svg_to_pil(
            f"""<defs>
            {lin_grad("phB", "0%", "0%", "0%", "100%", [(0, "#C79BFF", 1), (1, "#7B4CE0", 1)])}
            </defs>
            <rect x="14" y="8" width="140" height="24" rx="12" fill="url(#phB)" stroke="{INK}" stroke-width="2.6"/>
            <path d="M28 14 Q84 11 140 14" fill="none" stroke="#F3E6FF" stroke-width="2.4" stroke-linecap="round" opacity="0.75"/>
            <circle cx="48" cy="20" r="3" fill="#8CF7FF"/><circle cx="84" cy="20" r="3.5" fill="#8CF7FF"/><circle cx="120" cy="20" r="3" fill="#8CF7FF"/>""",
            168, 48,
        ),
        0.5, 0.22,
    )
    sprites["plat_phase_ghost"] = (
        svg_to_pil(
            f"""<rect x="14" y="8" width="140" height="24" rx="12" fill="#B58CFF" fill-opacity="0.22" stroke="#D8C2FF" stroke-width="2.4" stroke-dasharray="8 6"/>""",
            168, 48,
        ),
        0.5, 0.22,
    )
    sprites["plat_bell"] = (
        svg_to_pil(
            f"""<defs>
            {lin_grad("blB", "0%", "0%", "0%", "100%", [(0, "#FFF2A6", 1), (0.55, "#F7B538", 1), (1, "#C97518", 1)])}
            {rad_grad("blD", "40%", "35%", "65%", [(0, "#FFFBE0", 1), (0.6, "#FFD15C", 1), (1, "#D6821E", 1)])}
            </defs>
            <ellipse cx="84" cy="46" rx="64" ry="7" fill="{INK}" opacity="0.16"/>
            <rect x="14" y="18" width="140" height="22" rx="11" fill="url(#blB)" stroke="{INK}" stroke-width="2.6"/>
            <path d="M68 18 C68 6, 100 6, 100 18 Z" fill="url(#blD)" stroke="{INK}" stroke-width="2.4"/>
            <circle cx="84" cy="7" r="4" fill="#FFF7C2" stroke="{INK}" stroke-width="2"/>
            <path d="M28 24 L52 24 M116 24 L140 24" stroke="#FFF9D6" stroke-width="2.4" stroke-linecap="round"/>""",
            168, 56,
        ),
        0.5, 0.38,
    )
    sprites["plat_conveyor"] = (
        svg_to_pil(
            f"""<defs>
            {lin_grad("cvB", "0%", "0%", "0%", "100%", [(0, "#6AF0E0", 1), (0.5, "#2BB8B0", 1), (1, "#18737A", 1)])}
            </defs>
            <ellipse cx="84" cy="43" rx="64" ry="7" fill="{INK}" opacity="0.16"/>
            <rect x="14" y="9" width="140" height="24" rx="12" fill="url(#cvB)" stroke="{INK}" stroke-width="2.6"/>
            <path d="M38 15 L47 21 L38 27 M62 15 L71 21 L62 27 M86 15 L95 21 L86 27 M110 15 L119 21 L110 27" fill="none" stroke="#FFF8B8" stroke-width="3.2" stroke-linecap="round" stroke-linejoin="round"/>""",
            168, 52,
        ),
        0.5, 0.24,
    )
    sprites["plat_wind"] = (
        svg_to_pil(
            f"""<defs>
            {lin_grad("wnB", "0%", "0%", "0%", "100%", [(0, "#B8F8FF", 1), (0.55, "#5CC8F2", 1), (1, "#2A7BB8", 1)])}
            </defs>
            <ellipse cx="84" cy="44" rx="64" ry="7" fill="{INK}" opacity="0.16"/>
            <rect x="14" y="10" width="140" height="24" rx="12" fill="url(#wnB)" stroke="{INK}" stroke-width="2.6"/>
            <path d="M36 16 Q52 10 66 16 T96 16 T128 16" fill="none" stroke="#FFFFFF" stroke-width="2.6" stroke-linecap="round"/>
            <path d="M76 26 L84 18 L92 26" fill="none" stroke="#FFFBE0" stroke-width="2.8" stroke-linecap="round" stroke-linejoin="round"/>""",
            168, 52,
        ),
        0.5, 0.24,
    )
    sprites["plat_warp"] = (
        svg_to_pil(
            f"""<defs>
            {lin_grad("wpB", "0%", "0%", "0%", "100%", [(0, "#FF9EE8", 1), (0.55, "#C44CE0", 1), (1, "#6A2099", 1)])}
            </defs>
            <ellipse cx="84" cy="44" rx="64" ry="7" fill="{INK}" opacity="0.16"/>
            <rect x="14" y="10" width="140" height="24" rx="12" fill="url(#wpB)" stroke="{INK}" stroke-width="2.6"/>
            <polygon points="46,16 52,22 46,28 40,22" fill="#FFF2A6"/>
            <polygon points="84,14 91,22 84,30 77,22" fill="#FFFFFF"/>
            <polygon points="122,16 128,22 122,28 116,22" fill="#FFF2A6"/>""",
            168, 52,
        ),
        0.5, 0.24,
    )
    sprites["plat_glass_a"] = (
        svg_to_pil(
            f"""<defs>
            {lin_grad("glA", "0%", "0%", "0%", "100%", [(0, "#E8FBFF", 0.92), (0.55, "#9BE2FF", 0.85), (1, "#58A8DE", 0.90)])}
            </defs>
            <rect x="14" y="9" width="140" height="24" rx="10" fill="url(#glA)" stroke="{INK}" stroke-width="2.5"/>
            <path d="M26 15 L44 15 M32 25 L56 14 M110 26 L132 14" stroke="#FFFFFF" stroke-width="2.4" stroke-linecap="round" opacity="0.85"/>""",
            168, 50,
        ),
        0.5, 0.24,
    )
    sprites["plat_glass_b"] = (
        svg_to_pil(
            f"""<defs>
            {lin_grad("glB", "0%", "0%", "0%", "100%", [(0, "#D6F2FF", 0.85), (0.55, "#78C2EB", 0.78), (1, "#4588BA", 0.84)])}
            </defs>
            <rect x="14" y="9" width="140" height="24" rx="10" fill="url(#glB)" stroke="{INK}" stroke-width="2.5" stroke-dasharray="14 4"/>
            <path d="M52 10 L62 20 L55 31 M84 10 L78 21 L89 32 M116 10 L108 22 L119 32" fill="none" stroke="#FFFFFF" stroke-width="2.2" stroke-linecap="round"/>""",
            168, 50,
        ),
        0.5, 0.24,
    )

    # 13b. Storybook Monsters (5 distinct archetypes)
    sprites["mon_slime"] = (
        svg_to_pil(
            f"""<defs>
            {rad_grad("msG", "38%", "34%", "65%", [(0, "#FF9EB5", 1), (0.55, "#E83E6B", 1), (1, "#9E1942", 1)])}
            </defs>
            <path d="M12 46 C10 26, 20 14, 34 14 C48 14, 58 26, 56 46 C56 54, 46 58, 34 58 C22 58, 12 54, 12 46 Z" fill="url(#msG)" stroke="{INK}" stroke-width="2.8"/>
            <polygon points="22,16 26,7 31,15" fill="#FFD166" stroke="{INK}" stroke-width="2"/>
            <polygon points="37,15 42,7 46,16" fill="#FFD166" stroke="{INK}" stroke-width="2"/>
            <circle cx="26" cy="34" r="4.5" fill="#FFFFFF"/><circle cx="42" cy="34" r="4.5" fill="#FFFFFF"/>
            <circle cx="27" cy="34" r="2.2" fill="{INK}"/><circle cx="41" cy="34" r="2.2" fill="{INK}"/>
            <path d="M21 27 L30 30 M47 27 L38 30" stroke="{INK}" stroke-width="2.6" stroke-linecap="round"/>
            <path d="M27 45 L30 49 L34 45 L38 49 L41 45" fill="none" stroke="#FFFFFF" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round"/>""",
            68, 68,
        ),
        0.5, 0.5,
    )
    sprites["mon_urchin"] = (
        svg_to_pil(
            f"""<defs>
            {rad_grad("muG", "42%", "38%", "60%", [(0, "#E68CFF", 1), (0.55, "#942BB8", 1), (1, "#481063", 1)])}
            </defs>
            <polygon points="34,4 39,17 52,10 47,23 62,26 50,34 62,42 47,45 52,58 39,51 34,64 29,51 16,58 21,45 6,42 18,34 6,26 21,23 16,10 29,17" fill="url(#muG)" stroke="{INK}" stroke-width="2.6" stroke-linejoin="round"/>
            <circle cx="34" cy="34" r="14" fill="#68198A" stroke="{INK}" stroke-width="2.2"/>
            <ellipse cx="34" cy="34" rx="7" ry="6" fill="#FFE066" stroke="{INK}" stroke-width="2"/>
            <circle cx="34" cy="34" r="2.8" fill="{INK}"/>""",
            68, 68,
        ),
        0.5, 0.5,
    )
    sprites["mon_swooper"] = (
        svg_to_pil(
            f"""<defs>
            {rad_grad("mwG", "40%", "36%", "62%", [(0, "#9CE8FF", 1), (0.6, "#3C6EE0", 1), (1, "#222E78", 1)])}
            </defs>
            <path d="M34 32 C22 18, 6 20, 4 34 C12 36, 18 42, 24 38 Z" fill="#4C7DF0" stroke="{INK}" stroke-width="2.4" stroke-linejoin="round"/>
            <path d="M34 32 C46 18, 62 20, 64 34 C56 36, 50 42, 44 38 Z" fill="#4C7DF0" stroke="{INK}" stroke-width="2.4" stroke-linejoin="round"/>
            <circle cx="34" cy="36" r="14" fill="url(#mwG)" stroke="{INK}" stroke-width="2.6"/>
            <polygon points="24,25 22,13 30,22" fill="#3C6EE0" stroke="{INK}" stroke-width="2.2"/>
            <polygon points="44,25 46,13 38,22" fill="#3C6EE0" stroke="{INK}" stroke-width="2.2"/>
            <circle cx="29" cy="35" r="3.4" fill="#7CF7FF"/><circle cx="39" cy="35" r="3.4" fill="#7CF7FF"/>
            <circle cx="29" cy="35" r="1.5" fill="{INK}"/><circle cx="39" cy="35" r="1.5" fill="{INK}"/>""",
            68, 68,
        ),
        0.5, 0.5,
    )
    sprites["mon_bomber"] = (
        svg_to_pil(
            f"""<defs>
            {rad_grad("mbG", "38%", "34%", "65%", [(0, "#FFE58F", 1), (0.55, "#FA8C16", 1), (1, "#AD3E08", 1)])}
            </defs>
            <path d="M34 10 L34 18" stroke="{INK}" stroke-width="3" stroke-linecap="round"/>
            <circle cx="34" cy="8" r="4.5" fill="#FF4D4F" stroke="{INK}" stroke-width="2"/>
            <circle cx="34" cy="37" r="19" fill="url(#mbG)" stroke="{INK}" stroke-width="2.8"/>
            <circle cx="26" cy="34" r="4" fill="#FFFFFF"/><circle cx="42" cy="34" r="4" fill="#FFFFFF"/>
            <circle cx="27" cy="34" r="2" fill="{INK}"/><circle cx="41" cy="34" r="2" fill="{INK}"/>
            <path d="M22 27 L30 30 M46 27 L38 30" stroke="{INK}" stroke-width="2.5" stroke-linecap="round"/>
            <ellipse cx="34" cy="44" rx="5" ry="3.5" fill="#5C1908"/>""",
            68, 68,
        ),
        0.5, 0.5,
    )
    sprites["mon_charger"] = (
        svg_to_pil(
            f"""<defs>
            {rad_grad("mcG", "38%", "34%", "65%", [(0, "#FFB88C", 1), (0.55, "#E0483E", 1), (1, "#781B24", 1)])}
            </defs>
            <path d="M18 22 L8 14 L14 28 Z" fill="#FFE066" stroke="{INK}" stroke-width="2.2" stroke-linejoin="round"/>
            <path d="M50 22 L60 14 L54 28 Z" fill="#FFE066" stroke="{INK}" stroke-width="2.2" stroke-linejoin="round"/>
            <rect x="14" y="20" width="40" height="32" rx="15" fill="url(#mcG)" stroke="{INK}" stroke-width="2.8"/>
            <path d="M16 34 L52 34" stroke="{INK}" stroke-width="2.2" opacity="0.45"/>
            <circle cx="26" cy="32" r="4" fill="#FFF7C2"/><circle cx="42" cy="32" r="4" fill="#FFF7C2"/>
            <circle cx="26" cy="32" r="1.9" fill="{INK}"/><circle cx="42" cy="32" r="1.9" fill="{INK}"/>""",
            68, 68,
        ),
        0.5, 0.5,
    )

    # 14. Cohesive Hazard (Storm/Frost Thorn Drop) & Giant Powerup
    sprites["hazard_shard"] = (
        svg_to_pil(
            f"""<defs>
            {rad_grad("hzG", "50%", "58%", "52%", [(0, "#FF9EBA", 1), (0.55, "#E03B70", 1), (1, "#7B1D4E", 1)])}
            </defs>
            <path d="M24 4 C29 18, 40 28, 40 39 C40 48, 33 54, 24 54 C15 54, 8 48, 8 39 C8 28, 19 18, 24 4 Z" fill="url(#hzG)" stroke="{INK}" stroke-width="2.6" stroke-linejoin="round"/>
            <path d="M24 14 C27 23, 32 30, 32 37 C32 42, 28 45, 24 45 C20 45, 16 42, 16 37 C16 30, 21 23, 24 14 Z" fill="#FFD1E1" opacity="0.45"/>
            <ellipse cx="19" cy="34" rx="2.6" ry="5" transform="rotate(-14 19 34)" fill="#FFFFFF" opacity="0.75"/>""",
            48, 58,
        ),
        0.5, 0.5,
    )
    sprites["pickup_giant"] = (
        svg_to_pil(
            f"""<defs>
            {rad_grad("pgG", "38%", "35%", "62%", [(0, "#FFF6A3", 1), (0.55, "#FFB732", 1), (1, "#E66E19", 1)])}
            </defs>
            <circle cx="26" cy="27" r="18" fill="url(#pgG)" stroke="{INK}" stroke-width="2.6"/>
            <polygon points="26,14 29,22 38,22 31,27 33,36 26,31 19,36 21,27 14,22 23,22" fill="#FFFBE0" stroke="{INK}" stroke-width="1.6" stroke-linejoin="round"/>""",
            52, 52,
        ),
        0.5, 0.5,
    )

    # 15. Seven Distinct Characters (72x72, clean Storybook silhouettes)
    def make_char(svg_inner):
        return (svg_to_pil(svg_inner, 72, 72), 0.5, 0.5)

    sprites["char_sprout"] = make_char(
        f"""<defs>{rad_grad("c0", "38%", "34%", "65%", [(0, "#FFFDF5", 1), (0.65, "#FFF3D6", 1), (1, "#E8D0A8", 1)])}</defs>
        <ellipse cx="36" cy="39" rx="25" ry="23" fill="url(#c0)" stroke="{INK}" stroke-width="2.8"/>
        <ellipse cx="29" cy="27" rx="7" ry="4" transform="rotate(-20 29 27)" fill="#FFFFFF" opacity="0.7"/>"""
    )
    sprites["char_rose"] = make_char(
        f"""<defs>{rad_grad("c1", "38%", "34%", "65%", [(0, "#FFF2F7", 1), (0.65, "#FFB8D4", 1), (1, "#E37BA5", 1)])}</defs>
        <ellipse cx="36" cy="40" rx="25" ry="22" fill="url(#c1)" stroke="{INK}" stroke-width="2.8"/>
        <path d="M28 19 C24 10, 34 8, 36 16 C38 8, 48 10, 44 19 Z" fill="#FF85B3" stroke="{INK}" stroke-width="2.2" stroke-linejoin="round"/>"""
    )
    sprites["char_mint"] = make_char(
        f"""<defs>{rad_grad("c2", "38%", "34%", "65%", [(0, "#F0FFF8", 1), (0.65, "#9BF0CB", 1), (1, "#50BF94", 1)])}</defs>
        <ellipse cx="36" cy="40" rx="25" ry="22" fill="url(#c2)" stroke="{INK}" stroke-width="2.8"/>
        <circle cx="31" cy="17" r="5" fill="#73E6A8" stroke="{INK}" stroke-width="2"/><circle cx="41" cy="17" r="5" fill="#73E6A8" stroke="{INK}" stroke-width="2"/>"""
    )
    sprites["char_bunny"] = make_char(
        f"""<defs>{rad_grad("c3", "38%", "34%", "65%", [(0, "#FFFFFF", 1), (0.65, "#E0F2FF", 1), (1, "#A8D0F0", 1)])}</defs>
        <ellipse cx="25" cy="19" rx="6" ry="15" transform="rotate(-10 25 19)" fill="#F2F9FF" stroke="{INK}" stroke-width="2.6"/>
        <ellipse cx="25" cy="20" rx="3" ry="9" transform="rotate(-10 25 20)" fill="#FFB8D2"/>
        <ellipse cx="47" cy="19" rx="6" ry="15" transform="rotate(10 47 19)" fill="#F2F9FF" stroke="{INK}" stroke-width="2.6"/>
        <ellipse cx="47" cy="20" rx="3" ry="9" transform="rotate(10 47 20)" fill="#FFB8D2"/>
        <ellipse cx="36" cy="43" rx="24" ry="21" fill="url(#c3)" stroke="{INK}" stroke-width="2.8"/>"""
    )
    sprites["char_kitsune"] = make_char(
        f"""<defs>{rad_grad("c4", "38%", "34%", "65%", [(0, "#FFF8EE", 1), (0.65, "#FFD2A6", 1), (1, "#EB9259", 1)])}</defs>
        <polygon points="15,32 14,10 30,22" fill="#FFA86B" stroke="{INK}" stroke-width="2.6" stroke-linejoin="round"/>
        <polygon points="57,32 58,10 42,22" fill="#FFA86B" stroke="{INK}" stroke-width="2.6" stroke-linejoin="round"/>
        <ellipse cx="36" cy="41" rx="25" ry="22" fill="url(#c4)" stroke="{INK}" stroke-width="2.8"/>
        <polygon points="36,24 38,28 42,29 38,30 36,34 34,30 30,29 34,28" fill="#FF5978"/>"""
    )
    sprites["char_slime"] = make_char(
        f"""<defs>{rad_grad("c5", "38%", "34%", "65%", [(0, "#B3F6FF", 1), (0.55, "#6B9DFF", 1), (1, "#5348C7", 1)])}</defs>
        <path d="M12 44 C12 24, 24 14, 36 14 C48 14, 60 24, 60 44 C60 57, 50 63, 36 63 C22 63, 12 57, 12 44 Z" fill="url(#c5)" stroke="{INK}" stroke-width="2.8"/>
        <polygon points="36,24 38,29 43,30 38,31 36,36 34,31 29,30 34,29" fill="#FFF7B2" opacity="0.9"/>"""
    )
    sprites["char_acorn"] = make_char(
        f"""<defs>{rad_grad("c6", "38%", "34%", "65%", [(0, "#FFE4BA", 1), (0.65, "#E0A56C", 1), (1, "#B06D3B", 1)])}</defs>
        <ellipse cx="36" cy="43" rx="23" ry="20" fill="url(#c6)" stroke="{INK}" stroke-width="2.8"/>
        <path d="M12 33 C14 17, 58 17, 60 33 C52 29, 20 29, 12 33 Z" fill="#7D492D" stroke="{INK}" stroke-width="2.6" stroke-linejoin="round"/>
        <path d="M36 18 L38 10" stroke="{INK}" stroke-width="3.2" stroke-linecap="round"/>"""
    )
    return sprites


def build_cosmetics():
    """Self-contained Storybook SVG wearables matching the ink outline."""
    def c_svg(w, h, body):
        return (svg_to_pil(body, w, h), 0.5, 0.5)

    c = {}
    c["cos_scarf"] = c_svg(120, 56,
        f'<path d="M16 18 Q60 30 104 18 Q106 32 94 34 Q60 44 26 34 Q14 32 16 18 Z" fill="#FF6B7A" stroke="{INK}" stroke-width="2.6" stroke-linejoin="round"/>'
        f'<path d="M74 28 L92 48 L74 50 L64 34 Z" fill="#E84A5F" stroke="{INK}" stroke-width="2.4" stroke-linejoin="round"/>')
    c["cos_goggles"] = c_svg(112, 48,
        f'<rect x="10" y="18" width="92" height="10" rx="4" fill="#594038" stroke="{INK}" stroke-width="2.2"/>'
        f'<circle cx="36" cy="24" r="15" fill="#7DE5FF" stroke="{INK}" stroke-width="2.8"/>'
        f'<circle cx="76" cy="24" r="15" fill="#7DE5FF" stroke="{INK}" stroke-width="2.8"/>'
        f'<circle cx="31" cy="19" r="4" fill="#FFFFFF" opacity="0.75"/><circle cx="71" cy="19" r="4" fill="#FFFFFF" opacity="0.75"/>')
    c["cos_wizhat"] = c_svg(112, 76,
        f'<ellipse cx="56" cy="62" rx="48" ry="10" fill="#5A4299" stroke="{INK}" stroke-width="2.6"/>'
        f'<path d="M24 58 L52 8 L88 58 Z" fill="#6F52BA" stroke="{INK}" stroke-width="2.6" stroke-linejoin="round"/>'
        f'<path d="M31 48 Q56 54 81 48" fill="none" stroke="#FFD166" stroke-width="4.5"/>')
    c["cos_flower"] = c_svg(116, 52,
        f'<path d="M18 32 Q58 20 98 32" fill="none" stroke="#47A857" stroke-width="5" stroke-linecap="round"/>'
        f'<circle cx="32" cy="26" r="8" fill="#FF94B8" stroke="{INK}" stroke-width="2"/><circle cx="32" cy="26" r="3" fill="#FFE066"/>'
        f'<circle cx="58" cy="20" r="9" fill="#FFFFFF" stroke="{INK}" stroke-width="2"/><circle cx="58" cy="20" r="3.5" fill="#FFE066"/>'
        f'<circle cx="84" cy="26" r="8" fill="#FF94B8" stroke="{INK}" stroke-width="2"/><circle cx="84" cy="26" r="3" fill="#FFE066"/>')
    c["cos_earmuffs"] = c_svg(112, 68,
        f'<path d="M22 40 C22 10, 90 10, 90 40" fill="none" stroke="#FF758F" stroke-width="7" stroke-linecap="round"/>'
        f'<ellipse cx="18" cy="42" rx="12" ry="16" fill="#FFE5EC" stroke="{INK}" stroke-width="2.6"/>'
        f'<ellipse cx="94" cy="42" rx="12" ry="16" fill="#FFE5EC" stroke="{INK}" stroke-width="2.6"/>')
    c["cos_halo"] = c_svg(112, 42,
        f'<ellipse cx="56" cy="21" rx="42" ry="11" fill="none" stroke="#FFF29C" stroke-width="7"/>'
        f'<ellipse cx="56" cy="21" rx="42" ry="11" fill="none" stroke="#FFB703" stroke-width="2.5"/>')
    c["cos_wing_r"] = c_svg(68, 64,
        f'<path d="M10 38 C22 10, 58 8, 60 24 C60 36, 42 46, 12 48 Z" fill="#FFFFFF" stroke="{INK}" stroke-width="2.6" stroke-linejoin="round"/>'
        f'<path d="M18 36 Q38 22 50 24" fill="none" stroke="#D9ECFF" stroke-width="3" stroke-linecap="round"/>')
    c["cos_wing_l"] = c_svg(68, 64,
        f'<path d="M58 38 C46 10, 10 8, 8 24 C8 36, 26 46, 56 48 Z" fill="#FFFFFF" stroke="{INK}" stroke-width="2.6" stroke-linejoin="round"/>'
        f'<path d="M50 36 Q30 22 18 24" fill="none" stroke="#D9ECFF" stroke-width="3" stroke-linecap="round"/>')
    c["cos_bfly"] = c_svg(104, 64,
        f'<path d="M50 34 C30 6, 6 10, 10 30 C14 44, 34 46, 50 38 Z" fill="#9CE5FF" stroke="{INK}" stroke-width="2.4"/>'
        f'<path d="M54 34 C74 6, 98 10, 94 30 C90 44, 70 46, 54 38 Z" fill="#9CE5FF" stroke="{INK}" stroke-width="2.4"/>'
        f'<circle cx="26" cy="26" r="5" fill="#FFF3B0"/><circle cx="78" cy="26" r="5" fill="#FFF3B0"/>')
    c["cos_backpack"] = c_svg(92, 76,
        f'<rect x="18" y="16" width="56" height="50" rx="14" fill="#D98245" stroke="{INK}" stroke-width="2.8"/>'
        f'<rect x="24" y="38" width="44" height="22" rx="8" fill="#B5622B" stroke="{INK}" stroke-width="2.2"/>'
        f'<rect x="41" y="28" width="10" height="8" rx="3" fill="#FFD166" stroke="{INK}" stroke-width="1.8"/>')
    c["cos_strawhat"] = c_svg(116, 60,
        f'<ellipse cx="58" cy="42" rx="52" ry="12" fill="#F4D37E" stroke="{INK}" stroke-width="2.6"/>'
        f'<path d="M30 40 C32 14, 84 14, 86 40 Z" fill="#F7DF9C" stroke="{INK}" stroke-width="2.6"/>'
        f'<path d="M31 34 Q58 39 85 34" fill="none" stroke="#E84A5F" stroke-width="5"/>')
    c["cos_beanie"] = c_svg(84, 72,
        f'<circle cx="42" cy="14" r="9" fill="#FFF2F5" stroke="{INK}" stroke-width="2.4"/>'
        f'<path d="M14 52 C14 22, 70 22, 70 52 Z" fill="#59B2FF" stroke="{INK}" stroke-width="2.6"/>'
        f'<rect x="10" y="46" width="64" height="14" rx="7" fill="#3B8AE0" stroke="{INK}" stroke-width="2.6"/>')
    c["cos_cape"] = c_svg(104, 72,
        f'<path d="M26 14 L78 14 L92 64 Q52 54 12 64 Z" fill="#E84A5F" stroke="{INK}" stroke-width="2.6" stroke-linejoin="round"/>'
        f'<circle cx="52" cy="16" r="5" fill="#FFD166" stroke="{INK}" stroke-width="2"/>')
    c["cos_crown"] = c_svg(92, 54,
        f'<path d="M14 44 L18 14 L34 30 L46 10 L58 30 L74 14 L78 44 Z" fill="#FFD166" stroke="{INK}" stroke-width="2.6" stroke-linejoin="round"/>'
        f'<circle cx="46" cy="30" r="4" fill="#FF5978"/>')
    c["cos_ribbon"] = c_svg(88, 52,
        f'<path d="M44 26 L16 12 L16 40 Z" fill="#FF6B9E" stroke="{INK}" stroke-width="2.4" stroke-linejoin="round"/>'
        f'<path d="M44 26 L72 12 L72 40 Z" fill="#FF6B9E" stroke="{INK}" stroke-width="2.4" stroke-linejoin="round"/>'
        f'<circle cx="44" cy="26" r="7" fill="#FF94B8" stroke="{INK}" stroke-width="2.4"/>')
    print(f"Built {len(c)} self-contained SVG cosmetic sprites")
    return c


ART_DIR = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "art")
PNG_SPRITES = [
    ("star_bumper",      "incoming/star_bumper.png",               72, 0.5, 0.50),
    ("pickup_magnet",    "magnet_pickup.png",                      52, 0.5, 0.50),
    ("pickup_coin",      "incoming/coin.png",                      52, 0.5, 0.50),
    ("treasure_chest",   "incoming/treasure_chest.png",            52, 0.5, 0.50),
    ("portal_disc",      "incoming/portal_disc.png",               56, 0.5, 0.50),
    ("gust_swirl",       "incoming/gust_swirl.png",                64, 0.5, 0.50),
    ("moon_token",       "incoming/moon_token.png",                44, 0.5, 0.50),
]


def _trim_resize(path, target_w):
    im = Image.open(path).convert("RGBA")
    a = np.array(im)[:, :, 3]
    ys, xs = np.where(a > 16)
    if len(xs) == 0:
        return im
    im = im.crop((xs.min(), ys.min(), xs.max() + 1, ys.max() + 1))
    if im.size[0] != target_w:
        th = max(1, round(im.size[1] * target_w / im.size[0]))
        im = im.resize((target_w, th), Image.Resampling.LANCZOS)
    return im


def build_png_sprites():
    sprites, missing = {}, []
    for name, rel, tw, ax, ay in PNG_SPRITES:
        path = os.path.join(ART_DIR, rel)
        if not os.path.exists(path):
            missing.append(name)
            continue
        sprites[name] = (_trim_resize(path, tw), ax, ay)
    if missing:
        print(f"WARN: missing PNG sprite sources: {', '.join(missing)}")
    print(f"Built {len(sprites)} PNG platform/pickup sprites")
    return sprites


def premultiply(im: Image.Image) -> Image.Image:
    arr = np.array(im, dtype=np.float32)
    a = arr[:, :, 3:4] / 255.0
    arr[:, :, :3] = np.clip(arr[:, :, :3] * a, 0.0, 255.0)
    return Image.fromarray(arr.astype(np.uint8), "RGBA")


def pack_atlas(sprites):
    AW, AH = 2048, 2048
    pad = 4
    atlas = Image.new("RGBA", (AW, AH), (0, 0, 0, 0))
    items = sorted(sprites.items(), key=lambda kv: -kv[1][0].height)
    x, y, row_h = pad, pad, 0
    meta = []
    for name, (im, ax, ay) in items:
        im = premultiply(im)
        w, h = im.size
        if x + w + pad > AW:
            x = pad
            y += row_h + pad
            row_h = 0
        assert y + h + pad <= AH, f"Atlas overflow on {name}"
        atlas.paste(im, (x, y))
        u0, v0 = x / AW, y / AH
        u1, v1 = (x + w) / AW, (y + h) / AH
        meta.append((name, u0, v0, u1, v1, w, h, ax, ay))
        x += w + pad
        if h > row_h:
            row_h = h

    atlas.save(os.path.join(OUT_DIR, "atlas.png"))
    with open(os.path.join(OUT_DIR, "atlas.txt"), "w") as f:
        f.write(f"{AW} {AH} {len(meta)}\n")
        for m in meta:
            f.write(f"{m[0]} {m[1]:.6f} {m[2]:.6f} {m[3]:.6f} {m[4]:.6f} {m[5]} {m[6]} {m[7]:.3f} {m[8]:.3f}\n")
    print(f"Built atlas.png ({len(meta)} sprites)")


def build_paper():
    S = 256
    rng = np.random.default_rng(42)
    base = rng.normal(0.5, 0.055, (S, S)).astype(np.float32)
    img = Image.fromarray(np.clip(base * 255.0, 0, 255).astype(np.uint8), "L")
    img = img.filter(ImageFilter.GaussianBlur(1.1))
    arr = np.array(img, dtype=np.uint8)
    rgba = np.stack([arr, arr, arr, np.full_like(arr, 255)], axis=-1)
    Image.fromarray(rgba, "RGBA").save(os.path.join(OUT_DIR, "paper.png"))
    print("Built seamless paper.png")


def build_font():
    font_path = "/usr/share/fonts/Adwaita/AdwaitaSans-Regular.ttf"
    px_size = 56
    if os.path.exists(font_path):
        font = ImageFont.truetype(font_path, px_size)
        try:
            font.set_variation_by_name("ExtraBold")
        except Exception:
            pass
    else:
        font = ImageFont.truetype("/usr/share/fonts/liberation/LiberationSans-Bold.ttf", px_size)

    W, H = 1024, 1024
    im = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    draw = ImageDraw.Draw(im)
    x, y, row_h = 6, 6, 0
    glyphs = []
    for code in range(32, 127):
        ch = chr(code)
        bbox = font.getbbox(ch)
        gw = max(1, bbox[2] - bbox[0] + 8)
        gh = max(1, bbox[3] - bbox[1] + 8)
        adv = font.getlength(ch)
        if x + gw + 6 > W:
            x = 6
            y += row_h + 6
            row_h = 0
        draw.text((x + 4 - bbox[0], y + 4 - bbox[1]), ch, font=font, fill=(255, 255, 255, 255))
        glyphs.append((
            code,
            x / W, y / H, (x + gw) / W, (y + gh) / H,
            float(gw), float(gh),
            float(bbox[0] - 4), float(bbox[1] - 4),
            float(adv),
        ))
        x += gw + 6
        if gh > row_h:
            row_h = gh

    arr = np.array(im, dtype=np.uint8)
    a = arr[:, :, 3]
    arr[:, :, 0] = a
    arr[:, :, 1] = a
    arr[:, :, 2] = a
    Image.fromarray(arr, "RGBA").save(os.path.join(OUT_DIR, "font.png"))
    with open(os.path.join(OUT_DIR, "font.txt"), "w") as f:
        f.write(f"{W} {H} {float(px_size):.1f} {len(glyphs)}\n")
        for g in glyphs:
            f.write(
                f"{g[0]} {g[1]:.6f} {g[2]:.6f} {g[3]:.6f} {g[4]:.6f} "
                f"{g[5]:.1f} {g[6]:.1f} {g[7]:.1f} {g[8]:.1f} {g[9]:.2f}\n"
            )
    print(f"Built AdwaitaSans ExtraBold font.png ({len(glyphs)} glyphs)")


if __name__ == "__main__":
    from gen_pack_content import (
        CHAR_SPECS,
        build_extra_platforms,
        build_52_characters,
        build_104_cosmetics,
    )
    sprites = build_sprites()
    sprites.update(build_cosmetics())
    sprites.update(build_extra_platforms(svg_to_pil))
    sprites.update(build_52_characters(svg_to_pil))
    sprites.update(build_104_cosmetics(svg_to_pil))
    sprites.update(build_png_sprites())
    pack_atlas(sprites)
    build_paper()
    build_font()

    # Emit src/generated_content.h for 52 characters & 104 cosmetics
    src_dir = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "src")
    with open(os.path.join(src_dir, "generated_content.h"), "w") as gf:
        gf.write("// Generated by tools/build_assets.py -- do not edit\n#pragma once\n\n")
        gf.write(f"#define CHAR_COUNT {len(CHAR_SPECS)}\n")
        gf.write("static const char *const GEN_CHAR_NAMES[CHAR_COUNT] = {\n")
        for n, *_ in CHAR_SPECS:
            gf.write(f'    "{n}",\n')
        gf.write("};\n")
        gf.write("static const char *const GEN_CHAR_SPR[CHAR_COUNT] = {\n")
        for i in range(len(CHAR_SPECS)):
            gf.write(f'    "char_{i:02d}",\n')
        gf.write("};\n")
        gf.write("#define GEN_COS_COUNT 104\n")
        gf.write("static const char *const GEN_COS_SPR[GEN_COS_COUNT] = {\n")
        for i in range(104):
            gf.write(f'    "cos_{i:03d}",\n')
        gf.write("};\n")
    print("Generated src/generated_content.h (52 chars, 104 cosmetics)")
