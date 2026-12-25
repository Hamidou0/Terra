#!/usr/bin/env python3
"""Deterministic generator for the pill-crafting material codex expansion.

Emits (idempotently; re-running rewrites generated entries wholesale):
  - data/materials.json: signature lineages (12x5), shared plants/minerals/
    primary resources topped up to the pinned budget (22/16/17 per tier),
    blood_tier_0..4 registry promotions, demonic_blood_tier_0..4.
    Final registry total: 345 entries (existing 33 authored + 312 generated).
  - data/items/codex_materials.json: matching item definitions + 60 seed items
    + demonic blood items.
  - data/farm_crops.json: +60 crops (8 plant-typed signature lineages x5 tiers
    + 4 shared plants/tier x5 tiers).
  - data/knowledge_lists.json: extended category filters.
  - data/gathering_pools.json: dedicated codex_* pools per tier/family.
  - data/towns.json: Cloudstep/Stonebridge librarians teach basic lists;
    tier-gated seed stock; one demonicBlood world NPC in Azure.
  - data/enemies.json + data/hidden_sites.json: demonic_cultivator profile.
  - data/minigame_balance.json: new knownTags + material appraisal fees +
    starter schematic ids for tier-0 pills.
  - data/balance.json: blood.demonicHarvestToxinThreshold.
  - data/schematics.json + data/recipes.json: all 125 tier 0-4 pills.
Schematic windows are centred on the expected recipe batch blend, so the
recipe batch fits its own schematic and free-craft matching discriminates
between sibling pills.
"""
import json, pathlib, re

ROOT = pathlib.Path(__file__).resolve().parent.parent
DATA = ROOT / "data"

ATTRS = ["strength", "dexterity", "constitution", "spiritual_essence",
         "divine_sense", "qi_control", "physical_stamina", "qi_stamina", "insight"]
GROUPED = {"body": ["strength", "dexterity", "constitution", "physical_stamina"],
           "qi": ["spiritual_essence", "qi_control", "qi_stamina"],
           "mind": ["insight", "divine_sense"]}
TOXINS = ["plant", "venom", "rot", "mineral", "demonic"]
EXPECTED_ATTR = [5.0, 15.0, 45.0, 135.0, 405.0]

def load(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))

def save(path, obj):
    path.write_text(json.dumps(obj, indent=2) + "\n", encoding="utf-8")

def slug(text):
    return re.sub(r"[^a-z0-9]+", "_", text.lower()).strip("_")

def rnd(x):
    return round(float(x), 3)

def knowledge_list(family, tier):
    return f"{'basic' if tier <= 3 else 'intermediate'}_{family}"

def quality(tier, contamination=0.03, moisture=0.1):
    grade = ["C", "C", "B", "A", "S"][tier]
    return {"grade": grade, "purity": rnd(0.76 + 0.04 * tier), "maturity": rnd(0.85 + 0.02 * tier),
            "contamination": contamination, "moisture": moisture, "damage": 0.0,
            "structuralIntegrity": rnd(0.9 + 0.02 * tier),
            "spiritualCoherence": rnd(0.75 + 0.04 * tier)}

def rarity(tier):
    return ["common", "uncommon", "rare", "rare", "precious"][tier]

# ---------------------------------------------------------------- materials
GEN_PREFIXES = ("sig_", "codex_plant_", "codex_min_", "codex_prim_")
def is_generated(mid):
    return mid.startswith(GEN_PREFIXES) or mid.startswith("blood_tier_") or mid.startswith("demonic_blood_")

mats_doc = load(DATA / "materials.json")
base_mats = [m for m in mats_doc["materials"] if not is_generated(m["id"])]

def existing_family(mat):
    if mat["category"] in ("herb", "liquid"):
        return "plants"
    if mat["category"] in ("ore", "crystal", "byproduct"):
        return "minerals"
    return "primary"

existing_counts = {}
for m in base_mats:
    key = (existing_family(m), int(m["tier"]))
    existing_counts[key] = existing_counts.get(key, 0) + 1

TARGET = {"plants": 22, "minerals": 16, "primary": 17}  # per tier, final

# ---- signature lineages: (lineage id, base name, id stem, category, family-list, plant-typed, composition, traits fn, toxin, tags, roles, mass, unit)
def sig_traits(kind, t):
    s = 1.0 + 0.55 * t
    table = {
        "strength": {"toughness": 3 + 0.8 * t, "tonic": 2 + 0.5 * t, "hardness": 1.5 + 0.4 * t, "earthResonance": 1.5},
        "dexterity": {"elasticity": 2 + 0.6 * t, "woodResonance": 2 + 0.4 * t, "qiConductivity": 1.5 + 0.3 * t, "yangResonance": 1.0, "volatility": 0.5},
        "constitution": {"medicinal": 2 + 0.5 * t, "tonic": 2 + 0.4 * t, "yangResonance": 1.5, "binding": 0.8, "poison": 0.3, "toxicity": 0.4},
        "spiritual_essence": {"spiritResonance": 3 + 0.6 * t, "medicinal": 2, "spiritualDensity": 2 + t, "qiConductivity": 2 + 0.4 * t},
        "divine_sense": {"yinResonance": 2 + 0.5 * t, "medicinal": 2.5 + 0.4 * t, "spiritualDensity": 1.5 + t, "corruption": 0.3},
        "qi_control": {"stabilizing": 3 + 0.6 * t, "binding": 1.5 + 0.3 * t, "earthResonance": 2, "qiConductivity": 1.5},
        "physical_stamina": {"tonic": 3 + 0.6 * t, "medicinal": 1.5, "toughness": 1.5 + 0.3 * t, "binding": 0.5},
        "qi_stamina": {"yangResonance": 3 + 0.6 * t, "fireResonance": 2 + 0.4 * t, "tonic": 1.5, "stabilizing": 0.8},
        "insight": {"yinResonance": 1.5, "medicinal": 2 + 0.4 * t, "spiritResonance": 1.5 + 0.3 * t, "spiritualDensity": 1.5 + t, "corruption": 0.4},
        "grouped_body": {"tonic": 2.5 + 0.5 * t, "medicinal": 2, "toughness": 2 + 0.4 * t, "binding": 1.0},
        "grouped_qi": {"spiritResonance": 3 + 0.6 * t, "catalyst": 2 + 0.4 * t, "qiConductivity": 2.5, "stabilizing": 1.0},
        "grouped_mind": {"yinResonance": 2 + 0.4 * t, "spiritResonance": 2 + 0.4 * t, "catalyst": 1.5 + 0.3 * t, "spiritualDensity": 2 + t},
    }
    return {k: rnd(v) for k, v in table[kind].items()}

