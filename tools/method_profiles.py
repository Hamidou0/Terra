#!/usr/bin/env python3
"""Deterministic method environment-profile generator (plan §3.3).

Builds terrain/layer/time/hazard affinity/resistance profiles from the
elemental definitions of the generated biomes and terrain hazard registry.
Shared by generate_tier0_4_content.py and generate_blood_content.py.
"""
from __future__ import annotations

import json
from pathlib import Path

DATA = Path(__file__).resolve().parent.parent / "data"

ELEMENT_LAYERS = {
    "earth": {"surface": 0.04, "cave": 0.03, "peak": 0.00},
    "fire": {"surface": 0.02, "cave": 0.05, "peak": -0.02},
    "water": {"surface": 0.03, "cave": 0.03, "peak": -0.02},
    "wood": {"surface": 0.04, "cave": 0.02, "peak": -0.02},
    "life": {"surface": 0.04, "cave": 0.03, "peak": -0.02},
    "wind": {"surface": 0.01, "cave": -0.03, "peak": 0.05},
    "lightning": {"surface": 0.01, "cave": 0.00, "peak": 0.06},
    "light": {"surface": 0.00, "cave": -0.03, "peak": 0.05},
    "darkness": {"surface": -0.02, "cave": 0.05, "peak": 0.00},
    "death": {"surface": -0.02, "cave": 0.05, "peak": 0.00},
    "destruction": {"surface": 0.01, "cave": 0.04, "peak": 0.01},
    "fate": {"surface": 0.01, "cave": 0.02, "peak": 0.04},
    "metal": {"surface": 0.01, "cave": 0.05, "peak": 0.01},
    "ice": {"surface": 0.01, "cave": 0.02, "peak": 0.04},
    "space": {"surface": 0.00, "cave": 0.02, "peak": 0.05},
    "time": {"surface": 0.00, "cave": 0.03, "peak": 0.04},
}

ELEMENT_TIME = {
    "earth": {"dawn": 1.00, "day": 1.00, "dusk": 1.00, "night": 1.00},
    "fire": {"dawn": 1.02, "day": 1.07, "dusk": 1.03, "night": 0.93},
    "water": {"dawn": 1.02, "day": 0.97, "dusk": 1.01, "night": 1.05},
    "wood": {"dawn": 1.06, "day": 1.03, "dusk": 0.99, "night": 0.94},
    "life": {"dawn": 1.07, "day": 1.05, "dusk": 0.99, "night": 0.91},
    "wind": {"dawn": 1.03, "day": 1.02, "dusk": 1.00, "night": 0.97},
    "lightning": {"dawn": 0.99, "day": 1.03, "dusk": 1.04, "night": 0.98},
    "light": {"dawn": 1.07, "day": 1.09, "dusk": 1.00, "night": 0.85},
    "darkness": {"dawn": 0.92, "day": 0.84, "dusk": 1.03, "night": 1.13},
    "death": {"dawn": 0.96, "day": 0.90, "dusk": 1.02, "night": 1.11},
    "destruction": {"dawn": 0.98, "day": 1.02, "dusk": 1.02, "night": 0.98},
    "fate": {"dawn": 1.01, "day": 1.00, "dusk": 1.01, "night": 1.00},
    "metal": {"dawn": 1.01, "day": 1.01, "dusk": 1.00, "night": 0.99},
    "ice": {"dawn": 0.98, "day": 0.94, "dusk": 1.00, "night": 1.07},
    "space": {"dawn": 0.99, "day": 0.98, "dusk": 1.01, "night": 1.04},
    "time": {"dawn": 1.03, "day": 1.00, "dusk": 1.01, "night": 1.01},
}

ELEMENT_AFFINITY = {
    "earth": {"sun": 0.0, "yang": 0.02, "yin": 0.02},
    "fire": {"sun": 0.20, "yang": 0.30, "yin": -0.18},
    "water": {"sun": 0.0, "yang": -0.02, "yin": 0.10},
    "wood": {"sun": 0.12, "yang": 0.12, "yin": 0.0},
    "life": {"sun": 0.14, "yang": 0.20, "yin": -0.06},
    "wind": {"sun": 0.04, "yang": 0.04, "yin": 0.02},
    "lightning": {"sun": 0.12, "yang": 0.18, "yin": -0.04},
    "light": {"sun": 0.30, "yang": 0.24, "yin": -0.18},
    "darkness": {"sun": -0.22, "yang": -0.16, "yin": 0.26},
    "death": {"sun": -0.12, "yang": -0.10, "yin": 0.22},
    "destruction": {"sun": 0.02, "yang": 0.04, "yin": 0.04},
    "fate": {"sun": 0.02, "yang": 0.02, "yin": 0.02},
    "metal": {"sun": 0.02, "yang": 0.04, "yin": 0.0},
    "ice": {"sun": -0.06, "yang": -0.08, "yin": 0.20},
    "space": {"sun": 0.02, "yang": 0.02, "yin": 0.06},
    "time": {"sun": 0.02, "yang": 0.02, "yin": 0.04},
}

