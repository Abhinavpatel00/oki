"""Data-driven Storybook SVG generators for 17 seasons, 52 characters, 104 accessories, and living-world props."""

INK = "#261C38"


def _lin(gid, c1, c2, c3=None):
    if c3 is None:
        return f'<linearGradient id="{gid}" x1="0%" y1="0%" x2="0%" y2="100%"><stop offset="0%" stop-color="{c1}"/><stop offset="100%" stop-color="{c2}"/></linearGradient>'
    return f'<linearGradient id="{gid}" x1="0%" y1="0%" x2="0%" y2="100%"><stop offset="0%" stop-color="{c1}"/><stop offset="50%" stop-color="{c2}"/><stop offset="100%" stop-color="{c3}"/></linearGradient>'


def _rad(gid, c1, c2, c3):
    return f'<radialGradient id="{gid}" cx="38%" cy="34%" r="65%"><stop offset="0%" stop-color="{c1}"/><stop offset="62%" stop-color="{c2}"/><stop offset="100%" stop-color="{c3}"/></radialGradient>'


def build_extra_platforms(svg_to_pil):
    sprites = {}

    def make_plat(gid, t1, t2, t3, b1, b2, trim=""):
        im = svg_to_pil(
            f"""<defs>{_lin(gid+"b", b1, b2)}{_lin(gid+"t", t1, t2, t3)}</defs>
            <ellipse cx="84" cy="45" rx="68" ry="9" fill="{INK}" opacity="0.16"/>
            <path d="M16 17 Q84 12 152 17 C156 29, 142 41, 120 43 C96 46, 70 46, 48 43 C26 40, 12 29, 16 17 Z" fill="url(#{gid}b)" stroke="{INK}" stroke-width="2.6" stroke-linejoin="round"/>
            <path d="M10 15 C12 7, 28 5, 48 6 C72 4, 98 4, 122 6 C142 6, 156 9, 158 16 C158 22, 147 26, 134 24 C122 28, 108 26, 94 23 C80 28, 64 27, 50 23 C36 27, 20 26, 10 15 Z" fill="url(#{gid}t)" stroke="{INK}" stroke-width="2.6" stroke-linejoin="round"/>
            <path d="M22 10 Q84 7 146 10" fill="none" stroke="#FFFFFF" stroke-width="2.2" stroke-linecap="round" opacity="0.45"/>
            {trim}""",
            168, 58,
        )
        return (im, 0.5, 0.22)

    # Rainy Petrichor Valley (water-puddle & lilypad tiles)
    sprites["plat_rainy_a"] = make_plat("rnA", "#8FE8D4", "#47C4A8", "#238F77", "#3D5C63", "#263B42",
        '<ellipse cx="84" cy="14" rx="28" ry="5" fill="#BDF7FF" opacity="0.75"/>'
        '<ellipse cx="84" cy="14" rx="18" ry="3" fill="none" stroke="#FFFFFF" stroke-width="1.6" opacity="0.8"/>')
    sprites["plat_rainy_b"] = make_plat("rnB", "#7BE089", "#42B568", "#228546", "#3E5A4F", "#253831",
        '<circle cx="42" cy="13" r="5" fill="#FF94C2"/><circle cx="42" cy="13" r="2" fill="#FFE680"/>'
        '<ellipse cx="118" cy="14" rx="14" ry="4" fill="#9AF2FF" opacity="0.7"/>')

    # Sunflower Meadow (100% plant-based)
    sprites["plat_sunflower_a"] = make_plat("sfA", "#9EE874", "#5EC452", "#35943B", "#785842", "#4F3728",
        '<circle cx="40" cy="14" r="6" fill="#FFD13B"/><circle cx="40" cy="14" r="2.8" fill="#6E4427"/>'
        '<circle cx="128" cy="14" r="6" fill="#FFD13B"/><circle cx="128" cy="14" r="2.8" fill="#6E4427"/>')
    sprites["plat_sunflower_b"] = make_plat("sfB", "#FFE47A", "#F2B63D", "#C4821D", "#785842", "#4F3728",
        '<circle cx="84" cy="13" r="5" fill="#FFF7C2"/><circle cx="84" cy="13" r="2.2" fill="#6E4427"/>')

    # Bamboo Mist
    sprites["plat_bamboo_a"] = make_plat("bmA", "#9CE6A8", "#50BF73", "#2B8F53", "#567048", "#35472C",
        '<line x1="36" y1="12" x2="36" y2="38" stroke="#2D5E38" stroke-width="2"/><line x1="132" y1="12" x2="132" y2="38" stroke="#2D5E38" stroke-width="2"/>')
    sprites["plat_bamboo_b"] = make_plat("bmB", "#B5ED9A", "#68C962", "#389643", "#4F6B43", "#314229",
        '<ellipse cx="64" cy="14" rx="7" ry="3" fill="#E2FFC4"/><ellipse cx="104" cy="14" rx="7" ry="3" fill="#E2FFC4"/>')

    # Lavender Provence
    sprites["plat_lav_a"] = make_plat("lvA", "#D9B8FF", "#A878F0", "#764AC2", "#756578", "#4D4152",
        '<circle cx="38" cy="13" r="4" fill="#F2E0FF"/><circle cx="48" cy="15" r="3" fill="#F2E0FF"/>'
        '<circle cx="124" cy="13" r="4" fill="#F2E0FF"/>')
    sprites["plat_lav_b"] = make_plat("lvB", "#E6C7FF", "#BA8CF7", "#8559CC", "#806F82", "#564959",
        '<ellipse cx="84" cy="13" rx="16" ry="3.5" fill="#F7EBFF" opacity="0.7"/>')

    # Coral Sea-Glass (no shells/animal parts)
    sprites["plat_coral_a"] = make_plat("crA", "#8CF2E8", "#3ECAC4", "#1E9496", "#426378", "#283E4F",
        '<circle cx="44" cy="14" r="4.5" fill="#FF8FA3"/><circle cx="124" cy="14" r="4.5" fill="#FFD166"/>')
    sprites["plat_coral_b"] = make_plat("crB", "#FFB0C4", "#F27496", "#C4476D", "#426378", "#283E4F",
        '<polygon points="84,8 89,14 84,20 79,14" fill="#9CF7FF"/>')

    # Lantern Market
    sprites["plat_lantern_a"] = make_plat("ltA", "#FF9A76", "#E85D4A", "#B0322A", "#5E383B", "#3B2226",
        '<circle cx="36" cy="15" r="4.5" fill="#FFE680"/><circle cx="132" cy="15" r="4.5" fill="#FFE680"/>')
    sprites["plat_lantern_b"] = make_plat("ltB", "#FFD37A", "#EB963B", "#BA5E1E", "#5E383B", "#3B2226",
        '<rect x="68" y="12" width="32" height="5" rx="2.5" fill="#FFF3B0"/>')

    # Crystal Cavern
    sprites["plat_cavern_a"] = make_plat("cvA", "#92E6FF", "#50A8E8", "#2B6BB8", "#3D325E", "#231C3B",
        '<polygon points="44,7 49,15 44,21 39,15" fill="#D8F8FF"/><polygon points="124,7 129,15 124,21 119,15" fill="#D8F8FF"/>')
    sprites["plat_cavern_b"] = make_plat("cvB", "#D1A3FF", "#965EEB", "#6232B5", "#3D325E", "#231C3B",
        '<polygon points="84,7 90,14 84,21 78,14" fill="#9CF7FF"/>')

    # Candy Cloudland
    sprites["plat_candy_a"] = make_plat("cdA", "#FFE0EE", "#FF9EC7", "#E6679C", "#D69E73", "#A66E49",
        '<circle cx="48" cy="14" r="3" fill="#FFF59E"/><circle cx="84" cy="13" r="3" fill="#9CF7FF"/><circle cx="120" cy="14" r="3" fill="#B2FF9E"/>')
    sprites["plat_candy_b"] = make_plat("cdB", "#D9F7FF", "#94DEFF", "#55B3EB", "#D69E73", "#A66E49",
        '<ellipse cx="84" cy="13" rx="22" ry="4" fill="#FFFFFF" opacity="0.75"/>')

    # Candy World (frosted wafer & mint-swirl sprinkle ledges)
    sprites["plat_candyw_a"] = make_plat("cwA", "#FFD1E6", "#FF75B5", "#D9418A", "#E8B07B", "#B87A48",
        '<rect x="34" y="12" width="10" height="3.5" rx="1.7" fill="#FFF380" transform="rotate(-15 39 14)"/>'
        '<rect x="80" y="11" width="10" height="3.5" rx="1.7" fill="#8CF7E8" transform="rotate(12 85 13)"/>'
        '<rect x="122" y="12" width="10" height="3.5" rx="1.7" fill="#B8FF9E" transform="rotate(-18 127 14)"/>')
    sprites["plat_candyw_b"] = make_plat("cwB", "#C8FFF2", "#75EED8", "#35BFA8", "#E8B07B", "#B87A48",
        '<circle cx="44" cy="13" r="5" fill="#FF85B8"/><circle cx="44" cy="13" r="2.2" fill="#FFFFFF"/>'
        '<circle cx="124" cy="13" r="5" fill="#FF85B8"/><circle cx="124" cy="13" r="2.2" fill="#FFFFFF"/>')

    # Underwater World with Bubbles
    sprites["plat_underwater_a"] = make_plat("uwA", "#8CF7FF", "#34C6DC", "#1685A3", "#2A5778", "#183750",
        '<circle cx="40" cy="13" r="5" fill="#D9FFFF" fill-opacity="0.65" stroke="#FFFFFF" stroke-width="1.3"/>'
        '<circle cx="122" cy="12" r="4" fill="#D9FFFF" fill-opacity="0.65" stroke="#FFFFFF" stroke-width="1.2"/>'
        '<circle cx="84" cy="14" r="3.2" fill="#D9FFFF" fill-opacity="0.7" stroke="#FFFFFF" stroke-width="1.1"/>')
    sprites["plat_underwater_b"] = make_plat("uwB", "#A3FFE8", "#47D6B8", "#1B9682", "#2A5778", "#183750",
        '<circle cx="56" cy="13" r="4.5" fill="#E0FFFF" fill-opacity="0.7" stroke="#FFFFFF" stroke-width="1.2"/>'
        '<circle cx="110" cy="13" r="5.5" fill="#E0FFFF" fill-opacity="0.7" stroke="#FFFFFF" stroke-width="1.3"/>')

    # Cotton / Fluffy World
    sprites["plat_cotton_a"] = make_plat("ctA", "#FFFFFF", "#F5F0FF", "#DFD4F7", "#E2D5F5", "#C4B2E3",
        '<circle cx="34" cy="13" r="7" fill="#FFFFFF" opacity="0.92"/>'
        '<circle cx="84" cy="12" r="8" fill="#FFFFFF" opacity="0.95"/>'
        '<circle cx="134" cy="13" r="7" fill="#FFFFFF" opacity="0.92"/>')
    sprites["plat_cotton_b"] = make_plat("ctB", "#FFF7FA", "#FFE3EE", "#F2C4D8", "#E6D2DC", "#C9AEBC",
        '<circle cx="48" cy="13" r="7.5" fill="#FFF9FC" opacity="0.92"/>'
        '<circle cx="116" cy="13" r="7.5" fill="#FFF9FC" opacity="0.92"/>')

    # Volcanic Ember
    sprites["plat_ember_a"] = make_plat("emA", "#FFB070", "#E86635", "#AD3618", "#473438", "#291D21",
        '<circle cx="48" cy="15" r="3.5" fill="#FFF08A"/><circle cx="120" cy="15" r="3.5" fill="#FFF08A"/>')
    sprites["plat_ember_b"] = make_plat("emB", "#FF8566", "#D94336", "#992121", "#473438", "#291D21",
        '<ellipse cx="84" cy="14" rx="18" ry="3.5" fill="#FFD166" opacity="0.7"/>')

    # Starlight Shrine
    sprites["plat_shrine_a"] = make_plat("shA", "#C4D6FF", "#7D9CF0", "#4A62BF", "#3B3759", "#221F38",
        '<polygon points="84,8 87,13 92,14 87,15 84,20 81,15 76,14 81,13" fill="#FFF7B2"/>')
    sprites["plat_shrine_b"] = make_plat("shB", "#FFCCE0", "#E08BB0", "#AD547E", "#3B3759", "#221F38",
        '<circle cx="42" cy="14" r="3.5" fill="#FFF5C2"/><circle cx="126" cy="14" r="3.5" fill="#FFF5C2"/>')

    # Living-world special tiles & pickups
    sprites["plat_bud_closed"] = make_plat("bdC", "#8CE68C", "#4FB85F", "#2D8542", "#6E5242", "#4A3429",
        f'<circle cx="84" cy="10" r="8" fill="#FF8AB8" stroke="{INK}" stroke-width="2"/>')
    sprites["plat_bud_open"] = make_plat("bdO", "#FFE0EE", "#FF9EC7", "#E05D96", "#6E5242", "#4A3429",
        f'<circle cx="66" cy="10" r="7" fill="#FFB3D1"/><circle cx="102" cy="10" r="7" fill="#FFB3D1"/><circle cx="84" cy="8" r="6" fill="#FFE66D"/>')
    sprites["plat_rainbow"] = make_plat("rbW", "#FF9EBA", "#FFE47A", "#8CE8FF", "#B59EFF", "#7E6CE0",
        '<path d="M22 12 Q84 8 146 12" fill="none" stroke="#FFFFFF" stroke-width="3" opacity="0.8"/>')

    # Empty cage; the colored songbird is drawn behind the bars at runtime so
    # every bird color has a matching cage preview without extra cage art.
    sprites["bird_cage"] = (
        svg_to_pil(
            f"""<path d="M28 4 L28 11" stroke="{INK}" stroke-width="2.6" stroke-linecap="round"/>
            <path d="M12 28 C12 14, 44 14, 44 28 L44 50 L12 50 Z" fill="#D9F4FF" fill-opacity="0.12" stroke="#D9A145" stroke-width="2.8" stroke-linejoin="round"/>
            <line x1="21" y1="18" x2="21" y2="50" stroke="#D9A145" stroke-width="2"/>
            <line x1="35" y1="18" x2="35" y2="50" stroke="#D9A145" stroke-width="2"/>
            <line x1="18" y1="46" x2="38" y2="46" stroke="#B57B2B" stroke-width="2.2" stroke-linecap="round"/>
            <rect x="10" y="48" width="36" height="6" rx="3" fill="#B57B2B" stroke="{INK}" stroke-width="2.2"/>""",
            56, 58,
        ),
        0.5, 0.5,
    )

    def make_songbird(body, wing, tail):
        return (
            svg_to_pil(
                f"""<ellipse cx="24" cy="24" rx="12" ry="10" fill="{body}" stroke="{INK}" stroke-width="2.4"/>
                <path d="M14 20 C6 10, 18 8, 22 18" fill="{wing}" stroke="{INK}" stroke-width="2.2" stroke-linejoin="round"/>
                <polygon points="35,22 43,24 35,27" fill="#FFB703" stroke="{INK}" stroke-width="1.8"/>
                <circle cx="30" cy="21" r="2" fill="{INK}"/>
                <path d="M12 26 L4 22 L8 30 Z" fill="{tail}" stroke="{INK}" stroke-width="1.8"/>""",
                48, 44,
            ),
            0.5, 0.5,
        )

    BIRD_PALETTES = {
        "songbird":          ("#70D6FF", "#A6E8FF", "#4BAEE0"),  # sky
        "songbird_gold":     ("#FFD166", "#FFE9A8", "#E0A22E"),
        "songbird_rose":     ("#FF8AB8", "#FFC1D8", "#D85C8A"),
        "songbird_mint":     ("#7CE8B0", "#B8F5D4", "#3FB87A"),
        "songbird_violet":   ("#B08CFF", "#D8C2FF", "#7B4CE0"),
        "songbird_coral":    ("#FF9E7A", "#FFC7B0", "#D86A45"),
        "songbird_snow":     ("#E8F4FF", "#FFFFFF", "#B8CDE8"),
        "songbird_midnight": ("#5C6BB5", "#93A4F0", "#384480"),
    }
    for name, (body, wing, tail) in BIRD_PALETTES.items():
        sprites[name] = make_songbird(body, wing, tail)

    # Additional cute animals & chibi characters freed from cages
    sprites["critter_bunny"] = (
        svg_to_pil(
            f"""<ellipse cx="18" cy="11" rx="4.5" ry="9" transform="rotate(-10 18 11)" fill="#FFF5F8" stroke="{INK}" stroke-width="2.2"/>
            <ellipse cx="18" cy="11" rx="2" ry="5.5" transform="rotate(-10 18 11)" fill="#FFA8C8"/>
            <ellipse cx="30" cy="11" rx="4.5" ry="9" transform="rotate(10 30 11)" fill="#FFF5F8" stroke="{INK}" stroke-width="2.2"/>
            <ellipse cx="30" cy="11" rx="2" ry="5.5" transform="rotate(10 30 11)" fill="#FFA8C8"/>
            <ellipse cx="24" cy="27" rx="11.5" ry="10.5" fill="#FFF5F8" stroke="{INK}" stroke-width="2.4"/>
            <circle cx="19.5" cy="25" r="1.9" fill="{INK}"/><circle cx="28.5" cy="25" r="1.9" fill="{INK}"/>
            <circle cx="16" cy="28" r="2.2" fill="#FFB3CE" opacity="0.8"/><circle cx="32" cy="28" r="2.2" fill="#FFB3CE" opacity="0.8"/>
            <polygon points="22.5,27 25.5,27 24,29" fill="#FF7EA8"/>""",
            48, 44,
        ),
        0.5, 0.5,
    )
    sprites["critter_kitty"] = (
        svg_to_pil(
            f"""<polygon points="12,18 14,7 22,15" fill="#FFB570" stroke="{INK}" stroke-width="2.2" stroke-linejoin="round"/>
            <polygon points="36,18 34,7 26,15" fill="#FFB570" stroke="{INK}" stroke-width="2.2" stroke-linejoin="round"/>
            <polygon points="14,16 15,10 20,15" fill="#FFD4E2"/><polygon points="34,16 33,10 28,15" fill="#FFD4E2"/>
            <ellipse cx="24" cy="26" rx="12" ry="10.5" fill="#FFB570" stroke="{INK}" stroke-width="2.4"/>
            <ellipse cx="24" cy="29" rx="7" ry="5" fill="#FFF2DC"/>
            <circle cx="19" cy="24" r="2" fill="{INK}"/><circle cx="29" cy="24" r="2" fill="{INK}"/>
            <polygon points="22.5,26.5 25.5,26.5 24,28.5" fill="#FF7A9E"/>
            <path d="M9 26 L15 26.5 M9 29 L15 28.5 M39 26 L33 26.5 M39 29 L33 28.5" stroke="{INK}" stroke-width="1.5" stroke-linecap="round"/>""",
            48, 44,
        ),
        0.5, 0.5,
    )
    sprites["critter_puppy"] = (
        svg_to_pil(
            f"""<ellipse cx="11" cy="25" rx="4.5" ry="9" transform="rotate(14 11 25)" fill="#A86D3B" stroke="{INK}" stroke-width="2.2"/>
            <ellipse cx="37" cy="25" rx="4.5" ry="9" transform="rotate(-14 37 25)" fill="#A86D3B" stroke="{INK}" stroke-width="2.2"/>
            <ellipse cx="24" cy="25" rx="11.5" ry="10.5" fill="#F2C68A" stroke="{INK}" stroke-width="2.4"/>
            <ellipse cx="24" cy="29" rx="6.5" ry="4.5" fill="#FFF2DB"/>
            <circle cx="19.5" cy="23.5" r="2" fill="{INK}"/><circle cx="28.5" cy="23.5" r="2" fill="{INK}"/>
            <ellipse cx="24" cy="27.5" rx="2.6" ry="1.8" fill="{INK}"/>
            <rect x="17" y="34" width="14" height="3.2" rx="1.6" fill="#FF5A78" stroke="{INK}" stroke-width="1.5"/>""",
            48, 44,
        ),
        0.5, 0.5,
    )
    sprites["critter_panda"] = (
        svg_to_pil(
            f"""<circle cx="14" cy="14" r="5" fill="#2B2438" stroke="{INK}" stroke-width="2"/>
            <circle cx="34" cy="14" r="5" fill="#2B2438" stroke="{INK}" stroke-width="2"/>
            <ellipse cx="24" cy="26" rx="12" ry="10.5" fill="#FFFFFF" stroke="{INK}" stroke-width="2.4"/>
            <ellipse cx="18.5" cy="24" rx="3.4" ry="4" transform="rotate(-15 18.5 24)" fill="#2B2438"/>
            <ellipse cx="29.5" cy="24" rx="3.4" ry="4" transform="rotate(15 29.5 24)" fill="#2B2438"/>
            <circle cx="19" cy="23.5" r="1.2" fill="#FFFFFF"/><circle cx="29" cy="23.5" r="1.2" fill="#FFFFFF"/>
            <ellipse cx="24" cy="28" rx="2.2" ry="1.5" fill="{INK}"/>
            <circle cx="15" cy="28.5" r="2" fill="#FFB0C8" opacity="0.8"/><circle cx="33" cy="28.5" r="2" fill="#FFB0C8" opacity="0.8"/>""",
            48, 44,
        ),
        0.5, 0.5,
    )
    sprites["critter_fox"] = (
        svg_to_pil(
            f"""<polygon points="12,18 13,6 22,15" fill="#FF843D" stroke="{INK}" stroke-width="2.2" stroke-linejoin="round"/>
            <polygon points="36,18 35,6 26,15" fill="#FF843D" stroke="{INK}" stroke-width="2.2" stroke-linejoin="round"/>
            <ellipse cx="24" cy="26" rx="12" ry="10" fill="#FF843D" stroke="{INK}" stroke-width="2.4"/>
            <path d="M13 27 Q24 22 35 27 Q32 36 24 36 Q16 36 13 27 Z" fill="#FFF4E6"/>
            <circle cx="19" cy="24" r="1.9" fill="{INK}"/><circle cx="29" cy="24" r="1.9" fill="{INK}"/>
            <circle cx="24" cy="28.5" r="2" fill="{INK}"/>""",
            48, 44,
        ),
        0.5, 0.5,
    )
    sprites["critter_frog"] = (
        svg_to_pil(
            f"""<circle cx="17" cy="16" r="5" fill="#7CE888" stroke="{INK}" stroke-width="2.2"/>
            <circle cx="31" cy="16" r="5" fill="#7CE888" stroke="{INK}" stroke-width="2.2"/>
            <ellipse cx="24" cy="27" rx="12.5" ry="9.5" fill="#7CE888" stroke="{INK}" stroke-width="2.4"/>
            <ellipse cx="24" cy="30" rx="8.5" ry="5.5" fill="#D9FFD6"/>
            <circle cx="17" cy="15.5" r="2.2" fill="{INK}"/><circle cx="31" cy="15.5" r="2.2" fill="{INK}"/>
            <circle cx="17.6" cy="14.8" r="0.8" fill="#FFFFFF"/><circle cx="31.6" cy="14.8" r="0.8" fill="#FFFFFF"/>
            <path d="M19 26 Q24 30 29 26" fill="none" stroke="{INK}" stroke-width="2" stroke-linecap="round"/>
            <circle cx="15" cy="26" r="2" fill="#FF9EBA" opacity="0.75"/><circle cx="33" cy="26" r="2" fill="#FF9EBA" opacity="0.75"/>""",
            48, 44,
        ),
        0.5, 0.5,
    )
    sprites["critter_owl"] = (
        svg_to_pil(
            f"""<polygon points="13,17 11,9 19,14" fill="#A582E8" stroke="{INK}" stroke-width="2"/>
            <polygon points="35,17 37,9 29,14" fill="#A582E8" stroke="{INK}" stroke-width="2"/>
            <ellipse cx="24" cy="25" rx="11.5" ry="11" fill="#A582E8" stroke="{INK}" stroke-width="2.4"/>
            <ellipse cx="24" cy="30" rx="7" ry="5.5" fill="#EDE2FF"/>
            <circle cx="19" cy="22" r="4.2" fill="#FFFDF5" stroke="{INK}" stroke-width="1.8"/>
            <circle cx="29" cy="22" r="4.2" fill="#FFFDF5" stroke="{INK}" stroke-width="1.8"/>
            <circle cx="19.5" cy="22" r="2" fill="{INK}"/><circle cx="28.5" cy="22" r="2" fill="{INK}"/>
            <polygon points="22,25 26,25 24,28.5" fill="#FFB703" stroke="{INK}" stroke-width="1.5"/>""",
            48, 44,
        ),
        0.5, 0.5,
    )
    sprites["critter_star"] = (
        svg_to_pil(
            f"""<ellipse cx="24" cy="8" rx="7.5" ry="2.4" fill="none" stroke="#FFE46B" stroke-width="2.2"/>
            <polygon points="24,11 27.6,19 36.2,19.8 29.6,25.6 31.6,34.2 24,29.6 16.4,34.2 18.4,25.6 11.8,19.8 20.4,19"
                     fill="#FFD95E" stroke="{INK}" stroke-width="2.2" stroke-linejoin="round"/>
            <circle cx="21" cy="22.5" r="1.7" fill="{INK}"/><circle cx="27" cy="22.5" r="1.7" fill="{INK}"/>
            <path d="M22 25.5 Q24 27.5 26 25.5" fill="none" stroke="{INK}" stroke-width="1.8" stroke-linecap="round"/>""",
            48, 44,
        ),
        0.5, 0.5,
    )
    sprites["critter_penguin"] = (
        svg_to_pil(
            f"""<ellipse cx="24" cy="25" rx="11.5" ry="12" fill="#46587A" stroke="{INK}" stroke-width="2.4"/>
            <ellipse cx="24" cy="27.5" rx="8" ry="8.5" fill="#F8FBFF"/>
            <circle cx="19.5" cy="22" r="1.9" fill="{INK}"/><circle cx="28.5" cy="22" r="1.9" fill="{INK}"/>
            <polygon points="21.5,24.5 26.5,24.5 24,27.5" fill="#FFB347" stroke="{INK}" stroke-width="1.4" stroke-linejoin="round"/>
            <circle cx="16.5" cy="25" r="2" fill="#FF9EBA" opacity="0.8"/><circle cx="31.5" cy="25" r="2" fill="#FF9EBA" opacity="0.8"/>""",
            48, 44,
        ),
        0.5, 0.5,
    )
    sprites["critter_koala"] = (
        svg_to_pil(
            f"""<circle cx="12" cy="18" r="6" fill="#A9B3C9" stroke="{INK}" stroke-width="2.2"/>
            <circle cx="12" cy="18" r="3" fill="#FFD8E4"/>
            <circle cx="36" cy="18" r="6" fill="#A9B3C9" stroke="{INK}" stroke-width="2.2"/>
            <circle cx="36" cy="18" r="3" fill="#FFD8E4"/>
            <ellipse cx="24" cy="26" rx="11.5" ry="10.5" fill="#B8C2D8" stroke="{INK}" stroke-width="2.4"/>
            <circle cx="19" cy="24" r="1.9" fill="{INK}"/><circle cx="29" cy="24" r="1.9" fill="{INK}"/>
            <ellipse cx="24" cy="27.5" rx="2.8" ry="3.6" fill="#464B5E"/>""",
            48, 44,
        ),
        0.5, 0.5,
    )
    sprites["critter_bear"] = (
        svg_to_pil(
            f"""<circle cx="14" cy="15" r="4.8" fill="#D4956A" stroke="{INK}" stroke-width="2.1"/>
            <circle cx="14" cy="15" r="2.2" fill="#FFE0C2"/>
            <circle cx="34" cy="15" r="4.8" fill="#D4956A" stroke="{INK}" stroke-width="2.1"/>
            <circle cx="34" cy="15" r="2.2" fill="#FFE0C2"/>
            <ellipse cx="24" cy="26" rx="12" ry="10.5" fill="#D4956A" stroke="{INK}" stroke-width="2.4"/>
            <ellipse cx="24" cy="29" rx="6" ry="4.5" fill="#FFE8D1"/>
            <circle cx="19" cy="24" r="1.9" fill="{INK}"/><circle cx="29" cy="24" r="1.9" fill="{INK}"/>
            <ellipse cx="24" cy="27.5" rx="2.2" ry="1.6" fill="{INK}"/>""",
            48, 44,
        ),
        0.5, 0.5,
    )
    sprites["critter_duck"] = (
        svg_to_pil(
            f"""<path d="M22 14 Q24 8 27 13" fill="none" stroke="#FFD94A" stroke-width="2.6" stroke-linecap="round"/>
            <ellipse cx="24" cy="26" rx="11.5" ry="10.5" fill="#FFE366" stroke="{INK}" stroke-width="2.4"/>
            <circle cx="19.5" cy="23.5" r="1.9" fill="{INK}"/><circle cx="28.5" cy="23.5" r="1.9" fill="{INK}"/>
            <ellipse cx="24" cy="27.5" rx="4.2" ry="2.2" fill="#FF9240" stroke="{INK}" stroke-width="1.5"/>
            <circle cx="15.5" cy="26.5" r="2" fill="#FF98B0" opacity="0.75"/><circle cx="32.5" cy="26.5" r="2" fill="#FF98B0" opacity="0.75"/>""",
            48, 44,
        ),
        0.5, 0.5,
    )
    sprites["critter_axolotl"] = (
        svg_to_pil(
            f"""<path d="M12 20 L6 16 M11 24 L5 24 M12 28 L6 31" stroke="#FF74A4" stroke-width="3" stroke-linecap="round"/>
            <path d="M36 20 L42 16 M37 24 L43 24 M36 28 L42 31" stroke="#FF74A4" stroke-width="3" stroke-linecap="round"/>
            <ellipse cx="24" cy="25" rx="12" ry="10" fill="#FFC2D9" stroke="{INK}" stroke-width="2.4"/>
            <circle cx="19.5" cy="23.5" r="1.9" fill="{INK}"/><circle cx="28.5" cy="23.5" r="1.9" fill="{INK}"/>
            <path d="M21 27 Q24 29.5 27 27" fill="none" stroke="{INK}" stroke-width="1.8" stroke-linecap="round"/>""",
            48, 44,
        ),
        0.5, 0.5,
    )
    sprites["critter_unicorn"] = (
        svg_to_pil(
            f"""<polygon points="24,6 21,16 27,16" fill="#FFD95E" stroke="{INK}" stroke-width="1.8" stroke-linejoin="round"/>
            <polygon points="14,17 16,10 21,15" fill="#FFF7FC" stroke="{INK}" stroke-width="1.8"/>
            <polygon points="34,17 32,10 27,15" fill="#FFF7FC" stroke="{INK}" stroke-width="1.8"/>
            <ellipse cx="24" cy="26.5" rx="11.5" ry="10" fill="#FFF7FC" stroke="{INK}" stroke-width="2.4"/>
            <path d="M16 17 Q24 14 32 17" fill="none" stroke="#FF8AC4" stroke-width="3" stroke-linecap="round"/>
            <circle cx="19.5" cy="25" r="1.9" fill="{INK}"/><circle cx="28.5" cy="25" r="1.9" fill="{INK}"/>
            <circle cx="16" cy="28" r="2" fill="#FFB3D6" opacity="0.8"/><circle cx="32" cy="28" r="2" fill="#FFB3D6" opacity="0.8"/>""",
            48, 44,
        ),
        0.5, 0.5,
    )
    sprites["critter_fairy"] = (
        svg_to_pil(
            f"""<ellipse cx="11" cy="23" rx="6" ry="4" transform="rotate(-22 11 23)" fill="#B8F2FF" stroke="{INK}" stroke-width="1.8"/>
            <ellipse cx="37" cy="23" rx="6" ry="4" transform="rotate(22 37 23)" fill="#B8F2FF" stroke="{INK}" stroke-width="1.8"/>
            <circle cx="24" cy="11" r="4" fill="#FFA8D2" stroke="{INK}" stroke-width="1.8"/>
            <ellipse cx="24" cy="25" rx="10.5" ry="10" fill="#FFE6D4" stroke="{INK}" stroke-width="2.4"/>
            <path d="M14 21 Q24 13 34 21" fill="#FFA8D2" stroke="{INK}" stroke-width="1.8"/>
            <circle cx="20" cy="25" r="1.8" fill="{INK}"/><circle cx="28" cy="25" r="1.8" fill="{INK}"/>
            <path d="M22 28 Q24 30 26 28" fill="none" stroke="{INK}" stroke-width="1.6" stroke-linecap="round"/>""",
            48, 44,
        ),
        0.5, 0.5,
    )
    sprites["critter_astronaut"] = (
        svg_to_pil(
            f"""<line x1="24" y1="6" x2="24" y2="11" stroke="{INK}" stroke-width="2"/>
            <circle cx="24" cy="5.5" r="2.2" fill="#70E4FF" stroke="{INK}" stroke-width="1.5"/>
            <ellipse cx="24" cy="25" rx="12" ry="11.5" fill="#F2F6FF" stroke="{INK}" stroke-width="2.4"/>
            <rect x="15" y="19" width="18" height="11" rx="5.5" fill="#3B4B75" stroke="{INK}" stroke-width="1.8"/>
            <circle cx="20" cy="24.5" r="1.7" fill="#9BF0FF"/><circle cx="28" cy="24.5" r="1.7" fill="#9BF0FF"/>
            <path d="M22 27 Q24 28.5 26 27" fill="none" stroke="#9BF0FF" stroke-width="1.5" stroke-linecap="round"/>""",
            48, 44,
        ),
        0.5, 0.5,
    )

    # Sky Chaser enemy (appears above 5,000m)
    sprites["enemy_chaser"] = (
        svg_to_pil(
            f"""<path d="M12 24 C3 14, 2 28, 12 31 Z" fill="#8C366C" stroke="{INK}" stroke-width="2.2" stroke-linejoin="round"/>
            <path d="M44 24 C53 14, 54 28, 44 31 Z" fill="#8C366C" stroke="{INK}" stroke-width="2.2" stroke-linejoin="round"/>
            <polygon points="17,15 14,5 23,13" fill="#FF4D6D" stroke="{INK}" stroke-width="2" stroke-linejoin="round"/>
            <polygon points="39,15 42,5 33,13" fill="#FF4D6D" stroke="{INK}" stroke-width="2" stroke-linejoin="round"/>
            <ellipse cx="28" cy="27" rx="14" ry="12.5" fill="#5D2A5F" stroke="{INK}" stroke-width="2.6"/>
            <ellipse cx="28" cy="30" rx="10" ry="7.5" fill="#7D3B7A" opacity="0.6"/>
            <polygon points="19,21 25,24 20,27" fill="#FFE066" stroke="{INK}" stroke-width="1.5"/>
            <polygon points="37,21 31,24 36,27" fill="#FFE066" stroke="{INK}" stroke-width="1.5"/>
            <path d="M21 32 Q28 36 35 32" fill="none" stroke="#FF8FA3" stroke-width="2.2" stroke-linecap="round"/>
            <polygon points="24,33 25.5,36 27,33" fill="#FFFFFF"/>
            <polygon points="29,33 30.5,36 32,33" fill="#FFFFFF"/>""",
            56, 52,
        ),
        0.5, 0.5,
    )
    sprites["pickup_umbrella"] = (
        svg_to_pil(
            f"""<path d="M8 28 C10 10, 42 10, 44 28 Q35 23 26 28 Q17 23 8 28 Z" fill="#5ED684" stroke="{INK}" stroke-width="2.6" stroke-linejoin="round"/>
            <path d="M26 26 L26 42 C26 46, 20 46, 20 42" fill="none" stroke="{INK}" stroke-width="2.8" stroke-linecap="round"/>
            <path d="M26 12 L26 26" stroke="#A6F7BD" stroke-width="2" stroke-linecap="round"/>""",
            52, 52,
        ),
        0.5, 0.5,
    )
    sprites["umbrella_open"] = (
        svg_to_pil(
            f"""<path d="M6 34 C10 8, 62 8, 66 34 Q51 27 36 34 Q21 27 6 34 Z" fill="#5ED684" stroke="{INK}" stroke-width="2.6" stroke-linejoin="round"/>
            <path d="M36 32 L36 46" stroke="{INK}" stroke-width="2.8" stroke-linecap="round"/>
            <path d="M24 16 Q36 12 48 16" fill="none" stroke="#C4FFD6" stroke-width="2.2" stroke-linecap="round"/>""",
            72, 50,
        ),
        0.5, 0.85,
    )
    sprites["pickup_clover"] = (
        svg_to_pil(
            f"""<circle cx="19" cy="19" r="9" fill="#63DB7D" stroke="{INK}" stroke-width="2.2"/>
            <circle cx="33" cy="19" r="9" fill="#63DB7D" stroke="{INK}" stroke-width="2.2"/>
            <circle cx="19" cy="31" r="9" fill="#4EC468" stroke="{INK}" stroke-width="2.2"/>
            <circle cx="33" cy="31" r="9" fill="#4EC468" stroke="{INK}" stroke-width="2.2"/>
            <path d="M26 32 L26 46" stroke="{INK}" stroke-width="2.8" stroke-linecap="round"/>""",
            52, 52,
        ),
        0.5, 0.5,
    )
    sprites["pickup_note_up"] = (
        svg_to_pil(
            f"""<path d="M18 38 L18 12 L38 8 L38 34" fill="none" stroke="{INK}" stroke-width="4" stroke-linecap="round" stroke-linejoin="round"/>
            <path d="M18 14 L38 10" stroke="#FFE066" stroke-width="3.5" stroke-linecap="round"/>
            <ellipse cx="12" cy="39" rx="7" ry="5" fill="#FFD166" stroke="{INK}" stroke-width="2.4"/>
            <ellipse cx="32" cy="35" rx="7" ry="5" fill="#FFD166" stroke="{INK}" stroke-width="2.4"/>
            <path d="M47 34 L47 17 M42 22 L47 17 L52 22" fill="none" stroke="#7CE8B0" stroke-width="3" stroke-linecap="round" stroke-linejoin="round"/>""",
            60, 60,
        ),
        0.5, 0.5,
    )
    sprites["pickup_note_down"] = (
        svg_to_pil(
            f"""<path d="M18 38 L18 12 L38 8 L38 34" fill="none" stroke="{INK}" stroke-width="4" stroke-linecap="round" stroke-linejoin="round"/>
            <path d="M18 14 L38 10" stroke="#FFE066" stroke-width="3.5" stroke-linecap="round"/>
            <ellipse cx="12" cy="39" rx="7" ry="5" fill="#FFD166" stroke="{INK}" stroke-width="2.4"/>
            <ellipse cx="32" cy="35" rx="7" ry="5" fill="#FFD166" stroke="{INK}" stroke-width="2.4"/>
            <path d="M47 17 L47 34 M42 29 L47 34 L52 29" fill="none" stroke="#8CC8FF" stroke-width="3" stroke-linecap="round" stroke-linejoin="round"/>""",
            60, 60,
        ),
        0.5, 0.5,
    )

    # ---------------------------------------------------------------
    # Midnight Garden (night biome): moonlit ledges, lantern towers and
    # a single soft petal used by the foreground drift layer.
    # ---------------------------------------------------------------
    sprites["plat_nocturne_a"] = make_plat("ntA", "#58719E", "#2C406C", "#172343",
        "#0A0F20", "#04060D",
        '<ellipse cx="44" cy="13" rx="10" ry="2.7" fill="#FFC46A" opacity="0.85"/>'
        '<ellipse cx="44" cy="13" rx="16" ry="4.5" fill="#FFC46A" opacity="0.16"/>'
        '<circle cx="126" cy="12" r="2.4" fill="#BFE4FF" opacity="0.75"/>'
        '<path d="M108 11 L110 6 L112 11 L117 12 L112 13 L110 18 L108 13 L103 12 Z" fill="#D6E8FF" opacity="0.65"/>')
    sprites["plat_nocturne_b"] = make_plat("ntB", "#637CAC", "#334A7A", "#1A284C",
        "#0B1126", "#05070F",
        '<path d="M20 12 Q84 7 148 12" fill="none" stroke="#FFD98A" stroke-width="1.8" opacity="0.45"/>'
        '<circle cx="84" cy="12" r="4.4" fill="#FFE3A0" opacity="0.92"/>'
        '<circle cx="84" cy="12" r="9" fill="#FFC46A" opacity="0.14"/>'
        '<circle cx="52" cy="13" r="2" fill="#CFE8FF" opacity="0.85"/>'
        '<circle cx="118" cy="13" r="1.7" fill="#CFE8FF" opacity="0.75"/>')

    # Lantern tower A — tiered moon-pagoda silhouette with a lit crown.
    sprites["night_tower_a"] = (
        svg_to_pil(
            f"""<defs>
            <linearGradient id="twAb" x1="0%" y1="0%" x2="0%" y2="100%">
                <stop offset="0%" stop-color="#27345F"/><stop offset="52%" stop-color="#111938"/>
                <stop offset="100%" stop-color="#05080F"/></linearGradient>
            <linearGradient id="twAr" x1="0%" y1="0%" x2="100%" y2="0%">
                <stop offset="0%" stop-color="#6F8DD4" stop-opacity="0.62"/>
                <stop offset="42%" stop-color="#3E548F" stop-opacity="0"/>
                <stop offset="100%" stop-color="#080C18" stop-opacity="0"/></linearGradient>
            <radialGradient id="twAg" cx="50%" cy="50%" r="50%">
                <stop offset="0%" stop-color="#FFE7B0" stop-opacity="0.85"/>
                <stop offset="45%" stop-color="#FFC46A" stop-opacity="0.30"/>
                <stop offset="100%" stop-color="#FFB24A" stop-opacity="0"/></radialGradient>
            </defs>
            <!-- plinth -->
            <path d="M38 418 L130 418 L120 396 L48 396 Z" fill="#070B16" stroke="#1B2650" stroke-width="2"/>
            <!-- lower tier -->
            <path d="M56 396 L112 396 L105 330 L63 330 Z" fill="url(#twAb)" stroke="#1D2A54" stroke-width="2"/>
            <path d="M38 332 Q84 314 130 332 L122 344 Q84 330 46 344 Z" fill="#1A2448" stroke="#2C3C72" stroke-width="1.8"/>
            <!-- middle tier -->
            <path d="M67 330 L101 330 L96 256 L72 256 Z" fill="url(#twAb)" stroke="#1D2A54" stroke-width="2"/>
            <path d="M50 258 Q84 242 118 258 L111 270 Q84 256 57 270 Z" fill="#1A2448" stroke="#2C3C72" stroke-width="1.8"/>
            <!-- upper tier -->
            <path d="M74 256 L94 256 L90 192 L78 192 Z" fill="url(#twAb)" stroke="#1D2A54" stroke-width="2"/>
            <path d="M58 194 Q84 180 110 194 L104 206 Q84 192 64 206 Z" fill="#1A2448" stroke="#2C3C72" stroke-width="1.8"/>
            <!-- spire + crown lantern -->
            <path d="M80 192 L80 66 L88 66 L88 192 Z" fill="url(#twAb)" stroke="#1D2A54" stroke-width="1.6"/>
            <path d="M70 68 L98 68 L94 56 L74 56 Z" fill="#1B2650" stroke="#31427A" stroke-width="1.6"/>
            <circle cx="84" cy="46" r="22" fill="url(#twAg)"/>
            <circle cx="84" cy="46" r="7.5" fill="#FFE7B0"/>
            <circle cx="84" cy="46" r="3.6" fill="#FFF6D8"/>
            <path d="M84 30 L84 38" stroke="#FFD98A" stroke-width="1.6" stroke-linecap="round"/>
            <path d="M84 54 L84 66" stroke="#FFC46A" stroke-width="1.4" stroke-linecap="round" opacity="0.7"/>
            <!-- rim light down the moon side -->
            <path d="M63 394 L69 332 M74 328 L79 258 M81 254 L84 196" stroke="url(#twAr)" stroke-width="2.4" stroke-linecap="round"/>
            <!-- lit windows -->
            <rect x="75" y="352" width="7" height="12" rx="2.4" fill="#FFC46A" opacity="0.9"/>
            <rect x="90" y="358" width="5" height="8" rx="2" fill="#FF9E5A" opacity="0.7"/>
            <rect x="79" y="296" width="6" height="10" rx="2" fill="#FFD98A" opacity="0.85"/>
            <rect x="86" y="222" width="5" height="9" rx="2" fill="#FFC46A" opacity="0.8"/>
            <!-- hanging lanterns under the eaves -->
            <circle cx="54" cy="341" r="3.2" fill="#FFD98A" opacity="0.9"/>
            <circle cx="114" cy="341" r="3.2" fill="#FFD98A" opacity="0.9"/>
            <circle cx="62" cy="267" r="2.6" fill="#FFE3A0" opacity="0.8"/>
            <circle cx="106" cy="267" r="2.6" fill="#FFE3A0" opacity="0.8"/>
            """,
            168, 424,
        ),
        0.5, 1.0,
    )

    # Lantern tower B — slender observatory spire; reads at a glance in a crowd.
    sprites["night_tower_b"] = (
        svg_to_pil(
            f"""<defs>
            <linearGradient id="twBb" x1="0%" y1="0%" x2="0%" y2="100%">
                <stop offset="0%" stop-color="#223058"/><stop offset="55%" stop-color="#0F1632"/>
                <stop offset="100%" stop-color="#05080F"/></linearGradient>
            <linearGradient id="twBr" x1="0%" y1="0%" x2="100%" y2="0%">
                <stop offset="0%" stop-color="#6B89D0" stop-opacity="0.55"/>
                <stop offset="46%" stop-color="#33477F" stop-opacity="0"/>
                <stop offset="100%" stop-color="#070A14" stop-opacity="0"/></linearGradient>
            <radialGradient id="twBg" cx="50%" cy="50%" r="50%">
                <stop offset="0%" stop-color="#BFE9FF" stop-opacity="0.75"/>
                <stop offset="40%" stop-color="#7FC6FF" stop-opacity="0.26"/>
                <stop offset="100%" stop-color="#5AA6E8" stop-opacity="0"/></radialGradient>
            </defs>
            <path d="M34 338 L110 338 L104 320 L40 320 Z" fill="#070B16" stroke="#1A2448" stroke-width="2"/>
            <path d="M46 320 L98 320 L90 118 L54 118 Z" fill="url(#twBb)" stroke="#1C2850" stroke-width="2"/>
            <path d="M44 122 Q70 108 100 122 L94 136 Q70 124 50 136 Z" fill="#1A2448" stroke="#2A3A6E" stroke-width="1.7"/>
            <rect x="50" y="92" width="44" height="30" rx="4" fill="#0B1022" stroke="#2C3C72" stroke-width="2"/>
            <circle cx="72" cy="107" r="18" fill="url(#twBg)"/>
            <circle cx="72" cy="107" r="6" fill="#DFF3FF"/>
            <path d="M46 92 L72 60 L98 92 Z" fill="#182344" stroke="#2C3C72" stroke-width="2"/>
            <path d="M72 60 L72 44" stroke="#BFE4FF" stroke-width="1.8" stroke-linecap="round"/>
            <circle cx="72" cy="42" r="3.6" fill="#E8F8FF"/>
            <path d="M52 318 L58 120" stroke="url(#twBr)" stroke-width="2.2" stroke-linecap="round"/>
            <rect x="64" y="250" width="5" height="14" rx="2.2" fill="#BFE4FF" opacity="0.85"/>
            <rect x="64" y="190" width="5" height="14" rx="2.2" fill="#FFD98A" opacity="0.8"/>
            <rect x="64" y="154" width="5" height="10" rx="2" fill="#BFE4FF" opacity="0.65"/>
            <path d="M64 314 L80 314 L80 296 Q72 288 64 296 Z" fill="#0A0F20" stroke="#243466" stroke-width="1.6"/>
            <path d="M48 324 L96 324" stroke="#FFC46A" stroke-width="1.6" opacity="0.35"/>
            """,
            144, 344,
        ),
        0.5, 1.0,
    )

    # A garden lamppost that lights the climbing route: slim moonlit post,
    # curved arm and a warm hanging lantern. Anchor is the base so it stands
    # on a ledge; mirrored when it grows from the right-hand edge.
    sprites["night_lamp"] = (
        svg_to_pil(
            f"""<defs>
            <linearGradient id="nlP" x1="0%" y1="0%" x2="100%" y2="0%">
                <stop offset="0%" stop-color="#5A74B8"/><stop offset="45%" stop-color="#2A3A66"/>
                <stop offset="100%" stop-color="#111A36"/></linearGradient>
            <linearGradient id="nlG" x1="0%" y1="0%" x2="0%" y2="100%">
                <stop offset="0%" stop-color="#FFFDF0"/><stop offset="45%" stop-color="#FFE08A"/>
                <stop offset="100%" stop-color="#FFB24A"/></linearGradient>
            <radialGradient id="nlA" cx="50%" cy="50%" r="50%">
                <stop offset="0%" stop-color="#FFF3C8" stop-opacity="0.80"/>
                <stop offset="48%" stop-color="#FFD06A" stop-opacity="0.26"/>
                <stop offset="100%" stop-color="#FFB84D" stop-opacity="0"/></radialGradient>
            </defs>
            <!-- warm aura behind the lantern -->
            <circle cx="50" cy="60" r="31" fill="url(#nlA)"/>
            <!-- pedestal -->
            <path d="M22 116 L42 116 L38 106 L26 106 Z" fill="#111A36" stroke="#3C4E82" stroke-width="1.8"/>
            <path d="M28 108 L36 108 L34 96 L30 96 Z" fill="url(#nlP)"/>
            <!-- post -->
            <rect x="29.5" y="48" width="5" height="50" fill="url(#nlP)" stroke="#3C4E82" stroke-width="1.2"/>
            <path d="M31 50 L31 96" stroke="#6C88C8" stroke-width="0.9" opacity="0.55"/>
            <!-- finial and curved arm -->
            <circle cx="32" cy="45" r="4.2" fill="#2A3A66" stroke="#5C74B0" stroke-width="1.4"/>
            <path d="M32 46 Q32 34 46 34 Q54 34 54 42" fill="none" stroke="#3C4E82" stroke-width="4" stroke-linecap="round"/>
            <path d="M33 45 Q34 36 46 36 Q51 36 52 41" fill="none" stroke="#6C88C8" stroke-width="1.1" stroke-linecap="round" opacity="0.6"/>
            <!-- hanging chain + lantern -->
            <path d="M54 42 L54 48" stroke="#5C74B0" stroke-width="1.8" stroke-linecap="round"/>
            <path d="M44 48 Q54 44 64 48 L61 52 L47 52 Z" fill="#2A3A66" stroke="#5C74B0" stroke-width="1.4"/>
            <rect x="46" y="51" width="16" height="18" rx="5" fill="url(#nlG)" stroke="#3C4E82" stroke-width="1.5"/>
            <path d="M54 54 C57 58 57 62 54 65 C51 62 51 58 54 54 Z" fill="#FFF9E6"/>
            <circle cx="54" cy="59.5" r="4.6" fill="#FFF3D2" opacity="0.65"/>
            <path d="M54 69 L48 69 L50 74 L58 74 L60 69 Z" fill="#2A3A66" stroke="#5C74B0" stroke-width="1.3"/>
            <circle cx="54" cy="76.5" r="1.6" fill="#FFD98A"/>
            """,
            64, 120,
        ),
        0.5, 1.0,
    )

    # A little glowing firefly: hot abdomen, pale wings and a baked halo. Drawn
    # additively at night so it reads as a living light, not another star.
    sprites["night_firefly"] = (
        svg_to_pil(
            f"""<defs>
            <radialGradient id="ffG" cx="50%" cy="52%" r="50%">
                <stop offset="0%" stop-color="#FFFFFF" stop-opacity="1"/>
                <stop offset="30%" stop-color="#F2FFB0" stop-opacity="0.95"/>
                <stop offset="62%" stop-color="#B6FF5A" stop-opacity="0.42"/>
                <stop offset="100%" stop-color="#7FE04A" stop-opacity="0"/></radialGradient>
            </defs>
            <!-- baked spherical aura -->
            <circle cx="16" cy="17" r="15.5" fill="url(#ffG)"/>
            <!-- wings -->
            <ellipse cx="9.5" cy="12.5" rx="5.6" ry="3.2" transform="rotate(-26 9.5 12.5)"
                     fill="#F2FFFF" opacity="0.72"/>
            <ellipse cx="22.5" cy="12.5" rx="5.6" ry="3.2" transform="rotate(26 22.5 12.5)"
                     fill="#F2FFFF" opacity="0.72"/>
            <ellipse cx="10.5" cy="20.5" rx="4.4" ry="2.4" transform="rotate(22 10.5 20.5)"
                     fill="#DCFFEE" opacity="0.42"/>
            <ellipse cx="21.5" cy="20.5" rx="4.4" ry="2.4" transform="rotate(-22 21.5 20.5)"
                     fill="#DCFFEE" opacity="0.42"/>
            <!-- head + abdomen -->
            <circle cx="16" cy="12.8" r="2.6" fill="#E6FF96"/>
            <path d="M14.5 10.6 L12.8 7.6 M17.5 10.6 L19.2 7.6"
                  stroke="#D8FF8A" stroke-width="0.9" stroke-linecap="round" opacity="0.8"/>
            <ellipse cx="16" cy="19.5" rx="4.6" ry="5.6" fill="#F6FFC0" stroke="#8FCB3A" stroke-width="0.8"/>
            <circle cx="16" cy="19.0" r="2.4" fill="#FFFFFF"/>
            """,
            32, 32,
        ),
        0.5, 0.5,
    )

    # Soft storybook petal (foreground drift, tinted per season at runtime).
    sprites["night_petal"] = (
        svg_to_pil(
            f"""<defs>
            <radialGradient id="ptG" cx="42%" cy="34%" r="72%">
                <stop offset="0%" stop-color="#FFFFFF" stop-opacity="0.98"/>
                <stop offset="62%" stop-color="#FFE9F2" stop-opacity="0.9"/>
                <stop offset="100%" stop-color="#FFC9DF" stop-opacity="0.55"/></radialGradient>
            </defs>
            <path d="M24 3 C37 9, 45 22, 41 35 C38 45, 28 48, 24 40 C20 48, 10 45, 7 35 C3 22, 11 9, 24 3 Z"
                  fill="url(#ptG)"/>
            <path d="M24 8 L24 38" stroke="#FFFFFF" stroke-width="1.2" stroke-linecap="round" opacity="0.55"/>
            <path d="M24 22 Q18 18 14 20 M24 30 Q30 26 34 28" fill="none" stroke="#FFFFFF" stroke-width="0.9" stroke-linecap="round" opacity="0.4"/>
            """,
            48, 48,
        ),
        0.5, 0.5,
    )

    # ---------------------------------------------------------------
    # Mushroom Hollow (theme 21): a bioluminescent twilight grove.
    # Mossy ledges, distant cap silhouettes, a giant glowing landmark
    # and small undergrowth decorations. All silhouettes are dark teal
    # so the cream/emerald glow spots stay readable at small sizes.
    # ---------------------------------------------------------------
    sprites["plat_shroom_a"] = make_plat("msA", "#B4F5D0", "#58C995", "#24795E",
        "#29464A", "#122428",
        '<ellipse cx="44" cy="13" rx="13" ry="3" fill="#C8FFE4" opacity="0.35"/>'
        '<path d="M40 14 Q40 7 44 7 Q48 7 48 14 Z" fill="#E8FFF2" stroke="#2B6B58" stroke-width="1.3"/>'
        '<path d="M40 9 Q44 5 48 9 Q49 12 44 12 Q39 12 40 9 Z" fill="#9BFFD0"/>'
        '<circle cx="44" cy="9" r="1.1" fill="#FFFFFF"/>'
        '<path d="M122 13 Q122 8 126 8 Q130 8 130 13 Z" fill="#D8FFEA" opacity="0.9"/>'
        '<circle cx="126" cy="9" r="1.1" fill="#FFFFFF" opacity="0.9"/>')
    sprites["plat_shroom_b"] = make_plat("msB", "#C8FAD8", "#6FD8A6", "#2E8D6C",
        "#2B4A4C", "#14292C",
        '<path d="M24 13 Q24 7 28 7 Q32 7 32 13 Z" fill="#D8FFEA" opacity="0.85"/>'
        '<path d="M78 14 Q78 6 84 6 Q90 6 90 14 Z" fill="#F0FFF5" stroke="#2B6B58" stroke-width="1.3"/>'
        '<path d="M78 9 Q84 3 90 9 Q91 12 84 12 Q77 12 78 9 Z" fill="#A8FFD6"/>'
        '<circle cx="84" cy="9" r="1.2" fill="#FFFFFF"/>'
        '<path d="M132 13 Q132 9 136 9 Q140 9 140 13 Z" fill="#D8FFEA" opacity="0.8"/>')

    sprites["bg_shroom_far"] = (
        svg_to_pil(
            f"""<defs>
            <linearGradient id="msFarG" x1="0%" y1="0%" x2="0%" y2="100%">
                <stop offset="0%" stop-color="#264A41" stop-opacity="0"/>
                <stop offset="38%" stop-color="#18342F" stop-opacity="0.72"/>
                <stop offset="100%" stop-color="#081719" stop-opacity="0.96"/></linearGradient>
            <radialGradient id="msFarGlow" cx="50%" cy="50%" r="50%">
                <stop offset="0%" stop-color="#8CFFD4" stop-opacity="0.30"/>
                <stop offset="55%" stop-color="#3ABF94" stop-opacity="0.08"/>
                <stop offset="100%" stop-color="#2A9B7C" stop-opacity="0"/></radialGradient>
            </defs>
            <ellipse cx="166" cy="78" rx="104" ry="58" fill="url(#msFarGlow)"/>
            <!-- distant caps and stems -->
            <path d="M6 126 Q38 84 74 126 Q72 138 38 140 Q10 138 6 126 Z" fill="url(#msFarG)"/>
            <path d="M34 140 Q32 114 38 102 L46 102 Q52 116 50 140 Z" fill="#0A1E1F"/>
            <path d="M68 154 Q68 118 74 102 L82 102 Q88 120 88 154 Z" fill="#091B1C"/>
            <path d="M44 106 Q76 62 112 106 Q110 120 78 122 Q48 120 44 106 Z" fill="url(#msFarG)"/>
            <path d="M106 154 Q106 116 112 98 L120 98 Q126 118 126 154 Z" fill="#0A1C1D"/>
            <path d="M92 102 Q126 58 162 102 Q160 116 126 118 Q96 116 92 102 Z" fill="url(#msFarG)"/>
            <path d="M158 156 Q158 120 164 104 L172 104 Q178 122 178 156 Z" fill="#091A1B"/>
            <path d="M150 108 Q184 66 218 108 Q216 122 184 124 Q154 122 150 108 Z" fill="url(#msFarG)"/>
            <path d="M210 152 Q210 112 216 94 L224 94 Q230 114 230 152 Z" fill="#091A1B"/>
            <path d="M198 98 Q234 48 272 98 Q270 114 234 116 Q202 114 198 98 Z" fill="url(#msFarG)"/>
            <path d="M252 154 Q252 118 258 102 L266 102 Q272 120 272 154 Z" fill="#0A1C1D"/>
            <path d="M240 106 Q276 66 312 106 Q310 120 276 122 Q244 120 240 106 Z" fill="url(#msFarG)"/>
            <!-- undergrowth and hanging fronds -->
            <path d="M0 190 L0 162 Q40 150 78 160 Q120 172 164 158 Q208 146 250 160 Q286 170 320 156 L320 190 Z" fill="#071516" opacity="0.95"/>
            <path d="M18 164 C24 146 34 140 44 142" fill="none" stroke="#0C2420" stroke-width="3" stroke-linecap="round"/>
            <path d="M154 168 C146 150 136 144 126 148" fill="none" stroke="#0C2420" stroke-width="3" stroke-linecap="round"/>
            <path d="M226 164 C232 148 242 142 252 146" fill="none" stroke="#0C2420" stroke-width="3" stroke-linecap="round"/>
            <!-- glowing spores between the caps -->
            <circle cx="54" cy="112" r="2.4" fill="#B8FFD8" opacity="0.55"/>
            <circle cx="102" cy="92" r="1.8" fill="#DFFFEC" opacity="0.45"/>
            <circle cx="176" cy="86" r="2.2" fill="#9BFFD0" opacity="0.45"/>
            <circle cx="252" cy="76" r="2.6" fill="#DFFFEC" opacity="0.55"/>
            <circle cx="292" cy="108" r="1.8" fill="#B8FFD8" opacity="0.40"/>
            """,
            320, 190,
        ),
        0.5, 1.0,
    )

    sprites["bg_shroom_hero"] = (
        svg_to_pil(
            f"""<defs>
            <linearGradient id="msHeroCap" x1="0%" y1="0%" x2="0%" y2="100%">
                <stop offset="0%" stop-color="#A2FFDB"/>
                <stop offset="36%" stop-color="#4BCBA4"/>
                <stop offset="76%" stop-color="#1C7768"/>
                <stop offset="100%" stop-color="#0C3B3A"/></linearGradient>
            <linearGradient id="msHeroStem" x1="0%" y1="0%" x2="100%" y2="0%">
                <stop offset="0%" stop-color="#F2FFF6"/>
                <stop offset="42%" stop-color="#D2F0DC"/>
                <stop offset="100%" stop-color="#6FAE9A"/></linearGradient>
            <radialGradient id="msHeroGlow" cx="50%" cy="50%" r="50%">
                <stop offset="0%" stop-color="#B8FFE0" stop-opacity="0.50"/>
                <stop offset="55%" stop-color="#4FD6A8" stop-opacity="0.16"/>
                <stop offset="100%" stop-color="#2AA98A" stop-opacity="0"/></radialGradient>
            </defs>
            <ellipse cx="110" cy="126" rx="108" ry="98" fill="url(#msHeroGlow)"/>
            <!-- stem -->
            <path d="M86 288 C80 246 84 204 98 174 L126 174 C140 206 142 250 134 288 Z"
                  fill="url(#msHeroStem)" stroke="#12302C" stroke-width="3.4" stroke-linejoin="round"/>
            <path d="M104 180 C100 216 100 252 104 284" fill="none" stroke="#FFFFFF"
                  stroke-width="2.2" opacity="0.35" stroke-linecap="round"/>
            <!-- cap -->
            <path d="M12 138 C16 74 66 34 110 34 C154 34 204 74 208 138
                     C202 160 166 174 110 174 C54 174 18 160 12 138 Z"
                  fill="url(#msHeroCap)" stroke="#0B2423" stroke-width="4" stroke-linejoin="round"/>
            <path d="M26 136 Q110 166 194 136" fill="none" stroke="#D8FFEA"
                  stroke-width="3" opacity="0.55" stroke-linecap="round"/>
            <!-- luminous spots -->
            <ellipse cx="62" cy="92" rx="14" ry="8" fill="#DFFFEC" opacity="0.34" transform="rotate(-14 62 92)"/>
            <ellipse cx="110" cy="76" rx="18" ry="9" fill="#DFFFEC" opacity="0.28"/>
            <ellipse cx="158" cy="94" rx="12" ry="7" fill="#DFFFEC" opacity="0.32" transform="rotate(12 158 94)"/>
            <ellipse cx="88" cy="116" rx="8" ry="5" fill="#DFFFEC" opacity="0.26"/>
            <ellipse cx="138" cy="116" rx="10" ry="5.5" fill="#DFFFEC" opacity="0.24"/>
            <!-- gills under the rim -->
            <path d="M42 150 Q110 184 178 150" fill="none" stroke="#E8FFF2"
                  stroke-width="2.6" opacity="0.62" stroke-linecap="round"/>
            <path d="M58 156 Q110 182 162 156" fill="none" stroke="#C8F5D8"
                  stroke-width="2.0" opacity="0.40" stroke-linecap="round"/>
            <!-- hanging vines and roots -->
            <path d="M46 168 C42 192 48 206 44 226" fill="none" stroke="#2C8F78"
                  stroke-width="2.2" opacity="0.8" stroke-linecap="round"/>
            <path d="M174 166 C178 186 172 200 176 218" fill="none" stroke="#2C8F78"
                  stroke-width="2.0" opacity="0.7" stroke-linecap="round"/>
            <path d="M92 288 C88 270 84 258 76 250" fill="none" stroke="#1C5C50"
                  stroke-width="2.4" opacity="0.65" stroke-linecap="round"/>
            <path d="M128 288 C132 268 138 258 146 250" fill="none" stroke="#1C5C50"
                  stroke-width="2.4" opacity="0.65" stroke-linecap="round"/>
            <!-- little mushrooms at the base -->
            <path d="M52 288 C50 276 53 268 58 264 L64 264 C69 270 70 278 68 288 Z"
                  fill="#D8FFEA" stroke="#173A34" stroke-width="1.8"/>
            <path d="M40 266 Q58 250 76 266 Q74 274 58 276 Q42 274 40 266 Z"
                  fill="#6FE3B4" stroke="#173A34" stroke-width="1.8"/>
            <circle cx="58" cy="262" r="2.0" fill="#FFFFFF" opacity="0.9"/>
            <path d="M158 288 C156 278 159 272 164 268 L169 268 C173 274 174 280 172 288 Z"
                  fill="#C8F5D8" stroke="#173A34" stroke-width="1.6"/>
            <path d="M148 270 Q164 256 180 270 Q178 276 164 278 Q150 276 148 270 Z"
                  fill="#8CE8C0" stroke="#173A34" stroke-width="1.6"/>
            <circle cx="164" cy="266" r="1.7" fill="#FFFFFF" opacity="0.8"/>
            """,
            220, 290,
        ),
        0.5, 1.0,
    )

    sprites["deco_shroom"] = (
        svg_to_pil(
            f"""<defs>
            <radialGradient id="dsG" cx="50%" cy="52%" r="50%">
                <stop offset="0%" stop-color="#C8FFE4" stop-opacity="0.55"/>
                <stop offset="60%" stop-color="#5BE6B8" stop-opacity="0.14"/>
                <stop offset="100%" stop-color="#2AA98A" stop-opacity="0"/></radialGradient>
            </defs>
            <ellipse cx="29" cy="51" rx="25" ry="4.5" fill="#061514" opacity="0.24"/>
            <circle cx="28" cy="27" r="16" fill="url(#dsG)"/>
            <path d="M23 50 C21 40 23 32 27 28 L32 28 C36 32 38 40 36 50 Z"
                  fill="#D8FFEA" stroke="#173A34" stroke-width="1.5"/>
            <path d="M13 30 Q27 15 41 30 Q39 36 27 38 Q15 36 13 30 Z"
                  fill="#6FE3B4" stroke="#173A34" stroke-width="1.6"/>
            <path d="M16 29 Q27 20 39 29" fill="none" stroke="#D8FFEA"
                  stroke-width="1.4" opacity="0.75" stroke-linecap="round"/>
            <circle cx="24" cy="26" r="1.4" fill="#FFFFFF"/>
            <circle cx="32" cy="25" r="1.0" fill="#DFFFEC"/>
            <!-- second, smaller cap -->
            <path d="M41 50 C40 44 42 39 45 36 L48 36 C50 39 51 44 50 50 Z"
                  fill="#C8F5D8" stroke="#173A34" stroke-width="1.4"/>
            <path d="M36 37 Q45 29 54 37 Q53 41 45 42 Q38 41 36 37 Z"
                  fill="#8CE8C0" stroke="#173A34" stroke-width="1.4"/>
            <circle cx="45" cy="35" r="1.1" fill="#FFFFFF" opacity="0.9"/>
            <!-- fern at the base -->
            <path d="M7 50 C9 39 13 32 19 27" fill="none" stroke="#2C7A62"
                  stroke-width="2.0" stroke-linecap="round"/>
            <path d="M13 39 Q9 35 6 36 M16 34 Q13 29 10 28 M18 30 Q18 24 15 22"
                  fill="none" stroke="#2C7A62" stroke-width="1.5" stroke-linecap="round"/>
            <circle cx="19" cy="27" r="1.6" fill="#B8FFD8" opacity="0.8"/>
            """,
            58, 54,
        ),
        0.5, 1.0,
    )

    sprites["deco_fern"] = (
        svg_to_pil(
            f"""<ellipse cx="32" cy="44" rx="26" ry="3" fill="#061514" opacity="0.20"/>
            <path d="M32 46 C30 30 24 18 12 10" fill="none" stroke="#2C7A62"
                  stroke-width="2.2" stroke-linecap="round"/>
            <path d="M32 46 C34 28 42 18 54 12" fill="none" stroke="#3A9878"
                  stroke-width="2.0" stroke-linecap="round"/>
            <path d="M32 46 C28 32 18 24 8 22" fill="none" stroke="#2C7A62"
                  stroke-width="2.0" stroke-linecap="round"/>
            <path d="M32 46 C38 32 48 26 58 24" fill="none" stroke="#3A9878"
                  stroke-width="2.0" stroke-linecap="round"/>
            <path d="M25 30 Q20 25 16 27 M28 34 Q22 31 18 34 M38 32 Q43 27 48 29 M40 38 Q46 35 50 38"
                  fill="none" stroke="#3A9878" stroke-width="1.5" stroke-linecap="round"/>
            <path d="M21 20 Q17 16 14 18 M45 21 Q50 17 53 19" fill="none"
                  stroke="#57B894" stroke-width="1.4" stroke-linecap="round"/>
            <circle cx="12" cy="10" r="1.8" fill="#B8FFD8" opacity="0.80"/>
            <circle cx="54" cy="12" r="1.7" fill="#DFFFEC" opacity="0.75"/>
            <circle cx="8" cy="22" r="1.3" fill="#9BFFD0" opacity="0.65"/>
           """,
            64, 46,
        ),
        0.5, 1.0,
    )
    return sprites