SIGNATURES = [
    # lineage, base name, stem, category, list family, plant-typed, composition, toxin type, tags, roles, mass, unit
    ("strength", "Dragonbone Marrow", "dragonbone_marrow", "mineral", "ores", False,
     {"mineral": 0.4, "beast": 0.35, "hide": 0.15, "spirit": 0.1}, "mineral", ["mineral", "beast", "raw"], ["mineralsubstrate" if False else "metalSubstrate", "binder"], 0.8, "chunk"),
    ("dexterity", "Windwhisper Grass", "windwhisper_grass", "herb", "plants", True,
     {"plant": 0.6, "water": 0.15, "spirit": 0.25}, "plant", ["herb", "volatile"], ["medicinalIngredient"], 0.06, "stalk"),
    ("constitution", "Crimson Bloodvine Heart", "crimson_bloodvine_heart", "herb", "plants", True,
     {"plant": 0.45, "blood": 0.3, "beast": 0.15, "water": 0.1}, "rot", ["herb", "blood", "toxic", "raw"], ["medicinalIngredient", "binder"], 0.08, "vine"),
    ("spiritual_essence", "Nine-Petal Spirit Lotus", "nine_petal_spirit_lotus", "herb", "plants", True,
     {"plant": 0.4, "spirit": 0.4, "water": 0.2}, "plant", ["herb", "spirit-aligned", "magical"], ["medicinalIngredient", "binder"], 0.05, "petal"),
    ("divine_sense", "Soul Lantern Fungus", "soul_lantern_fungus", "fungus", "plants", True,
     {"fungus": 0.4, "spirit": 0.3, "water": 0.3}, "rot", ["fungus", "spirit-aligned", "toxic"], ["medicinalIngredient", "catalyst"], 0.1, "cap"),
    ("qi_control", "Qi-Stabilizing Jade", "qi_stabilizing_jade", "mineral", "ores", False,
     {"mineral": 0.55, "crystal": 0.2, "spirit": 0.25}, "mineral", ["mineral", "spirit-aligned"], ["binder", "flux"], 0.5, "tablet"),
    ("physical_stamina", "Golden Tonic Root", "golden_tonic_root", "herb", "plants", True,
     {"plant": 0.55, "beast": 0.2, "water": 0.15, "spirit": 0.1}, "plant", ["herb", "edible"], ["medicinalIngredient", "binder"], 0.12, "root"),
    ("qi_stamina", "Yangfire Root", "yangfire_root", "herb", "plants", True,
     {"plant": 0.5, "ash": 0.2, "spirit": 0.3}, "plant", ["herb", "fire-aligned", "volatile"], ["medicinalIngredient", "fuel"], 0.1, "root"),
    ("insight", "Lucid Mind Fungus", "lucid_mind_fungus", "fungus", "plants", True,
     {"fungus": 0.4, "spirit": 0.35, "water": 0.25}, "rot", ["fungus", "spirit-aligned"], ["medicinalIngredient", "catalyst"], 0.1, "cap"),
    ("grouped_body", "Tri-Essence Body Root", "tri_body_root", "herb", "plants", True,
     {"plant": 0.5, "beast": 0.2, "blood": 0.15, "spirit": 0.15}, "rot", ["herb", "blood", "edible"], ["medicinalIngredient", "binder"], 0.12, "root"),
    ("grouped_qi", "Tri-Essence Qi Crystal", "tri_qi_crystal", "crystal", "crystals", False,
     {"mineral": 0.3, "crystal": 0.4, "spirit": 0.3}, "mineral", ["crystal", "spirit-aligned", "magical"], ["catalyst", "runeMedium"], 0.2, "crystal"),
    ("grouped_mind", "Tri-Essence Mind Crystal", "tri_mind_crystal", "crystal", "crystals", False,
     {"crystal": 0.45, "spirit": 0.35, "mineral": 0.2}, "mineral", ["crystal", "spirit-aligned", "magical"], ["catalyst", "runeMedium"], 0.2, "crystal"),
]
TIER_EPITHETS = ["", " Major", " Elder", " King", " Ancestor"]
SIG_BY_LINEAGE = {}  # (lineage, tier) -> material id
sig_mats = []
for lineage, base_name, stem, cat, fam, plant_typed, comp, tox_type, tags, roles, mass, unit in SIGNATURES:
    for t in range(5):
        traits = sig_traits(lineage, t)
        mid = f"sig_{stem}_t{t}"
        SIG_BY_LINEAGE[(lineage, t)] = mid
        contam = 0.12 if "toxic" in tags else 0.04
        sig_mats.append({
            "id": mid, "name": base_name + TIER_EPITHETS[t], "category": cat,
            "description": f"Signature {lineage} ingredient (tier {t}).",
            "composition": comp, "traits": traits,
            "quality": quality(t, contamination=contam, moisture=0.25 if cat in ("herb", "fungus") else 0.0),
            "potency": rnd(4 + 2.5 * t), "spiritualDensity": traits.get("spiritualDensity", rnd(0.6 + 0.5 * t)),
            "mass": mass, "unit": unit, "tags": tags, "roles": roles,
            "tier": t, "rarity": rarity(t) if t < 4 else "precious",
            "knowledgeListId": knowledge_list(fam, t), "signatureLineage": lineage,
        })

# Signature bundles are concentrated preparations: normalize their mass so
# a signature lot is not diluted by heavier base ingredients in a batch.
for _m in sig_mats:
    _m["mass"] = 0.4

# ---- shared plants
PLANT_ADJ = {
    "medicinal": ["Golden", "Jade", "Silver", "Moonlit", "Amber", "Verdant", "Cloud", "River"],
    "poison": ["Serpent", "Widow", "Nightshade", "Venom", "Rotheart", "Grave", "Bane", "Mandrake"],
    "blood": ["Crimson", "Scarlet", "Iron", "War", "Vermilion", "Sanguine", "Blood", "Gore"],
    "spirit": ["Thunder", "Starfall", "Void", "Celestial", "Tribulation", "Aurora", "Phantom", "Heavenly"],
    "stabilizing": ["Stone", "Ironroot", "Calm", "Stillwater", "Mountain", "Tortoise", "Bedrock", "Serene"],
}
PLANT_NOUN = ["Root", "Leaf", "Petal", "Flower", "Vine", "Bloom", "Herb", "Stalk", "Fruit", "Seed"]
PLANT_THEMES = ["medicinal", "poison", "blood", "spirit", "stabilizing"]

def plant_traits(theme, t):
    if theme == "medicinal":
        return {"medicinal": rnd(2.5 + 0.7 * t), "tonic": rnd(1.2 + 0.4 * t), "binding": 0.4,
                "spiritualDensity": rnd(1 + 0.5 * t), "qiConductivity": 0.8}
    if theme == "poison":
        return {"poison": rnd(1.8 + 0.7 * t), "toxicity": rnd(1.2 + 0.5 * t), "medicinal": 0.5,
                "volatility": rnd(0.6 + 0.2 * t), "corruption": rnd(0.3 + 0.15 * t)}
    if theme == "blood":
        return {"medicinal": rnd(1.8 + 0.4 * t), "poison": 0.4, "toxicity": 0.5, "yangResonance": 1.5,
                "binding": 0.5, "toughness": 1.0}
    if theme == "spirit":
        return {"medicinal": 2.0, "spiritResonance": rnd(2.5 + 0.6 * t), "spiritualDensity": rnd(1.8 + 0.7 * t),
                "stabilizing": 1.0, "qiConductivity": 1.2}
    return {"stabilizing": rnd(1.8 + 0.5 * t), "binding": rnd(0.7 + 0.2 * t), "medicinal": 1.5,
            "waterResonance": 1.0, "earthResonance": 0.8}

def plant_comp(theme):
    return {
        "medicinal": {"plant": 0.6, "water": 0.15, "spirit": 0.25},
        "poison": {"plant": 0.55, "water": 0.1, "ash": 0.2, "spirit": 0.15},
        "blood": {"plant": 0.45, "blood": 0.3, "beast": 0.15, "water": 0.1},
        "spirit": {"plant": 0.4, "spirit": 0.45, "water": 0.15},
        "stabilizing": {"plant": 0.5, "earth": 0.2, "water": 0.2, "spirit": 0.1},
    }[theme]

def unique_name_id(used_ids, prefix, name, tier):
    base = f"{prefix}_{slug(name)}_t{tier}"
    mid, n = base, 2
    while mid in used_ids:
        mid = f"{base}_{n}"
        n += 1
    used_ids.add(mid)
    return mid

plant_mats, plant_theme_of = [], {}
for t in range(5):
    deficit = TARGET["plants"] - existing_counts.get(("plants", t), 0)
    used = {m["id"] for m in base_mats} | {m["id"] for m in sig_mats}
    gen_so_far = [m for m in plant_mats if m["tier"] == t]
    for i in range(deficit):
        theme = PLANT_THEMES[i % len(PLANT_THEMES)]
        adj = PLANT_ADJ[theme][(i * 3 + t * 2) % len(PLANT_ADJ[theme])]
        noun = PLANT_NOUN[(i + t) % len(PLANT_NOUN)] if theme != "poison" or i % 2 == 0 else "Thorn"
        name = f"{adj} {noun}"
        # avoid duplicate display names within the tier
        names_tier = {m["name"] for m in gen_so_far}
        k = 2
        base_name = name
        while name in names_tier:
            name = f"{base_name} {['II','III','IV','V'][k-2]}"
            k += 1
        cat = "fungus" if (i % 5 == 4 and theme in ("poison", "medicinal")) else "herb"
        traits = plant_traits(theme, t)
        tags = ["herb" if cat == "herb" else "fungus", "raw"]
        if theme == "poison":
            tags.append("toxic")
        if theme == "spirit":
            tags.append("spirit-aligned")
        if theme == "blood":
            tags.append("blood")
        roles = ["medicinalIngredient", "poisonBase"] if theme == "poison" else ["medicinalIngredient", "binder"]
        mid = unique_name_id(used, "codex_plant", name, t)
        entry = {
            "id": mid, "name": name, "category": cat,
            "description": f"A {theme} plant gathered in tier {t} wilds.",
            "composition": plant_comp(theme), "traits": traits,
            "quality": quality(t, contamination=0.18 if theme == "poison" else 0.04, moisture=0.15),
            "potency": rnd(2.5 + 1.8 * t + (1.0 if theme == "poison" else 0.0)),
            "spiritualDensity": traits.get("spiritualDensity", rnd(0.5 + 0.4 * t)),
            "mass": 0.07, "unit": "sprig", "tags": tags, "roles": roles,
            "tier": t, "rarity": rarity(t), "knowledgeListId": knowledge_list("plants", t),
        }
        plant_mats.append(entry)
        plant_theme_of[mid] = theme

