#!/usr/bin/env python3
"""Audit Arctic's offline CS2 skin catalogue.

Run from the repository root:
    python tools/audit_skin_mapping.py
    python tools/audit_skin_mapping.py --strict-current

The July 2026 schema snapshot provides independently sourced paint IDs/names,
item definitions, weapon/paint associations and wear bounds. October 2026
counts provide a CURRENT completeness target, not proof of individual pairs.
No network access, game process, or third-party Python packages required.
"""
from __future__ import annotations

import argparse
from collections import Counter, defaultdict
import json
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
REF = ROOT / "tests/data/cs2_econ_reference_2026-07.json"
WEAPONS = ROOT / "catalogue/weapons.tsv"
SKINS = ROOT / "catalogue/skins.tsv"
RUNTIME = ROOT / "src/skins/SkinRuntime.cpp"


def rows(path: Path, expected: int):
    for line_no, text in enumerate(path.read_text(encoding="utf-8-sig").splitlines(), 1):
        if not text or text.startswith("#"):
            continue
        parts = text.split("\t")
        if len(parts) != expected:
            raise ValueError(f"{path.name}:{line_no}: expected {expected} fields, got {len(parts)}")
        yield line_no, parts


def normalize(text: str) -> str:
    return "".join(ch for ch in text.casefold() if ch.isalnum())


def runtime_definition_map() -> dict[str, int]:
    source = RUNTIME.read_text(encoding="utf-8")
    found = re.search(
        r"static\s+const\s+std::map<std::string,std::uint16_t>\s+ids\s*\{(.*?)\};",
        source, re.S)
    if not found:
        raise ValueError("src/skins/SkinRuntime.cpp: cannot find Definition() map")
    return {key: int(index) for key, index in
            re.findall(r'\{"([^"]+)",(\d+)\}', found.group(1))}