# 52 Distinct Cute Characters (0..51) — 100% plant/fruit/crystal/celestial/cat/critter friendly, ZERO honey!
# (name, c1, c2, c3, kind, accent)
CHAR_SPECS = [
    # 0..7 Mochi & Sprouts
    ("SPROUT",    "#FFFDF5", "#FFF3D6", "#E8D0A8", "mochi", "#7BE079"),
    ("ROSE",      "#FFF2F7", "#FFB8D4", "#E37BA5", "mochi", "#FF85B3"),
    ("MINT",      "#F0FFF8", "#9BF0CB", "#50BF94", "mochi", "#73E6A8"),
    ("MATCHA",    "#F4FFE8", "#BCE88E", "#7CB84B", "mochi", "#5E9E35"),
    ("PEACH",     "#FFF5EE", "#FFC29E", "#EB8A5B", "mochi", "#FF9A76"),
    ("BLUEBERRY", "#EEF5FF", "#9AC0FF", "#5482E0", "mochi", "#78A6FF"),
    ("LAVENDER",  "#F7F0FF", "#D2B2FF", "#986CE0", "mochi", "#BA8CFF"),
    ("COCOA",     "#FCEEE6", "#C48D6E", "#87533A", "mochi", "#A66D50"),
    # 8..15 Cozy Cats!
    ("CALICO",    "#FFFDF8", "#F7E6C8", "#D9B88C", "cat",   "#F08A4B"),
    ("TUXEDO",    "#5A586E", "#38364A", "#222030", "cat",   "#FFFFFF"),
    ("SAKURACAT", "#FFF2F7", "#FFC2DA", "#E683AC", "cat",   "#FF6B9E"),
    ("ASTROCAT",  "#D9F0FF", "#7AA8F2", "#4768C4", "cat",   "#FFE66D"),
    ("GINGERCAT", "#FFF2DC", "#FFB96B", "#D97B29", "cat",   "#FFE0A3"),
    ("SIAMESE",   "#FFF7E8", "#EBD5B3", "#BD9A72", "cat",   "#6E5042"),
    ("MINTCAT",   "#ECFFF8", "#9AEBC8", "#4BB88C", "cat",   "#FFFFFF"),
    ("CLOUDCAT",  "#FFFFFF", "#EBF4FF", "#C4D9F2", "cat",   "#FFD1E0"),
    # 16..23 Woodland Critters
    ("BUNNY",     "#FFFFFF", "#E0F2FF", "#A8D0F0", "bunny", "#FFB8D2"),
    ("ACORN",     "#FFE4BA", "#E0A56C", "#B06D3B", "acorn", "#7D492D"),
    ("REDPANDA",  "#FFE6D1", "#E87A48", "#AD4521", "cat",   "#5C3024"),
    ("HEDGEHOG",  "#FFF3E0", "#D9B08C", "#9E704D", "round", "#785038"),
    ("FROG",      "#E8FFE6", "#8CE67E", "#48AD44", "frog",  "#B8FF9E"),
    ("TURTLE",    "#E6FFF0", "#7ED99A", "#3E9960", "cap",   "#5E8C54"),
    ("OWL",       "#F7EFE6", "#C9A88C", "#8C684E", "bird",  "#FFE0A3"),
    ("CHIPMUNK",  "#FFEBD6", "#D99559", "#9C5B2B", "cat",   "#6E3B1D"),
    # 24..31 Spirits & Mythic
    ("KITSUNE",   "#FFF8EE", "#FFD2A6", "#EB9259", "fox",   "#FF5978"),
    ("STARSLIME", "#B3F6FF", "#6B9DFF", "#5348C7", "slime", "#FFF7B2"),
    ("CLOUDPUFF", "#FFFFFF", "#EEF7FF", "#C9E2FA", "cloud", "#FFD1E6"),
    ("RAINDROP",  "#E6FCFF", "#80E2FF", "#35A7EB", "drop",  "#FFFFFF"),
    ("EMBERFOX",  "#FFF0D9", "#FF8C42", "#CC3B24", "fox",   "#FFE66D"),
    ("MOONBUNNY", "#F5F0FF", "#C8B8FA", "#8670D6", "bunny", "#FFE680"),
    ("CRYSTAL",   "#E8FCFF", "#9AE6FF", "#509CE0", "gem",   "#FFFFFF"),
    ("LANTERN",   "#FFF3D1", "#FF9A52", "#CC4B28", "round", "#FFE875"),
    # 32..37 Ocean & Sky
    ("PENGUIN",   "#525E78", "#343D54", "#1E2436", "bird",  "#FFFFFF"),
    ("AXOLOTL",   "#FFF0F6", "#FFB3D1", "#E376A3", "axo",   "#FF5C96"),
    ("PUFFIN",    "#4A4E69", "#2E3247", "#1B1E2E", "bird",  "#FF8A47"),
    ("STARFISH",  "#FFE8D6", "#FF9E7D", "#D95D48", "star",  "#FFE699"),
    ("FIREFLY",   "#F0FFD6", "#B5F26B", "#6BB832", "round", "#FFF78A"),
    ("SEAGLASS",  "#E6FFF9", "#7CF2D8", "#35B8A0", "gem",   "#FFFFFF"),
    # 38..45 Cozy Vegan Sweets
    ("SHORTCAKE", "#FFF9F2", "#FFE0EB", "#F0A8C2", "cake",  "#FF5478"),
    ("BOBA",      "#FFF5E6", "#E3B88C", "#B58254", "cup",   "#4A3228"),
    ("MELONPAN",  "#FFF7D6", "#F7CA6B", "#CC8F2E", "round", "#FFE89E"),
    ("TAIYAKI",   "#FFE8C2", "#E39B4B", "#AD6321", "round", "#FFF0D6"),
    ("MACARON",   "#FFE6F2", "#FF9EC9", "#D9669B", "cake",  "#FFF7FB"),
    ("DUMPLING",  "#FFFFFF", "#FFF0D9", "#E8CFA8", "round", "#FFE2BA"),
    ("ONIGIRI",   "#FFFFFF", "#F2F5FA", "#D5DCE8", "tri",   "#2B382C"),
    ("MATCHAROLL","#EBFFE0", "#9EE079", "#5AA83E", "round", "#FFFFFF"),
    # 46..51 Cozy Birds & Celestial
    ("ROBIN",     "#E8D8CC", "#B88C72", "#7D5642", "bird",  "#FF704D"),
    ("BLUEJAY",   "#E0F0FF", "#6BA8F2", "#3568B8", "bird",  "#FFFFFF"),
    ("CANARY",    "#FFFBE0", "#FFE45E", "#E0B224", "bird",  "#FFFDF0"),
    ("DUCKLING",  "#FFFCE0", "#FFE666", "#E6B422", "bird",  "#FF9233"),
    ("COMETCAT",  "#E6E8FF", "#8C98F2", "#4B52B8", "cat",   "#FFE66D"),
    ("SUNSPIRIT", "#FFFBE6", "#FFD152", "#EB8A24", "star",  "#FFF8C9"),
]


