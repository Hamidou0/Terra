#!/usr/bin/env python3
"""Deterministic generator for blood/toxin/aging/alchemy content (v56).

Pins typed toxin profiles onto organic items and emits:
  data/items/alchemy_tier_0..4.json, data/items/blood_tier_0..4.json,
  data/techniques_blood_tier_0..4.json, data/methods_blood_tier_0..4.json,
and appends the blood combat style, blood weapon profile, bleed metadata,
and the blood_harvesting utility skill. Re-running is idempotent for the
generated files (they are rewritten wholesale); toxin pinning only fills
missing profiles on authored organic items.
"""
import json, glob, copy, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from method_profiles import blood_method_fields

ROOT = pathlib.Path(__file__).resolve().parent.parent
DATA = ROOT / "data"
ATTRS = ["strength", "dexterity", "constitution", "spiritual_essence",
         "divine_sense", "qi_control", "physical_stamina", "qi_stamina", "insight"]
GROUPED = {
    "body": ["strength", "dexterity", "constitution", "physical_stamina"],
    "qi": ["spiritual_essence", "qi_control", "qi_stamina"],
    "mind": ["insight", "divine_sense"],
}
TOXINS = ["plant", "venom", "rot", "mineral", "demonic"]
TIER_NAMES = ["Mortal", "Qi Condensation", "Foundation", "Golden Core", "Nascent Soul"]
GROUPED_GAIN = [0.5, 1.5, 4.5, 13.5, 40.5]
ATTR_CAP = [2.0, 6.0, 18.0, 54.0, 162.0]
MAXQI_CAP = [5.0, 20.0, 80.0, 320.0, 1280.0]
BODY_CAP = [10.0, 40.0, 160.0, 640.0, 2560.0]
MERIDIAN_CAP = [0.5, 2.0, 8.0, 32.0, 128.0]
WEAPON_DMG = [9.0, 19.0, 32.0, 68.0, 82.0]

def load(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))

def save(path, obj):
    path.write_text(json.dumps(obj, indent=2) + "\n", encoding="utf-8")

def item_base(iid, name, category, tier, value, description, **kw):
    d = {"id": iid, "name": name, "category": category, "tier": tier,
         "description": description, "stackLimit": 20, "weight": 0.05,
         "value": value, "rarity": "common"}
    d.update(kw)
    return d

# ---------- organic toxin pinning ----------
materials = {}
mp = DATA / "materials.json"
if mp.exists():
    for m in load(mp).get("materials", []):
        materials[m["id"]] = m

def toxin_for_item(it):
    iid = it.get("id", "")
    tier = int(it.get("tier", 0) or 0)
    cat = it.get("category", "")
    mat = materials.get(iid)
    if mat:
        comp = mat.get("composition", {})
        traits = mat.get("traits", {})
        tox = float(traits.get("toxicity", 0) or 0) + float(traits.get("poison", 0) or 0)
        if "mineral" in comp or "metal" in comp or mat.get("category") == "mineral":
            typ = "mineral"
        elif traits.get("poison", 0) or "beast" in comp:
            typ = "venom" if traits.get("poison", 0) else "rot"
        elif "fungus" in comp or "blood" in comp:
            typ = "rot"
        elif "plant" in comp or mat.get("category") == "herb":
            typ = "plant"
        else:
            typ = "plant"
        amount = round(0.05 + tox * 0.04 + tier * 0.02, 3)
        return {typ: amount}
    name = (it.get("name", "") + " " + iid).lower()
    if cat == "pill":
        return {"plant": round(0.1 + tier * 0.05, 3)}
    if any(k in name for k in ("mushroom", "fungus", "rot", "spoiled")):
        return {"rot": round(0.12 + tier * 0.03, 3)}
    if any(k in name for k in ("venom", "poison", "snake", "toad", "scorpion")):
        return {"venom": round(0.15 + tier * 0.03, 3)}
    if any(k in name for k in ("herb", "flower", "petal", "root", "leaf", "ginseng", "lotus")):
        return {"plant": round(0.06 + tier * 0.02, 3)}
    if any(k in name for k in ("meat", "fish", "beast")):
        return {"rot": round(0.08 + tier * 0.02, 3)}
    if any(k in name for k in ("ore", "mineral", "crystal")):
        return {"mineral": round(0.08 + tier * 0.02, 3)}
    if cat == "food":
        return {"rot": round(0.08 + tier * 0.02, 3)}
    if cat in ("material", "ingredient"):
        return {"plant": round(0.06 + tier * 0.02, 3)}
    return None

