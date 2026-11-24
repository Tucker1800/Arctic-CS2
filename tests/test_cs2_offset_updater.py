"""Offline regression tests for the scheduled CS2 reference updater."""
import copy
import json
from pathlib import Path
import tempfile
import unittest

from scripts import update_cs2_offsets as updater


class OffsetUpdaterTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        (self.root / "src/memory").mkdir(parents=True)
        (self.root / "docs").mkdir(parents=True)
        for relative in (
            "src/memory/BuildCompatibility.hpp",
            "docs/RUNTIME-OFFSETS.md",
            "docs/CS2-OFFSETS-14199.json",
        ):
            (self.root / relative).write_bytes((updater.ROOT / relative).read_bytes())
        # Keep updater fixtures independent of the checkout's current snapshot.
        header_path = self.root / updater.BUILD_FILE
        header_path.write_text(updater.BUILD_RE.sub(
            lambda match: match.group(1) + "14199" + match.group(3),
            header_path.read_text()))
        (self.root / updater.DOC_FILE).write_text("# Installed build audit\n\nTest fixture.\n")
        self.offsets = json.loads(
            (updater.ROOT / "docs/CS2-OFFSETS-14199.json").read_text(encoding="utf-8")
        )["offsets"]
        self.sha = "a" * 40

    def info(self, build=14199, offsets=None):
        values = offsets if offsets is not None else self.offsets
        return {
            "build_number": build,
            "timestamp": "2026-11-19T04:38:44.229898800+00:00",
            "stats": {"offsets": {
                "modules": len(values),
                "total": sum(len(v) for v in values.values()),
            }},
        }

    def test_valid_reference(self):
        self.assertEqual(updater.validate(self.info(), self.offsets), 14199)

    def test_nanosecond_timestamp_supported_on_python39(self):
        info = self.info()
        info["timestamp"] = "2026-11-23T23:24:51.835603200Z"
        self.assertEqual(updater.validate(info, self.offsets), 14199)

    def test_invalid_timestamp_still_rejected(self):
        for stamp in ("2026-99-23T23:24:51.835603200Z", "2026-11-23T23:24:51"):
            info = self.info()
            info["timestamp"] = stamp
            with self.assertRaises(ValueError):
                updater.validate(info, self.offsets)

    def test_rejects_missing_critical_field(self):
        values = copy.deepcopy(self.offsets)
        del values["client.dll"]["dwViewMatrix"]
        with self.assertRaises(ValueError):
            updater.validate(self.info(offsets=values), values)

    def test_rejects_inconsistent_entity_aliases(self):
        values = copy.deepcopy(self.offsets)
        values["client.dll"]["dwEntityList"] += 8
        with self.assertRaises(ValueError):
            updater.validate(self.info(offsets=values), values)

    def test_rejects_metadata_count_mismatch(self):
        info = self.info()
        info["stats"]["offsets"]["total"] += 1
        with self.assertRaises(ValueError):
            updater.validate(info, self.offsets)

    def test_rejects_invalid_upstream_sha(self):
        with self.assertRaises(ValueError):
            updater.apply_update(self.root, self.info(14200), self.offsets, "invalid")

    def test_current_build_is_noop(self):
        self.assertFalse(updater.apply_update(
            self.root, self.info(), self.offsets, self.sha
        ))
        self.assertNotIn(updater.START, (self.root / updater.DOC_FILE).read_text())

    def test_older_source_does_not_downgrade(self):
        self.assertFalse(updater.apply_update(
            self.root, self.info(14198), self.offsets, self.sha
        ))
        header = (self.root / updater.BUILD_FILE).read_text()
        self.assertEqual(updater.local_build(header), 14199)
        self.assertFalse((self.root / "docs/CS2-OFFSETS-14198.json").exists())

    def test_new_build_updates_reference_only(self):
        self.assertTrue(updater.apply_update(
            self.root, self.info(14200), self.offsets, self.sha
        ))
        header = (self.root / updater.BUILD_FILE).read_text()
        self.assertEqual(updater.local_build(header), 14200)
        self.assertIn("novemberUpdateBuild = 14198;", header)
        self.assertIn("if (build == novemberUpdateBuild)", header)
        new_snapshot = json.loads(
            (self.root / "docs/CS2-OFFSETS-14200.json").read_text()
        )
        self.assertEqual(new_snapshot["source_commit"], self.sha)
        self.assertEqual(new_snapshot["offsets"], self.offsets)
        self.assertTrue((self.root / "docs/CS2-OFFSETS-14199.json").exists())
        doc = (self.root / updater.DOC_FILE).read_text()
        self.assertIn("CS2-OFFSETS-14200.json", doc)
        self.assertIn("Installed build audit", doc)
        self.assertEqual(doc.count(updater.START), 1)
        self.assertEqual(doc.count(updater.END), 1)
        self.assertFalse(updater.apply_update(
            self.root, self.info(14200), self.offsets, self.sha
        ))

    def test_correction_to_same_build_creates_reviewable_change(self):
        values = copy.deepcopy(self.offsets)
        values["client.dll"]["dwCSGOInput"] += 8
        self.assertTrue(updater.apply_update(
            self.root, self.info(offsets=values), values, self.sha
        ))
        updated = json.loads(
            (self.root / "docs/CS2-OFFSETS-14199.json").read_text()
        )
        self.assertEqual(updated["offsets"], values)
        header = (self.root / updater.BUILD_FILE).read_text()
        self.assertEqual(updater.local_build(header), 14199)

    def test_marker_based_doc_updates_do_not_duplicate_sections(self):
        self.assertTrue(updater.apply_update(
            self.root, self.info(14200), self.offsets, self.sha
        ))
        self.assertTrue(updater.apply_update(
            self.root, self.info(14201), self.offsets, self.sha
        ))
        doc = (self.root / updater.DOC_FILE).read_text()
        self.assertEqual(doc.count(updater.START), 1)
        self.assertEqual(doc.count(updater.END), 1)
        self.assertIn("CS2-OFFSETS-14201.json", doc)


if __name__ == "__main__":
    unittest.main()
