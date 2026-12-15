#!/usr/bin/env python3
"""Standardize the third-party pixel-art packs in assets/sprites/ into the
canonical textures Terra requests from assets/ui/.

Modes:
    census   Print a dimension/alpha census of every pack (read-only).
    contact  Render numbered contact sheets of the slice packs into
             build/audit/ so slice -> meaning mapping can be curated.
    import   Apply the curated mapping below: normalize each approved source
             (trim alpha, resize/pad, optional biome tint) into assets/ui/
             under the exact names the game pickers request, and upsert the
             matching manifest entries (diamond/nearest flags). Originals in
             assets/sprites/ are never modified.

Canonical forms:
    flat ground tile  64x32 procedurally painted flat diamond (no source
                      slice edges), NEAREST, diamond UVs
    world sprite      alpha bbox padded to a bottom-aligned square, NEAREST
    item icon         alpha bbox fitted into 64x64, LANCZOS (smooth icons)

Ground tiles (ground_*, terrain_*, biome_*) are NOT taken from pack slices:
the slice packs are modular cliff/pool sets whose rims and side faces read
as directional edges on flat ground. Instead the flat painter below fills
the diamond with a solid palette color plus seeded speckle and an optional
tiny non-directional motif (grass blades, ripples, pebbles, plank seams,
crystal sparkles), tinted per biome/kind from the tables further down.
"""

import argparse
import json
import os
import random
import sys
import zlib
from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "assets" / "sprites"
UI = ROOT / "assets" / "ui"
MANIFEST = UI / "visuals.json"

FOREST = SRC / "Forest Isometric Pack Free" / "Forest Isometric Pack Free"
CAVE = SRC / "2D Isometric Cave tiles - Free package" / "Free"
ISO = SRC / "isometric tileset" / "isometric tileset" / "separated images"
NOBG = SRC / "sprites_no_background"
ICONS = SRC / "Animated Rpg Icons Free version"
CRITTERS = SRC / "critters" / "critters"


# --------------------------------------------------------------------------
# Image helpers
# --------------------------------------------------------------------------

def trimmed(img):
    """Crop to the alpha bounding box."""
    img = img.convert("RGBA")
    bbox = img.getchannel("A").getbbox()
    return img.crop(bbox) if bbox else img


def tinted(img, factors):
    r, g, b = factors

    def scale(v, f):
        return max(0, min(255, int(v * f)))

    channels = img.split()
    out = [
        channels[0].point(lambda v: scale(v, r)),
        channels[1].point(lambda v: scale(v, g)),
        channels[2].point(lambda v: scale(v, b)),
        channels[3],
    ]
    return Image.merge("RGBA", out)


def make_tile(source, out, tint=(1.0, 1.0, 1.0), flip=False):
    """Legacy slice path (unused for ground now): crop + resize to 64x32."""
    img = trimmed(Image.open(source))
    if tint != (1.0, 1.0, 1.0):
        img = tinted(img, tint)
    if flip:
        img = img.transpose(Image.FLIP_LEFT_RIGHT)
    img = img.resize((64, 32), Image.NEAREST)
    img.save(out)