# Hazards are tagged with the elemental themes they embody for affinity and
# resistance generation. Every id here is registered in terrain_hazards.json.
HAZARD_ELEMENTS = {
    "lava": {"fire", "earth"},
    "heat": {"fire"},
    "steam": {"fire", "water"},
    "smoke": {"fire", "wood"},
    "lightning": {"lightning", "fire"},
    "cold": {"ice", "water"},
    "freezing_mist": {"ice", "water"},
    "glass_storm": {"wind", "earth"},
    "spore": {"wood", "life"},
    "disease": {"water", "death", "wood"},
    "poison_mist": {"wood", "water", "death"},
    "blight_mold": {"death", "wood", "water"},
    "corruption": {"destruction", "death"},
    "demon": {"destruction", "death"},
    "demonic_miasma": {"death", "destruction"},
    "curse": {"death", "darkness"},
    "void": {"space", "darkness"},
    "drown": {"water"},
    "crystal_shards": {"earth", "metal"},
    "rockfall": {"earth"},
    "mud": {"earth", "water"},
    "guardian": {"wood", "life"},
    "ghost": {"death", "darkness"},
    "sleep": {"light", "darkness"},
    "illusion": {"light", "space"},
    "glare": {"light"},
    "mirage": {"light", "fire"},
    "thin_air": {"wind"},
    "fall": {"wind"},
    "beast": {"life", "wood"},
    "cave_in": {"earth"},
    "time_warp": {"time", "space"},
    "darkness": {"darkness"},
}


