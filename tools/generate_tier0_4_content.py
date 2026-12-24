#!/usr/bin/env python3
"""Deterministic tier 0-4 content expansion generator.

Generates authored expansion JSON files and additive world wiring. IDs are
stable once generated; rerunning rewrites the same content.
"""
from __future__ import annotations

import json
import math
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DATA = ROOT / "data"

TIERS = [0, 1, 2, 3, 4]
EXPECTED_ATTR = {0: 5.0, 1: 15.0, 2: 45.0, 3: 135.0, 4: 405.0}
WEAPON_BASE = {0: 4.5, 1: 10.0, 2: 20.5, 3: 36.0, 4: 60.0}
OFFENSE_BASE = {0: 9.0, 1: 14.0, 2: 24.0, 3: 30.0, 4: 40.0}
DEFENSE_BASE = {0: 7.0, 1: 10.0, 2: 13.0, 3: 16.0, 4: 20.0}
TRAINING_BASE = {0: 1.5, 1: 4.5, 2: 13.5, 3: 40.5, 4: 121.5}
PRICE_POWER = {0: 1.0, 1: 2.41, 2: 5.8, 3: 13.97, 4: 33.62}
REALM = {0: "", 1: "qi_condensation", 2: "foundation_establishment",
         3: "core_formation", 4: "nascent_soul"}

BAND_TARGET = {"bad": 0.62, "common": 1.0, "rare": 1.48, "legendary": 2.10}
BAND_VALUE_WEIGHT = {"bad": 0.5, "common": 1.0, "rare": 2.0, "legendary": 4.0}
BAND_GRADE = {"bad": "D", "common": "C", "rare": "B", "legendary": "A"}

ROLE_BANDS = {
    0: {
        "offense": {"bad": 4, "common": 5, "rare": 5, "legendary": 4},
        "defense": {"bad": 2, "common": 4, "rare": 4, "legendary": 2},
        "movement": {"bad": 2, "common": 2, "rare": 2, "legendary": 2},
        "training": {"bad": 2, "common": 4, "rare": 4, "legendary": 2},
    },
    1: None,
}
for t in [1, 2, 3, 4]:
    ROLE_BANDS[t] = {
        "offense": {"bad": 4, "common": 6, "rare": 6, "legendary": 4},
        "defense": {"bad": 3, "common": 4, "rare": 5, "legendary": 3},
        "movement": {"bad": 2, "common": 3, "rare": 3, "legendary": 2},
        "training": {"bad": 1, "common": 2, "rare": 1, "legendary": 1},
    }

ROLE_COUNTS = {0: {"offense": 18, "defense": 12, "movement": 8, "training": 12}}
for t in [1, 2, 3, 4]:
    ROLE_COUNTS[t] = {"offense": 20, "defense": 15, "movement": 10, "training": 5}

ELEMENTS = ["earth", "wind", "water", "fire", "lightning", "light", "darkness",
            "life", "death", "destruction", "fate", "metal", "wood", "ice",
            "space", "time"]

# Style ID, display name, profile damage/speed factors, str/dex shares,
# primary attributes, technique speed, 2H, profile description.
STYLES = {
    "sword": dict(name="Sword Dao", damage=1.0, speed=1.0, strShare=0.45,
                  dexShare=0.55, techSpeed=1.05, twoHanded=False,
                  desc="Balanced cutting, guarding, and blade control."),
    "spear": dict(name="Spear Arts", damage=1.08, speed=0.92, strShare=0.55,
                  dexShare=0.45, techSpeed=1.15, twoHanded=True,
                  desc="Reach, thrusting power, and line control."),
    "dagger": dict(name="Dagger Craft", damage=0.72, speed=1.35, strShare=0.30,
                   dexShare=0.70, techSpeed=1.45, twoHanded=False,
                   desc="Fast entries, feints, and precise openings."),
    "saber": dict(name="Saber Arts", damage=1.22, speed=0.85, strShare=0.60,
                  dexShare=0.40, techSpeed=0.95, twoHanded=False,
                  desc="Heavy cleaving strikes and bleeding pressure."),
    "staff": dict(name="Staff Arts", damage=0.88, speed=0.88, strShare=0.50,
                  dexShare=0.50, techSpeed=1.0, twoHanded=True,
                  desc="Defensive control, sweeps, and strong guards."),
    "halberd": dict(name="Halberd Arts", damage=1.38, speed=0.72, strShare=0.65,
                    dexShare=0.35, techSpeed=0.85, twoHanded=True,
                    desc="Heavy polearm cleaves and staggering thrusts."),
    "fan": dict(name="Fan Arts", damage=0.9525, speed=1.15, strShare=0.25,
                dexShare=0.75, techSpeed=1.35, twoHanded=False,
                desc="Hybrid physical and soul arts, evasion, and Qi finesse."),
    "whip": dict(name="Whip Arts", damage=0.82, speed=1.22, strShare=0.35,
                 dexShare=0.65, techSpeed=1.35, twoHanded=False,
                 desc="Fast control, bleeding lashes, and evasive footwork."),
    "claw": dict(name="Claw Arts", damage=0.93, speed=1.12, strShare=0.55,
                 dexShare=0.45, techSpeed=1.30, twoHanded=False,
                 desc="Rending claw strikes with relentless pressure."),
    "hammer": dict(name="Hammer Arts", damage=1.55, speed=0.65, strShare=0.85,
                   dexShare=0.15, techSpeed=0.75, twoHanded=True,
                   desc="Devastating physical blows, guard-breaking, and slowness."),
    "twin_blades": dict(name="Twin Blade Arts", damage=0.78, speed=1.30,
                         strShare=0.40, dexShare=0.60, techSpeed=1.45,
                         twoHanded=True,
                         desc="Paired blades, rapid multi-strikes, and evasions."),
}
STYLE_IDS = list(STYLES.keys())
TECH_STYLE_IDS = STYLE_IDS + ["bare_fist"]

STYLE_XP = {
    "sword": {"strength": 0.6, "dexterity": 0.7, "insight": 0.2},
    "spear": {"strength": 0.7, "dexterity": 0.6, "constitution": 0.3},
    "dagger": {"dexterity": 0.8, "insight": 0.3, "strength": 0.2},
    "saber": {"strength": 0.8, "dexterity": 0.5, "constitution": 0.2},
    "staff": {"strength": 0.6, "dexterity": 0.55, "constitution": 0.4},
    "halberd": {"strength": 0.85, "dexterity": 0.4, "constitution": 0.3},
    "fan": {"dexterity": 0.65, "insight": 0.4, "spiritual_essence": 0.35},
    "whip": {"dexterity": 0.8, "insight": 0.3, "strength": 0.25},
    "claw": {"strength": 0.6, "dexterity": 0.75, "constitution": 0.25},
    "hammer": {"strength": 0.9, "constitution": 0.5, "dexterity": 0.25},
    "twin_blades": {"dexterity": 0.8, "strength": 0.4, "insight": 0.2},
}
STYLE_BONUS = {
    "saber": {"damage": 0.018, "speed": 0.002, "physicalDefense": 0.009,
              "soulDefense": 0.006, "staminaCostReduction": 0.008,
              "qiCostReduction": 0.005},
    "staff": {"damage": 0.013, "speed": 0.003, "physicalDefense": 0.014,
              "soulDefense": 0.010, "staminaCostReduction": 0.012,
              "qiCostReduction": 0.008},
    "halberd": {"damage": 0.020, "speed": 0.001, "physicalDefense": 0.008,
                "soulDefense": 0.005, "staminaCostReduction": 0.006,
                "qiCostReduction": 0.004},
    "fan": {"damage": 0.011, "speed": 0.006, "physicalDefense": 0.008,
            "soulDefense": 0.013, "staminaCostReduction": 0.008,
            "qiCostReduction": 0.012},
    "whip": {"damage": 0.013, "speed": 0.006, "physicalDefense": 0.007,
             "soulDefense": 0.007, "staminaCostReduction": 0.008,
             "qiCostReduction": 0.006},
    "claw": {"damage": 0.014, "speed": 0.005, "physicalDefense": 0.009,
             "soulDefense": 0.006, "staminaCostReduction": 0.009,
             "qiCostReduction": 0.005},
    "hammer": {"damage": 0.021, "speed": 0.0015, "physicalDefense": 0.012,
               "soulDefense": 0.008, "staminaCostReduction": 0.005,
               "qiCostReduction": 0.004},
    "twin_blades": {"damage": 0.012, "speed": 0.007, "physicalDefense": 0.008,
                    "soulDefense": 0.007, "staminaCostReduction": 0.008,
                    "qiCostReduction": 0.006},
}
WEAPON_WEIGHT = {
    "sword": 2.8, "spear": 3.4, "dagger": 1.0, "saber": 3.3, "staff": 3.0,
    "halberd": 4.6, "fan": 0.9, "whip": 1.4, "claw": 1.2, "hammer": 5.8,
    "twin_blades": 2.2,
}
WEAPON_DURABILITY = {
    "sword": 140, "spear": 130, "dagger": 95, "saber": 165, "staff": 150,
    "halberd": 155, "fan": 80, "whip": 85, "claw": 105, "hammer": 200,
    "twin_blades": 110,
}
STYLE_NOUN = {
    "sword": "Blade", "spear": "Spear", "dagger": "Dagger", "saber": "Saber",
    "staff": "Staff", "halberd": "Halberd", "fan": "Fan", "whip": "Whip",
    "claw": "Claw", "hammer": "Hammer", "twin_blades": "Twin Blades",
}
WEAPON_THEMES = ["Ash", "Frost", "Thunder", "Jade", "Void", "Star", "Crimson",
                 "Azure", "Iron", "Moon", "Wind", "Ember", "Onyx", "Golden",
                 "Cloud", "Spirit", "Stone", "Storm", "Silver", "Sun"]