def make_tile_flat(out, base_rgb, tint, flip, seed_name):
    """Paint a flat 64x32 diamond: solid tinted base, seeded speckle, and an
    optional tiny non-directional motif chosen by target-name keywords.
    No borders, rims, corners, or face shading anywhere."""
    rng = random.Random(zlib.crc32(seed_name.encode()))
    base = tuple(max(0, min(255, int(c * t))) for c, t in zip(base_rgb, tint))
    img = Image.new("RGBA", (64, 32), (0, 0, 0, 0))
    px = img.load()

    def shade(factor):
        return tuple(max(0, min(255, int(c * factor))) for c in base) + (255,)

    def inside(x, y):
        return abs(x - 31.5) / 31.5 + abs(y - 15.5) / 15.5 <= 1.0

    wood = "wood" in seed_name
    for y in range(32):
        for x in range(64):
            if not inside(x, y):
                continue
            roll = rng.random()
            if roll < 0.045:
                color = shade(0.84)
            elif roll < 0.09:
                color = shade(1.13)
            else:
                color = shade(0.96 + rng.random() * 0.08)
            if wood and y % 8 == 4:
                color = shade(0.82)
            px[x, y] = color

    def plot(x, y, color):
        if 0 <= x < 64 and 0 <= y < 32 and inside(x, y):
            px[x, y] = color

    if any(k in seed_name for k in ("water", "lake", "river", "mirror")):
        for _ in range(2):
            cx, cy = rng.randrange(18, 46), rng.randrange(10, 22)
            for dx in range(-2, 3):
                plot(cx + dx, cy, shade(1.35))
    elif any(k in seed_name for k in ("grass", "forest", "garden", "flower",
                                      "meadow", "bamboo", "grove", "field",
                                      "verdant", "isles")):
        for _ in range(3):
            cx, cy = rng.randrange(14, 50), rng.randrange(13, 22)
            plot(cx, cy, shade(1.3))
            plot(cx - 1, cy - 1, shade(1.3))
            plot(cx, cy - 2, shade(1.22))
            plot(cx + 1, cy - 1, shade(1.22))
    elif "crystal" in seed_name:
        for _ in range(4):
            plot(rng.randrange(14, 50), rng.randrange(9, 23), shade(1.45))
    elif any(k in seed_name for k in ("stone", "plaza", "ruin", "rock", "peak",
                                      "dirt", "path", "camp", "waystation",
                                      "resource", "exit", "ash", "cinder")):
        for _ in range(5):
            cx, cy = rng.randrange(14, 50), rng.randrange(9, 23)
            plot(cx, cy, shade(0.88))
            plot(cx + 1, cy, shade(0.92))
    if flip:
        img = img.transpose(Image.FLIP_LEFT_RIGHT)
    img.save(out)


def make_sprite(source, out, size=None, crop_box=None, tint=(1.0, 1.0, 1.0)):
    """Upright sprite -> square canvas, bottom-aligned (feet on the canvas
    bottom edge so footed drawing anchors correctly)."""
    img = Image.open(source).convert("RGBA")
    if crop_box:
        img = img.crop(crop_box)
    if tint != (1.0, 1.0, 1.0):
        img = tinted(img, tint)
    img = trimmed(img)
    if size:
        scale = size / max(img.width, img.height)
        img = img.resize(
            (max(1, round(img.width * scale)), max(1, round(img.height * scale))),
            Image.NEAREST,
        )
        canvas = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    else:
        canvas = Image.new("RGBA", (max(img.width, img.height),) * 2, (0, 0, 0, 0))
    canvas.alpha_composite(img, ((canvas.width - img.width) // 2,
                                 canvas.height - img.height))
    canvas.save(out)