# ---- shared minerals/metals
MIN_ADJ = {
    "ore": ["Riverbed", "Ember", "Frost", "Gloom", "Cinder", "Granite", "Rustred", "Deep"],
    "metal": ["Starfall", "Moonbright", "Cloudforge", "Tideiron", "Sunspun", "Nightsteel", "Dawn", "Void"],
    "crystal": ["Prism", "Aurora", "Soul", "Sky", "Thousand", "Echo", "Hollow", "Lumen"],
    "mineral_toxin": ["Mercury", "Lead-Marrow", "Cinnabar", "Widowite", "Grave", "Bitter", "Fell", "Sallow"],
    "stabilizer": ["Still", "Bedrock", "Tortoise", "Qing", "Mountain", "Anchoring", "Deep", "Serene"],
}
MIN_NOUN = {"ore": ["Iron Ore", "Copper Vein", "Tin Chunk", "Nickel Ore"],
            "metal": ["Essence", "Ingot", "Alloy", "Bar"],
            "crystal": ["Crystal", "Shard", "Geode", "Prism"],
            "mineral_toxin": ["Ore", "Marrow", "Vein", "Shale"],
            "stabilizer": ["Marble", "Stone", "Jade", "Tablet"]}
MIN_THEMES = ["ore", "metal", "crystal", "mineral_toxin", "stabilizer"]
MIN_CAT = {"ore": "ore", "metal": "metal", "crystal": "crystal", "mineral_toxin": "mineral", "stabilizer": "mineral"}

def min_traits(theme, t):
    if theme == "ore":
        return {"metalResonance": rnd(2.5 + 0.6 * t), "hardness": rnd(3 + 0.7 * t), "toughness": rnd(2 + 0.5 * t), "abrasive": 1.0}
    if theme == "metal":
        return {"metalResonance": rnd(3.5 + 0.7 * t), "hardness": rnd(4 + 0.7 * t), "toughness": rnd(3 + 0.6 * t), "heatTolerance": rnd(1.5 + 0.4 * t), "conductive": 1.5, "spiritualDensity": rnd(0.8 + 0.4 * t)}
    if theme == "crystal":
        return {"spiritResonance": rnd(3 + 0.7 * t), "qiConductivity": rnd(2.5 + 0.6 * t), "catalyst": rnd(1.5 + 0.5 * t), "spiritualDensity": rnd(2 + t), "conductive": 2.0}
    if theme == "mineral_toxin":
        return {"metalResonance": 2.0, "hardness": rnd(2.5 + 0.4 * t), "toxicity": rnd(1.8 + 0.6 * t), "poison": rnd(0.8 + 0.3 * t), "abrasive": 1.5}
    return {"stabilizing": rnd(2.5 + 0.6 * t), "earthResonance": rnd(2 + 0.4 * t), "hardness": rnd(2.5 + 0.5 * t), "binding": 0.6}

def min_comp(theme):
    return {"ore": {"mineral": 0.4, "metal": 0.5, "earth": 0.1},
            "metal": {"metal": 0.65, "mineral": 0.2, "spirit": 0.15},
            "crystal": {"mineral": 0.35, "crystal": 0.4, "spirit": 0.25},
            "mineral_toxin": {"mineral": 0.55, "metal": 0.3, "earth": 0.15},
            "stabilizer": {"mineral": 0.6, "earth": 0.25, "spirit": 0.15}}[theme]

min_mats, min_theme_of = [], {}
for t in range(5):
    deficit = TARGET["minerals"] - existing_counts.get(("minerals", t), 0)
    used = {m["id"] for m in base_mats} | {m["id"] for m in sig_mats} | {m["id"] for m in plant_mats}
    gen_so_far = [m for m in min_mats if m["tier"] == t]
    for i in range(deficit):
        theme = MIN_THEMES[i % len(MIN_THEMES)]
        adj = MIN_ADJ[theme][(i * 3 + t) % len(MIN_ADJ[theme])]
        noun = MIN_NOUN[theme][(i + t * 2) % len(MIN_NOUN[theme])]
        name = f"{adj} {noun}"
        names_tier = {m["name"] for m in gen_so_far}
        k = 2
        base_name = name
        while name in names_tier:
            name = f"{base_name} {['II','III','IV','V'][k-2]}"
            k += 1
        cat = MIN_CAT[theme]
        traits = min_traits(theme, t)
        tags = [cat if cat in ("ore", "metal", "crystal") else "mineral", "raw"]
        if theme == "mineral_toxin":
            tags.append("toxic")
        if theme in ("crystal", "metal"):
            tags.append("magical"); tags.append("spirit-aligned")
        roles = {"ore": ["metalSubstrate", "abrasive"], "metal": ["metalSubstrate"],
                 "crystal": ["catalyst", "runeMedium"], "mineral_toxin": ["metalSubstrate", "poisonBase"],
                 "stabilizer": ["binder", "flux"]}[theme]
        mid = unique_name_id(used, "codex_min", name, t)
        entry = {
            "id": mid, "name": name, "category": cat,
            "description": f"A {theme.replace('_', ' ')} of tier {t} deposits.",
            "composition": min_comp(theme), "traits": traits,
            "quality": quality(t, contamination=0.2 if theme == "mineral_toxin" else 0.03, moisture=0.0),
            "potency": rnd(3 + 2 * t), "spiritualDensity": traits.get("spiritualDensity", rnd(0.4 + 0.4 * t)),
            "mass": 0.6 if cat != "crystal" else 0.25, "unit": "chunk" if cat != "crystal" else "shard",
            "tags": tags, "roles": roles, "tier": t, "rarity": rarity(t),
            "knowledgeListId": knowledge_list("crystals" if cat == "crystal" else "ores", t),
        }
        min_mats.append(entry)
        min_theme_of[mid] = theme

# ---- shared primary resources
PRIM_THEMES = ["hide", "meat", "gland", "fungus", "core", "part_hide", "part_meat", "part_gland", "part_fungus",
               "part_core", "part_pearl", "part_shell", "part_feather", "part_antler", "hide2", "gland2", "fungus2"]
PRIM_ADJ = {
    "hide": ["Ironhide", "Stormwolf", "Mistfox", "River", "Stoneback", "Embermane", "Frostpelt", "Dusk"],
    "meat": ["Spirit Boar", "Thunder Hare", "Storm Stag", "Ember Ox", "Moon Carp", "Jade Deer", "Cinder Ram", "Mist Elk"],
    "gland": ["Frost Python", "Ember Toad", "Night Widow", "Crimson Serpent", "Basilisk", "Dusk Scorpion", "Venomback", "Grave Toad"],
    "fungus": ["Rotheart", "Grave Rot", "Soul Lantern", "Pale Witch", "Corpse", "Duskcap", "Gloom", "Wraith"],
    "core": ["Ancient Wyrm", "Star Beast", "Void Horror", "Tide Leviathan", "Ember Drake", "Gloom Matriarch", "Sky Tyrant", "Deep Horror"],
    "part": ["Sky", "River", "Moon", "Cliff", "Jade", "Storm", "Mist", "Ember"],
}