WEAPON_BANDS = ["bad", "common", "rare", "legendary"]

# Per-tier, per-style authored band sequence. This is balanced so every style
# has at least one weapon in each band across tiers 0-4, and each of the eight
# new styles has a tier-4 legendary showcase weapon for curated rewards.
WEAPON_BAND_TABLE = {
    0: {
        "sword": ["common", "legendary", "rare", "legendary", "bad"],
        "spear": ["common", "legendary", "rare", "rare", "bad"],
        "dagger": ["rare", "bad", "legendary", "rare", "legendary"],
        "saber": ["bad", "rare", "rare", "common", "legendary"],
        "staff": ["common", "bad", "common", "common", "rare"],
        "halberd": ["rare", "common", "common", "bad", "rare"],
        "fan": ["common", "bad", "rare", "rare"],
        "whip": ["legendary", "rare", "common", "rare"],
        "claw": ["common", "common", "bad", "common"],
        "hammer": ["legendary", "rare", "bad", "legendary"],
        "twin_blades": ["common", "bad", "legendary", "common"],
    },
    1: {
        "sword": ["rare", "legendary", "bad", "common"],
        "spear": ["rare", "legendary", "legendary", "rare"],
        "dagger": ["legendary", "common", "common", "bad"],
        "saber": ["common", "rare", "bad", "common", "bad"],
        "staff": ["bad", "common", "rare", "bad", "common"],
        "halberd": ["common", "legendary", "common", "legendary", "rare"],
        "fan": ["common", "rare", "legendary", "bad", "common"],
        "whip": ["rare", "rare", "legendary", "common", "rare"],
        "claw": ["legendary", "rare", "rare", "rare", "common"],
        "hammer": ["legendary", "bad", "common", "bad"],
        "twin_blades": ["common", "bad", "rare", "rare"],
    },
    2: {
        "sword": ["rare", "common", "rare", "common", "rare"],
        "spear": ["common", "bad", "common", "rare"],
        "dagger": ["rare", "common", "legendary", "rare"],
        "saber": ["rare", "common", "rare", "rare"],
        "staff": ["legendary", "rare", "common", "legendary"],
        "halberd": ["legendary", "legendary", "bad", "common"],
        "fan": ["rare", "legendary", "bad", "common", "bad"],
        "whip": ["legendary", "bad", "rare", "common", "legendary"],
        "claw": ["bad", "rare", "legendary", "bad", "common"],
        "hammer": ["common", "bad", "legendary", "rare", "bad"],
        "twin_blades": ["common", "bad", "rare", "common", "common"],
    },
    3: {
        "sword": ["common", "rare", "common", "common", "legendary"],
        "spear": ["common", "rare", "bad", "rare", "bad"],
        "dagger": ["common", "rare", "bad", "bad", "bad"],
        "saber": ["common", "common", "common", "legendary", "rare"],
        "staff": ["rare", "common", "common", "common"],
        "halberd": ["legendary", "rare", "rare", "rare"],
        "fan": ["rare", "legendary", "legendary", "bad"],
        "whip": ["common", "rare", "legendary", "bad"],
        "claw": ["legendary", "legendary", "legendary", "rare"],
        "hammer": ["legendary", "rare", "rare", "bad", "bad"],
        "twin_blades": ["common", "common", "common", "bad", "rare"],
    },
    4: {
        "sword": ["bad", "rare", "rare", "common"],
        "spear": ["rare", "rare", "common", "rare", "rare"],
        "dagger": ["rare", "common", "common", "bad", "common"],
        "saber": ["common", "legendary", "rare", "bad", "bad"],
        "staff": ["common", "legendary", "common", "rare", "bad"],
        "halberd": ["legendary", "legendary", "bad", "common", "common"],
        "fan": ["legendary", "bad", "bad", "rare", "bad"],
        "whip": ["common", "legendary", "common", "common"],
        "claw": ["legendary", "common", "rare", "rare"],
        "hammer": ["rare", "legendary", "bad", "legendary"],
        "twin_blades": ["rare", "common", "legendary", "rare"],
    },
}

PROFILE_DESCS = {
    "sword": "Balanced 1H blade; standard damage and speed.",
    "spear": "Two-handed reach weapon; above-average damage, slightly slower.",
    "dagger": "Fast 1H blade; low raw damage, high speed.",
    "saber": "Heavy 1H cleaver; high damage, slower than a sword.",
    "staff": "Two-handed defensive pole; moderate damage, strong guard.",
    "halberd": "Two-handed heavy polearm; high damage, slow.",
    "fan": "1H hybrid physical/soul art; fast and evasion-oriented.",
    "whip": "1H control weapon; fast, lower raw damage and durability.",
    "claw": "1H rending weapon; quick, balanced damage.",
    "hammer": "Two-handed heavy weapon; highest damage, slowest.",
    "twin_blades": "Paired two-handed blades; fast multi-strike pressure.",
}