def build_52_characters(svg_to_pil):
    sprites = {}
    for idx, (name, c1, c2, c3, kind, acc) in enumerate(CHAR_SPECS):
        gid = f"ch{idx}"
        extra = ""
        if kind == "cat":
            extra = (
                f'<polygon points="14,34 14,10 31,22" fill="{c2}" stroke="{INK}" stroke-width="2.5" stroke-linejoin="round"/>'
                f'<polygon points="58,34 58,10 41,22" fill="{c2}" stroke="{INK}" stroke-width="2.5" stroke-linejoin="round"/>'
                f'<polygon points="18,28 18,16 27,22" fill="{acc}" opacity="0.75"/>'
                f'<polygon points="54,28 54,16 45,22" fill="{acc}" opacity="0.75"/>'
            )
        elif kind == "bunny":
            extra = (
                f'<ellipse cx="25" cy="18" rx="6" ry="15" transform="rotate(-10 25 18)" fill="{c2}" stroke="{INK}" stroke-width="2.5"/>'
                f'<ellipse cx="25" cy="19" rx="3" ry="9" transform="rotate(-10 25 19)" fill="{acc}"/>'
                f'<ellipse cx="47" cy="18" rx="6" ry="15" transform="rotate(10 47 18)" fill="{c2}" stroke="{INK}" stroke-width="2.5"/>'
                f'<ellipse cx="47" cy="19" rx="3" ry="9" transform="rotate(10 47 19)" fill="{acc}"/>'
            )
        elif kind == "fox":
            extra = (
                f'<polygon points="14,32 13,9 30,22" fill="{c2}" stroke="{INK}" stroke-width="2.5" stroke-linejoin="round"/>'
                f'<polygon points="58,32 59,9 42,22" fill="{c2}" stroke="{INK}" stroke-width="2.5" stroke-linejoin="round"/>'
            )
        elif kind == "frog":
            extra = (
                f'<circle cx="23" cy="20" r="8" fill="{c2}" stroke="{INK}" stroke-width="2.4"/>'
                f'<circle cx="49" cy="20" r="8" fill="{c2}" stroke="{INK}" stroke-width="2.4"/>'
            )
        elif kind == "axo":
            extra = (
                f'<path d="M12 30 L4 22 M11 36 L3 36 M12 42 L5 48" stroke="{acc}" stroke-width="4" stroke-linecap="round"/>'
                f'<path d="M60 30 L68 22 M61 36 L69 36 M60 42 L67 48" stroke="{acc}" stroke-width="4" stroke-linecap="round"/>'
            )
        elif kind == "bird":
            extra = (
                f'<path d="M12 40 C4 34, 6 24, 14 28" fill="{c3}" stroke="{INK}" stroke-width="2.2"/>'
                f'<path d="M60 40 C68 34, 66 24, 58 28" fill="{c3}" stroke="{INK}" stroke-width="2.2"/>'
            )
        elif kind == "acorn":
            extra = (
                f'<path d="M12 32 C14 16, 58 16, 60 32 C52 28, 20 28, 12 32 Z" fill="{acc}" stroke="{INK}" stroke-width="2.5"/>'
                f'<path d="M36 17 L38 9" stroke="{INK}" stroke-width="3" stroke-linecap="round"/>'
            )
        elif kind == "cake":
            extra = (
                f'<path d="M14 28 Q36 36 58 28" fill="none" stroke="{acc}" stroke-width="5" stroke-linecap="round"/>'
                f'<circle cx="36" cy="14" r="5" fill="{acc}" stroke="{INK}" stroke-width="2"/>'
            )
        elif kind == "cup":
            extra = (
                f'<rect x="33" y="6" width="6" height="14" rx="2" fill="{acc}" stroke="{INK}" stroke-width="2"/>'
                f'<ellipse cx="36" cy="21" rx="24" ry="6" fill="#FFFDF8" stroke="{INK}" stroke-width="2.2"/>'
            )

        body = f'<ellipse cx="36" cy="41" rx="24" ry="21" fill="url(#{gid})" stroke="{INK}" stroke-width="2.8"/>'
        if kind == "drop":
            body = f'<path d="M36 10 C45 24, 58 34, 58 46 C58 57, 48 63, 36 63 C24 63, 14 57, 14 46 C14 34, 27 24, 36 10 Z" fill="url(#{gid})" stroke="{INK}" stroke-width="2.8"/>'
        elif kind == "slime":
            body = f'<path d="M12 45 C12 24, 24 14, 36 14 C48 14, 60 24, 60 45 C60 58, 50 63, 36 63 C22 63, 12 58, 12 45 Z" fill="url(#{gid})" stroke="{INK}" stroke-width="2.8"/>'
        elif kind == "tri":
            body = f'<path d="M36 14 C48 14, 60 44, 58 56 C56 62, 16 62, 14 56 C12 44, 24 14, 36 14 Z" fill="url(#{gid})" stroke="{INK}" stroke-width="2.8"/><rect x="26" y="50" width="20" height="12" rx="3" fill="{acc}"/>'

        svg = (
            f'<defs>{_rad(gid, c1, c2, c3)}</defs>'
            f'{extra if kind in ("cat","bunny","fox","frog","axo","bird","cup") else ""}'
            f'{body}'
            f'{extra if kind in ("acorn","cake") else ""}'
            f'<ellipse cx="28" cy="29" rx="6" ry="3.5" transform="rotate(-20 28 29)" fill="#FFFFFF" opacity="0.6"/>'
        )
        sprites[f"char_{idx:02d}"] = (svg_to_pil(svg, 72, 72), 0.5, 0.5)
    return sprites