ORGANIC_CATS = {"food", "material", "ingredient", "pill"}
pinned = 0
for path in sorted(glob.glob(str(DATA / "items" / "*.json"))):
    doc = load(pathlib.Path(path))
    changed = False
    for it in doc.get("items", []):
        if it.get("category") in ORGANIC_CATS and "toxins" not in it:
            prof = toxin_for_item(it)
            if prof:
                it["toxins"] = prof
                it["organic"] = True
                changed = True
                pinned += 1
    if changed:
        save(pathlib.Path(path), doc)
print(f"pinned toxins on {pinned} authored organic items")

# ---------- alchemy + blood items per tier ----------
type_cycle = {"strength": "rot", "dexterity": "venom", "constitution": "mineral",
              "spiritual_essence": "plant", "divine_sense": "demonic",
              "qi_control": "plant", "physical_stamina": "rot",
              "qi_stamina": "mineral", "insight": "plant"}

for tier in range(5):
    items = []
    g = GROUPED_GAIN[tier]
    tname = TIER_NAMES[tier]
    for attr in ATTRS:
        items.append(item_base(
            f"pill_focused_{attr}_t{tier}", f"{tname} {attr.replace('_',' ').title()} Pill",
            "pill", tier, 40 * (tier + 1),
            f"Focused {attr} pill (tier {tier}).",
            toxins={type_cycle[attr]: round(0.1 + 0.05 * tier, 3)},
            organic=True,
            pillEffects={"attributeGain": {attr: round(1.4 * g, 3)}} if False else {},
            attributeGain={attr: round(1.4 * g, 3)}))
        items[-1].pop("pillEffects", None)
    for group, attrs in GROUPED.items():
        items.append(item_base(
            f"pill_grouped_{group}_t{tier}", f"{tname} {group.title()} Group Pill",
            "pill", tier, 90 * (tier + 1),
            f"Grouped {'/'.join(attrs)} pill (tier {tier}).",
            toxins={"plant": round(0.15 + 0.05 * tier, 3)}, organic=True,
            attributeGain={a: g for a in attrs}))
    items.append(item_base(f"pill_qi_recovery_t{tier}", f"{tname} Qi Recovery Pill",
        "pill", tier, 60 * (tier + 1), "Restores current Qi.",
        toxins={"plant": round(0.1 + 0.04 * tier, 3)}, organic=True,
        pillEffects={"qiRestorePercent": 15 + 10 * tier}))
    items.append(item_base(f"pill_qi_buff_t{tier}", f"{tname} Qi Gathering Pill",
        "pill", tier, 70 * (tier + 1), "Quickens cultivation for a time.",
        toxins={"plant": round(0.1 + 0.04 * tier, 3)}, organic=True,
        pillEffects={"cultivationBuffMultiplier": 1.5, "cultivationBuffHours": 4 + 2 * tier}))
    items.append(item_base(f"pill_max_qi_t{tier}", f"{tname} Max Qi Pill",
        "pill", tier, 120 * (tier + 1), "Permanently raises base maximum Qi (capped).",
        toxins={"mineral": round(0.12 + 0.04 * tier, 3)}, organic=True,
        pillEffects={"baseMaximumQiGain": round(MAXQI_CAP[tier] * 0.25, 3)}))
    items.append(item_base(f"pill_body_tempering_t{tier}", f"{tname} Body Tempering Pill",
        "pill", tier, 110 * (tier + 1), "Tempers the physical body (capped).",
        toxins={"rot": round(0.12 + 0.04 * tier, 3)}, organic=True,
        pillEffects={"bodyTemperingGain": round(BODY_CAP[tier] * 0.25, 3)}))
    items.append(item_base(f"pill_blood_recovery_t{tier}", f"{tname} Blood Recovery Pill",
        "pill", tier, 80 * (tier + 1), "Restores blood health.",
        toxins={"rot": round(0.1 + 0.04 * tier, 3)}, organic=True,
        pillEffects={"bloodRestorePercent": 20 + 10 * tier}))
    items.append(item_base(f"pill_blood_tempering_t{tier}", f"{tname} Blood Tempering Pill",
        "pill", tier, 110 * (tier + 1), "Tempers the blood pool (capped).",
        toxins={"demonic": round(0.12 + 0.04 * tier, 3)}, organic=True,
        pillEffects={"bloodTemperingGain": round(BODY_CAP[tier] * 0.25, 3)}))
    items.append(item_base(f"pill_meridian_t{tier}", f"{tname} Meridian Pill",
        "pill", tier, 100 * (tier + 1), "Improves meridian quality (capped).",
        toxins={"plant": round(0.1 + 0.04 * tier, 3)}, organic=True,
        meridianQuality=round(MERIDIAN_CAP[tier] * 0.2, 3),
        pillEffects={}))
    # fix: meridian pill effect is the meridianQuality field itself
    for it in items:
        if it["id"].startswith("pill_meridian_"):
            it.pop("pillEffects", None)
    for tox in TOXINS:
        items.append(item_base(f"antidote_{tox}_t{tier}", f"{tname} {tox.title()} Antidote",
            "pill", tier, 50 * (tier + 1), f"Purges {tox} toxins.",
            toxins={"plant": 0.05}, organic=True,
            toxinCures={tox: round(0.5 + 0.25 * tier, 3)}))
    items.append(item_base(f"antidote_multi_t{tier}", f"{tname} Broad Antidote",
        "pill", tier, 90 * (tier + 1), "Purges all toxin types with diminished effect.",
        toxins={"plant": 0.08}, organic=True,
        toxinCures={tox: round(0.4 + 0.2 * tier, 3) for tox in TOXINS}))
    save(DATA / "items" / f"alchemy_tier_{tier}.json",
         {"schemaVersion": 1, "items": items})

    blood_items = []
    blood_items.append(item_base(f"blood_tier_{tier}", f"Tier {tier} Blood Essence",
        "material", tier, 80 * (tier + 1), "Harvested, preserved blood.",
        toxins={"rot": round(0.2 + 0.05 * tier, 3)}, organic=True, stackLimit=50))
    archetypes = [
        ("blood_blade", "Crimson Bleeding Blade", 0.55, 1.0 + 0.4 * tier, {"bleedChance": 0.5, "bleedAmount": round(1.0 + 0.5 * tier, 3)}),
        ("blood_thorn", "Thornblood Piercer", 0.4, 0.9 + 0.35 * tier, {"bleedChance": 0.4, "bleedAmount": round(0.8 + 0.4 * tier, 3)}),
        ("blood_focus", "Blood Focus Relic", 0.25, 0.6 + 0.3 * tier, {"bloodSpellPower": round(0.15 + 0.05 * tier, 3), "bleedChance": 0.2, "bleedAmount": round(0.5 + 0.25 * tier, 3)}),
    ]
    for slug, name, except_speed, _unused, extra in archetypes:
        dmg = round(WEAPON_DMG[tier] * 1.15, 2)
        w = item_base(slug + f"_t{tier}", f"{tname} {name}", "weapon", tier,
            120 * (tier + 1) * (tier + 1), "A blood-aspected weapon.",
            toxins={"demonic": round(0.1 + 0.04 * tier, 3)}, organic=True,
            combatStyleId="blood", weaponProfileId="blood",
            equipmentSlots=["main_hand"], requiredAnatomy=["right_arm"],
            physicalDamage=dmg, maximumDurability=100 + 25 * tier,
            scalingAttribute="strength", scalingPerPoint=0.02, runeSlots=1,
            stackLimit=1, weight=1.2)
        w.update(extra)
        if slug == "blood_thorn":
            w["toxins"] = {"venom": round(0.3 + 0.1 * tier, 3)}
            w["toxinChance"] = 0.35
            w["toxinAmount"] = round(0.5 + 0.25 * tier, 3)
        w["speedFactorNote"] = None
        w.pop("speedFactorNote", None)
        blood_items.append(w)
    save(DATA / "items" / f"blood_tier_{tier}.json",
         {"schemaVersion": 1, "items": blood_items})