def load_json(path: Path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def write_json(path: Path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(data, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")


def band_sequence(tier: int, role: str) -> list[str]:
    counts = ROLE_BANDS[tier][role]
    result: list[str] = []
    remaining = dict(counts)
    while len(result) < sum(counts.values()):
        progressed = False
        for band in WEAPON_BANDS:
            if remaining.get(band, 0) > 0:
                result.append(band)
                remaining[band] -= 1
                progressed = True
                if len(result) == sum(counts.values()):
                    break
        if not progressed:
            break
    return result


def kind_sequence(total: int, counts: tuple[int, int, int]) -> list[str]:
    kinds = ["guard", "parry", "evade"]
    result: list[str] = []
    remaining = dict(zip(kinds, counts))
    while len(result) < total:
        for kind in kinds:
            if remaining[kind] > 0:
                result.append(kind)
                remaining[kind] -= 1
                if len(result) == total:
                    break
    return result


def req_attrs(tier: int, primary: str, secondary: str | None = None):
    expected = EXPECTED_ATTR[tier]
    attrs = {primary: round(max(1.0, expected * 0.50), 2)}
    if secondary:
        attrs[secondary] = round(max(1.0, expected * 0.35), 2)
    for key, val in attrs.items():
        assert val <= expected + 1e-9, (tier, primary, val, expected)
    return attrs


MOVEMENT_TABLE = {
    0: {"bad": (1.02, 0.88), "common": (1.04, 0.84), "rare": (1.06, 0.81), "legendary": (1.08, 0.78)},
    1: {"bad": (1.03, 0.85), "common": (1.06, 0.80), "rare": (1.09, 0.76), "legendary": (1.12, 0.72)},
    2: {"bad": (1.04, 0.82), "common": (1.08, 0.75), "rare": (1.12, 0.70), "legendary": (1.16, 0.65)},
    3: {"bad": (1.05, 0.78), "common": (1.10, 0.70), "rare": (1.15, 0.64), "legendary": (1.20, 0.58)},
    4: {"bad": (1.06, 0.74), "common": (1.12, 0.65), "rare": (1.18, 0.59), "legendary": (1.25, 0.54)},
}

NODE_SETS = {
    "arms": ["left_arm", "right_arm"],
    "legs": ["left_leg", "right_leg"],
    "core": ["torso", "lower_dantian", "central_dantian"],
    "senses": ["head", "eyes", "ears"],
    "vitals": ["heart", "lungs"],
    "species": ["tail", "wings", "horns"],
    "soul": ["soul_sea", "third_eye"],
    "meridians": ["meridians"],
}
PRIMARY_GROUPS = [("arms", NODE_SETS["arms"]), ("legs", NODE_SETS["legs"]),
                  ("core", NODE_SETS["core"]), ("senses", NODE_SETS["senses"]),
                  ("vitals", NODE_SETS["vitals"]), ("species", NODE_SETS["species"])]

STYLE_LEVELS = {
    0: (1, 2),
    1: (3, 4),
    2: (5, 6),
    3: (5, 6),
    4: (6, 6),
}


def make_manual_item(item_id, name, tier, category, grant_field, grant_value,
                     quality, value, currency, role=None, description=""):
    grant_key = "grantedSkillId" if grant_field == "skill" else "grantedMethodId"
    item = {
        "id": item_id,
        "name": name,
        "category": category,
        "description": description or f"A {quality.lower()} manual for {name}.",
        "stackLimit": 1,
        "weight": 0.2,
        "value": int(max(1, value)),
        "currency": currency,
        "tier": tier,
        "rarity": "rare" if tier >= 3 else ("uncommon" if tier >= 1 else "common"),
        grant_key: grant_value,
        "sourceQuality": quality,
        "shopEligible": True,
    }
    if role:
        item["skillRole"] = role
    return item


def generate():
    styles_data = load_json(DATA / "combat_styles.json")
    styles_by_id = {s["id"]: s for s in styles_data["styles"]}
    level_template = styles_by_id["sword"]["levels"]
    methods_base = load_json(DATA / "methods.json")
    items_docs = {}

    # ------------------------------------------------------------------
    # Firearms? No. Generate weapons (50/tier), techniques (50/tier),
    # methods (24/tier), manuals.
    # ------------------------------------------------------------------
    all_new_techniques = []
    all_new_methods = []
    all_new_weapons = []
    new_manuals_by_tier: dict[int, list[dict]] = {t: [] for t in TIERS}
    style_offense_by_tier_style: dict[tuple[int, str], str] = {}
    technique_names_by_id: dict[str, str] = {}
    EXPANSION_STYLE_UNLOCKS.clear()

    for tier in TIERS:
        # ---------------- methods ----------------
        tier_methods = generate_methods(tier)
        all_new_methods.extend(tier_methods)
        write_json(DATA / f"methods_tier_{tier}.json",
                   {"schemaVersion": 1, "methods": tier_methods})

        # ---------------- techniques ----------------
        tier_techniques = generate_techniques(tier)
        all_new_techniques.extend(tier_techniques)
        clean_techniques = []
        for tech in tier_techniques:
            clean = dict(tech)
            clean.pop("powerBandTarget", None)
            clean_techniques.append(clean)
        write_json(DATA / f"techniques_tier_{tier}.json",
                   {"schemaVersion": 1, "techniques": clean_techniques})
        for tech in tier_techniques:
            technique_names_by_id[tech["id"]] = tech["name"]
            if tech.get("combatStyleId") in STYLE_IDS and tech["role"] == "offense":
                style_offense_by_tier_style[(tier, tech["combatStyleId"])] = tech["id"]

        # ---------------- weapons (after techniques for attached skills) ---
        tier_weapons = generate_weapons(tier, style_offense_by_tier_style)
        all_new_weapons.extend(tier_weapons)

        # ---------------- manuals ----------------
        for tech in tier_techniques:
            q = "Poor" if tier == 0 and tech["powerBandTarget"] in ("bad", "common") else (
                "Common" if tier == 0 else "Good" if tier == 1 else "Excellent" if tier == 2 else "Profound")
            currency = "gold" if tier == 0 else "spirit_stones"
            value = max(10, int(round(28 * PRICE_POWER[tier] *
                BAND_VALUE_WEIGHT[tech["powerBandTarget"]])))
            manual = make_manual_item(
                f"exp_t{tier}_tech_manual_{tech['id'].replace('exp_', '')}",
                f"{tech['name']} Manual", tier, "combat_skill", "skill", tech["id"],
                q, value, currency, role=tech["role"],
                description=f"A {q.lower()} written manual for {tech['name']}.")
            new_manuals_by_tier[tier].append(manual)
        for method in tier_methods:
            q = "Poor" if tier == 0 else "Common" if tier == 1 else "Good" if tier == 2 else (
                "Excellent" if tier == 3 else "Profound")
            currency = "gold" if tier == 0 else "spirit_stones"
            value = max(20, int(round(45 * PRICE_POWER[tier] * method.get("_valueWeight", 1.0))))
            manual = make_manual_item(
                f"exp_t{tier}_method_manual_{method['id'].replace('exp_', '')}",
                f"{method['name']} Manual", tier, "manual", "method", method["id"],
                q, value, currency,
                description=f"A {q.lower()} manual teaching {method['name']}.")
            new_manuals_by_tier[tier].append(manual)

        all_items_tier = tier_weapons + new_manuals_by_tier[tier]
        write_json(DATA / "items" / f"expansion_tier_{tier}.json",
                   {"schemaVersion": 1, "items": all_items_tier})

    # Strip generation-only fields before writing methods again.
    for tier in TIERS:
        part = load_json(DATA / f"methods_tier_{tier}.json")
        for m in part["methods"]:
            m.pop("_valueWeight", None)
        write_json(DATA / f"methods_tier_{tier}.json", part)

    # ------------------------------------------------------------------
    # Weapon profiles (runtime + classifier factors)
    # ------------------------------------------------------------------
    profiles = []
    for style_id in STYLE_IDS:
        s = STYLES[style_id]
        profiles.append({
            "id": style_id,
            "combatStyleId": style_id,
            "damageFactor": round(s["damage"], 4),
            "speedFactor": round(s["speed"], 4),
        })
    write_json(DATA / "weapon_profiles.json", {"schemaVersion": 1, "profiles": profiles})

    # ------------------------------------------------------------------
    # Combat styles: add 8 new styles + additive unlocks for 12 styles
    # ------------------------------------------------------------------
    for style_id in STYLE_IDS:
        if style_id in styles_by_id:
            continue
        s = STYLES[style_id]
        style = {
            "id": style_id,
            "name": s["name"],
            "category": "weapon",
            "description": s["desc"] + " Applies while a matching weapon is equipped.",
            "trainingXpPerHour": STYLE_XP[style_id],
            "bonusPerLevel": STYLE_BONUS[style_id],
            "levels": level_template,
            "unlocks": [],
        }
        styles_data["styles"].append(style)
        styles_by_id[style_id] = style
    for style in styles_data["styles"]:
        if style["id"] not in TECH_STYLE_IDS:
            continue
        existing = {u["techniqueId"] for u in style.get("unlocks", [])}
        for unlock in EXPANSION_STYLE_UNLOCKS.get(style["id"], []):
            if unlock["techniqueId"] not in existing:
                style.setdefault("unlocks", []).append(unlock)
                existing.add(unlock["techniqueId"])
    write_json(DATA / "combat_styles.json", styles_data)

    # ------------------------------------------------------------------
    # World / acquisition wiring
    # ------------------------------------------------------------------
    wire_world(tier_weapons=all_new_weapons,
               technique_manual_items=[m for t in TIERS for m in new_manuals_by_tier[t]
                                       if m["category"] == "combat_skill"],
               method_manual_items=[m for t in TIERS for m in new_manuals_by_tier[t]
                                    if m["category"] == "manual"],
               all_new_techniques=all_new_techniques,
               all_new_methods=all_new_methods,
               style_offense_by_tier_style=style_offense_by_tier_style)

    print(f"Generated {len(all_new_weapons)} weapons, {len(all_new_techniques)} techniques, "
          f"{len(all_new_methods)} methods, "
          f"{sum(len(v) for v in new_manuals_by_tier.values())} manuals")


# Unlocks are computed inside generate_techniques and applied to styles file;
# this global is populated there before wiring.
EXPANSION_STYLE_UNLOCKS: dict[str, list[dict]] = {}


def generate_methods(tier: int) -> list[dict]:
    realm = REALM[tier]
    grade_choices = {0: ["D", "C"], 1: ["C", "B"], 2: ["B"], 3: ["B", "A"],
                     4: ["A", "S"]}[tier]
    base_growth = {0: (1.05, 1.20), 1: (1.15, 1.30), 2: (1.20, 1.35),
                   3: (1.25, 1.45), 4: (1.30, 1.55)}[tier]
    secondary_growth = {0: (1.02, 1.10), 1: (1.05, 1.18), 2: (1.08, 1.20),
                        3: (1.10, 1.25), 4: (1.12, 1.30)}[tier]
    qi_range = {0: (0.90, 1.05), 1: (0.95, 1.12), 2: (1.00, 1.20),
                3: (1.05, 1.30), 4: (1.10, 1.40)}[tier]
    expected = EXPECTED_ATTR[tier]
    primary_req = {0: (3, 4), 1: (8, 12), 2: (25, 35), 3: (75, 105),
                   4: (225, 320)}[tier]
    secondary_req = {0: (2, 3), 1: (5, 8), 2: (15, 22), 3: (45, 70),
                     4: (135, 210)}[tier]
    root_grade = {0: "", 1: "", 2: "C", 3: "B", 4: "A"}[tier]
    root_value = {0: 0, 1: 1.5, 2: 3.0, 3: 5.0, 4: 7.0}[tier]
    if tier == 4 and root_grade == "A":
        root_grade = "B"  # partially A; keep B/bounds valid for all tier-4 methods
    root_value = min(root_value, {0: 0, 1: 2, 2: 3, 3: 5, 4: 8}[tier])
    element_names = {
        "earth": "Mountain", "wind": "Gale", "water": "Tidal",
        "fire": "Ember", "lightning": "Thunder", "light": "Astral",
        "darkness": "Umbral", "life": "Verdant", "death": "Bone Lotus",
        "destruction": "Ruin", "fate": "Karmic", "metal": "Iron",
        "wood": "Root", "ice": "Frost", "space": "Void", "time": "Temporal",
    }
    element_attr = {
        "earth": ("constitution", "strength"), "wind": ("dexterity", "qi_control"),
        "water": ("qi_control", "spiritual_essence"), "fire": ("spiritual_essence", "qi_control"),
        "lightning": ("qi_control", "dexterity"), "light": ("divine_sense", "spiritual_essence"),
        "darkness": ("divine_sense", "insight"), "life": ("constitution", "spiritual_essence"),
        "death": ("spiritual_essence", "insight"), "destruction": ("strength", "qi_control"),
        "fate": ("insight", "divine_sense"), "metal": ("strength", "constitution"),
        "wood": ("constitution", "spiritual_essence"), "ice": ("qi_control", "constitution"),
        "space": ("insight", "qi_control"), "time": ("insight", "divine_sense"),
    }

    methods: list[dict] = []
    entries = []
    for element in ELEMENTS:
        entries.append((f"single_{element}", [element], f"{element_names[element]} Method",
                        {"min": primary_req[0], "max": primary_req[1]}))
    dual_sets = [
        ["water", "fire"], ["fire", "earth"], ["wind", "lightning"],
        ["ice", "wind"], ["wood", "death"], ["wood", "fire"],
        ["fire", "lightning"], ["water", "wind"], ["earth", "wind"],
        ["light", "fire"], ["darkness", "water"], ["earth", "space"],
        ["light", "space"], ["destruction", "metal"], ["time", "fate"],
    ]
    triple_sets = [
        ["space", "time", "destruction"], ["darkness", "death", "destruction"],
        ["light", "lightning", "wind"], ["life", "wood", "water"],
        ["earth", "metal", "fire"], ["wood", "fire", "earth"],
        ["water", "wind", "ice"], ["fate", "time", "space"],
        ["light", "space", "time"], ["destruction", "fire", "metal"],
    ]
    dual = dual_sets[tier % len(dual_sets)], dual_sets[(tier + 5) % len(dual_sets)]
    triple = triple_sets[tier % len(triple_sets)], triple_sets[(tier + 4) % len(triple_sets)]
    for i, els in enumerate(dual):
        entries.append((f"dual_{i}", els, f"{'_'.join(element_names[e] for e in els)} Fusion Method", {}))
    for i, els in enumerate(triple):
        entries.append((f"triple_{i}", els, f"{'_'.join(element_names[e] for e in els)} Unity Method", {}))
    non_elemental = [
        ("body", "Iron Marrow Body Method", ["body", "tempering", "external"]),
        ("qi", "Azure Circulation Breath Method", ["qi", "breath", "recovery"]),
        ("soul", "Soul Lantern Clarity Method", ["soul", "mental", "insight"]),
        ("art", "Sword Heart Alchemy Canon", ["weapon-heart", "alchemy", "formation"]),
    ]
    for i, (key, name, tags) in enumerate(non_elemental):
        entries.append((f"none_{key}", [], name, {"tags": tags, "nonElemental": True}))

    # rotate names by tier suffix to keep methods distinct across tiers
    tier_titles = ["Mortal", "Qi Condensation", "Foundation", "Golden Core", "Nascent Soul"]
    for idx, (suffix, els, base_name, meta) in enumerate(entries):
        method_id = f"exp_t{tier}_method_{suffix}"
        if suffix.startswith("single_"):
            element = els[0]
            primary, secondary = element_attr[element]
        elif els:
            primary, secondary = "qi_control", "spiritual_essence"
        else:
            primary, secondary = ("constitution", "strength") if "body" in suffix else (
                ("qi_control", "spiritual_essence") if "qi" in suffix else
                ("divine_sense", "insight") if "soul" in suffix else ("insight", "dexterity"))
        req_primary = round(primary_req[0] + (primary_req[1] - primary_req[0]) * ((idx % 5) / 4.0), 2)
        req_secondary = round(secondary_req[0] + (secondary_req[1] - secondary_req[0]) * ((idx % 3) / 2.0), 2)
        req_primary = min(req_primary, expected * 0.80)
        req_secondary = min(req_secondary, expected * 0.55)
        growth_primary = round(base_growth[0] + (base_growth[1] - base_growth[0]) * ((idx % 4) / 3.0), 4)
        growth_secondary = round(secondary_growth[0] + (secondary_growth[1] - secondary_growth[0]) * ((idx % 3) / 2.0), 4)
        qi_cap = round(qi_range[0] + (qi_range[1] - qi_range[0]) * ((idx % 4) / 3.0), 4)
        qi_rec = round(qi_range[0] + (qi_range[1] - qi_range[0]) * (((idx + 2) % 4) / 3.0), 4)
        grade = grade_choices[idx % len(grade_choices)]
        body_parts = NODE_SETS[list(NODE_SETS)[idx % 6]]
        primary_node = body_parts[idx % len(body_parts)]
        soul_parts = ["soul_sea"] if idx % 3 != 0 else ["soul_sea", "third_eye"]
        global_attrs = [primary, secondary]
        body_map = {node: round(1.15 + 0.20 * ((idx + j) % 3) / 2.0, 3)
                    for j, node in enumerate(body_parts)}
        # Every method adds one secondary node gain; meridians are covered
        # across every tier while staying out of the primary physical set.
        secondary_candidates = ["meridians", "torso", "head", "left_arm",
                                "left_leg", "right_arm", "right_leg", "eyes"]
        if idx % 4 == 0:
            secondary_parts = ["meridians"]
        else:
            secondary_parts = []
            for candidate in secondary_candidates:
                if candidate not in body_map:
                    secondary_parts = [candidate]
                    break
        for j, node in enumerate(secondary_parts):
            body_map[node] = round(1.05 + 0.05 * ((idx + j) % 3), 3)
        soul_map = {node: round(1.10 + 0.20 * ((idx + j) % 3) / 2.0, 3)
                    for j, node in enumerate(soul_parts)}
        global_map = {attr: round(1.05 + 0.15 * ((idx + j) % 3) / 2.0, 3)
                      for j, attr in enumerate(global_attrs)}
        preferred = els[:]
        opposed = [e for e in ELEMENTS if e not in els][:2] if els else ["death", "destruction"] if "life" not in base_name else ["life", "light"]
        opposed_tags = ["life"] if "destruction" in els else ["destruction"]
        method = {
            "id": method_id,
            "name": f"{base_name} ({tier_titles[tier]})",
            "grade": grade,
            "description": f"A tier-{tier} cultivation method themed around "
                           f"{', '.join(els) if els else 'non-elemental self-refinement'}.",
            "tier": tier,
            "attributeGrowthMultipliers": {
                primary: growth_primary,
                secondary: growth_secondary,
            },
            "gainMultipliers": {
                "globalAttributes": global_map,
                "bodyParts": body_map,
                "soulParts": soul_map,
            },
            "qiCapacityMultiplier": qi_cap,
            "qiRecoveryMultiplier": qi_rec,
            "lifespanMultiplier": round(1.0 + 0.02 * tier + 0.01 * (idx % 3), 3),
            "requirements": {
                "attributes": {primary: req_primary, secondary: req_secondary},
                "elements": els,
                "anatomy": [],
                "minimumRootGrade": root_grade if tier >= 2 else "",
                "minimumRootValue": root_value,
                "minimumRealmId": realm,
            },
            "tags": list(meta.get("tags", [])) + ["tier" + str(tier)] if isinstance(meta, dict) and meta.get("tags") else
                    (els[:] if els else ["non-elemental", "body"]),
            "effects": {
                "affinity_training": round(1.0 + 0.05 * tier, 2),
                "comprehension": round(1.0 + 0.04 * tier, 2),
            },
            "compatibility": {
                "preferredElements": preferred,
                "opposedElements": opposed,
                "preferredTags": els[:] if els else list(meta.get("tags", [])) or ["body", "qi", "soul"],
                "opposedTags": opposed_tags,
                "complementaryMethods": [],
            },
            "environment": {
                "terrain": {"mirror_lake": 1.1, "old_forest": 1.1, "mountain_pass": 1.15},
                "layers": {"peak": 1.1, "cave": 1.0},
                "time": {"dawn": 1.1, "day": 1.0, "night": 1.05},
                "qiSensitivity": 1.0 + 0.05 * tier,
                "elementSensitivity": 1.1 if els else 0.9,
                "sunlightAffinity": 0.15 if "light" in els or "fire" in els else -0.05,
                "yangAffinity": 0.15 if "fire" in els or "light" in els or "life" in els else 0.0,
                "yinAffinity": 0.15 if "darkness" in els or "death" in els or "ice" in els else 0.0,
            },
            "_valueWeight": round(1.0 + 0.15 * (BAND_VALUE_WEIGHT.get(
                "legendary" if grade in ("S",) else "rare" if grade in ("A", "B") else "common", 1)), 3),
        }
        methods.append(method)
    assert len(methods) == 24
    # Complementary methods stay inside the same tier and are symmetric.
    for index, method in enumerate(methods):
        partners = [methods[(index + 1) % len(methods)]["id"],
                    methods[(index + 7) % len(methods)]["id"]]
        method["compatibility"]["complementaryMethods"] = partners
    # coverage: all 16 single elements exactly once
    single_elements = [m["requirements"]["elements"][0] for m in methods
                       if len(m["requirements"]["elements"]) == 1]
    assert sorted(single_elements) == sorted(ELEMENTS)
    return methods


def generate_techniques(tier: int) -> list[dict]:
    expected = EXPECTED_ATTR[tier]
    offense_bands = band_sequence(tier, "offense")
    defense_bands = band_sequence(tier, "defense")
    movement_bands = band_sequence(tier, "movement")
    training_bands = band_sequence(tier, "training")

    techniques: list[dict] = []
    # 1) style offense/defense for 12 styles
    style_offense = []
    style_defense = []
    for idx, style_id in enumerate(TECH_STYLE_IDS):
        offense_band = offense_bands[idx]
        defense_band = defense_bands[idx]
        if style_id == "bare_fist":
            s_speed = 1.10
            s_damage_factor = 1.0
            s_str_share, s_dex_share = 0.5, 0.5
            nodes = ["right_arm"]
            primary, secondary = "strength", "dexterity"
        else:
            s = STYLES[style_id]
            s_speed = s["techSpeed"]
            s_damage_factor = s["damage"]
            s_str_share, s_dex_share = s["strShare"], s["dexShare"]
            nodes = ["right_arm", "left_arm"] if s["twoHanded"] else ["right_arm"]
            primary, secondary = ("strength", "dexterity") if s_str_share >= s_dex_share else (
                "dexterity", "strength")
        off_level, def_level = STYLE_LEVELS[tier]
        off_id = f"exp_t{tier}_{style_id}_offense"
        def_id = f"exp_t{tier}_{style_id}_defense"
        style_offense_by_style = off_id
        style_offenses_names = {
            "bare_fist": "Iron Palm", "sword": "Blade", "spear": "Spear",
            "dagger": "Dagger", "saber": "Saber", "staff": "Staff",
            "halberd": "Halberd", "fan": "Fan", "whip": "Whip",
            "claw": "Claw", "hammer": "Hammer", "twin_blades": "Twin Blade",
        }
        off_name = f"{style_offenses_names.get(style_id, style_id)} Art of {['Dawn', 'Tide', 'Peak', 'Core', 'Soul'][tier]}"
        def_name = f"{style_offenses_names.get(style_id, style_id)} Ward of {['Dawn', 'Tide', 'Peak', 'Core', 'Soul'][tier]}"
        off = make_offense_technique(
            tier, off_id, off_name, offense_band, s_speed, s_damage_factor,
            style_id=style_id, required_style_level=off_level, nodes=nodes,
            primary=primary, secondary=secondary, str_share=s_str_share,
            dex_share=s_dex_share, elemental_required=False)
        total_defense_kinds = kind_sequence(ROLE_COUNTS[tier]["defense"],
                                            (4, 4, 4) if tier == 0 else (5, 5, 5))
        defn = make_defense_technique(
            tier, def_id, def_name, defense_band, s_speed,
            style_id=style_id, required_style_level=def_level, nodes=nodes,
            primary=primary, secondary=secondary, str_share=s_str_share,
            dex_share=s_dex_share, defense_kind=total_defense_kinds[idx])
        techniques.append(off)
        techniques.append(defn)
        style_offense.append(off)
        style_defense.append(defn)
        off_name_map[(tier, style_id)] = off_id
        if style_id != "bare_fist":
            EXPANSION_STYLE_UNLOCKS.setdefault(style_id, []).append({
                "level": off_level, "techniqueId": off_id,
                "learnCost": 10 + tier * 30 + BAND_ORDER[offense_band] * 12,
            })
            EXPANSION_STYLE_UNLOCKS.setdefault(style_id, []).append({
                "level": def_level, "techniqueId": def_id,
                "learnCost": 12 + tier * 30 + BAND_ORDER[defense_band] * 12,
            })
        else:
            EXPANSION_STYLE_UNLOCKS.setdefault("bare_fist", []).append({
                "level": off_level, "techniqueId": off_id,
                "learnCost": 10 + tier * 30 + BAND_ORDER[offense_band] * 12,
            })
            EXPANSION_STYLE_UNLOCKS.setdefault("bare_fist", []).append({
                "level": def_level, "techniqueId": def_id,
                "learnCost": 12 + tier * 30 + BAND_ORDER[defense_band] * 12,
            })

    # 2) free offense
    free_offense_count = ROLE_COUNTS[tier]["offense"] - len(TECH_STYLE_IDS)
    for i in range(free_offense_count):
        band = offense_bands[len(TECH_STYLE_IDS) + i]
        style_name = ["Palm", "Fist", "Soul", "Elemental", "Qi", "Body", "Spirit", "Fang"][i % 8]
        tech = make_offense_technique(
            tier, f"exp_t{tier}_free_offense_{i}",
            f"{style_name} Art of {['Mortal', 'Condensation', 'Foundation', 'Core', 'Nascent'][tier]} {i+1}",
            band, 1.15 + 0.05 * (i % 4), 1.0, style_id="", required_style_level=0,
            nodes=["right_arm"], primary="strength", secondary="dexterity",
            str_share=0.5, dex_share=0.5, elemental_required=True)
        techniques.append(tech)

    # 3) free defense
    free_defense_count = ROLE_COUNTS[tier]["defense"] - len(TECH_STYLE_IDS)
    if free_defense_count > 0:
        total_defense_kinds = kind_sequence(ROLE_COUNTS[tier]["defense"], (5, 5, 5))
        for i in range(free_defense_count):
            band = defense_bands[len(TECH_STYLE_IDS) + i]
            kind = total_defense_kinds[len(TECH_STYLE_IDS) + i]
            tech = make_defense_technique(
                tier, f"exp_t{tier}_free_defense_{i}",
                f"Spirit Ward {i+1} of {['Mortal', 'Condensation', 'Foundation', 'Core', 'Nascent'][tier]}",
                band, 1.10, style_id="", required_style_level=0,
                nodes=["left_arm"], primary="constitution", secondary="dexterity",
                str_share=0.5, dex_share=0.5, defense_kind=kind)
            techniques.append(tech)

    # 4) movement
    for i, band in enumerate(movement_bands):
        combat_factor, travel_factor = MOVEMENT_TABLE[tier][band]
        tech = make_movement_technique(tier, f"exp_t{tier}_movement_{i}", band,
                                       combat_factor, travel_factor, i)
        techniques.append(tech)

    # 5) training
    training = make_training_techniques(tier, training_bands)
    techniques.extend(training)

    # Element coverage: tag first 16 non-training techniques across all roles.
    element_idx = 0
    for tech in techniques:
        if tech["role"] == "training":
            continue
        if element_idx >= len(ELEMENTS):
            break
        element = ELEMENTS[element_idx]
        tech["elementId"] = element
        tech["requirements"]["elements"] = [element]
        element_idx += 1
    assert element_idx == len(ELEMENTS), (tier, element_idx)

    # Verify role counts and band counts in-generation.
    for role, count in ROLE_COUNTS[tier].items():
        got = [t for t in techniques if t["role"] == role]
        assert len(got) == count, (tier, role, len(got), count)
        got_bands = {b: 0 for b in WEAPON_BANDS}
        for t in got:
            got_bands[t["powerBandTarget"]] += 1
        assert got_bands == ROLE_BANDS[tier][role], (tier, role, got_bands)
    assert len(techniques) == 50
    return techniques


BAND_ORDER = {"bad": 0, "common": 1, "rare": 2, "legendary": 3}
off_name_map: dict[tuple[int, str], str] = {}


def style_profile_for(style_id: str):
    if not style_id:
        return dict(damage=1.0, strShare=0.5, dexShare=0.5, twoHanded=False)
    if style_id == "bare_fist":
        return dict(damage=1.0, strShare=0.5, dexShare=0.5, twoHanded=False)
    return STYLES[style_id]


def make_offense_technique(tier, tech_id, name, band, speed, damage_factor,
                           style_id, required_style_level, nodes, primary,
                           secondary, str_share, dex_share, elemental_required):
    target = OFFENSE_BASE[tier] * BAND_TARGET[band]
    speed_factor = 0.75 + 0.25 * speed
    weighted = target / speed_factor  # requirementsFactor = 1
    profile = style_profile_for(style_id)
    if style_id == "fan":
        unit = target / speed_factor
        physical = unit * (0.55 / 0.9525)
        soul = unit * (0.35 / 0.9525)
        weighted = physical + 1.15 * soul
        assert abs((weighted * speed_factor) - target) < 1e-5
    else:
        physical = weighted
        soul = 0.0
    req = req_attrs(tier, primary, secondary)
    weights = {node: round(1.0 / len(nodes), 4) for node in nodes}
    shares_sum = max(1e-6, str_share + dex_share)
    tech = {
        "id": tech_id,
        "name": name,
        "tier": tier,
        "role": "offense",
        "description": f"Tier-{tier} {band} offensive technique.",
        "combatStyleId": style_id,
        "requiredStyleLevel": required_style_level,
        "elementId": "",
        "qiCost": round(0.0 if tier == 0 and band in ("bad", "common") else 0.5 + tier * 1.5, 3),
        "staminaCost": round(2.0 + tier * 3.0 + (5.0 if style_id == "hammer" else 0.0), 2),
        "speed": speed,
        "physicalDamage": round(physical, 5),
        "soulDamage": round(soul, 5),
        "rank": 1,
        "maxLevel": 10,
        "attributeXpPerHour": {primary: round(0.4 + 0.15 * tier, 3),
                               secondary: round(0.25 + 0.1 * tier, 3)},
        "strengthShare": round(str_share / shares_sum, 4),
        "dexterityShare": round(dex_share / shares_sum, 4),
        "strengthWeights": weights,
        "dexterityWeights": weights,
        "combatAnatomy": ["right_arm"],
        "requirements": {"attributes": req, "elements": [], "anatomy": []},
        "actuationNode": "right_arm",
        "powerMetricVersion": 2,
        "powerBandTarget": band,
    }
    if style_id in ("bare_fist", "", "fan", "whip"):
        tech["requiresFreeHand"] = False
        tech["combatStyleId"] = style_id
    if style_id in ("",) and tier == 0:
        tech["requiresFreeHand"] = False
    return tech


def make_defense_technique(tier, tech_id, name, band, speed, style_id,
                           required_style_level, nodes, primary, secondary,
                           str_share, dex_share, defense_kind):
    target = DEFENSE_BASE[tier] * BAND_TARGET[band]
    speed_factor = 0.75 + 0.25 * speed
    total = target / speed_factor
    profile = style_profile_for(style_id)
    if defense_kind == "guard":
        values = {"physicalDefense": total * 0.6, "soulDefense": total * 0.4,
                  "physicalParry": 0.0, "soulParry": 0.0,
                  "physicalEvade": 0.0, "soulEvade": 0.0}
    elif defense_kind == "parry":
        values = {"physicalDefense": 0.0, "soulDefense": 0.0,
                  "physicalParry": total * 0.75, "soulParry": total * 0.25,
                  "physicalEvade": 0.0, "soulEvade": 0.0}
    else:
        values = {"physicalDefense": 0.0, "soulDefense": 0.0,
                  "physicalParry": 0.0, "soulParry": 0.0,
                  "physicalEvade": total * 0.7, "soulEvade": total * 0.3}
    req = req_attrs(tier, primary, secondary)
    weights = {node: round(1.0 / len(nodes), 4) for node in nodes}
    shares_sum = max(1e-6, str_share + dex_share)
    tech = {
        "id": tech_id,
        "name": name,
        "tier": tier,
        "role": "defense",
        "description": f"Tier-{tier} {band} {defense_kind} defensive technique.",
        "combatStyleId": style_id,
        "requiredStyleLevel": required_style_level,
        "elementId": "",
        "defenseKind": defense_kind,
        "qiCost": round(0.0 if tier == 0 and band in ("bad", "common") else 0.3 + tier * 1.0, 3),
        "staminaCost": round(1.0 + tier * 1.5, 2),
        "speed": speed,
        "physicalDefense": round(values["physicalDefense"], 5),
        "soulDefense": round(values["soulDefense"], 5),
        "physicalParry": round(values["physicalParry"], 5),
        "soulParry": round(values["soulParry"], 5),
        "physicalEvade": round(values["physicalEvade"], 5),
        "soulEvade": round(values["soulEvade"], 5),
        "rank": 1,
        "maxLevel": 10,
        "attributeXpPerHour": {secondary: round(0.35 + 0.1 * tier, 3),
                               primary: round(0.2 + 0.1 * tier, 3)},
        "strengthShare": round(str_share / shares_sum, 4),
        "dexterityShare": round(dex_share / shares_sum, 4),
        "strengthWeights": weights,
        "dexterityWeights": weights,
        "visualShare": 0.0,
        "auditoryShare": 0.0,
        "combatAnatomy": ["left_arm"],
        "requirements": {"attributes": req, "elements": [], "anatomy": []},
        "actuationNode": "left_arm",
        "powerMetricVersion": 2,
        "powerBandTarget": band,
    }
    return tech


def make_movement_technique(tier, tech_id, band, combat_factor, travel_factor, index):
    target = (1.0 / max(0.25, travel_factor) - 1.0) + 5.0 * max(0.0, combat_factor - 1.0)
    expected_base = {0: 0.36, 1: 0.50, 2: 0.68, 3: 0.86, 4: 1.05}[tier]
    ratio = target / expected_base
    # Each table row is engineered to land inside its band; assert here.
    if band == "bad":
        assert ratio < 0.75, (tier, band, ratio)
    elif band == "common":
        assert 0.75 <= ratio < 1.25, (tier, band, ratio)
    elif band == "rare":
        assert 1.25 <= ratio < 1.75, (tier, band, ratio)
    else:
        assert ratio >= 1.75, (tier, band, ratio)
    names = ["Cloud Step", "Gale Rush", "Shadow Trail", "Thunder Step", "Wind Walk",
             "Star Prowl", "Tide Glide", "Void Slip", "Ember Dash", "Frost Stride"]
    name = f"{names[index % len(names)]} {['of Mortals', 'of Qi', 'of Foundation', 'of the Core', 'of the Nascent'][tier]}"
    tech = {
        "id": tech_id,
        "name": name,
        "tier": tier,
        "role": "movement",
        "description": f"Tier-{tier} {band} movement art; faster travel and round speed.",
        "combatStyleId": "",
        "elementId": "",
        "travelCapable": True,
        "travelSpeedFactor": round(travel_factor, 4),
        "combatSpeedFactor": round(combat_factor, 4),
        "combatSpeedBonus": round(0.10 + 0.15 * BAND_ORDER[band] + 0.05 * tier, 3),
        "speed": round(1.5 + 0.06 * tier + 0.10 * BAND_ORDER[band], 3),
        "qiCost": round(0.4 + 0.8 * tier, 3),
        "staminaCost": round(2.0 + 2.0 * tier, 2),
        "divineSenseCost": 0.0,
        "rank": 1,
        "maxLevel": 10,
        "attributeXpPerHour": {"dexterity": round(0.4 + 0.1 * tier, 3),
                               "qi_control": round(0.15 + 0.05 * tier, 3),
                               "physical_stamina": 0.15},
        "bodyXpShares": {"left_leg": 0.5, "right_leg": 0.5},
        "combatAnatomy": ["left_leg", "right_leg"],
        "requirements": {"attributes": req_attrs(tier, "dexterity", "qi_control"),
                          "elements": [], "anatomy": []},
        "actuationNode": "left_leg",
        "powerMetricVersion": 2,
        "powerBandTarget": band,
    }
    return tech


TIER0_TRAINING_GROUPS = [
    ("arms", ["left_arm", "right_arm"]),
    ("legs", ["left_leg", "right_leg"]),
    ("core", ["torso", "lower_dantian", "central_dantian"]),
    ("senses", ["head", "eyes", "ears"]),
    ("vitals", ["heart", "lungs"]),
    ("species", ["tail", "wings", "horns"]),
]


# Mortal tier-0 drills use plain conditioning names instead of cultivator
# "Iron/Swift ... Drill" labels.
TIER0_TRAINING_NAMES = {
    ("arms", "strength"): "Grip & Curls",
    ("arms", "dexterity"): "Wrist & Arm Weaving",
    ("legs", "strength"): "Squats",
    ("legs", "dexterity"): "Footwork Steps",
    ("core", "strength"): "Planks",
    ("core", "dexterity"): "Spine & Dantian Twists",
    ("senses", "strength"): "Neck Bridges",
    ("senses", "dexterity"): "Balance & Head-Turn Drills",
    ("vitals", "strength"): "Deep-Breath",
    ("vitals", "dexterity"): "Quick-Breath Coordination",
    ("species", "strength"): "Tail, Wing & Horn Drive",
    ("species", "dexterity"): "Tail Balance & Wing Gliding",
}


def training_shares(nodes: list[str]) -> dict[str, float]:
    shares: dict[str, float] = {}
    n = len(nodes)
    primary_each = round(0.84 / n, 4)
    for node in nodes:
        shares[node] = primary_each
    remainder = round(1.0 - sum(shares.values()), 4)
    fills = ["torso", "left_leg", "right_leg", "head"]
    i = 0
    while remainder > 1e-6 and i < len(fills):
        node = fills[i]
        if node not in shares:
            add = min(remainder, 0.16 / 2)
            shares[node] = round(shares.get(node, 0.0) + add, 4)
            remainder = round(1.0 - sum(shares.values()), 4)
        i += 1
    # Normalize exactly.
    total = sum(shares.values())
    for node in shares:
        shares[node] = round(shares[node] / total, 5)
    return shares


def make_training_techniques(tier: int, bands: list[str]) -> list[dict]:
    techs: list[dict] = []
    if tier == 0:
        assert len(bands) == 12
        for group_index, (group_name, nodes) in enumerate(TIER0_TRAINING_GROUPS):
            for attr_index, attr in enumerate(["strength", "dexterity"]):
                index = group_index * 2 + attr_index
                band = bands[index]
                total = TRAINING_BASE[tier] * BAND_TARGET[band]
                primary_rate = round(total * 0.85, 5)
                support_rate = round(total - primary_rate, 5)
                shares = training_shares(nodes)
                tech_id = f"exp_t{tier}_training_{attr}_{group_name}"
                drill_name = TIER0_TRAINING_NAMES[(group_name, attr)]
                techs.append({
                    "id": tech_id,
                    "name": drill_name,
                    "tier": tier,
                    "role": "training",
                    "description": f"Mortal {attr} drill, {drill_name}; targets {', '.join(nodes)}.",
                    "combatStyleId": "",
                    "qiCost": 0.0,
                    "staminaCost": 0.0,
                    "speed": 1.0,
                    "rank": 1,
                    "maxLevel": 10,
                    "attributeXpPerHour": {attr: primary_rate, "physical_stamina": support_rate},
                    "bodyXpShares": shares,
                    "strengthWeights" if attr == "strength" else "dexterityWeights": shares,
                    "requirements": {"attributes": {}, "elements": [], "anatomy": []},
                    "actuationNode": "torso",
                    "powerMetricVersion": 2,
                    "powerBandTarget": band,
                })
        return techs

    # Refined tiers 1-4: five drills per tier.
    categories = [
        ("arms", ["left_arm", "right_arm"], "strength"),
        ("legs", ["left_leg", "right_leg"], "dexterity"),
        ("core", ["torso", "lower_dantian", "central_dantian", "meridians"], "constitution"),
        ("vitals", ["heart", "lungs"], "strength"),
        ("species", ["tail", "wings", "horns"], "dexterity"),
    ]
    for i, band in enumerate(bands):
        group_name, nodes, attr = categories[i % len(categories)]
        total = TRAINING_BASE[tier] * BAND_TARGET[band]
        primary_rate = round(total * 0.85, 5)
        support_rate = round(total - primary_rate, 5)
        shares = training_shares(nodes)
        techs.append({
            "id": f"exp_t{tier}_refined_training_{i}_{group_name}",
            "name": f"Refined {group_name.title()} Drill of {['', 'Qi', 'Foundation', 'Core', 'Nascent'][tier]}",
            "tier": tier,
            "role": "training",
            "description": f"Tier-{tier} refined {attr} drill focused on the {group_name} region.",
            "combatStyleId": "",
            "qiCost": 0.0,
            "staminaCost": 0.0,
            "speed": 1.0,
            "rank": 1,
            "maxLevel": 10,
            "attributeXpPerHour": {attr: primary_rate, "physical_stamina": support_rate},
            "bodyXpShares": shares,
            "strengthWeights" if attr == "strength" else "dexterityWeights": shares,
            "requirements": {"attributes": {}, "elements": [], "anatomy": []},
            "actuationNode": "torso",
            "powerMetricVersion": 2,
            "powerBandTarget": band,
        })
    return techs


def generate_weapons(tier: int, offense_map: dict[tuple[int, str], str]) -> list[dict]:
    counts = {style: 4 for style in STYLE_IDS}
    extra_styles = [STYLE_IDS[(tier * 3 + i) % len(STYLE_IDS)] for i in range(6)]
    for style in extra_styles:
        counts[style] += 1
    assert len(sum(WEAPON_BAND_TABLE[tier].values(), [])) == 50
    for style in STYLE_IDS:
        assert len(WEAPON_BAND_TABLE[tier][style]) == counts[style]
    weapons = []
    expected = EXPECTED_ATTR[tier]
    for style_id in STYLE_IDS:
        for band in WEAPON_BAND_TABLE[tier][style_id]:
            idx = len(weapons)
            prof = STYLES[style_id]
            baseline = WEAPON_BASE[tier]
            target_weighted = baseline * BAND_TARGET[band] * prof["damage"]
            if style_id == "fan":
                # 0.55 physical + 0.35 soul; weighted = 0.9525 raw unit.
                physical = baseline * BAND_TARGET[band] * 0.55
                soul = baseline * BAND_TARGET[band] * 0.35
                assert abs((physical + 1.15 * soul) - target_weighted) < 1e-6
            else:
                physical = target_weighted
                soul = 0.0
            profile_id = style_id
            attached = offense_map.get((tier, style_id), "")
            req = {}
            req_attr = "strength" if prof["strShare"] >= prof["dexShare"] else "dexterity"
            req_sec = "dexterity" if req_attr == "strength" else "strength"
            req[req_attr] = round(expected * 0.55, 2)
            req[req_sec] = round(expected * 0.30, 2)
            rarity = ("common" if band in ("bad", "common") and tier <= 2 else
                      "uncommon" if band == "common" else
                      "rare" if band == "rare" else
                      "epic" if tier <= 3 else "legendary")
            if band == "bad":
                rarity = "common"
            currency = "gold" if tier == 0 else "spirit_stones"
            value = int(max(5, round(45 * PRICE_POWER[tier] * BAND_VALUE_WEIGHT[band] *
                                      (1.0 + prof["damage"] * 0.25))))
            theme = WEAPON_THEMES[(idx * 3 + tier * 5) % len(WEAPON_THEMES)]
            noun = STYLE_NOUN[style_id]
            name = f"{theme} {noun} ({['Mortal', 'Qi', 'Foundation', 'Core', 'Nascent'][tier]} {band.title()} {idx + 1})"
            weight = round(WEAPON_WEIGHT[style_id] * (1.0 + tier * 0.12), 2)
            durability = int(round(WEAPON_DURABILITY[style_id] * (1.0 + tier * 0.65)))
            rune_slots = 1 if tier == 0 else (2 if tier >= 2 or style_id == "fan" else 1)
            weapon = {
                "id": f"exp_t{tier}_weapon_{idx:02d}_{style_id}",
                "name": name,
                "category": "weapon",
                "description": f"A tier-{tier} {band} {style_id.replace('_', ' ')} weapon.",
                "stackLimit": 1,
                "weight": weight,
                "value": value,
                "currency": currency,
                "tier": tier,
                "rarity": rarity,
                "combatStyleId": style_id,
                "weaponProfileId": profile_id,
                "equipmentSlots": ["main_hand"],
                "requiredAnatomy": ["left_arm", "right_arm"] if prof["twoHanded"] else ["right_arm"],
                "twoHanded": bool(prof["twoHanded"]),
                "physicalDamage": round(physical, 5),
                "soulDamage": round(soul, 5),
                "stats": {"physicalDamage": round(physical, 5), **({"soulDamage": round(soul, 5)} if soul > 0 else {})},
                "maximumDurability": durability,
                "runeSlots": rune_slots,
                "requirements": req,
                "attachedSkillId": attached,
                "attachedFromTier": tier,
                "scalingAttribute": req_attr,
                "scalingPerPoint": 0.04,
                "currency": currency,
                "craftable": False,
                "shopEligible": True,
                "unique": False,
                "powerBandTarget": band,
            }
            if style_id == "fan":
                weapon["magical"] = True
            weapons.append(weapon)
    # exact band counts
    got = {b: sum(1 for w in weapons if w["powerBandTarget"] == b) for b in WEAPON_BANDS}
    assert got == {"bad": 10, "common": 15, "rare": 15, "legendary": 10}, got
    # write clean files without generator-only markers? We keep _target? Remove before writing.
    clean_weapons = []
    for w in weapons:
        clean = dict(w)
        clean.pop("powerBandTarget", None)
        clean_weapons.append(clean)
    return clean_weapons


# ---------------------------------------------------------------------------
# World wiring
# ---------------------------------------------------------------------------

def wire_world(tier_weapons, technique_manual_items, method_manual_items,
               all_new_techniques, all_new_methods, style_offense_by_tier_style):
    tier_weapon_by_id = {w["id"]: w for w in tier_weapons}
    # -------- towns --------
    towns_doc = load_json(DATA / "towns.json")
    towns = {t["id"]: t for t in towns_doc["towns"]}
    trainers = {
        "green_river_trainer": {
            "styles": [("saber", 2, "gold", 1, 30, 45),
                       ("staff", 2, "gold", 1, 30, 45),
                       ("whip", 2, "gold", 1, 30, 45)],
            "level": 2,
        },
        "cloudstep_swordmaster": {
            "styles": [("saber", 4, "gold", 2, 60, 90),
                       ("staff", 4, "gold", 2, 60, 90),
                       ("twin_blades", 4, "gold", 2, 60, 90),
                       ("whip", 4, "gold", 2, 60, 90)],
            "level": 4,
        },
        "azure_weapon_master": {
            "styles": [(sid, 6, "spirit_stones", 1, 20, 35) for sid in STYLE_IDS if sid not in ("sword", "dagger", "spear")],
            "level": 6,
        },
    }
    for town in towns_doc["towns"]:
        npcs = {n["id"]: n for n in town.get("npcs", [])}
        for npc_id, spec in trainers.items():
            if npc_id not in npcs:
                continue
            npc = npcs[npc_id]
            for sid, max_rank, currency, train_cost, base_cost, def_cost in spec["styles"]:
                if not any(o.get("styleId") == sid for o in npc.setdefault("combatStyleOffers", [])):
                    offer = {
                        "styleId": sid,
                        "maximumRank": max_rank,
                        "trainingCurrency": currency,
                        "trainingCostPerHour": train_cost,
                        "lessonCurrency": currency,
                        "baseLessonCost": base_cost,
                        "techniqueLessonCosts": {},
                    }
                    # Cost for the tier 0 style lessons at that trainer.
                    for tech in all_new_techniques:
                        if tech.get("combatStyleId") == sid and tech.get("requiredStyleLevel", 0) <= max_rank:
                            offer["techniqueLessonCosts"][tech["id"]] = base_cost + 18 * tech["tier"]
                    npc["combatStyleOffers"].append(offer)
                npc["combatStyleLevels"][sid] = max(int(npc.get("combatStyleLevels", {}).get(sid, 0)), spec["level"])
        # generic technique offers
        if "green_river_trainer" in npcs:
            npc = npcs["green_river_trainer"]
            offers = npc.setdefault("techniqueOffers", [])
            existing_ids = {o["techniqueId"] for o in offers}
            for tech in all_new_techniques:
                if tech["role"] == "training" and tech["tier"] == 0 and tech["id"] not in existing_ids:
                    offers.append({"techniqueId": tech["id"], "price": 20 + 10 * BAND_ORDER.get(tech.get("powerBandTarget", "common"), 1),
                                   "currency": "gold", "minimumFavor": 0})
                elif tech["role"] == "movement" and tech["tier"] == 0 and tech["id"] not in existing_ids:
                    offers.append({"techniqueId": tech["id"], "price": 35,
                                   "currency": "gold", "minimumFavor": 0})
        if "azure_weapon_master" in npcs:
            npc = npcs["azure_weapon_master"]
            offers = npc.setdefault("techniqueOffers", [])
            existing_ids = {o["techniqueId"] for o in offers}
            for tech in all_new_techniques:
                if tech["role"] == "training" and tech["tier"] >= 1 and tech["id"] not in existing_ids:
                    offers.append({"techniqueId": tech["id"], "price": 25 * tech["tier"] + 10,
                                   "currency": "spirit_stones", "minimumFavor": 10 * tech["tier"]})
                elif tech["role"] == "movement" and tech["tier"] >= 1 and tech["id"] not in existing_ids:
                    offers.append({"techniqueId": tech["id"], "price": 30 * tech["tier"],
                                   "currency": "spirit_stones", "minimumFavor": 5 * tech["tier"]})
        # shop / library stock
        buildings = {b["id"]: b for b in town.get("buildings", [])}
        if "green_river_forge" in buildings:
            stock = buildings["green_river_forge"].setdefault("stockItemIds", [])
            seen = set(stock)
            # Tier-0 bad/common weapons stay available in the mortal forge.
            selected = select_weapons_by_tier_band(tier_weapon_by_id, 0, ["bad", "common"])
            for wid in selected:
                if wid not in seen:
                    stock.append(wid); seen.add(wid)
        if "green_river_library" in buildings:
            stock = buildings["green_river_library"].setdefault("stockItemIds", [])
            seen = set(stock)
            for manual in technique_manual_items:
                if manual["tier"] == 0 and manual["id"] not in seen:
                    stock.append(manual["id"]); seen.add(manual["id"])
            for manual in method_manual_items:
                if manual["tier"] == 0 and manual["id"] not in seen:
                    stock.append(manual["id"]); seen.add(manual["id"])
        if "azure_spirit_forge" in buildings:
            stock = buildings["azure_spirit_forge"].setdefault("stockItemIds", [])
            seen = set(stock)
            for wid in select_weapons_by_tier_band(tier_weapon_by_id, 3, ["legendary", "rare"]) + \
                       select_weapons_by_tier_band(tier_weapon_by_id, 4, ["legendary", "rare"]):
                if wid not in seen:
                    stock.append(wid); seen.add(wid)
        if "azure_auction" in buildings:
            stock = buildings["azure_auction"].setdefault("stockItemIds", [])
            seen = set(stock)
            # Tier-3/4 bad/common relics routed to authored auction lots.
            for wid in select_weapons_by_tier_band(tier_weapon_by_id, 3, ["bad", "common"])[:6] + \
                       select_weapons_by_tier_band(tier_weapon_by_id, 4, ["bad", "common"])[:6] + \
                       select_weapons_by_tier_band(tier_weapon_by_id, 4, ["rare"])[:4]:
                if wid not in seen:
                    stock.append(wid); seen.add(wid)
            for manual in method_manual_items:
                if manual["tier"] >= 3 and manual["id"] not in seen and len([x for x in stock if x in
                        {m["id"] for m in method_manual_items}]) < 8:
                    stock.append(manual["id"]); seen.add(manual["id"])
        if "azure_library" in buildings:
            stock = buildings["azure_library"].setdefault("stockItemIds", [])
            seen = set(stock)
            for manual in technique_manual_items:
                if manual["tier"] >= 1 and manual["id"] not in seen:
                    stock.append(manual["id"]); seen.add(manual["id"])
        if "azure_method_shop" in buildings:
            stock = buildings["azure_method_shop"].setdefault("stockItemIds", [])
            seen = set(stock)
            for manual in method_manual_items:
                if manual["tier"] >= 1 and manual["id"] not in seen:
                    stock.append(manual["id"]); seen.add(manual["id"])
    write_json(DATA / "towns.json", towns_doc)

    # -------- loot tables: hidden site chests / reward tables --------
    loot_doc = load_json(DATA / "loot_tables.json")
    loot_by_id = {t["id"]: t for t in loot_doc["lootTables"]}
    low = loot_by_id["cave_chest_low"]
    high = loot_by_id["ruin_chest_high"]
    for table in (low, high):
        table["rolls"] = [r for r in table["rolls"]
                          if not str(r.get("itemId", "")).startswith("exp_")]
    def add_roll(table, roll):
        for existing in table["rolls"]:
            if existing.get("itemId") == roll.get("itemId") and existing.get("category") == roll.get("category"):
                return
        table["rolls"].append(roll)
    for wid, w in sorted(tier_weapon_by_id.items()):
        target = low if w["tier"] <= 1 else high
        add_roll(target, {"itemId": wid, "chance": 0.05 if w["tier"] >= 3 else 0.03})
    for manual in method_manual_items:
        if manual["tier"] >= 3:
            add_roll(high, {"itemId": manual["id"], "chance": 0.06})
    for manual in technique_manual_items:
        if manual["tier"] >= 3:
            add_roll(high, {"itemId": manual["id"], "chance": 0.04})

    # Curated tier 3-4 reward bundles for hidden sites: one showcase legendary
    # tier-4 weapon per new style, plus mixed rares and manuals. This makes the
    # 8 new styles explicitly represented in authored high-tier rewards.
    new_styles = ["saber", "staff", "halberd", "fan", "whip", "claw", "hammer",
                  "twin_blades"]
    t3_rare_by_style = {}
    t4_legendary_by_style = {}
    for wid in select_weapons_by_tier_band(tier_weapon_by_id, 3, ["rare"]):
        t3_rare_by_style.setdefault(tier_weapon_by_id[wid]["combatStyleId"], wid)
    for wid in select_weapons_by_tier_band(tier_weapon_by_id, 4, ["legendary"]):
        t4_legendary_by_style.setdefault(tier_weapon_by_id[wid]["combatStyleId"], wid)
    for style_id in new_styles:
        assert style_id in t4_legendary_by_style, style_id
        assert style_id in t3_rare_by_style, style_id
    t3_manuals = [m for m in technique_manual_items
                  if m["tier"] == 3 and m.get("skillRole") in ("offense", "defense", "movement")]
    t4_manuals = [m for m in technique_manual_items
                  if m["tier"] == 4 and m.get("skillRole") in ("offense", "defense", "movement")]
    t3_method_manuals = [m for m in method_manual_items if m["tier"] == 3]
    t4_method_manuals = [m for m in method_manual_items if m["tier"] == 4]
    curated = {
        "exp_vault_t3_relics": {
            "id": "exp_vault_t3_relics",
            "itemBudgetId": "chest_high",
            "containerProfileId": "ruin_cache_high",
            "tier": 3,
            "rolls": [
                {"currency": "spirit_stones", "chance": 1.0,
                 "currencyMin": 40, "currencyMax": 140},
            ] + [
                {"itemId": t3_rare_by_style[style_id], "chance": 0.28}
                for style_id in new_styles
            ] + [
                {"itemId": wid, "chance": 0.16}
                for wid in select_weapons_by_tier_band(tier_weapon_by_id, 3, ["common"])[:8]
            ] + [
                {"itemId": m["id"], "chance": 0.18}
                for m in t3_manuals[:6]
            ] + [
                {"itemId": m["id"], "chance": 0.14}
                for m in t3_method_manuals[:4]
            ],
        },
        "exp_vault_t4_showcase": {
            "id": "exp_vault_t4_showcase",
            "itemBudgetId": "chest_high",
            "containerProfileId": "ruin_cache_high",
            "tier": 4,
            "rolls": [
                {"currency": "spirit_stones", "chance": 1.0,
                 "currencyMin": 80, "currencyMax": 260},
            ] + [
                {"itemId": t4_legendary_by_style[style_id], "chance": 0.35}
                for style_id in new_styles
            ] + [
                {"itemId": wid, "chance": 0.20}
                for wid in select_weapons_by_tier_band(tier_weapon_by_id, 4, ["rare"])[:8]
            ] + [
                {"itemId": m["id"], "chance": 0.22}
                for m in t4_manuals[:6]
            ] + [
                {"itemId": m["id"], "chance": 0.18}
                for m in t4_method_manuals[:4]
            ],
        },
    }
    for table_id, table in curated.items():
        loot_by_id[table_id] = table
        if not any(t["id"] == table_id for t in loot_doc["lootTables"]):
            loot_doc["lootTables"].append(table)
        else:
            loot_doc["lootTables"] = [table if t["id"] == table_id else t
                                      for t in loot_doc["lootTables"]]
    write_json(DATA / "loot_tables.json", loot_doc)

    # Hidden sites: keep the original three entries and add two high-tier
    # authored vault sites referencing the curated reward bundles above.
    sites_doc = load_json(DATA / "hidden_sites.json")
    sites_doc["hiddenSites"] = [s for s in sites_doc["hiddenSites"]
                                if not str(s.get("id", "")).startswith("exp_")]
    sites_doc["hiddenSites"].extend([
        {
            "id": "exp_azureseal_vault",
            "name": "Azure-Sealed Weapon Vault",
            "kind": "ruin",
            "parentKinds": ["peak", "spirit_spring", "cliffside"],
            "minTier": 3,
            "maxTier": 4,
            "depthMin": 3,
            "depthMax": 5,
            "guardianProfileId": "ruin_guardian",
            "lootTableId": "ruin_guardian",
            "chestTableId": "exp_vault_t3_relics",
            "ancientChance": 0.20,
            "respawnDays": 28,
        },
        {
            "id": "exp_ascendant_armory",
            "name": "Ascendant Armory",
            "kind": "ruin",
            "parentKinds": ["peak", "spirit_spring", "cliffside"],
            "minTier": 4,
            "maxTier": 4,
            "depthMin": 4,
            "depthMax": 6,
            "guardianProfileId": "ruin_guardian",
            "lootTableId": "ruin_guardian",
            "chestTableId": "exp_vault_t4_showcase",
            "ancientChance": 0.25,
            "respawnDays": 35,
        },
    ])
    write_json(DATA / "hidden_sites.json", sites_doc)

    # -------- item templates for dynamic style generation --------
    templates_doc = load_json(DATA / "item_templates.json")
    existing_tids = {t["id"] for t in templates_doc["templates"]}
    for style_id in STYLES:
        if style_id in ("sword", "spear", "dagger") or style_id in existing_tids:
            continue
        prof = STYLES[style_id]
        tiers = []
        for tier in TIERS:
            base = WEAPON_BASE[tier] * prof["damage"]
            low_d = max(1.0, round(base * 0.85, 1))
            high_d = max(low_d + 1.0, round(base * 1.10, 1))
            tiers.append({
                "tier": tier,
                "variantsPerTheme": 1,
                "damage": [low_d, high_d],
                "durability": int(round(WEAPON_DURABILITY[style_id] * (1.0 + tier * 0.65))),
                "weight": round(WEAPON_WEIGHT[style_id] * (1.0 + tier * 0.12), 2),
                "value": [int(max(5, round(20 * PRICE_POWER[tier]))),
                          int(max(10, round(60 * PRICE_POWER[tier])))],
                "currency": "gold" if tier <= 1 else "spirit_stones",
            })
        templates_doc["templates"].append({
            "id": style_id,
            "category": "weapon",
            "combatStyleId": style_id,
            "weaponProfileId": style_id,
            "equipmentSlots": ["main_hand"],
            "attachedSkillId": style_offense_by_tier_style.get((0, style_id), ""),
            "attachedFromTier": 2,
            "scalingAttribute": "strength" if prof["strShare"] >= prof["dexShare"] else "dexterity",
            "scalingPerPoint": 0.04,
            "namePatterns": [f"{{theme}} {STYLE_NOUN[style_id]}"],
            "themes": [{"name": "Ash"}, {"name": "Frost"}, {"name": "Thunder", "elementId": "lightning"}],
            "tiers": tiers,
        })
    write_json(DATA / "item_templates.json", templates_doc)


def select_weapons_by_tier_band(tier_weapon_by_id, tier, bands):
    # Need target band metadata; recover from weapon profile/metric using same
    # deterministic band assignment as generation. Instead re-derive from
    # stored target isn't written; use classifier-like stats.
    expected = EXPECTED_ATTR[tier]
    baseline = WEAPON_BASE[tier]
    result = []
    for wid, w in sorted(tier_weapon_by_id.items()):
        if w["tier"] != tier:
            continue
        profile = {"sword": 1.0, "spear": 1.08, "dagger": 0.72, "saber": 1.22,
                   "staff": 0.88, "halberd": 1.38, "fan": 0.9525, "whip": 0.82,
                   "claw": 0.93, "hammer": 1.55, "twin_blades": 0.78}[w["combatStyleId"]]
        metric = (w["physicalDamage"] + 1.15 * w["soulDamage"]) / profile
        ratio = metric / baseline
        band = "bad" if ratio < 0.75 else "common" if ratio < 1.25 else "rare" if ratio < 1.75 else "legendary"
        if band in bands:
            result.append(wid)
    return result


if __name__ == "__main__":
    generate()
