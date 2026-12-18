"""Unpack only the Dragoon source files into a new working directory."""
import argparse
from pathlib import Path
import shutil
import struct
import subprocess
from tempfile import TemporaryDirectory
from xml.sax.saxutils import quoteattr

from build_dragoon import CLIPS


def entries(data):
    if struct.unpack_from("<3I", data) != (0, 16, 20):
        raise ValueError("Expected an unpacked Sonic archive")
    pos = 16
    while pos < len(data):
        step, size, offset = struct.unpack_from("<3I", data, pos)
        if offset <= 20 or offset + size > step or pos + step > len(data):
            raise ValueError(f"Invalid archive entry at {pos}")
        name = data[pos + 20:data.index(0, pos + 20, pos + offset)].decode()
        if name in ("", ".", "..") or any(c in name for c in "/\\:"):
            raise ValueError(f"Invalid archive name {name!r}")
        yield name, data[pos+offset:pos+offset+size]
        pos += step


def prepare(game, output, unpack, havok):
    output.mkdir(parents=True)
    raw = output / "raw"
    with TemporaryDirectory(dir=output) as stage:
        tmp = Path(stage)

        def extract(path, directory):
            directory.mkdir(exist_ok=True, parents=True)
            decoded = tmp / "archive.ar"
            subprocess.run([unpack, path, decoded], check=True)
            for name, data in entries(decoded.read_bytes()):
                (directory / name).write_bytes(data)

        extract(game / "BossCommon.ar.00", output / "title")
        extract(game / "#BossEggDragoon.ar.00", raw)
        for i in range(7):
            extract(game / f"BossEggDragoon.ar.{i:02}", raw)
        # Terrain emitters, models and materials are in 00, textures in 01.
        for i in range(2):
            extract(game / f"BossFinalDarkGaia.ar.{i:02}", output / "Gaia")
        extract(game / "SuperSonic.ar.00", output / "SuperSonic.ar")
        extract(game / "EvilSonic.ar.00", output / "EvilSonic.ar")
        for lang in ("English", "Japanese"):
            extract(game / "voices" / lang / "EvilSonic.ar.00", output / lang)
        for name, data in entries((game / "Packed/BossEggDragoon/Stage.pfd").read_bytes()):
            if name.startswith("tg-") and name.endswith(".ar"):
                (tmp / name).write_bytes(data)
                extract(tmp / name, output / "packed" / name)
        (output / "full").mkdir()
        for filename in ("bgm_boss_night_egg.csb", "vs_boss_eggman_robo_e.cpk",
                         "vs_boss_eggman_robo_j.cpk", "vs_boss_evil_e.cpk", "vs_boss_evil_j.cpk"):
            shutil.copyfile(game / "Sound" / filename, output / "full" / filename)

        # The converter reads and rewrites a configuration beside itself.
        # Run an isolated copy so a user's tool preferences are never changed.
        local = tmp / havok.name
        shutil.copy2(havok, local)
        shutil.copytree(havok.parent / "modules", tmp / "modules")

        def convert(skeleton, clips):
            config = ('<common generate-log="false" verbosity="0"/>\n'
                      '<hk_to_gltf><animation sample-rate="30" scale-type="NONE"/>'
                      f'<skeleton skeleton-path={quoteattr((raw/skeleton).as_posix())} visualize="false"/>'
                      '<scene units="METER" up-axis="Y+" forward-axis="Z+" right-handed="true"/>'
                      '</hk_to_gltf>')
            local.with_suffix(".config").write_text(config, encoding="utf-8")
            files = [raw / (key + ".anm.hkx") for key in clips]
            subprocess.run([local, "hk_to_gltf", *files], cwd=tmp, check=True)
            for clip in files:
                if not clip.with_suffix(".glb").is_file():
                    raise ValueError(f"Conversion did not produce {clip.with_suffix('.glb')}")

        convert("em_boss_egb_body.skl.hkx", ["egb_" + name for name in CLIPS])
        convert("em_eggman.skl.hkx", ["eggman_egb_boss_wait"])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path, help="Extracted GameData/game directory")
    parser.add_argument("output", type=Path)
    parser.add_argument("--x-decompress", required=True, type=Path)
    parser.add_argument("--havok-toolset", required=True, type=Path)
    args = parser.parse_args()
    if args.output.exists():
        parser.error("Choose a new output directory")
    prepare(args.game.resolve(), args.output.resolve(), args.x_decompress.resolve(strict=True),
            args.havok_toolset.resolve(strict=True))


if __name__ == "__main__":
    main()
