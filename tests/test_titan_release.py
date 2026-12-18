import importlib.util
import io
import json
import plistlib
from pathlib import Path
import re
import sys
from tempfile import TemporaryDirectory
import unittest
import zipfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from inject_userdata_into_ipa import standard_zip_offsets
from package_titan import entries, check_boss_code
from build_boss_previews import cover_gaia_edges, install_tile
from split_file import split_file


class TitanRelease(unittest.TestCase):
    def test_boss_assets_require_corresponding_iphone_code(self):
        prefix = "Payload/Arcade.app/"
        phoenix = b"GoToChinaBoss Phoenix.bin"
        dragoon = b"GoToEggManLandBoss SoloGaia/Dragoon/Scene.bin SoloGaia/Dragoon/Audio.bin"
        with TemporaryDirectory() as folder:
            app = Path(folder) / "code.ipa"
            for binary in [b"base", phoenix, dragoon, phoenix + dragoon]:
                with zipfile.ZipFile(app, "w") as archive:
                    archive.writestr(prefix + "Info.plist", plistlib.dumps({"CFBundleExecutable": "Arcade"}))
                    archive.writestr(prefix + "Arcade", binary)
                if phoenix in binary and dragoon in binary:
                    check_boss_code(app, phoenix=True, dragoon=True)
                else:
                    with self.assertRaises(ValueError):
                        check_boss_code(app, phoenix=True, dragoon=True)

    def test_arcade_selector_contains_all_base_stages_and_the_final_boss(self):
        text = (ROOT / "src/UnleashedRecomp/patches/arcade_native_catalog.h").read_text(encoding="utf-8")
        rows = re.findall(r'^\s*\{(\d+), (\d+), "(\w+)", "([^"]+)"', text, re.M)
        base = json.loads((ROOT / "arcade/stages.json").read_bytes())
        expected = [(i, stage["label"]) for c in base["countries"] for i, stage in enumerate(c["stages"])]
        self.assertIn(("2", "7", "GoToChinaBoss", "Dark Gaia Phoenix"), rows)
        self.assertEqual([(int(i), name) for _, i, seq, name in rows[:-2] if seq != "GoToChinaBoss"], expected)
        self.assertEqual(rows[-2:], [("8", "1", "GoToEggManLandBoss", "Egg Dragoon"),
                                     ("8", "2", "GoToDarkGaia", "Dark Gaia")])
        self.assertEqual(len({row[2] for row in rows}), 55)

    def test_boss_previews_only_replace_mod_atlas_and_gaia_background(self):
        base = entries(dragoon=True)
        full = entries(dragoon=True, previews=True)
        self.assertEqual(set(full) - set(base), {"SoloGaia/PhoenixLoading.dds", "SoloGaia/DragoonLoading.dds"})
        self.assertEqual({k for k in base if base[k] != full[k]},
                         {"mods/DayStageArcade/+WorldMap.ar.00", "mods/DayStageArcade/+WorldMap.arl",
                          "game/Loading/mat_loadinfo_bg_lb.dds"})

    def test_gaia_edges_preserve_interior(self):
        data = bytearray(128 + 231 * 130 * 8)
        data[:4], data[84:88] = b"DDS ", b"DXT1"
        data[12:20] = bytes.fromhex("080200009c030000")
        for y in range(130):
            start = 128 + 231 * 8 * y
            data[start+8:start+16] = bytes([y, 0, 1, 2, 0xe4, 1, 2, 3])
            data[start+1832:start+1840] = bytes([3, 2, 1, y, 0x1b, 4, 8, 12])
        fixed = cover_gaia_edges(bytes(data))
        self.assertEqual(fixed[:128], data[:128])
        for y in range(130):
            start = 128 + 231 * 8 * y
            self.assertEqual(fixed[start:start+8], bytes([y, 0, 1, 2, 0x1b, 64, 128, 192]))
            self.assertEqual(fixed[start+8:start+1840], data[start+8:start+1840])
            self.assertEqual(fixed[start+1840:start+1848], bytes([3, 2, 1, y, 0xe4, 16, 32, 48]))
        self.assertEqual(cover_gaia_edges(fixed), fixed)
        with self.assertRaises(ValueError):
            cover_gaia_edges(fixed[:-1])

    def test_preserve_day_atlas(self):
        atlas = bytearray(128 + 256 * 128 * 8)
        atlas[:4], atlas[84:88] = b"DDS ", b"DXT1"
        atlas[12:20] = bytes.fromhex("0002000000040000")
        result = install_tile(atlas, b"\xff" * (68 * 34 * 8))
        self.assertEqual(result[:128], atlas[:128])
        for row in range(128):
            start = 128 + row * 2048
            expected = bytearray(2048)
            if 68 <= row < 102:
                expected[1088:1624] = b"\xff" * 536
            self.assertEqual(result[start:start + 2048], expected)
        with self.assertRaises(ValueError):
            install_tile(atlas, b"")

        # Phoenix has a pure white placeholder in the two columns that
        # straddle the neighboring act. Keep the left pixel and divider.
        x = 128 + 68 * 2048 + 135 * 8
        atlas[x:x+8] = bytes.fromhex("ffff00000c0c0c0c")
        result = install_tile(atlas, bytes(68 * 34 * 8))
        self.assertEqual(result[x:x+8], bytes.fromhex("ffff00005c5c5c5c"))

    def test_unchanged_game_data_and_original_sounds(self):
        files = entries()
        self.assertEqual(len(files), 1573)
        for arch in ["BossDarkGaia1_1Run", "BossDarkGaia1_2Run", "BossDarkGaia1_3Run",
                     "BossDarkGaiaMoray", "BossFinalDarkGaia", "BossHydra", "SuperSonic"]:
            self.assertIn("game/" + arch + ".arl", files)
        self.assertIn("game/Sound/bgm_boss_last2.csb", files)
        self.assertEqual(files["save/SYS-DATA"], "d38076bf3be1467069ddd269db52019f0f2e6c2ed6de506b594a6f1d9e498ed2")
        self.assertFalse(any(n.endswith((".toml", ".mp4", ".log", ".py", ".pdb")) for n in files))

    def test_separate_dragoon_pack_preserves_every_base_asset(self):
        base = entries()
        full = entries(dragoon=True)
        self.assertEqual({k: full[k] for k in base}, base)
        self.assertEqual(set(full)-set(base), {
            "SoloGaia/Dragoon/Scene.bin", "SoloGaia/Dragoon/Audio.bin",
            "SoloGaia/Dragoon/bgm_boss_last2.csb"})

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