print("generated alchemy + blood items")

# ---------- techniques & methods (template based) ----------
tech_template = load(DATA / "techniques_tier_1.json")["techniques"][0]
method_template = load(DATA / "methods_tier_1.json")["methods"][0]

for tier in range(5):
    techniques = []
    base_dmg = [4.0, 9.0, 22.0, 68.0, 205.0][tier]
    specs = [
        ("bleed_strike", "offense", base_dmg, 0.0, {"bleedChance": 0.55, "bleedAmount": round(1.0 + 0.5 * tier, 3)}, 0),
        ("toxin_strike", "offense", base_dmg * 0.8, 0.0, {"toxinType": "venom", "toxinChance": 0.5, "toxinAmount": round(0.6 + 0.3 * tier, 3), "bleedChance": 0.3, "bleedAmount": round(0.7 + 0.3 * tier, 3)}, 2),
        ("blood_shroud", "defense", 0.0, base_dmg * 0.6, {"bloodRestorePercent": 5.0}, 4),
    ]
    if tier >= 1:
        specs.append(("blood_drain", "offense", base_dmg * 0.9, 0.0,
                      {"bloodCostPercent": 5.0, "bloodDrainPercent": 30.0, "bleedChance": 0.35, "bleedAmount": round(0.8 + 0.4 * tier, 3)}, 6))
        specs.append(("blood_nourish", "training", 0.0, 0.0, {"bloodRestorePercent": 10.0}, 3))
    for idx, (slug, role, pdmg, pdef, extra, style_level) in enumerate(specs):
        t = copy.deepcopy(tech_template)
        t.update({
            "id": f"blood_t{tier}_{slug}",
            "name": f"{TIER_NAMES[tier]} Blood {slug.replace('_',' ').title()}",
            "tier": tier, "role": role, "combatStyleId": "blood",
            "requiredStyleLevel": style_level + tier,
            "elementId": "", "qiCost": 0.0 if tier == 0 else 2.0 + 2 * tier,
            "staminaCost": 4.0,
            "speed": 1.0, "physicalDamage": pdmg, "soulDamage": (base_dmg * 0.25 if tier >= 1 and role == "offense" else 0.0),
            "physicalDefense": pdef, "soulDefense": pdef * 0.5,
            "defenseKind": "guard" if role == "defense" else "",
            "strengthShare": 0.4, "dexterityShare": 0.6,
            "strengthWeights": {"right_arm": 1.0}, "dexterityWeights": {"right_arm": 1.0},
            "actuationNode": "right_arm", "combatAnatomy": ["right_arm"],
            "requiresFreeHand": False,
            "attributeXpPerHour": {"strength": 0.4, "constitution": 0.4},
            "requirements": {"attributes": {"constitution": [3, 8, 25, 75, 225][tier]},
                             "elements": [], "anatomy": []},
        })
        t.pop("powerMetricVersion", None)
        t.pop("powerClassOverride", None)
        t.pop("powerBandOverride", None)
        for k in ("bleedChance", "bleedAmount", "toxinType", "toxinChance", "toxinAmount",
                  "bloodCostPercent", "bloodRestorePercent", "bloodDrainPercent"):
            t.pop(k, None)
        t.update(extra)
        techniques.append(t)
    save(DATA / f"techniques_blood_tier_{tier}.json",
         {"schemaVersion": 1, "techniques": techniques})

    methods = []
    for idx in range(2):
        m = copy.deepcopy(method_template)
        variant = "forge" if idx == 0 else "life"
        blood_fields = blood_method_fields(variant, tier)
        m.update({
            "id": f"blood_t{tier}_method_{idx}",
            "name": f"{TIER_NAMES[tier]} Crimson Method {idx + 1}",
            "tier": tier, "grade": "C" if tier < 2 else "B",
            "requirements": {"attributes": {"constitution": [3, 8, 25, 75, 225][tier]},
                             "elements": [], "anatomy": [], "minimumRootGrade": "", "minimumRootValue": 0.5},
            "tags": blood_fields["tags"],
            "compatibility": blood_fields["compatibility"],
            "environment": blood_fields["environment"],
        })
        gm = m.get("gainMultipliers", {})
        gm["bodyParts"] = {"blood": 1.25, "heart": 1.15, "torso": 1.1, "right_arm": 1.1}
        gm["globalAttributes"] = {"constitution": 1.1, "strength": 1.05}
        m["gainMultipliers"] = gm
        if "bodyXpShares" in m:
            m["bodyXpShares"] = {"blood": 0.5, "heart": 0.25, "torso": 0.25}
        methods.append(m)
    save(DATA / f"methods_blood_tier_{tier}.json",
         {"schemaVersion": 1, "methods": methods})