def prim_spec(theme, t, i):
    # returns (category, name, composition, traits, tags, roles, mass, unit)
    adj_pool = PRIM_ADJ["part"]
    adj = adj_pool[(i * 2 + t) % len(adj_pool)]
    if theme in ("hide", "hide2"):
        adj = PRIM_ADJ["hide"][(i * 3 + t) % len(PRIM_ADJ["hide"])]
        return ("hide", f"{adj} Hide", {"hide": 0.6, "beast": 0.3, "spirit": 0.1},
                {"toughness": rnd(2.5 + 0.7 * t), "elasticity": rnd(1.8 + 0.4 * t), "binding": 0.4, "heatTolerance": 1.0},
                ["hide", "beast", "raw"], ["binder"], 0.8, "hide")
    if theme in ("meat", "part_meat"):
        adj = PRIM_ADJ["meat"][(i * 3 + t) % len(PRIM_ADJ["meat"])]
        return ("meat", f"{adj} Meat", {"beast": 0.55, "spirit": 0.3, "water": 0.15},
                {"tonic": rnd(2.5 + 0.7 * t), "toughness": 1.2, "spiritualDensity": rnd(1.2 + 0.5 * t), "binding": 0.3},
                ["beast", "edible"], ["medicinalIngredient", "binder"], 0.5, "meat")
    if theme in ("gland", "part_gland", "gland2"):
        adj = PRIM_ADJ["gland"][(i * 3 + t) % len(PRIM_ADJ["gland"])]
        noun = "Gallbladder" if i % 2 else "Venom Gland"
        return ("gland", f"{adj} {noun}", {"beast": 0.6, "spirit": 0.2, "water": 0.2},
                {"poison": rnd(2 + 0.7 * t), "toxicity": rnd(1.5 + 0.5 * t), "medicinal": 0.3, "corruption": rnd(0.3 + 0.1 * t)},
                ["beast", "venom", "toxic", "raw"], ["poisonBase", "medicinalIngredient"], 0.2, "gland")
    if theme in ("fungus", "part_fungus", "fungus2"):
        adj = PRIM_ADJ["fungus"][(i * 3 + t) % len(PRIM_ADJ["fungus"])]
        noun = "Fungus" if i % 2 else "Cap"
        return ("fungus", f"{adj} {noun}", {"fungus": 0.45, "spirit": 0.25, "water": 0.3},
                {"toxicity": rnd(1.2 + 0.5 * t), "corruption": rnd(0.8 + 0.3 * t), "medicinal": rnd(0.8 + 0.3 * t), "yinResonance": 1.2},
                ["fungus", "toxic", "raw"], ["medicinalIngredient", "poisonBase"], 0.15, "cap")
    if theme in ("core", "part_core"):
        adj = PRIM_ADJ["core"][(i * 3 + t) % len(PRIM_ADJ["core"])]
        return ("core", f"{adj} Core", {"beast": 0.45, "spirit": 0.45, "crystal": 0.1},
                {"spiritResonance": rnd(2.5 + 0.6 * t), "catalyst": rnd(1.5 + 0.4 * t), "spiritualDensity": rnd(2 + 0.8 * t), "toughness": 1.5},
                ["core", "beast", "magical"], ["catalyst", "runeMedium"], 0.3, "core")
    if theme == "part_pearl":
        return ("pearl", f"{adj} Pearl", {"spirit": 0.6, "water": 0.3, "mineral": 0.1},
                {"spiritResonance": rnd(2 + 0.5 * t), "spiritualDensity": rnd(1.5 + 0.6 * t), "waterResonance": 1.5, "stabilizing": 1.0},
                ["spirit-aligned", "magical"], ["catalyst", "binder"], 0.1, "pearl")
    if theme == "part_shell":
        return ("shell", f"{adj} Shell", {"hide": 0.5, "beast": 0.3, "earth": 0.2},
                {"hardness": rnd(2.5 + 0.6 * t), "toughness": rnd(2 + 0.5 * t), "earthResonance": 1.2, "abrasive": 1.0},
                ["beast", "raw"], ["binder", "abrasive"], 0.6, "shell")
    if theme == "part_feather":
        return ("feather", f"{adj} Feather", {"beast": 0.5, "spirit": 0.3, "wood": 0.2},
                {"elasticity": rnd(2 + 0.5 * t), "woodResonance": 1.5, "spiritualDensity": rnd(1 + 0.4 * t), "binding": 0.3},
                ["beast", "raw"], ["binder"], 0.1, "feather")
    if theme == "part_antler":
        return ("antler", f"{adj} Antler", {"beast": 0.5, "spirit": 0.3, "earth": 0.2},
                {"hardness": rnd(2 + 0.5 * t), "earthResonance": 1.5, "toughness": 1.8, "medicinal": 1.0},
                ["beast", "medicinal" if False else "beast"], ["medicinalIngredient", "binder"], 0.5, "antler")
    # part_hide fallback repeats hide
    return prim_spec("hide", t, i + 1)

prim_mats, prim_theme_of = [], {}
for t in range(5):
    deficit = TARGET["primary"] - existing_counts.get(("primary", t), 0)
    used = {m["id"] for m in base_mats} | {m["id"] for m in sig_mats} | {m["id"] for m in plant_mats} | {m["id"] for m in min_mats}
    gen_so_far = [m for m in prim_mats if m["tier"] == t]
    for i in range(deficit):
        theme = PRIM_THEMES[i % len(PRIM_THEMES)]
        cat, name, comp, traits, tags, roles, mass, unit = prim_spec(theme, t, i)
        names_tier = {m["name"] for m in gen_so_far}
        k = 2
        base_name = name
        while name in names_tier:
            name = f"{base_name} {['II','III','IV','V'][k-2]}"
            k += 1
        mid = unique_name_id(used, "codex_prim", name, t)
        entry = {
            "id": mid, "name": name, "category": cat,
            "description": f"A tier {t} beast resource: {theme.replace('_', ' ')}.",
            "composition": comp, "traits": {kk: rnd(vv) for kk, vv in traits.items()},
            "quality": quality(t, contamination=0.15 if cat in ("gland", "fungus") else 0.05, moisture=0.2 if cat == "meat" else 0.05),
            "potency": rnd(2.5 + 1.8 * t), "spiritualDensity": traits.get("spiritualDensity", rnd(0.4 + 0.4 * t)),
            "mass": mass, "unit": unit, "tags": tags, "roles": roles,
            "tier": t, "rarity": rarity(t), "knowledgeListId": knowledge_list("beasts", t),
        }
        prim_mats.append(entry)
        prim_theme_of[mid] = theme

# ---- blood promotions + demonic variants
blood_mats = []
for t in range(5):
    blood_mats.append({
        "id": f"blood_tier_{t}", "name": f"Tier {t} Blood Essence", "category": "blood",
        "description": "Harvested, preserved blood.",
        "composition": {"blood": 0.8, "spirit": 0.1, "water": 0.1},
        "traits": {"medicinal": rnd(1 + 0.4 * t), "tonic": rnd(1 + 0.3 * t), "toxicity": rnd(0.5 + 0.2 * t), "binding": 0.5},
        "quality": quality(t, contamination=0.15, moisture=0.3),
        "potency": rnd(3 + 1.5 * t), "spiritualDensity": rnd(0.5 + 0.4 * t),
        "mass": 0.5, "unit": "vial", "tags": ["blood", "toxic", "raw"], "roles": ["medicinalIngredient", "poisonBase"],
        "tier": t, "rarity": rarity(t), "knowledgeListId": knowledge_list("beasts", t),
    })
    blood_mats.append({
        "id": f"demonic_blood_tier_{t}", "name": f"Tier {t} Demonic Blood Essence", "category": "blood",
        "description": "Blood drawn from a demonic-tainted corpse; it hums with corruption.",
        "composition": {"blood": 0.7, "spirit": 0.15, "water": 0.15},
        "traits": {"medicinal": rnd(0.8 + 0.3 * t), "tonic": rnd(1.2 + 0.3 * t), "toxicity": rnd(1 + 0.3 * t),
                   "corruption": rnd(1.5 + 0.6 * t), "poison": rnd(0.5 + 0.2 * t), "yangResonance": 1.0},
        "quality": quality(t, contamination=0.35, moisture=0.3),
        "potency": rnd(4 + 2 * t), "spiritualDensity": rnd(0.8 + 0.5 * t),
        "mass": 0.5, "unit": "vial", "tags": ["blood", "demonic", "toxic", "corrupt" if False else "raw"],
        "roles": ["medicinalIngredient", "poisonBase", "catalyst"],
        "tier": t, "rarity": rarity(t) if t < 4 else "precious",
        "knowledgeListId": knowledge_list("beasts", t),
    })

