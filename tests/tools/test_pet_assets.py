import json
import sys
import tempfile
import unittest
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

import generate_sakura_assets as gen  # noqa: E402


def _make_minimal_manifest(tmpdir: Path, **overrides) -> Path:
    img = Image.new("RGBA", (67, 120), (255, 180, 200, 255))
    img.save(tmpdir / "sprite.png")
    manifest = {
        "schema_version": 1,
        "budget": {"max_poses": 48, "max_bytes": 1024 * 1024},
        "poses": {
            "base": {"file": "sprite.png", "crop": [0, 0, 67, 120], "anchor_x": 33, "anchor_y": 119},
        },
        "actions": {
            name: {
                "enum_id": i,
                "mode": "loop",
                "entry": [],
                "loop": [{"pose": "base", "duration_ms": 500}],
                "quiet_loop": [{"pose": "base", "duration_ms": 500}],
            }
            for i, name in enumerate(gen.ACTION_ORDER)
        },
    }
    manifest.update(overrides)
    mpath = tmpdir / "manifest.json"
    mpath.write_text(json.dumps(manifest), encoding="utf-8")
    return mpath


class TestPetAssets(unittest.TestCase):
    def test_repo_manifest_valid_and_deterministic(self):
        bundle = gen.load_and_validate_manifest(gen.DEFAULT_MANIFEST)
        self.assertEqual(len(bundle["poses"]), 22)
        self.assertLessEqual(len(bundle["poses"]), 48)
        self.assertLessEqual(bundle["total_bytes"], 1024 * 1024)
        self.assertEqual(len(bundle["actions"]), 7)
        # Cheer uses wider 80x120 frames; regular actions use 67x120.
        pose_sizes = {p["name"]: (p["width"], p["height"]) for p in bundle["poses"]}
        self.assertEqual(pose_sizes["cheer_6"], (80, 120))
        self.assertEqual(pose_sizes["meeting_open"], (67, 120))
        h1 = gen.render_actions_header(bundle)
        h2 = gen.render_actions_header(gen.load_and_validate_manifest(gen.DEFAULT_MANIFEST))
        self.assertEqual(h1, h2)
        self.assertIn(f"PET_ACTION_ASSETS_BYTE_COUNT {bundle['total_bytes']}u", h1)

    def test_rejects_out_of_bounds_crop(self):
        with tempfile.TemporaryDirectory() as td:
            p = _make_minimal_manifest(
                Path(td),
                poses={"base": {"file": "sprite.png", "crop": [10, 0, 67, 120], "anchor_x": 33, "anchor_y": 119}},
            )
            with self.assertRaisesRegex(ValueError, "out of bounds"):
                gen.load_and_validate_manifest(p)

    def test_rejects_unknown_pose_reference(self):
        with tempfile.TemporaryDirectory() as td:
            p = _make_minimal_manifest(Path(td))
            data = json.loads(p.read_text(encoding="utf-8"))
            data["actions"]["cheer"]["loop"] = [{"pose": "nonexistent", "duration_ms": 200}]
            p.write_text(json.dumps(data), encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "unknown pose"):
                gen.load_and_validate_manifest(p)

    def test_rejects_zero_duration(self):
        with tempfile.TemporaryDirectory() as td:
            p = _make_minimal_manifest(Path(td))
            data = json.loads(p.read_text(encoding="utf-8"))
            data["actions"]["coding"]["loop"] = [{"pose": "base", "duration_ms": 0}]
            p.write_text(json.dumps(data), encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "positive integer"):
                gen.load_and_validate_manifest(p)

    def test_rejects_wrong_mask_length(self):
        with self.assertRaisesRegex(ValueError, "Mask length mismatch"):
            gen.verify_mask_length(b"\x00\x01", 67, 120, "bad_pose")

    def test_rejects_over_budget(self):
        with tempfile.TemporaryDirectory() as td:
            p = _make_minimal_manifest(Path(td), budget={"max_poses": 48, "max_bytes": 1000})
            with self.assertRaisesRegex(ValueError, "exceeds budget.max_bytes"):
                gen.load_and_validate_manifest(p)

    def test_export_contact_sheet(self):
        with tempfile.TemporaryDirectory() as td:
            bundle = gen.load_and_validate_manifest(gen.DEFAULT_MANIFEST)
            out = Path(td) / "sheet.png"
            gen.export_contact_sheet(bundle, out)
            self.assertTrue(out.is_file())
            with Image.open(out) as im:
                self.assertGreater(im.width, 400)
                self.assertGreater(im.height, 400)


if __name__ == "__main__":
    unittest.main()