print("generated blood techniques + methods")

# ---------- style, profiles, utility skill ----------
styles_doc = load(DATA / "combat_styles.json")
if not any(s["id"] == "blood" for s in styles_doc["styles"]):
    unlocks = []
    for tier in range(5):
        for slug, lvl in (("bleed_strike", 0), ("toxin_strike", 2), ("blood_shroud", 4), ("blood_drain", 6), ("blood_nourish", 3)):
            if tier == 0 and slug in ("blood_drain", "blood_nourish"):
                continue
            unlocks.append({"level": lvl + tier, "techniqueId": f"blood_t{tier}_{slug}", "learnCost": 10 * (tier + 1)})
    styles_doc["styles"].append({
        "id": "blood", "name": "Blood Arts", "category": "blood",
        "description": "Crimson path: bleeding, toxins, and blood recovery. Usable unarmed or with blood weapons.",
        "trainingXpPerHour": {"constitution": 0.6, "strength": 0.3, "dexterity": 0.4},
        "bonusPerLevel": {"damage": 0.03, "speed": 0.005, "physicalDefense": 0.015,
                          "soulDefense": 0.01, "staminaCostReduction": 0.01, "qiCostReduction": 0.01},
        "levels": [{"level": i, "name": f"Blood {i}", "experienceRequired": i * 100} for i in range(11)],
        "unlocks": unlocks,
    })
    save(DATA / "combat_styles.json", styles_doc)