all_gen_mats = sig_mats + plant_mats + min_mats + prim_mats + blood_mats
final_mats = base_mats + all_gen_mats
assert len(final_mats) == 345, len(final_mats)
mats_doc["materials"] = final_mats
save(DATA / "materials.json", mats_doc)
MAT = {m["id"]: m for m in final_mats}
print(f"materials: {len(final_mats)} total ({len(all_gen_mats)} generated)")

# ---------------------------------------------------------------- item defs
def toxin_for(mat):
    t = int(mat["tier"])
    cat = mat["category"]
    tags = mat.get("tags", [])
    if mat["id"].startswith("demonic_blood_"):
        return {"rot": rnd(0.2 + 0.05 * t), "demonic": rnd(0.15 + 0.06 * t)}
    if mat["id"].startswith("blood_tier_"):
        return {"rot": rnd(0.2 + 0.05 * t)}
    if cat in ("ore", "metal", "mineral", "crystal", "core", "pearl", "shell"):
        base = 0.28 if "toxic" in tags else 0.06
        return {"mineral": rnd(base + 0.03 * t)}
    if cat == "gland" or "venom" in tags:
        return {"venom": rnd(0.22 + 0.05 * t)}
    if cat == "fungus":
        return {"rot": rnd(0.14 + 0.04 * t)}
    if cat in ("hide", "meat", "feather", "antler", "beast"):
        return {"rot": rnd(0.08 + 0.02 * t)}
    if plant_theme_of.get(mat["id"]) == "poison":
        return {"plant": rnd(0.18 + 0.05 * t)}
    return {"plant": rnd(0.06 + 0.02 * t)}

def item_category_for(mat):
    if mat["category"] in ("herb", "fungus", "meat", "liquid"):
        return "ingredient"
    return "material"

items = []
for mat in all_gen_mats:
    if mat["id"].startswith("blood_tier_"):
        continue  # item defs already exist in data/items/blood_tier_*.json
    t = mat["tier"]
    # Values sit on the ingredient/material power baseline (8 * pricePower)
    # so generated materials classify as common-band and stay reachable by
    # ordinary shop/gathering pools at every tier.
    price_power = [1.0, 2.41, 5.8, 13.97, 33.62][t]
    if mat["id"].startswith("sig_"):
        factor = 1.1
    elif mat["id"].startswith("demonic_blood_"):
        factor = 1.15
    else:
        factor = [0.9, 0.97, 1.04][sum(ord(c) for c in mat["id"]) % 3]
    items.append({
        "id": mat["id"], "name": mat["name"], "category": item_category_for(mat),
        "description": mat["description"], "stackLimit": 50,
        "weight": mat["mass"], "value": max(1, round(8 * price_power * factor)),
        "rarity": mat["rarity"], "tier": t,
        "currency": "gold",
        "toxins": toxin_for(mat), "organic": True,
    })

# crops: 8 plant-typed signature lineages + 4 shared plants per tier
PLANT_LINEAGES = [s[0] for s in SIGNATURES if s[5]]
assert len(PLANT_LINEAGES) == 8, PLANT_LINEAGES
crop_mats = []  # material ids that become crops, per tier
for t in range(5):
    ids = [SIG_BY_LINEAGE[(lin, t)] for lin in PLANT_LINEAGES]
    shared = [m["id"] for m in plant_mats if m["tier"] == t and m["category"] == "herb"][:4]
    assert len(shared) == 4, (t, shared)
    crop_mats.append(ids + shared)

SEED_IDS_BY_TIER = {}
all_crop_ids = []
for t in range(5):
    SEED_IDS_BY_TIER[t] = []
    for mid in crop_mats[t]:
        seed_id = f"{mid}_seeds"
        SEED_IDS_BY_TIER[t].append(seed_id)
        all_crop_ids.append(mid)
        items.append({
            "id": seed_id, "name": MAT[mid]["name"] + " Seeds", "category": "material",
            "description": f"Seeds of {MAT[mid]['name']}.",
            "stackLimit": 99, "weight": 0.02, "value": 5 + 4 * t, "rarity": rarity(t),
            "tier": t, "currency": "gold" if t < 3 else "spirit_stones",
            "toxins": {"plant": rnd(0.05 + 0.02 * t)}, "organic": True,
        })

save(DATA / "items" / "codex_materials.json", {"schemaVersion": 1, "items": items})
print(f"codex items: {len(items)} (incl. {len(all_crop_ids)} seeds)")

# ---------------------------------------------------------------- crops
crops_doc = load(DATA / "farm_crops.json")
base_crops = [c for c in crops_doc["crops"] if c["id"] in ("wheat_grain", "rice_grain", "spirit_rice")]
new_crops = []
for t in range(5):
    for mid in crop_mats[t]:
        rot = [1.1, 0.9, 1.0, 0.5]
        rot = rot[t % 4:] + rot[:t % 4]
        new_crops.append({
            "id": mid, "name": MAT[mid]["name"], "seedItemId": f"{mid}_seeds",
            "baseGrowDays": 20.0 + 8 * t, "minAmbientQi": rnd(0.7 * t),
            "baseYield": 8.0 + 2 * t, "seedReturnChance": 0.25,
            "harvestFertilityCost": 15.0 + 5 * t, "seasonGrowth": rot,
        })
assert len(new_crops) == 60
crops_doc["crops"] = base_crops + new_crops
save(DATA / "farm_crops.json", crops_doc)
print(f"crops: {len(crops_doc['crops'])} (60 generated)")

# ---------------------------------------------------------------- knowledge lists
kl_doc = load(DATA / "knowledge_lists.json")
EXTEND = {
    "plants": ["fungus", "blood"],
    "ores": ["metal", "mineral"],
    "beasts": ["meat", "gland", "pearl", "shell", "feather", "antler", "blood", "core"],
}
for lst in kl_doc["lists"]:
    fam = lst["id"].rsplit("_", 1)[-1]
    for cat in EXTEND.get(fam, []):
        if cat not in lst["categories"]:
            lst["categories"].append(cat)
save(DATA / "knowledge_lists.json", kl_doc)

# ---------------------------------------------------------------- gathering pools
pools_doc = load(DATA / "gathering_pools.json")
base_pools = [p for p in pools_doc["pools"] if not p["id"].startswith("codex_")]
for p in base_pools:
    if p["id"] == "spirit_spring_gather" and "spirit_pearl" not in p.get("featuredIds", []):
        p["featuredIds"] = list(p.get("featuredIds", [])) + ["spirit_pearl"]
blood_ids = [f"blood_tier_{t}" for t in range(5)] + [f"demonic_blood_tier_{t}" for t in range(5)]
def pool(pid, tags, cats, tier, attr, tool, featured, danger=0.05):
    return {"id": pid, "tags": tags, "categories": cats, "tierMin": tier, "tierMax": tier,
            "bandWeights": {"common": 0.7, "rare": 0.25, "legendary": 0.05},
            "maxNormalizedValue": 0, "minItems": 1, "maxItems": 2,
            "minAbundance": 0.5, "maxAbundance": 1.1, "attribute": attr, "toolCategory": tool,
            "danger": danger, "toolTierMin": 0, "depletionSensitivity": 0.6, "regrowDays": 2,
            "featuredIds": featured, "excludedIds": blood_ids}
new_pools = []
for t in range(5):
    sig_plants = [SIG_BY_LINEAGE[(lin, t)] for lin in PLANT_LINEAGES]
    new_pools.append(pool(f"codex_plants_t{t}", ["family:verdant", "layer:surface"], ["ingredient"], t,
                          "insight", "harvesting", sig_plants))
    sig_minerals = [SIG_BY_LINEAGE[(lin, t)] for lin in ("strength", "qi_control", "grouped_qi", "grouped_mind")]
    new_pools.append(pool(f"codex_minerals_t{t}", ["layer:cave"], ["material"], t,
                          "constitution", "mining", sig_minerals, danger=0.15))
    prim_ids = [m["id"] for m in prim_mats
                if m["tier"] == t and item_category_for(m) == "ingredient"][:6]
    new_pools.append(pool(f"codex_primary_t{t}", ["family:verdant", "layer:surface"], ["ingredient"], t,
                          "insight", "harvesting", prim_ids))
