#!/usr/bin/env python3
"""Review-only CS2 offset snapshot updater (never enables native hooks)."""
from __future__ import annotations

import copy
import json
import os
from pathlib import Path
import re
import sys
from datetime import datetime
from urllib.request import Request, urlopen

ROOT = Path(__file__).resolve().parents[1]
UPSTREAM = "sezzyaep/CS2-OFFSETS"
UPSTREAM_URL = "https://github.com/" + UPSTREAM
REF_URL = "https://api.github.com/repos/" + UPSTREAM + "/git/ref/heads/main"
BUILD_FILE = Path("src/memory/BuildCompatibility.hpp")
DOC_FILE = Path("docs/RUNTIME-OFFSETS.md")
START = "<!-- BEGIN AUTOMATED CS2 OFFSET REFERENCE -->"
END = "<!-- END AUTOMATED CS2 OFFSET REFERENCE -->"
BUILD_RE = re.compile(r"(?m)^([ \t]*inline constexpr int latestKnownBuild = )([0-9]+)(;)")
SHA_RE = re.compile(r"^[0-9a-f]{40}$")
REQUIRED = {
    "client.dll": {"dwCSGOInput", "dwEntityList", "dwGameEntitySystem",
                   "dwLocalPlayerPawn", "dwViewAngles", "dwViewMatrix",
                   "dwPrediction", "dwGameEntitySystem_highestEntityIndex"},
    "engine2.dll": {"dwBuildNumber", "dwNetworkGameClient",
                    "dwNetworkGameClient_clientTickCount"},
}
MODULES = {"client.dll", "engine2.dll", "inputsystem.dll",
           "matchmaking.dll", "soundsystem.dll"}
KEY_RE = re.compile(r"^[A-Za-z][A-Za-z0-9_]*$")


def get_json(url: str) -> dict:
    headers = {"User-Agent": "Arctic-CS2-offset-checker/1.0",
               "Accept": "application/vnd.github+json" if url.startswith("https://api.github.com/") else "application/json"}
    token = os.environ.get("GH_TOKEN")
    if token and url.startswith("https://api.github.com/"):
        headers["Authorization"] = "Bearer " + token
    with urlopen(Request(url, headers=headers), timeout=25) as response:
        raw = response.read(1_048_577)
        if len(raw) > 1_048_576:
            raise ValueError("upstream JSON is too large")
    value = json.loads(raw)
    if not isinstance(value, dict):
        raise ValueError("upstream JSON root must be an object")
    return value


def fetch_upstream() -> tuple[dict, dict, str]:
    # Pin both JSON files to one upstream commit so an update between requests
    # cannot silently mix a build number and offset table from different builds.
    ref = get_json(REF_URL)
    sha = ref.get("object", {}).get("sha")
    if not isinstance(sha, str) or not SHA_RE.fullmatch(sha):
        raise ValueError("invalid upstream git commit")
    base = "https://raw.githubusercontent.com/" + UPSTREAM + "/" + sha + "/"
    return get_json(base + "info.json"), get_json(base + "offsets.json"), sha


def validate(info: dict, offsets: dict) -> int:
    build = info.get("build_number")
    if type(build) is not int or not 10000 <= build <= 1000000:
        raise ValueError("invalid upstream CS2 build number")
    stamp = info.get("timestamp")
    if not isinstance(stamp, str):
        raise ValueError("upstream generation timestamp missing")
    # Python 3.9 accepts microseconds, while the source publishes nanoseconds.
    # Keep the original timestamp in the snapshot; trim only for validation.
    parse_stamp = re.sub(r"(\.\d{6})\d{1,3}(?=[+-]\d{2}:\d{2}$)", r"\1",
                         stamp.replace("Z", "+00:00"))
    moment = datetime.fromisoformat(parse_stamp)
    if moment.tzinfo is None:
        raise ValueError("upstream generation timestamp has no time zone")
    if not isinstance(offsets, dict) or set(offsets) != MODULES:
        raise ValueError("unexpected upstream module list")
    count = 0
    for module, fields in offsets.items():
        if not isinstance(fields, dict) or not fields:
            raise ValueError("empty or malformed module: " + module)
        for name, value in fields.items():
            if not isinstance(name, str) or not KEY_RE.fullmatch(name):
                raise ValueError("invalid offset key in " + module)
            if type(value) is not int or not 0 <= value <= 0xFFFFFFFF:
                raise ValueError("invalid offset value for " + name)
        count += len(fields)
    for module, fields in REQUIRED.items():
        if not fields.issubset(offsets[module]) or any(offsets[module][key] == 0 for key in fields):
            raise ValueError("missing required offsets in " + module)
    if offsets["client.dll"]["dwEntityList"] != offsets["client.dll"]["dwGameEntitySystem"]:
        raise ValueError("entity system aliases are inconsistent")
    stats = info.get("stats", {}).get("offsets", {})
    if stats.get("total") != count or stats.get("modules") != len(offsets) or count < 25:
        raise ValueError("upstream offset count does not match metadata")
    return build