profiles_doc = load(DATA / "weapon_profiles.json")
bleed_profiles = {"sword": (0.35, 1.0), "saber": (0.4, 1.2), "dagger": (0.45, 0.8),
                  "spear": (0.3, 1.0), "halberd": (0.3, 1.4), "twin_blades": (0.5, 0.7),
                  "claw": (0.5, 0.8), "whip": (0.4, 0.9)}
for p in profiles_doc["profiles"]:
    if p["combatStyleId"] in bleed_profiles:
        chance, amount = bleed_profiles[p["combatStyleId"]]
        p.setdefault("bleedChance", chance)
        p.setdefault("bleedAmount", amount)
if not any(p["id"] == "blood" for p in profiles_doc["profiles"]):
    profiles_doc["profiles"].append({
        "id": "blood", "combatStyleId": "blood", "damageFactor": 1.15, "speedFactor": 1.0,
        "bleedChance": 0.5, "bleedAmount": 1.2, "toxinType": "demonic",
        "toxinChance": 0.2, "toxinAmount": 0.4, "bloodSpellPower": 0.15})
save(DATA / "weapon_profiles.json", profiles_doc)

util_doc = load(DATA / "utility_skills.json")
if not any(s["id"] == "blood_harvesting" for s in util_doc["skills"]):
    util_doc["skills"].append({
        "id": "blood_harvesting", "name": "Blood Harvesting",
        "description": "Drain preserved blood from the fallen.",
        "attribute": "constitution", "resource": "", "baseCost": 0.0, "discoverWeight": 0.2})
    save(DATA / "utility_skills.json", util_doc)

# ---------- recipes + schematics for blood pills ----------
recipes_doc = load(DATA / "recipes.json")
have = {r["id"] for r in recipes_doc["recipes"]}
for tier in range(5):
    for slug, out in (("blood_recovery", f"pill_blood_recovery_t{tier}"),
                      ("blood_tempering", f"pill_blood_tempering_t{tier}")):
        rid = f"blood_{slug}_recipe_t{tier}"
        if rid not in have:
            recipes_doc["recipes"].append({
                "id": rid, "name": out, "category": "alchemy",
                "outputItemId": out, "outputQuantity": 1,
                "difficulty": 1.0 + tier,
                "ingredients": [{"itemId": f"blood_tier_{tier}", "quantity": 1},
                                {"itemId": "spirit_ginseng", "quantity": 1}]})
save(DATA / "recipes.json", recipes_doc)

schematics_doc = load(DATA / "schematics.json")
have_s = {s["id"] for s in schematics_doc["schematics"]}
# The material-codex generator owns blood-recovery schematics keyed by
# outputTemplate (schematic_pill_blood_recovery_t*); do not re-add clones.
have_outputs = {s.get("outputTemplate") for s in schematics_doc["schematics"]}
tmpl = schematics_doc["schematics"][0]
for tier in range(5):
    sid = f"blood_recovery_pill_t{tier}"
    if sid not in have_s and f"pill_blood_recovery_t{tier}" not in have_outputs:
        s = copy.deepcopy(tmpl)
        s.update({"id": sid, "name": f"{TIER_NAMES[tier]} Blood Recovery Pill",
                  "outputTemplate": f"pill_blood_recovery_t{tier}",
                  "difficulty": 10 + 10 * tier, "requiredLevel": 1 + tier})
        schematics_doc["schematics"].append(s)
save(DATA / "schematics.json", schematics_doc)
print("done")