pools_doc["pools"] = base_pools + new_pools
save(DATA / "gathering_pools.json", pools_doc)
print(f"gathering pools: {len(pools_doc['pools'])} ({len(new_pools)} codex)")

# ---------------------------------------------------------------- towns / enemies / sites
towns_doc = load(DATA / "towns.json")
BASIC_LISTS = ["basic_plants", "basic_ores", "basic_beasts", "basic_crystals"]
for town in towns_doc["towns"]:
    for npc in town.get("npcs", []):
        if npc["id"] in ("cloudstep_librarian", "stonebridge_librarian"):
            npc["teachingKnowledgeLists"] = list(BASIC_LISTS)
    all_seed_ids = [sid for ids in SEED_IDS_BY_TIER.values() for sid in ids]
    for b in town.get("buildings", []):
        stock = b.setdefault("stockItemIds", [])
        # strip previous placements so reruns can move seeds between shops
        stock[:] = [sid for sid in stock if sid not in all_seed_ids]
        def add_stock(ids):
            for sid in ids:
                if sid not in stock:
                    stock.append(sid)
        # Town tier caps: public_mortal general stores cap at tier 0 here,
        # so tier 1-2 seeds live at the exchanges (no tier cap, both
        # currencies) and tier 3-4 seeds at the Azure alchemist.
        if b["id"] == "green_river_general":
            add_stock(SEED_IDS_BY_TIER[0])
        elif b["id"] in ("cloudstep_exchange", "stonebridge_exchange"):
            add_stock(SEED_IDS_BY_TIER[1] + SEED_IDS_BY_TIER[2])
        elif b["id"] == "azure_alchemy":
            add_stock(SEED_IDS_BY_TIER[3] + SEED_IDS_BY_TIER[4])
    if town["id"] == "azure_cloud_city":
        if not any(n["id"] == "demonic_cultivator" for n in town["npcs"]):
            town["npcs"].append({
                "id": "demonic_cultivator", "name": "Pale Stranger", "occupation": "Wandering Cultivator",
                "buildingId": "azure_alchemy", "homeId": "azure_cultivator_home",
                "workStartHour": 10, "workEndHour": 20, "realmTier": 2, "demonicBlood": True,
                "dialogue": "The cauldron knows what the body forgets.",
            })
save(DATA / "towns.json", towns_doc)

enemies_doc = load(DATA / "enemies.json")
if not any(e["id"] == "demonic_cultivator" for e in enemies_doc["enemies"]):
    enemies_doc["enemies"].append({
        "id": "demonic_cultivator", "name": "Demonic Cultivator", "kind": "rogue_cultivator",
        "tierMin": 1, "tierMax": 4, "attributeScale": 1.2, "demonicBlood": True,
        "techniqueIds": ["iron_strike", "flame_palm", "shadow_cut"], "lootTableId": "rogue_cultivator",
    })
save(DATA / "enemies.json", enemies_doc)

sites_doc = load(DATA / "hidden_sites.json")
if not any(s["id"] == "demonic_shrine" for s in sites_doc["hiddenSites"]):
    sites_doc["hiddenSites"].append({
        "id": "demonic_shrine", "name": "Demonic Shrine", "kind": "ruin",
        "parentKinds": ["peak", "spirit_spring"], "minTier": 1, "maxTier": 4,
        "depthMin": 2, "depthMax": 3, "guardianProfileId": "demonic_cultivator",
        "lootTableId": "rogue_cultivator", "chestTableId": "cave_chest_low",
        "ancientChance": 0.1, "respawnDays": 21,
    })
save(DATA / "hidden_sites.json", sites_doc)

# ---------------------------------------------------------------- balances
mb = load(DATA / "minigame_balance.json")
for tag in ["blood", "demonic", "fungus", "mineral", "venom"]:
    if tag not in mb["knownTags"]:
        mb["knownTags"].append(tag)
mb["appraisal"].setdefault("materialBaseFee", 10.0)
mb["appraisal"].setdefault("materialFeePerTier", 5.0)
mb["appraisal"].setdefault("materialValueFraction", 0.1)
starters = mb["freeCraft"].setdefault("starterSchematicIds", [])
for sid in ["schematic_pill_focused_strength_t0", "schematic_pill_grouped_body_t0",
            "schematic_pill_qi_recovery_t0", "schematic_antidote_plant_t0"]:
    if sid not in starters:
        starters.append(sid)
save(DATA / "minigame_balance.json", mb)

bal = load(DATA / "balance.json")
bal.setdefault("blood", {})["demonicHarvestToxinThreshold"] = 1.0
save(DATA / "balance.json", bal)

# ---------------------------------------------------------------- recipes + schematics
def mats_of_tier(t):
    return [m for m in final_mats if int(m["tier"]) == t]

def pick(pool_mats, key, fallback_ids=(), score_trait=None):
    """Deterministic themed pick: argmax of the bucket's signature trait
    (tie-break by id), so sibling recipes spike on different traits."""
    cands = sorted(pool_mats, key=lambda m: m["id"])
    if not cands:
        for fid in fallback_ids:
            if fid in MAT:
                return fid
        cands = sorted(mats_of_tier(0), key=lambda m: m["id"])
    if score_trait:
        return max(cands, key=lambda m: (m["traits"].get(score_trait, 0.0), m["potency"], m["id"]))["id"]
    idx = sum(ord(c) for c in key) % len(cands)
    return cands[idx]["id"]

BUCKET_SCORE = {"medicinal": "medicinal", "stabilizing": "stabilizing", "spirit": "spiritualDensity",
                "spirit_plant": "spiritResonance", "spirit_crystal": "spiritualDensity",
                "crystal": "catalyst", "core": "spiritualDensity", "gland": "poison",
                "fungus": "corruption", "poison_plant": "poison", "blood_plant": "medicinal",
                "blood_tonic": "tonic", "tonic": "tonic", "mineral_tox": "toxicity",
                "tough": "toughness", "plant": "medicinal", "any": "potency"}

def themed(t, pill_id, kind):
    ms = mats_of_tier(t)
    plants = [m for m in ms if m["category"] in ("herb", "fungus", "liquid")]
    medicinal = [m for m in plants if m["traits"].get("medicinal", 0) >= 1.5]
    stabilizing = [m for m in ms if m["traits"].get("stabilizing", 0) >= 1.5]
    spirit = [m for m in ms if m["traits"].get("spiritualDensity", 0) >= 1.5]
    crystals = [m for m in ms if m["category"] == "crystal"]
    cores = [m for m in ms if m["category"] == "core"]
    glands = [m for m in ms if m["category"] == "gland"]
    fungi = [m for m in ms if m["category"] == "fungus"]
    poison_plants = [m for m in plants if m["traits"].get("poison", 0) >= 1.0]
    blood_plants = [m for m in plants if m["composition"].get("blood", 0) >= 0.15]
    tonic = [m for m in ms if m["traits"].get("tonic", 0) >= 2.0]
    minerals_tox = [m for m in ms if m["category"] == "mineral"]
    tough = [m for m in ms if m["traits"].get("toughness", 0) >= 2.0]
    key = pill_id + kind
    spirit_plants = [m for m in plants if m["traits"].get("spiritResonance", 0) >= 2.0]
    blood_tonic = [m for m in ms if m["composition"].get("blood", 0) >= 0.1 and m["traits"].get("tonic", 0) >= 1.0]
    return {
        "medicinal": medicinal or plants, "stabilizing": stabilizing or plants,
        "spirit": spirit or crystals or plants, "crystal": crystals or spirit,
        "spirit_plant": spirit_plants or plants, "spirit_crystal": crystals or spirit,
        "core": cores or crystals, "gland": glands, "fungus": fungi or plants,
        "poison_plant": poison_plants or glands, "blood_plant": blood_plants or plants,
        "blood_tonic": blood_tonic or tonic or plants,
        "tonic": tonic or plants, "mineral_tox": minerals_tox or crystals,
        "tough": tough or ms, "plant": plants, "any": ms,
    }

