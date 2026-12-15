import importlib.util
import io
import json
from pathlib import Path
import re
import sys
from tempfile import TemporaryDirectory
import unittest
import zipfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from inject_userdata_into_ipa import standard_zip_offsets
from package_titan import entries
from split_file import split_file


class TitanRelease(unittest.TestCase):
    def test_arcade_selector_contains_all_base_stages_and_the_final_boss(self):
        text = (ROOT / "src/UnleashedRecomp/patches/arcade_native_catalog.h").read_text(encoding="utf-8")
        rows = re.findall(r'^\s*\{(\d+), (\d+), "(\w+)", "([^"]+)"', text, re.M)
        base = json.loads((ROOT / "arcade/stages.json").read_bytes())
        expected = [(i, stage["label"]) for c in base["countries"] for i, stage in enumerate(c["stages"])]
        self.assertEqual([(int(i), name) for _, i, _, name in rows[:-1]], expected)
        self.assertEqual(rows[-1], ("8", "1", "GoToDarkGaia", "Dark Gaia"))
        self.assertEqual(len({row[2] for row in rows}), 53)

    def test_unchanged_game_data_and_original_sounds(self):
        files = entries()
        self.assertEqual(len(files), 1573)
        for arch in ["BossDarkGaia1_1Run", "BossDarkGaia1_2Run", "BossDarkGaia1_3Run",
                     "BossDarkGaiaMoray", "BossFinalDarkGaia", "BossHydra", "SuperSonic"]:
            self.assertIn("game/" + arch + ".arl", files)
        self.assertIn("game/Sound/bgm_boss_last2.csb", files)
        self.assertEqual(files["save/SYS-DATA"], "d38076bf3be1467069ddd269db52019f0f2e6c2ed6de506b594a6f1d9e498ed2")
        self.assertFalse(any(n.endswith((".toml", ".mp4", ".log", ".py", ".pdb")) for n in files))

    def test_zip_defaults_restored_on_error(self):
        before = zipfile.ZIP64_LIMIT
        with self.assertRaises(RuntimeError):
            with standard_zip_offsets():
                self.assertGreater(zipfile.ZIP64_LIMIT, 2**31)
                raise RuntimeError("interrupted pack")
        self.assertEqual(zipfile.ZIP64_LIMIT, before)

    def test_standard_zip_above_signed_offset_boundary(self):
        # A virtual prefix puts the central directory past 2 GiB without
        # allocating a large file on the developer machine or CI runner.
        class OffsetStream(io.BytesIO):
            base = 2**31 + 512

            def tell(self):
                return self.base + super().tell()

            def seek(self, offset, whence=0):
                if whence == 0:
                    offset -= self.base
                return self.base + super().seek(offset, whence)

        stream = OffsetStream()
        with standard_zip_offsets(), zipfile.ZipFile(stream, "w", allowZip64=False) as archive:
            archive.writestr("asset", b"test audio")
        data = stream.getvalue()
        self.assertNotIn(b"PK\x06\x06", data)
        self.assertNotIn(b"PK\x06\x07", data)
        self.assertEqual(int.from_bytes(data[-6:-2], "little"),
                         stream.base + data.index(b"PK\x01\x02"))
        central = data.index(b"PK\x01\x02")
        self.assertEqual(int.from_bytes(data[central + 42:central + 46], "little"), stream.base)

    def test_verified_download_rejects_bad_parts_and_preserves_existing_output(self):
        spec = importlib.util.spec_from_file_location("download", ROOT / "Get-Arcade.py")
        app = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(app)
        with TemporaryDirectory() as temp:
            folder = Path(temp)
            original = folder / "source" / app.NAMES["ios"]
            original.parent.mkdir()
            original.write_bytes(b"data for package test")
            name = app.NAMES["ios"]
            split_file(original, folder, name, 7)
            output = app.download(folder, "ios", True)
            self.assertEqual(output.read_bytes(), original.read_bytes())
            with self.assertRaises(FileExistsError):
                app.download(folder, "ios", True)
            self.assertEqual(output.read_bytes(), original.read_bytes())
            output.unlink()
            (folder / (name + ".part002")).write_bytes(b"corrupt")
            with self.assertRaises(OSError):
                app.download(folder, "ios", True)
            self.assertFalse(output.exists())