def _load(path: Path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


_biomes_doc = _load(DATA / "biomes.json")
BIOMES = _biomes_doc.get("biomes", _biomes_doc) if isinstance(_biomes_doc, dict) else _biomes_doc
_hazards_doc = _load(DATA / "terrain_hazards.json")
HAZARD_IDS = [h["id"] for h in _hazards_doc.get("hazards", [])]


def _unique(values):
    seen = set()
    out = []
    for value in values:
        if value and value not in seen:
            seen.add(value)
            out.append(value)
    return out


def _averaged(table, elements, keys, default_value=0.0):
    if not elements:
        return {key: default_value for key in keys}
    out = {}
    for key in keys:
        out[key] = sum(table.get(element, {}).get(key, default_value)
                       for element in elements) / len(elements)
    return out


def build_environment_profile(preferred, opposed, tier=0, *,
                              variant="normal", moonlight_required=False,
                              authored_terrain=None):
    """Returns an environment JSON object for one method.

    preferred/opposed are element-id iterables (already validated).
    """
    preferred = _unique(preferred)
    opposed = _unique(e for e in opposed if e not in preferred)
    body_sensitivity = {
        0: 0.55 + 0.04 * min(tier, 5),
        1: 1.25 + 0.03 * min(tier, 5),
        2: 1.05 + 0.04 * min(tier, 5),
        3: 0.90 + 0.03 * min(tier, 5),
    }.get(len(preferred), 0.90 + 0.03 * min(tier, 5))
    if variant in ("blood_forge", "blood_life"):
        body_sensitivity = 1.20 + 0.03 * min(tier, 5)
    element_sensitivity = min(1.45, max(0.55, round(body_sensitivity, 3)))

    # Qi specialization: single-element specialists read ambient Qi more
    # strongly; non-elemental methods stay stable.
    if not preferred:
        qi_sensitivity = 0.72 + 0.03 * min(tier, 5)
    elif len(preferred) == 1:
        qi_sensitivity = 0.98 + 0.05 * min(tier, 5)
    elif len(preferred) == 2:
        qi_sensitivity = 0.92 + 0.04 * min(tier, 5)
    else:
        qi_sensitivity = 0.88 + 0.04 * min(tier, 5)
    if variant in ("blood_forge", "blood_life"):
        qi_sensitivity = 1.05 + 0.04 * min(tier, 5)
    qi_sensitivity = min(1.50, max(0.55, round(qi_sensitivity, 3)))

    # Terrain: match biome element weights against preferred/opposed themes.
    terrain = dict(authored_terrain or {})
    for biome in BIOMES:
        if biome.get("layer") != "surface" and not terrain:
            # Cave/peak biomes are still profiled: they are training sites too.
            pass
        biome_id = biome["id"]
        elements = biome.get("elements", {})
        match = sum(weight for element, weight in elements.items()
                    if element in preferred)
        against = sum(weight for element, weight in elements.items()
                      if element in opposed)
        value = 1.0
        if match > 0.0 and match >= against:
            value = 1.05 + min(0.22, 0.14 * match)
        elif against > 0.0:
            value = 0.94 - min(0.18, 0.10 * against)
        if variant == "blood_forge":
            if "fire" in elements:
                value += 0.05
            if "water" in elements or "ice" in elements:
                value -= 0.05
        elif variant == "blood_life":
            if "life" in elements or "wood" in elements:
                value += 0.05
            if "ice" in elements or "metal" in elements:
                value -= 0.04
        value = round(max(0.55, min(1.35, value)), 3)
        if value != 1.0:
            terrain[biome_id] = value

    layers_raw = _averaged(ELEMENT_LAYERS, preferred,
                           ["surface", "cave", "peak"], 0.0)
    layers = {key: round(max(0.75, min(1.25, 1.0 + delta)), 3)
              for key, delta in layers_raw.items()}
    if variant == "blood_forge":
        layers["cave"] = round(min(1.25, layers["cave"] + 0.08), 3)
        layers["surface"] = round(min(1.25, layers["surface"] + 0.04), 3)
        layers["peak"] = round(max(0.80, min(layers["peak"], 0.94)), 3)
    elif variant == "blood_life":
        layers["surface"] = round(min(1.25, layers["surface"] + 0.07), 3)
        layers["cave"] = round(min(1.25, layers["cave"] + 0.04), 3)
        layers["peak"] = round(max(0.80, min(layers["peak"], 0.92)), 3)
    if not preferred and variant == "normal":
        layers = {"surface": 1.0, "cave": 0.95, "peak": 0.88}

    times_raw = _averaged(ELEMENT_TIME, preferred,
                          ["dawn", "day", "dusk", "night"], 1.0)
    time_mult = {key: round(max(0.80, min(1.25, value)), 3)
                 for key, value in times_raw.items()}
    if not preferred and variant == "normal":
        time_mult = {"dawn": 1.0, "day": 1.0, "dusk": 1.0, "night": 1.0}
    if variant in ("blood_forge", "blood_life"):
        time_mult["night"] = min(time_mult["night"], 0.98)
        time_mult["day"] = max(time_mult["day"], 1.04)

    affinities_raw = _averaged(ELEMENT_AFFINITY, preferred,
                               ["sun", "yang", "yin"], 0.0)
    if not preferred and variant == "normal":
        sunlight = 0.0
        yang = 0.0
        yin = 0.0
    else:
        sunlight = round(max(-1.0, min(1.0, 1.5 * affinities_raw["sun"])), 3)
        yang = round(max(-1.0, min(1.0, 1.5 * affinities_raw["yang"])), 3)
        yin = round(max(-1.0, min(1.0, 1.5 * affinities_raw["yin"])), 3)
    if variant == "blood_forge":
        sunlight = max(sunlight, 0.20)
        yang = max(yang, 0.25)
        yin = min(yin, -0.15)
    elif variant == "blood_life":
        sunlight = max(sunlight, 0.12)
        yang = max(yang, 0.18)
        yin = min(yin, -0.10)

    hazard_penalty = {}
    hazard_resistance = {}
    preferred_set = set(preferred)
    opposed_set = set(opposed)
    for hazard_id in HAZARD_IDS:
        themes = HAZARD_ELEMENTS.get(hazard_id, set())
        if not themes:
            continue
        match = len(themes & preferred_set)
        against = len(themes & opposed_set)
        if match == 0 and against == 0:
            continue
        if match > 0 and match >= against:
            penalty = round(1.08 + 0.06 * match, 3)
            resistance = round(min(0.55, 0.22 + 0.08 * match), 3)
            if variant == "blood_forge" and hazard_id in {
                    "lava", "heat", "steam", "smoke", "lightning"}:
                penalty = round(min(1.35, penalty + 0.08), 3)
                resistance = round(min(0.60, resistance + 0.10), 3)
            if variant == "blood_life" and hazard_id in {
                    "spore", "poison_mist", "disease", "blight_mold",
                    "guardian", "beast", "demonic_miasma"}:
                penalty = round(min(1.35, penalty + 0.08), 3)
                resistance = round(min(0.60, resistance + 0.10), 3)
            hazard_penalty[hazard_id] = penalty
            hazard_resistance[hazard_id] = resistance
        else:
            penalty = round(max(0.78, 0.95 - 0.05 * against), 3)
            hazard_penalty[hazard_id] = penalty

    profile = {
        "terrain": terrain,
        "layers": layers,
        "time": time_mult,
        "qiSensitivity": qi_sensitivity,
        "elementSensitivity": element_sensitivity,
        "sunlightAffinity": sunlight,
        "yangAffinity": yang,
        "yinAffinity": yin,
    }
    if hazard_penalty:
        profile["hazardPenalty"] = hazard_penalty
    if hazard_resistance:
        profile["hazardResistance"] = hazard_resistance
    if moonlight_required:
        profile["moonlightRequired"] = True
    return profile


def blood_method_fields(variant: str, tier: int = 0):
    """Locked option B shape for a blood method variant ('forge' or 'life')."""
    preferred = ["fire", "life"]
    opposed = ["water", "ice"]
    profile = build_environment_profile(
        preferred, opposed, tier,
        variant="blood_forge" if variant == "forge" else "blood_life")
    return {
        "tags": ["fire", "life", "blood", "tier" + str(tier)],
        "compatibility": {
            "preferredElements": preferred,
            "opposedElements": opposed,
            "preferredTags": ["fire", "life"],
            "opposedTags": ["water", "ice"],
            "complementaryMethods": [],
        },
        "environment": profile,
    }