def recipe_ingredients(pill_id, t, family):
    """Ordered ingredient ids; count scales with tier (2,3,3,4,4)."""
    th = themed(t, pill_id, "recipe")
    def p(kind):
        pool = th[kind]
        return pick(pool, pill_id + kind, score_trait=BUCKET_SCORE.get(kind))
    ings = []  # list of [material_id, quantity]
    def add(x, qty=1):
        if x and all(i[0] != x for i in ings):
            ings.append([x, qty])
    def add1(x):
        add(x, 1)
    if family[0] == "focused":
        add(SIG_BY_LINEAGE[(family[1], t)], 3)
        add(p("tonic") if family[1] in ("physical_stamina", "constitution") else p("medicinal"))
        if t >= 1:
            add(p("crystal"))
        if t >= 2 and len(ings) < 4:
            add(p("core") if t >= 3 else p("stabilizing"))
        if t >= 3 and p("crystal") not in ings:
            add(p("crystal"))
    elif family[0] == "grouped":
        add(SIG_BY_LINEAGE[(f"grouped_{family[1]}", t)], 3)
        add(p("medicinal"))
        if t >= 1:
            add(p("spirit"))
        if t >= 2:
            add(p("core") if t >= 3 else p("crystal"))
    elif family[0] == "antidote":
        tox = family[1]
        if tox == "plant":
            add(p("stabilizing")); add(p("medicinal"))
            if t >= 2: add(p("poison_plant"))
        elif tox == "venom":
            add(p("gland"), 2); add(p("stabilizing"))
            if t >= 2: add(p("medicinal"))
        elif tox == "rot":
            add(p("fungus"), 2); add(p("stabilizing"))
            if t >= 2: add(p("medicinal"))
        elif tox == "mineral":
            add(p("mineral_tox"), 2); add(p("stabilizing"))
            if t >= 2: add(p("tough"))
        elif tox == "demonic":
            add(f"demonic_blood_tier_{t}", 3); add(p("stabilizing"))
            if t >= 2: add(p("crystal"))
        else:  # multi
            add(p("stabilizing")); add(p("poison_plant"))
            if t >= 1: add(p("spirit_plant"))
            if t >= 2: add(p("medicinal"))
    else:  # support by slug
        slug_name = family[1]
        if slug_name == "qi_recovery":
            add(p("spirit_plant")); add(p("crystal"))
            if t >= 2: add(p("stabilizing"))
        elif slug_name == "qi_buff":
            add(p("tonic")); add(p("spirit_plant"))
            if t >= 2: add(p("crystal"))
            if t >= 3: add(p("medicinal"))
        elif slug_name == "max_qi":
            add(p("spirit_crystal")); add(p("core") if t >= 2 else p("crystal"))
            if t >= 2: add(p("spirit_plant"))
            if t >= 3: add(p("stabilizing"))
        elif slug_name == "body_tempering":
            add(p("tonic")); add(p("tough"))
            if t >= 2: add(p("stabilizing"))
        elif slug_name == "blood_recovery":
            add(f"blood_tier_{t}", 3); add(p("blood_plant"))
            if t >= 2: add(p("stabilizing"))
        elif slug_name == "blood_tempering":
            add(f"blood_tier_{t}", 3); add(p("tough"))
            if t >= 1: add(p("blood_tonic"))
            if t >= 2: add(p("blood_plant"))
        elif slug_name == "meridian":
            add(p("spirit_plant")); add(p("stabilizing"))
            if t >= 1: add(p("spirit_crystal"))
            if t >= 3: add(p("tonic"))
    # enforce tier ingredient-count floor by padding with stabilizing/medicinal
    floor = [2, 3, 3, 4, 4][t]
    pad_kinds = ["stabilizing", "medicinal", "tonic", "spirit", "tough", "plant", "any"]
    pad_i = 0
    guard = 0
    while len(ings) < floor and guard < 50:
        guard += 1
        before = len(ings)
        kind = pad_kinds[pad_i % len(pad_kinds)]
        add(pick(th[kind], pill_id + kind + str(pad_i)))
        pad_i += 1
        if len(ings) == before:
            # deterministic pick collided twice; take the next unused candidate
            for cand in sorted(mats_of_tier(t), key=lambda m: m["id"]):
                if all(cand["id"] != i[0] for i in ings):
                    add(cand["id"])
                    break
    return ings[:4]

PROC = {p["id"]: p for p in load(DATA / "processes.json")["processes"]}
INTERACTIONS = sorted(load(DATA / "trait_interactions.json")["interactions"], key=lambda x: x["id"])
TRAIT_MAX = {t["id"]: t.get("maximum", 10) for t in load(DATA / "material_traits.json")["traits"]}
AUDIT_OPS = [("grind", 3.0), ("boil", 2.0), ("infuse_qi", 500.0)]

def _normalize_comp(comp):
    total = sum(v for v in comp.values() if v > 0)
    if total <= 0:
        return comp
    return {k: (v / total if v > 0 else 0.0) for k, v in comp.items()}

def blend_preview(ing_ids):
    """Replicate CraftingEngine buildBatch + grind/boil/infuse_qi at default
    amounts (effect 1.0) + trait interactions, as the engine applies them."""
    total = 0.0
    comp, traits = {}, {}
    potency = 0.0
    purity = cohesion = contamination = 0.0
    for mid, qty in ing_ids:
        m = MAT[mid]
        q = m["quality"]
        cond = q["purity"] * (1 - q["contamination"]) * (1 - q["damage"])
        contrib = m["mass"] * qty
        total += contrib
        potency += m["potency"] * qty * cond
        purity += q["purity"] * contrib
        cohesion += q["spiritualCoherence"] * contrib
        contamination += q["contamination"] * contrib
        for k, v in m["composition"].items():
            comp[k] = comp.get(k, 0.0) + v * contrib
        for k, v in m["traits"].items():
            traits[k] = traits.get(k, 0.0) + v * contrib * cond
    comp = _normalize_comp(comp)
    for k in traits:
        traits[k] = min(traits[k] / total, TRAIT_MAX.get(k, 10))
    purity /= total; cohesion /= total; contamination /= total
    for op_id, amount in AUDIT_OPS:
        proc = PROC[op_id]
        ratio = amount / max(0.001, proc.get("defaultAmount", 5.0))
        intensity = min(2.0, max(0.25, 0.5 + 0.5 * ratio))
        effect = intensity  # control clamps to 1.0 at scores 0.9 / skill 6
        for k, delta in proc.get("compositionChanges", {}).items():
            comp[k] = max(0.0, comp.get(k, 0.0) + delta * effect)
        comp = _normalize_comp(comp)
        for k, delta in proc.get("traitChanges", {}).items():
            traits[k] = min(TRAIT_MAX.get(k, 10), max(0.0, traits.get(k, 0.0) + delta * effect))
        if proc.get("heat") and proc.get("volatileLossScale", 0) > 0:
            binding = traits.get("binding", 0.0)
            protected = min(1.0, binding / (binding + 2.0)) if binding + 2.0 > 0 else 0.0
            volatility = traits.get("volatility", 0.0)
            loss = volatility * proc["volatileLossScale"] * 0.5 * (1 - protected) * min(2.0, max(0.25, ratio))
            traits["volatility"] = max(0.0, volatility - loss)
        if proc.get("consumesCatalyst"):
            catalyst = traits.get("catalyst", 0.0)
            if catalyst > 0:
                traits["catalyst"] = max(0.0, catalyst - catalyst * 0.5 * 1.0)
        losses = proc.get("losses", {})
        loss_scale = 0.75 * min(1.5, max(0.5, 0.5 + 0.5 * ratio))
        potency *= max(0.0, 1.0 - losses.get("potencyFraction", 0.0) * loss_scale)
    stability_bonus = 0.0
    instability = 0.0
    for ia in INTERACTIONS:
        first = traits.get(ia["firstTrait"], 0.0)
        second = traits.get(ia["secondTrait"], 0.0)
        if first < ia.get("firstThreshold", 0.1) or second < ia.get("secondThreshold", 0.1):
            continue
        effect = min(first, second) * ia.get("scale", 1.0)
        if ia["channel"] == "instability":
            binding = traits.get("binding", 0.0)
            effect *= 1.0 - min(1.0, binding / (binding + effect + 0.001))
            instability += effect
        if ia["channel"] == "purification":
            contamination = max(0.0, contamination - effect * 0.01)
            traits["toxicity"] = max(0.0, traits.get("toxicity", 0.0) - effect * 0.05)
            potency = max(0.0, potency - effect * 0.01)
        if ia["channel"] == "stability":
            stability_bonus += effect
        if ia.get("consumesSecond"):
            consumed_trait = ia.get("consumesTrait", ia["secondTrait"])
            traits[consumed_trait] = max(0.0, traits.get(consumed_trait, 0.0) - effect)
    for k in traits:
        traits[k] = min(traits[k], TRAIT_MAX.get(k, 10))
    stability = max(0.0, min(10.0, traits.get("binding", 0) * 0.4 + traits.get("stabilizing", 0) * 0.4 +
                             purity * 2.0 + cohesion - traits.get("volatility", 0) * 0.3 -
                             instability * 0.5 + stability_bonus))
    return comp, traits, potency, stability