def local_build(header: str) -> int:
    matches = list(BUILD_RE.finditer(header))
    if len(matches) != 1:
        raise ValueError("expected exactly one latestKnownBuild constant")
    return int(matches[0].group(2))


def make_doc_section(build: int, stamp: str, sha: str) -> str:
    return (
        START + "\n"
        "## Latest published CS2 offset reference: build " + str(build) + "\n\n"
        "Generated upstream: " + stamp + " (UTC offset as supplied). "
        "Source: [" + UPSTREAM + "](" + UPSTREAM_URL + "/tree/" + sha + ").\n\n"
        "Saved snapshot: [CS2-OFFSETS-" + str(build) + ".json](CS2-OFFSETS-" + str(build) + ".json).\n\n"
        "**Reference only.** Arctic resolves runtime globals and schema fields using its own "
        "scanner. The snapshot and latestKnownBuild do not enable compatibility for native "
        "hooks, camera, movement, chams or skin refresh. These must be independently "
        "verified against the matching game binaries before enabling.\n"
        + END + "\n\n"
    )


def replace_doc_header(doc: str, section: str) -> str:
    if START in doc or END in doc:
        if doc.count(START) != 1 or doc.count(END) != 1:
            raise ValueError("broken automatic documentation markers")
        first = doc.index(START)
        last = doc.index(END, first) + len(END)
        return doc[:first] + section + doc[last:].lstrip("\n")
    # First migration from the manually maintained build-14199 heading.
    if doc.startswith("## Latest published CS2 build"):
        boundary = doc.find("\n---\n")
        if boundary == -1:
            raise ValueError("old documentation header has no separator")
        return section + doc[boundary + len("\n---\n"):].lstrip("\n")
    return section + doc


def apply_update(root: Path, info: dict, offsets: dict, sha: str) -> bool:
    build = validate(info, offsets)
    if not isinstance(sha, str) or not SHA_RE.fullmatch(sha):
        raise ValueError("invalid pinned source commit")
    header_path = root / BUILD_FILE
    doc_path = root / DOC_FILE
    header = header_path.read_text(encoding="utf-8")
    existing = local_build(header)
    if build < existing:
        print("Source build " + str(build) + " older than local " + str(existing) + "; leaving repository unchanged.")
        return False

    snapshot_path = root / "docs" / ("CS2-OFFSETS-" + str(build) + ".json")
    old_snapshot = None
    if snapshot_path.is_file():
        old_snapshot = json.loads(snapshot_path.read_text(encoding="utf-8"))
        if old_snapshot.get("build_number") != build:
            raise ValueError("existing snapshot filename/build mismatch")
    if build == existing and old_snapshot is not None and old_snapshot.get("offsets") == offsets:
        print("CS2 build " + str(build) + " is already recorded; no changes.")
        return False

    snapshot = {
        "build_number": build,
        "generated_at": info["timestamp"],
        "source": UPSTREAM_URL,
        "source_commit": sha,
        "purpose": ("Reference data only: no automatic activation of native game hooks "
                    "or verified build-specific layouts."),
        "offsets": copy.deepcopy(offsets),
    }
    updated_header = BUILD_RE.sub(
        lambda match: match.group(1) + str(build) + match.group(3), header, count=1
    )
    doc = doc_path.read_text(encoding="utf-8")
    updated_doc = replace_doc_header(doc, make_doc_section(build, info["timestamp"], sha))
    # Validate everything before writing any files. Preserve prior build snapshots.
    encoded = json.dumps(snapshot, indent=2, ensure_ascii=False) + "\n"
    snapshot_path.write_text(encoded, encoding="utf-8")
    if updated_header != header:
        header_path.write_text(updated_header, encoding="utf-8")
    if updated_doc != doc:
        doc_path.write_text(updated_doc, encoding="utf-8")
    print("Updated CS2 reference snapshot for build " + str(build) + ". Native hooks remain restricted.")
    return True


def main() -> int:
    try:
        info, offsets, sha = fetch_upstream()
        apply_update(ROOT, info, offsets, sha)
        return 0
    except (ValueError, KeyError, OSError, TypeError, json.JSONDecodeError) as exc:
        print("CS2 offset check failed: " + str(exc), file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