def make_icon(source, out):
    """Item icon -> fitted into a centered 64x64 canvas (smooth downscale)."""
    img = trimmed(Image.open(source))
    scale = 64 / max(img.width, img.height)
    img = img.resize((max(1, round(img.width * scale)),
                      max(1, round(img.height * scale))), Image.LANCZOS)
    canvas = Image.new("RGBA", (64, 64), (0, 0, 0, 0))
    canvas.alpha_composite(img, ((64 - img.width) // 2, (64 - img.height) // 2))
    canvas.save(out)


# --------------------------------------------------------------------------
# Source pools (identified from numbered contact sheets of the slice packs)
# --------------------------------------------------------------------------

def forest_slices(first, last):
    return [FOREST / "Tileset" / f"Slice {n}.png" for n in range(first, last + 1)]


def cave_slices(first, last):
    return [CAVE / "TileSet" / f"Slice {n}.png" for n in range(first, last + 1)]


def iso_tiles(first, last):
    # tile_000.png is contact-sheet index 1.
    return [ISO / f"tile_{n:03d}.png" for n in range(first, last + 1)]


SAND = forest_slices(53, 72)          # flat pale sand diamonds
WATER = forest_slices(73, 88)         # flat water diamonds
DARK = iso_tiles(90, 103)             # flat dark cave diamonds
CRYSTAL_L = iso_tiles(104, 114)       # flat light crystal diamonds
CRYSTAL_D = iso_tiles(86, 89)         # flat deep blue crystal diamonds
BROWN = cave_slices(1, 2) + iso_tiles(19, 20)   # brown dirt flats / dirt+sprout
GREY = [CAVE / "TileSet" / "Slice 94.png", ISO / "tile_063.png"]
GREEN_FLAT = [CAVE / "TileSet" / "Slice 93.png"]

# Biome -> (source pool, RGB tint). Exotic biomes get a tinted neutral flat so
# every biome id resolves to pixel art; a future biome without an entry here
# simply keeps its generated texture (picker fallback).
BIOME_TILES = {
    "river_meadow": (SAND, (0.50, 0.78, 0.38)),
    "old_forest": (SAND, (0.34, 0.58, 0.30)),
    "spirit_bamboo": (SAND, (0.55, 0.85, 0.45)),
    "blossom_grove": (SAND, (1.10, 0.72, 0.82)),
    "moonwell_glade": (SAND, (0.65, 0.85, 0.95)),
    "fungal_hollow": (SAND, (0.62, 0.50, 0.78)),
    "petrified_forest": (GREY, (0.85, 0.75, 0.60)),
    "mirror_lake": (WATER, (1.0, 1.0, 1.0)),
    "reed_marsh": (SAND, (0.55, 0.65, 0.40)),
    "blood_marsh": (SAND, (0.75, 0.45, 0.38)),
    "geyser_basin": (GREY, (0.85, 1.00, 1.05)),
    "salt_flats": (SAND, (1.08, 1.08, 1.05)),
    "cloud_terrace": (SAND, (1.12, 1.12, 1.15)),
    "mountain_pass": (GREY, (0.95, 0.95, 1.00)),
    "thunder_crest": (GREY, (0.65, 0.72, 0.95)),
    "moonlit_summit": (SAND, (1.05, 1.08, 1.20)),
    "floating_isles": (SAND, (0.80, 0.95, 0.75)),
    "singing_dunes": (SAND, (1.05, 0.92, 0.68)),
    "meteor_scar": (DARK, (1.25, 0.75, 0.65)),
    "obsidian_caldera": (DARK, (0.85, 0.85, 1.05)),
    "cinder_forest": (GREY, (0.55, 0.48, 0.48)),
    "ashen_battlefield": (GREY, (0.70, 0.68, 0.68)),
    "demon_forge": (GREY, (1.45, 0.55, 0.30)),
    "bone_fields": (SAND, (1.02, 0.96, 0.78)),
    "dream_mist": (SAND, (0.95, 0.92, 1.10)),
    "crystal_flats": (CRYSTAL_L, (1.0, 1.0, 1.0)),
    "time_lost_ruins": (GREY, (1.00, 0.92, 0.75)),
    "worldroot_hollow": (BROWN, (0.65, 0.75, 0.45)),
    "crystal_cavern": (CRYSTAL_D, (1.0, 1.0, 1.0)),
    "magma_chamber": (DARK, (1.50, 0.55, 0.28)),
    "fungal_cavern": (DARK, (0.90, 0.75, 1.20)),
    "abandoned_mine": (BROWN, (1.0, 1.0, 1.0)),
    "bone_catacombs": (DARK, (1.30, 1.25, 1.05)),
    "underground_river": (WATER, (0.45, 0.62, 0.95)),
    "root_cavern": (BROWN, (0.75, 0.68, 0.45)),
    "sealed_vault": (GREY, (0.55, 0.60, 0.75)),
    "sky_shrine": (SAND, (1.15, 1.05, 0.80)),
    "aurora_ridge": (SAND, (0.85, 1.05, 1.15)),
}

TERRAIN_TILES = {
    "path": (BROWN, (1.05, 0.95, 0.75)),
    "water": (WATER, (1.0, 1.0, 1.0)),
    "forest": (SAND, (0.34, 0.58, 0.30)),
    "rock": (GREY, (1.0, 1.0, 1.0)),
    "lava": (GREY, (1.50, 0.50, 0.25)),
    "cave_floor": (DARK, (1.0, 1.0, 1.0)),
    "mushroom": (SAND, (0.72, 0.58, 0.85)),
    "crystal": (CRYSTAL_L, (1.0, 1.0, 1.0)),
    "sand": (SAND, (1.02, 0.94, 0.72)),
    "snow": (SAND, (1.06, 1.08, 1.18)),
    "ash": (GREY, (0.62, 0.60, 0.60)),
    "bone": (SAND, (1.02, 0.96, 0.78)),
    "cloud": (SAND, (1.12, 1.12, 1.15)),
    "ruins": (GREY, (1.00, 0.92, 0.74)),
    "exit": (BROWN, (1.15, 1.00, 0.70)),
    "cave_mouth": (DARK[-4:], (0.90, 0.80, 0.70)),
    "peak_trail": (GREY, (1.05, 0.98, 0.85)),
    "camp": (SAND, (0.90, 0.80, 0.60)),
    "field": (SAND, (0.75, 0.72, 0.42)),
    "flower": (SAND, (0.60, 0.80, 0.45)),
    "garden": (SAND, (0.55, 0.80, 0.40)),
    "hive": (SAND, (1.00, 0.85, 0.50)),
    "resource": (GREY, (0.90, 0.85, 0.70)),
    "waystation": (BROWN, (1.00, 0.90, 0.65)),
}

TOWN_TILES = {
    "ground_grass": (SAND, (0.50, 0.78, 0.38), 4),
    "ground_street": (SAND, (0.80, 0.78, 0.72), 3),
    "ground_stone": (GREY, (1.00, 1.00, 1.00), 3),
    "ground_dirt": (BROWN, (1.00, 1.00, 1.00), 1),
    "ground_water": (WATER, (1.0, 1.0, 1.0), 1),
    "ground_plaza": (GREY, (1.05, 1.00, 0.88), 1),
    "ground_wood": (BROWN, (1.20, 1.05, 0.80), 1),
}

# World sprites (name in assets/ui -> source, optional pre-crop box).
SPRITES = {
    "sprite_tree_pine_a": (FOREST / "Trees" / "Tree_1.png", None),
    "sprite_tree_pine_b": (FOREST / "Trees" / "Tree_2.png", None),
    "sprite_tree_pine_c": (FOREST / "Trees" / "Tree_3.png", None),
    "sprite_tree_dead_a": (FOREST / "Trees" / "death_Tree_2.png", None),
    "sprite_tree_dead_b": (FOREST / "Trees" / "death_Tree_3.png", None),
    "sprite_tree_broadleaf_a": (NOBG / "oak-tree-a.png", None),
    "sprite_tree_broadleaf_b": (NOBG / "oak-tree-b.png", None),
    "sprite_rock_cluster_a": (NOBG / "rock-pile-a.png", None),
    "sprite_rock_cluster_b": (NOBG / "rock-pile-b.png", None),
    "sprite_rock_cluster_c": (NOBG / "rock-pile-c.png", None),
    "sprite_crystal_cluster_a": (NOBG / "blue-crystal-a.png", None),
    "sprite_crystal_cluster_b": (NOBG / "purple-crystal-a.png", None),
    "sprite_crystal_cluster_c": (CAVE / "Decorations" / "Slice 17.png", None),
    "sprite_mushroom_cluster_a": (NOBG / "brown-mushrooms-a.png", None),
    "sprite_mushroom_cluster_b": (NOBG / "red-mushrooms-a.png", None),
    "sprite_mushroom_cluster_c": (NOBG / "red-mushrooms-b.png", None),
    "sprite_cave_mouth_a": (CAVE / "Decorations" / "Slice 36.png", None),
    "sprite_cave_mouth_b": (NOBG / "stone-archway-a.png", None),
    "sprite_peak_marker_a": (NOBG / "stone-pedestal-a.png", None),
    "sprite_critter_boar": (CRITTERS / "boar" / "boar_SE_idle_0.png", None),
    "sprite_critter_wolf": (CRITTERS / "wolf" / "wolf-idle.png", (0, 0, 64, 64)),
    # Stag strip frames are 32px wide (24 frames in 768px); crop one frame.
    "sprite_critter_stag": (CRITTERS / "stag" / "critter_stag_SE_idle.png", (0, 0, 32, 41)),
    # Badger strip frames are 42px wide (22 frames in 924px).
    "sprite_critter_badger": (CRITTERS / "badger" / "critter_badger_SE_idle.png", (0, 0, 42, 32)),
    # Tinted spirit-beast variants.
    "sprite_critter_ironhide_boar": (CRITTERS / "boar" / "boar_SE_idle_0.png", None, (1.75, 1.28, 0.82)),
    "sprite_critter_stormwolf": (CRITTERS / "wolf" / "wolf-idle.png", (0, 0, 64, 64), (0.75, 0.90, 1.30)),
    "sprite_critter_spirit_stag": (CRITTERS / "stag" / "critter_stag_SE_idle.png", (0, 0, 32, 41), (0.65, 1.15, 1.05)),
    "sprite_critter_crag_badger": (CRITTERS / "badger" / "critter_badger_SE_idle.png", (0, 0, 42, 32), (0.85, 0.85, 0.82)),
}

# Explicit item icons from the no-background set (name -> source).
EXPLICIT_ICONS = {
    "icon_iron_sword": NOBG / "steel-sword-a.png",
    "icon_wooden_sword": NOBG / "steel-sword-b.png",
    "icon_storage_ring": NOBG / "sapphire-ring-a.png",
    "icon_cauldron": NOBG / "cauldron-a.png",
    "icon_coin_pouch": NOBG / "coin-pouch-a.png",
    "icon_gold_coins": NOBG / "gold-coin-stack-a.png",
    "icon_spellbook_blue": NOBG / "blue-spellbook-a.png",
    "icon_spellbook_purple": NOBG / "purple-spellbook-a.png",
    "icon_spellbook_red": NOBG / "red-spellbook-a.png",
    "icon_potion_red": NOBG / "red-potion-a.png",
    "icon_potion_green": NOBG / "green-potion-a.png",
    "icon_potion_purple": NOBG / "purple-potion-a.png",
    "icon_potion_yellow": NOBG / "yellow-potion-a.png",
    "icon_potion_brown": NOBG / "brown-potion-bottle-a.png",
    "icon_gem_sack_green": NOBG / "green-gem-sack-a.png",
    "icon_gem_sack_red": NOBG / "red-gem-sack-a.png",
    "icon_anvil": NOBG / "blacksmith-anvil-a.png",
}

ICON_CATEGORY_PREFIX = {
    "Armor": "armor_",
    "Bows": "bow_",
    "HeavyWeapons": "heavy_",
    "MagicStaves": "staff_",
    "Shields": "shield_",
    "Swords": "sword_",
}

ATTRIBUTION = """\
Third-party pixel art used by Terra (see tools/standardize_sprites.py).
Ground tiles (ground_*, terrain_*, biome_*) are procedurally generated flat
64x32 diamonds; the packs supply trees/sprites/icons only.
- Forest Isometric Pack Free (KipperFalcon): CC0 1.0. Trees and props.
- 2D Isometric Cave tiles (KipperFalcon): CC0-style free pack (see pack README).
  Decorations, minerals, cave-mouth art.
- Isometric Tileset (separated images): free pack as supplied by the project
  owner. Stone slab sprite variants.
- sprites_no_background: supplied by the project owner. Props, characters,
  broadleaf/rock/crystal/mushroom sprites, explicit item icons.
- Animated RPG Icons Free version (Vivid Motion Assets): commercial license,
  in-game use; only trimmed static derivatives are shipped. Item icons.
- Critters: free pack as supplied by the project owner. Boar/wolf/stag/badger
  frames (plus tinted spirit-beast variants).
Raw packs stay in assets/sprites/ (git-ignored); only standardized derivatives
under assets/ui/ are shipped.
"""


# --------------------------------------------------------------------------
# Modes
# --------------------------------------------------------------------------

def census():
    from collections import Counter
    packs = {}
    for path in sorted(SRC.rglob("*.png")):
        top = path.relative_to(SRC).parts[0]
        with Image.open(path) as im:
            im.load()
            packs.setdefault(top, Counter())[(im.width, im.height, im.mode)] += 1
    for top in sorted(packs):
        print(f"== {top} ({sum(packs[top].values())} png)")
        for size, count in packs[top].most_common(12):
            print("  ", size, count)


def contact_sheet(files, out_path, cols=8, cell=32, scale=3):
    rows = (len(files) + cols - 1) // cols
    label_h = 14
    sheet = Image.new("RGBA", (cols * cell * scale, rows * (cell * scale + label_h)),
                      (24, 24, 28, 255))
    draw = ImageDraw.Draw(sheet)
    for i, path in enumerate(files):
        x, y = (i % cols) * cell * scale, (i // cols) * (cell * scale + label_h)
        tile = Image.open(path).convert("RGBA").resize((cell * scale,) * 2, Image.NEAREST)
        sheet.alpha_composite(tile, (x, y))
        draw.text((x + 2, y + cell * scale + 2), f"#{i + 1}", fill=(255, 255, 120, 255))
    out_path.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(out_path)
    print(out_path, sheet.size, "n=", len(files))


def contact():
    out = ROOT / "build" / "audit"
    packs = [
        ("forest_tileset", sorted((FOREST / "Tileset").glob("Slice *.png"))),
        ("cave_tileset", sorted((CAVE / "TileSet").glob("Slice *.png"))),
        ("iso_tileset", sorted(p for p in ISO.glob("tile_*.png"))),
    ]
    for label, files in packs:
        files = sorted(files, key=lambda p: int("".join(c for c in p.stem if c.isdigit())))
        half = (len(files) + 1) // 2
        contact_sheet(files[:half], out / f"{label}_1.png")
        contact_sheet(files[half:], out / f"{label}_2.png")


def update_manifest(updates):
    """updates: name -> partial entry dict merged over visuals.json."""
    data = json.loads(MANIFEST.read_text(encoding="utf-8"))
    # Drop stale slug artifacts from earlier buggy runs.
    data["textures"] = [t for t in data["textures"] if "_128x128" not in t["name"]]
    entries = {t["name"]: t for t in data["textures"]}
    for name, fields in updates.items():
        entry = entries.get(name, {"name": name, "file": f"{name}.png"})
        entry.update(fields)
        entries[name] = entry
    data["textures"] = [entries[name] for name in sorted(entries)]
    MANIFEST.write_text(json.dumps(data, indent=4) + "\n", encoding="utf-8")


def import_all():
    manifest = {}
    report = []

    def variants(pool, tint, count):
        result = []
        for i in range(count):
            src = pool[i % len(pool)]
            flip = i >= len(pool)
            shade = 0.94 if flip and i % 2 else 1.0
            result.append((src, tuple(c * shade for c in tint), flip))
        return result

    def flat_base_for(pool):
        # Canonical base color per source pool; the flat painter ignores the
        # slice pixels entirely (packs supply the palette, not the tile art).
        if pool and pool[0] in WATER:
            return (96, 168, 232)
        if pool and pool[0] in CRYSTAL_L:
            return (159, 216, 239)
        if pool and pool[0] in CRYSTAL_D:
            return (62, 123, 196)
        if pool and pool[0] in DARK:
            return (46, 60, 104)
        if pool and pool[0] in BROWN:
            return (140, 96, 64)
        if pool and pool[0] in GREY:
            return (142, 146, 153)
        if pool and pool[0] in GREEN_FLAT:
            return (96, 204, 96)
        return (216, 200, 160)  # SAND base

    def tile_group(prefix, pool, tint, count=3, bare_first=False):
        suffixes = ["", "_b", "_c", "_d"][:count] if bare_first else ["_a", "_b", "_c", "_d"][:count]
        base = flat_base_for(pool)
        for suffix, (src, t, flip) in zip(suffixes, variants(pool, tint, count)):
            name = prefix + suffix
            out = UI / f"{name}.png"
            make_tile_flat(out, base, t, flip, name)
            manifest[name] = {"diamond": True, "nearest": True}
            report.append(f"tile {name} flat base={base} tint={t} flip={flip}")

    for biome, (pool, tint) in BIOME_TILES.items():
        tile_group(f"biome_{biome}", pool, tint)
    for kind, (pool, tint) in TERRAIN_TILES.items():
        tile_group(f"terrain_{kind}", pool, tint)
    for name, (pool, tint, count) in TOWN_TILES.items():
        tile_group(name, pool, tint, count, bare_first=True)

    for name, spec in SPRITES.items():
        source, crop_box = spec[0], spec[1]
        tint = spec[2] if len(spec) > 2 else (1.0, 1.0, 1.0)
        size = 64 if "critter" in name else None
        make_sprite(source, UI / f"{name}.png", size=size, crop_box=crop_box, tint=tint)
        manifest[name] = {"nearest": True}
        report.append(f"sprite {name} <- {source.name}")

    for name, source in EXPLICIT_ICONS.items():
        make_icon(source, UI / f"{name}.png")
        manifest[name] = {"file": f"{name}.png"}
        report.append(f"icon {name} <- {source.name}")

    # Animated icon pack: static 128x128 singles only (skip 512x256 sheets).
    for folder in sorted(p for p in ICONS.iterdir() if p.is_dir()):
        category = folder.name
        prefix = ICON_CATEGORY_PREFIX.get(category, "")
        for pack_dir in sorted(p for p in folder.iterdir() if p.is_dir()):
            for source in sorted(pack_dir.glob("*.png")):
                with Image.open(source) as probe:
                    if probe.size != (128, 128):
                        continue
                stem = source.stem
                changed = True
                while changed:
                    changed = False
                    for suffix in ("_Static", "_STATIC_128x128", "_128x128_Static", "_128x128"):
                        if stem.endswith(suffix):
                            stem = stem[: -len(suffix)]
                            changed = True
                pack = pack_dir.name
                if stem.startswith(pack + "_"):
                    stem = stem[len(pack) + 1:]
                slug = stem.lower().replace("-", "_")
                name = f"icon_{prefix}{slug}"
                if name in manifest:  # same slug in two packs (e.g. NATURE swords)
                    name += "_2"
                make_icon(source, UI / f"{name}.png")
                manifest[name] = {"file": f"{name}.png"}
                report.append(f"icon {name} <- {source.name}")

    update_manifest(manifest)
    (UI / "ATTRIBUTIONS.txt").write_text(ATTRIBUTION, encoding="utf-8")
    print("\n".join(report))
    print(f"imported {len(report)} textures; manifest entries updated: {len(manifest)}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=["census", "contact", "import"])
    args = parser.parse_args()
    if args.mode == "census":
        census()
    elif args.mode == "contact":
        contact()
    else:
        import_all()


if __name__ == "__main__":
    main()