def window_trait(v):
    lo = max(0.0, v - max(0.15, v * 0.05))
    hi = v + max(0.18, v * 0.06)
    return [rnd(lo), rnd(hi)]

def window_comp(v):
    return [rnd(max(0.0, v - 0.05)), rnd(min(1.0, v + 0.05))]

COMP_KEYS = sorted({k for m in final_mats for k in m["composition"]})
TRAIT_KEYS = sorted({k for m in final_mats for k in m["traits"]})

PILLS = []  # (pill_id, tier, family tuple)
for t in range(5):
    for a in ATTRS:
        PILLS.append((f"pill_focused_{a}_t{t}", t, ("focused", a)))
    for g in GROUPED:
        PILLS.append((f"pill_grouped_{g}_t{t}", t, ("grouped", g)))
    for s in ["qi_recovery", "qi_buff", "max_qi", "body_tempering", "blood_recovery", "blood_tempering", "meridian"]:
        PILLS.append((f"pill_{s}_t{t}", t, ("support", s)))
    for tox in TOXINS:
        PILLS.append((f"antidote_{tox}_t{t}", t, ("antidote", tox)))
    PILLS.append((f"antidote_multi_t{t}", t, ("antidote", "multi")))
assert len(PILLS) == 125
PILL_IDS = {p[0] for p in PILLS}

recipes_doc = load(DATA / "recipes.json")
base_recipes = [r for r in recipes_doc["recipes"]
                if r["outputItemId"] not in PILL_IDS and not r["id"].startswith("blood_")]
new_recipes = []
recipe_ings = {}
for pill_id, t, family in PILLS:
    ings = recipe_ingredients(pill_id, t, family)
    recipe_ings[pill_id] = ings
    if pill_id.startswith("pill_blood_recovery_"):
        rid = f"blood_blood_recovery_recipe_t{t}"
    elif pill_id.startswith("pill_blood_tempering_"):
        rid = f"blood_blood_tempering_recipe_t{t}"
    else:
        rid = f"{pill_id}_recipe"
    new_recipes.append({
        "id": rid, "name": pill_id, "category": "alchemy", "outputItemId": pill_id,
        "outputQuantity": 1, "difficulty": rnd(1.0 + 0.4 * t),
        "ingredients": [{"itemId": mid, "quantity": qty} for mid, qty in ings],
    })
# keep ids unique (legacy blood ids already unique; others keyed by pill)
seen = set()
for r in new_recipes:
    assert r["id"] not in seen, r["id"]
    seen.add(r["id"])
recipes_doc["recipes"] = base_recipes + new_recipes
save(DATA / "recipes.json", recipes_doc)
print(f"recipes: {len(recipes_doc['recipes'])} ({len(new_recipes)} pill recipes)")

schematics_doc = load(DATA / "schematics.json")
base_schems = [s for s in schematics_doc["schematics"]
               if s.get("outputTemplate") not in PILL_IDS and not s["id"].startswith("blood_recovery_pill_")]
new_schems = []
for pill_id, t, family in PILLS:
    ings = recipe_ings[pill_id]
    comp, traits, potency, stability = blend_preview(ings)
    # Dense windows: every composition key and trait is scored, with
    # near-zero bands for absent components, so sparse-blend schematics
    # cannot fit unrelated batches in free craft.
    tc = {}
    for k in COMP_KEYS:
        v = comp.get(k, 0.0)
        tc[k] = window_comp(v) if v >= 0.08 else [0.0, rnd(max(0.05, v + 0.05))]
    tt = {}
    for k in TRAIT_KEYS:
        v = traits.get(k, 0.0)
        if v >= 0.35:
            tt[k] = window_trait(v)
        elif v >= 0.12:
            tt[k] = [0.0, rnd(v + 0.45)]
        else:
            tt[k] = [0.0, 0.6]
    sid = f"schematic_{pill_id}"
    fam_mod = {"focused": 4, "grouped": 6, "support": 0, "antidote": 2}[family[0]]
    s = {
        "id": sid, "name": pill_id.replace("_", " ").title(), "family": "pill",
        "outputTemplate": pill_id, "tier": t,
        "difficulty": 15 + 12 * t + fam_mod, "requiredSkill": "alchemy",
        "requiredLevel": 1 + 2 * t, "detailLevel": 2,
        "revealsIngredients": True, "revealsOperationOrder": True, "revealsAmounts": True,
        "targetComposition": tc, "targetTraits": tt,
        "targetProperties": {"potency": [rnd(max(0.1, potency * 0.5)), rnd(potency * 1.6 + 1.0)],
                             "stability": [rnd(max(0.0, stability - 1.8)), rnd(min(10.0, stability + 2.2))]},
        "targetOperationAmounts": {"grind": [2, 4], "boil": [1, 3], "infuse_qi": [300, 700]},
        "attributeRequirements": {"dexterity": rnd(max(2.0, EXPECTED_ATTR[t] * 0.5)),
                                  "insight": rnd(max(2.0, EXPECTED_ATTR[t] * 0.5)),
                                  "qi_control": rnd(max(1.5, EXPECTED_ATTR[t] * 0.35))},
        "weights": {"composition": 0.3, "traits": 0.45, "properties": 0.25},
        "currency": "spirit_stones",
    }
    if family[0] == "focused":
        s["requiredSignatureLineages"] = [family[1]]
    elif family[0] == "grouped":
        s["requiredSignatureLineages"] = [f"grouped_{family[1]}"]
    new_schems.append(s)
# Pill schematics precede the legacy prototypes: their dense windows fit
# recipe batches exactly, and free-craft ties resolve to the intended pill
# rather than a sparse legacy window that also contains the batch.
schematics_doc["schematics"] = new_schems + base_schems
save(DATA / "schematics.json", schematics_doc)
print(f"schematics: {len(schematics_doc['schematics'])} ({len(new_schems)} pill schematics)")

# ---- free-craft discrimination preview (python replica of fitScore w/o properties)
def fit_dist(actual, rng):
    lo, hi = rng
    if lo <= actual <= hi:
        return 0.0
    if actual < lo:
        return (lo - actual) / max(0.001, lo)
    return (actual - hi) / max(0.001, hi * 0.25)

def free_fit(comp, traits, schem):
    cd = sum(fit_dist(comp.get(k, 0.0), v) for k, v in schem["targetComposition"].items())
    td = sum(fit_dist(traits.get(k, 0.0), v) for k, v in schem["targetTraits"].items())
    ca = cd / max(1, len(schem["targetComposition"]))
    ta = td / max(1, len(schem["targetTraits"]))
    base = 1.0 - (ca * 0.3 + ta * 0.45) / 0.75
    return max(0.0, min(1.0, base))

mismatch = []
for pill_id, t, family in PILLS:
    comp, traits, potency, stability = blend_preview(recipe_ings[pill_id])
    best, best_id = -1.0, None
    for s in new_schems + base_schems:
        if s["tier"] != t and family[0] not in ("focused", "grouped"):
            pass  # free craft considers all tiers; tier mismatch handled by trait scale generally
        req = s.get("requiredSignatureLineages", [])
        if req and not any(MAT[i[0]].get("signatureLineage") in req for i in recipe_ings[pill_id]):
            continue
        f = free_fit(comp, traits, s)
        if f > best:
            best, best_id = f, s["outputTemplate"]
    if best_id != pill_id:
        mismatch.append((pill_id, best_id, round(best, 3)))
print(f"free-craft preview mismatches: {len(mismatch)}/125")
for m in mismatch[:20]:
    print("  MISMATCH", m)
print("done")