def canonical_key(weapon_id: str) -> str:
    if weapon_id.startswith("weapon_"):
        return weapon_id[len("weapon_"):]
    return weapon_id


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--strict-current", action="store_true",
                        help="fail if July-based catalogue is not complete against October 2026 counts")
    args = parser.parse_args()
    ref = json.loads(REF.read_text(encoding="utf-8"))
    failures: list[str] = []
    notices: list[str] = []

    weapons: dict[str, tuple[str, str]] = {}
    for line, cells in rows(WEAPONS, 4):
        wid, name, category, image = cells
        if not wid or not name or wid in weapons:
            failures.append(f"weapons.tsv:{line}: blank or duplicated weapon ID/name: {wid}")
        weapons[wid] = (name, category)

    runtime_ids = runtime_definition_map()
    paint_names = ref["paint_names"]
    wear_bounds = ref["wear_bounds"]
    ref_pairs = {weapon: set(map(int, values)) for weapon, values in ref["weapon_pairs"].items()}
    present_pairs: dict[str, set[int]] = defaultdict(set)
    known_pairs: set[tuple[str, int]] = set()
    ids: set[str] = set()
    counts: Counter[str] = Counter()
    display_only = 0
    painted = 0

    for line, v in rows(SKINS, 14):
        sid, wid, label, paint, rarity, rarity_color, minimum, maximum, stat, souvenir, image, phase, wears, collections = v
        if sid in ids or not sid:
            failures.append(f"skins.tsv:{line}: blank/duplicate skin ID: {sid}")
        ids.add(sid)
        if wid not in weapons:
            failures.append(f"skins.tsv:{line}: orphan skin references {wid}")
            continue
        _, category = weapons[wid]
        if not paint:
            if not (sid.startswith("skin-vanilla-") and wid.startswith("sfui_wpnhud_") and category == "Knives"):
                failures.append(f"skins.tsv:{line}: non-knife record has no paint kit: {label}")
            display_only += 1
            continue
        if not paint.isdecimal() or int(paint) <= 0:
            failures.append(f"skins.tsv:{line}: invalid paint index {paint!r}")
            continue
        paint_num = int(paint)
        key = (wid, paint_num)
        if key in known_pairs:
            failures.append(f"skins.tsv:{line}: duplicate weapon/paint pair {key}")
        known_pairs.add(key)
        present_pairs[wid].add(paint_num)
        counts[category] += 1
        painted += 1
        if paint not in paint_names:
            failures.append(f"skins.tsv:{line}: paint kit {paint} not in independent schema")
        else:
            display_name = label.rsplit("|", 1)[-1].strip()
            if normalize(display_name) != normalize(paint_names[paint]):
                failures.append(
                    f"skins.tsv:{line}: {label!r} kit {paint} is "
                    f"{paint_names[paint]!r} in independent schema")
        if not image:
            failures.append(f"skins.tsv:{line}: missing inventory image for {label}")
        if not (minimum and maximum):
            failures.append(f"skins.tsv:{line}: missing wear range for {label}")
        else:
            try:
                lo, hi = float(minimum), float(maximum)
                if not (0 <= lo <= hi <= 1):
                    failures.append(f"skins.tsv:{line}: invalid wear interval {minimum}..{maximum}")
                bounds = wear_bounds.get(paint, [None, None])
                if bounds[0] is not None and abs(lo - float(bounds[0])) > .001:
                    failures.append(f"skins.tsv:{line}: wear min differs from schema for kit {paint}")
                if bounds[1] is not None and abs(hi - float(bounds[1])) > .001:
                    failures.append(f"skins.tsv:{line}: wear max differs from schema for kit {paint}")
            except ValueError:
                failures.append(f"skins.tsv:{line}: invalid wear numbers")
        if stat not in ("0", "1") or souvenir not in ("0", "1"):
            failures.append(f"skins.tsv:{line}: invalid StatTrak/souvenir flags")

    # The schema contains every classic weapon/paint association available in
    # July 2026. Additions since July are allowed, but omissions are errors.
    missing_older = []
    for wid, required in ref_pairs.items():
        for paint in sorted(required - present_pairs[wid]):
            missing_older.append(f"{wid} / kit {paint}")
    for missing in missing_older[:30]:
        failures.append(f"missing independently verified July weapon finish: {missing}")
    if len(missing_older) > 30:
        failures.append(f"...and {len(missing_older)-30} further July skin pairs")

    # Every real painted model requires a Definition mapping. SFUI display
    # records and stock items with no finishes do not qualify.
    active_models = sorted(present_pairs)
    for wid in active_models:
        normalized = canonical_key(wid)
        got = runtime_ids.get(normalized)
        expected = ref["item_definitions"].get(wid)
        if got is None:
            failures.append(f"src/skins/SkinRuntime.cpp: {wid} has painted skins but no definition mapping")
        elif expected is not None and got != expected:
            failures.append(f"src/skins/SkinRuntime.cpp: {wid} definition {got} != schema {expected}")

    expected_counts = ref["latest_gun_counts"]
    current_gaps = []
    for wid, expected in sorted(expected_counts.items()):
        actual = len(present_pairs[wid])
        if actual != expected:
            current_gaps.append((wid, actual, expected))
    if current_gaps:
        notices.append(f"October 2026 completeness: {len(current_gaps)} weapons differ "
                       f"({sum(expected-actual for _, actual, expected in current_gaps):+d} net missing finishes)")
    if display_only != 20:
        failures.append(f"expected 20 art-only knife entries, got {display_only}")
    if counts["Gloves"] != ref["latest_glove_count"]:
        notices.append(f"gloves: {counts['Gloves']} vs current {ref['latest_glove_count']}")
    if counts["Knives"] != ref["latest_knife_count"]:
        notices.append(f"knives: {counts['Knives']} vs current {ref['latest_knife_count']}")

    print(f"Arctic catalogue: {len(weapons)} listed models, {painted} painted finishes, "
          f"{display_only} display-only records.")
    print(f"Painted: {counts['Knives']} knife, {counts['Gloves']} glove, "
          f"{painted-counts['Knives']-counts['Gloves']} weapon finishes.")
    print(f"Checked {sum(map(len, ref_pairs.values()))} independent July 2026 weapon/paint pairs.")
    for wid, actual, expected in current_gaps:
        print(f"  CURRENT GAP: {wid}: {actual} / {expected} ({expected-actual:+d})")
    for msg in notices:
        print("NOTICE:", msg)
    for msg in failures:
        print("ERROR:", msg)
    if failures:
        print(f"FAILED: {len(failures)} catalogue/schema mapping errors")
        return 1
    if args.strict_current and (current_gaps or
                                counts["Gloves"] != ref["latest_glove_count"] or
                                counts["Knives"] != ref["latest_knife_count"]):
        print("FAILED strict current completeness: newer schema entries need review.")
        return 2
    print("PASSED structural/schema checks. Counts alone cannot prove in-game model rendering.")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError, KeyError, json.JSONDecodeError) as exc:
        print(f"ERROR: could not audit catalogue: {exc}", file=sys.stderr)
        sys.exit(1)