# 104 Self-Contained SVG Accessories across 4 slots:
# 28 Head (0..27), 24 Face (28..51), 26 Neck (52..77), 26 Back (78..103)
HEAD_PALETTES = [
    ("#6F52BA", "#FFD166"), ("#FF94B8", "#FFE066"), ("#FF758F", "#FFE5EC"), ("#FFF29C", "#FFB703"),
    ("#F4D37E", "#E84A5F"), ("#59B2FF", "#FFF2F5"), ("#FFD166", "#FF5978"), ("#63DB7D", "#FFFFFF"),
    ("#FF8A47", "#FFF3B0"), ("#B58CFF", "#8CF7FF"), ("#FF5C8A", "#FFFFFF"), ("#4ECDC4", "#FFE66D"),
    ("#F77F00", "#FCBF49"), ("#8338EC", "#FFBE0B"),
]


def build_104_cosmetics(svg_to_pil):
    sprites = {}
    idx = 0

    # 28 Head items (0..27): 14 shapes x 2 colorways
    for i in range(28):
        c1, c2 = HEAD_PALETTES[i % len(HEAD_PALETTES)]
        shape = i % 7
        if shape == 0:  # Wizard / Party cone hat
            svg = f'<ellipse cx="56" cy="60" rx="44" ry="9" fill="{c1}" stroke="{INK}" stroke-width="2.5"/><path d="M24 56 L54 8 L86 56 Z" fill="{c1}" stroke="{INK}" stroke-width="2.5" stroke-linejoin="round"/><path d="M32 46 Q56 52 80 46" fill="none" stroke="{c2}" stroke-width="4.5"/>'
        elif shape == 1:  # Crown / Tiara
            svg = f'<path d="M16 44 L20 14 L36 30 L50 8 L64 30 L80 14 L84 44 Z" fill="{c1}" stroke="{INK}" stroke-width="2.5" stroke-linejoin="round"/><circle cx="50" cy="28" r="4.5" fill="{c2}"/>'
        elif shape == 2:  # Flower / Leaf Crown
            svg = f'<path d="M18 32 Q58 20 98 32" fill="none" stroke="#47A857" stroke-width="5" stroke-linecap="round"/><circle cx="32" cy="25" r="8" fill="{c1}" stroke="{INK}" stroke-width="2"/><circle cx="58" cy="19" r="9" fill="{c2}" stroke="{INK}" stroke-width="2"/><circle cx="84" cy="25" r="8" fill="{c1}" stroke="{INK}" stroke-width="2"/>'
        elif shape == 3:  # Beanie / Beret
            svg = f'<circle cx="42" cy="14" r="8" fill="{c2}" stroke="{INK}" stroke-width="2.3"/><path d="M14 50 C14 20, 70 20, 70 50 Z" fill="{c1}" stroke="{INK}" stroke-width="2.5"/><rect x="10" y="44" width="64" height="13" rx="6.5" fill="{c1}" stroke="{INK}" stroke-width="2.5"/>'
        elif shape == 4:  # Halo / Star Ring
            svg = f'<ellipse cx="56" cy="21" rx="40" ry="10" fill="none" stroke="{c1}" stroke-width="6.5"/><ellipse cx="56" cy="21" rx="40" ry="10" fill="none" stroke="{c2}" stroke-width="2.4"/>'
        elif shape == 5:  # Cat Ears Headband!
            svg = f'<path d="M22 44 C22 18, 90 18, 90 44" fill="none" stroke="{INK}" stroke-width="4" stroke-linecap="round"/><polygon points="24,34 22,10 42,24" fill="{c1}" stroke="{INK}" stroke-width="2.4" stroke-linejoin="round"/><polygon points="88,34 90,10 70,24" fill="{c1}" stroke="{INK}" stroke-width="2.4" stroke-linejoin="round"/>'
        else:  # Leaf / Sprout / Umbrella Cap
            svg = f'<path d="M14 38 C18 14, 86 14, 90 38 Z" fill="{c1}" stroke="{INK}" stroke-width="2.5"/><circle cx="52" cy="14" r="5" fill="{c2}" stroke="{INK}" stroke-width="2"/>'
        w, h = (112, 72) if shape in (0, 3) else (104, 54)
        sprites[f"cos_{idx:03d}"] = (svg_to_pil(svg, w, h), 0.5, 0.5)
        idx += 1

    # 24 Face items (28..51): Goggles, Round Glasses, Star Shades, Heart Glasses, Cat Whiskers, Blush Stickers
    for i in range(24):
        c1, c2 = HEAD_PALETTES[i % len(HEAD_PALETTES)]
        shape = i % 6
        if shape == 0:  # Aviator Goggles
            svg = f'<rect x="10" y="18" width="92" height="10" rx="4" fill="#594038" stroke="{INK}" stroke-width="2"/><circle cx="36" cy="24" r="14" fill="{c1}" stroke="{INK}" stroke-width="2.6"/><circle cx="76" cy="24" r="14" fill="{c1}" stroke="{INK}" stroke-width="2.6"/>'
        elif shape == 1:  # Round Glasses
            svg = f'<line x1="48" y1="24" x2="64" y2="24" stroke="{INK}" stroke-width="3"/><circle cx="34" cy="24" r="14" fill="{c2}" fill-opacity="0.35" stroke="{c1}" stroke-width="3.2"/><circle cx="78" cy="24" r="14" fill="{c2}" fill-opacity="0.35" stroke="{c1}" stroke-width="3.2"/>'
        elif shape == 2:  # Star Shades
            svg = f'<polygon points="34,10 38,20 48,20 40,26 43,36 34,30 25,36 28,26 20,20 30,20" fill="{c1}" stroke="{INK}" stroke-width="2.2"/><polygon points="78,10 82,20 92,20 84,26 87,36 78,30 69,36 72,26 64,20 74,20" fill="{c1}" stroke="{INK}" stroke-width="2.2"/>'
        elif shape == 3:  # Heart Glasses
            svg = f'<circle cx="30" cy="20" r="8" fill="{c1}" stroke="{INK}" stroke-width="2"/><circle cx="40" cy="20" r="8" fill="{c1}" stroke="{INK}" stroke-width="2"/><circle cx="72" cy="20" r="8" fill="{c1}" stroke="{INK}" stroke-width="2"/><circle cx="82" cy="20" r="8" fill="{c1}" stroke="{INK}" stroke-width="2"/>'
        elif shape == 4:  # Cat Whiskers!
            svg = f'<line x1="12" y1="18" x2="32" y2="22" stroke="{c1}" stroke-width="3" stroke-linecap="round"/><line x1="10" y1="28" x2="32" y2="28" stroke="{c1}" stroke-width="3" stroke-linecap="round"/><line x1="100" y1="18" x2="80" y2="22" stroke="{c1}" stroke-width="3" stroke-linecap="round"/><line x1="102" y1="28" x2="80" y2="28" stroke="{c1}" stroke-width="3" stroke-linecap="round"/>'
        else:  # Cute Band-Aid / Star Sticker
            svg = f'<rect x="66" y="14" width="24" height="12" rx="5" transform="rotate(-14 78 20)" fill="{c2}" stroke="{INK}" stroke-width="2"/>'
        sprites[f"cos_{idx:03d}"] = (svg_to_pil(svg, 112, 48), 0.5, 0.5)
        idx += 1

    # 26 Neck items (52..77): Scarf, Ribbon, Bowtie, Yarn Collar, Flower Lei, Medallion
    for i in range(26):
        c1, c2 = HEAD_PALETTES[i % len(HEAD_PALETTES)]
        shape = i % 5
        if shape == 0:  # Cozy Scarf
            svg = f'<path d="M16 18 Q60 30 104 18 Q106 32 94 34 Q60 44 26 34 Q14 32 16 18 Z" fill="{c1}" stroke="{INK}" stroke-width="2.5"/><path d="M74 28 L92 48 L74 50 L64 34 Z" fill="{c2}" stroke="{INK}" stroke-width="2.3"/>'
        elif shape == 1:  # Ribbon / Bowtie
            svg = f'<path d="M56 26 L26 12 L26 40 Z" fill="{c1}" stroke="{INK}" stroke-width="2.4" stroke-linejoin="round"/><path d="M56 26 L86 12 L86 40 Z" fill="{c1}" stroke="{INK}" stroke-width="2.4" stroke-linejoin="round"/><circle cx="56" cy="26" r="7" fill="{c2}" stroke="{INK}" stroke-width="2.3"/>'
        elif shape == 2:  # Cat Yarn Collar + Charm (no bell, cozy star charm!)
            svg = f'<path d="M20 20 Q60 34 100 20" fill="none" stroke="{c1}" stroke-width="8" stroke-linecap="round"/><circle cx="60" cy="34" r="7" fill="{c2}" stroke="{INK}" stroke-width="2.2"/>'
        elif shape == 3:  # Flower Lei
            svg = f'<circle cx="32" cy="26" r="7" fill="{c1}" stroke="{INK}" stroke-width="2"/><circle cx="56" cy="30" r="8" fill="{c2}" stroke="{INK}" stroke-width="2"/><circle cx="80" cy="26" r="7" fill="{c1}" stroke="{INK}" stroke-width="2"/>'
        else:  # Gold Medallion
            svg = f'<path d="M32 16 L60 32 L88 16" fill="none" stroke="{c1}" stroke-width="4" stroke-linecap="round"/><polygon points="60,24 63,31 70,31 64,35 66,42 60,38 54,42 56,35 50,31 57,31" fill="{c2}" stroke="{INK}" stroke-width="2"/>'
        sprites[f"cos_{idx:03d}"] = (svg_to_pil(svg, 116, 54), 0.5, 0.5)
        idx += 1

    # 26 Back items (78..103): Butterfly Wings, Angel Wings, Cape, Backpack, Cat Tail, Leaf Cloak
    for i in range(26):
        c1, c2 = HEAD_PALETTES[i % len(HEAD_PALETTES)]
        shape = i % 5
        if shape == 0:  # Butterfly Wings
            svg = f'<path d="M50 34 C30 6, 6 10, 10 30 C14 44, 34 46, 50 38 Z" fill="{c1}" stroke="{INK}" stroke-width="2.4"/><path d="M54 34 C74 6, 98 10, 94 30 C90 44, 70 46, 54 38 Z" fill="{c1}" stroke="{INK}" stroke-width="2.4"/><circle cx="26" cy="26" r="5" fill="{c2}"/><circle cx="78" cy="26" r="5" fill="{c2}"/>'
        elif shape == 1:  # Cape
            svg = f'<path d="M26 14 L78 14 L92 64 Q52 54 12 64 Z" fill="{c1}" stroke="{INK}" stroke-width="2.5" stroke-linejoin="round"/><circle cx="52" cy="16" r="5" fill="{c2}" stroke="{INK}" stroke-width="2"/>'
        elif shape == 2:  # Backpack
            svg = f'<rect x="24" y="14" width="56" height="48" rx="14" fill="{c1}" stroke="{INK}" stroke-width="2.6"/><rect x="30" y="36" width="44" height="20" rx="8" fill="{c2}" stroke="{INK}" stroke-width="2"/>'
        elif shape == 3:  # Cozy Cat Tail!
            svg = f'<path d="M52 54 C76 54, 94 38, 86 20 C82 12, 72 18, 76 26 C80 34, 68 44, 52 44 Z" fill="{c1}" stroke="{INK}" stroke-width="2.5"/>'
        else:  # Leaf / Fairy Wings
            svg = f'<path d="M50 36 C28 14, 8 18, 12 36 C16 48, 36 48, 50 40 Z" fill="{c2}" stroke="{INK}" stroke-width="2.3"/><path d="M54 36 C76 14, 96 18, 92 36 C88 48, 68 48, 54 40 Z" fill="{c2}" stroke="{INK}" stroke-width="2.3"/>'
        sprites[f"cos_{idx:03d}"] = (svg_to_pil(svg, 104, 68), 0.5, 0.5)
        idx += 1

    return sprites
