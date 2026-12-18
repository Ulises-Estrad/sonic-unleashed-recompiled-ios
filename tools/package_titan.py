"""Package the exact Arcade data from a fresh Windows release into the device IPA.

Run with Python 3.10+. The allowlist deliberately excludes PC settings, personal
saves, debug files and playtest recordings. A used profile fails the seed check.
"""

import argparse
import hashlib
import plistlib
from pathlib import Path, PurePosixPath
import shutil
import tempfile
import zipfile

from inject_userdata_into_ipa import inject, verify, validate_ios_bundle

MANIFEST = Path(__file__).resolve().parents[1] / "arcade" / "content.sha256"
FOLDERS = {"game", "update", "dlc", "patched", "save", "mods", "ArcadeMusic", "SoloGaia"}
OPTIONS = {"ModsDB.ini", "cpkredir.ini", "ArcadeCountryNames.dds"}


def entries(path=MANIFEST, *, dragoon=False, previews=False):
    result = {}
    lines = path.read_text(encoding="utf-8").splitlines()
    if dragoon:
        lines.extend(path.with_name("dragoon.sha256").read_text(encoding="utf-8").splitlines())
    for line in lines:
        digest, name = line.split("  ", 1)
        rel = PurePosixPath(name)
        if (len(digest) != 64 or len(bytes.fromhex(digest)) != 32 or name in result
                or not rel.parts or rel.as_posix() != name or ".." in rel.parts
                or ":" in name or "\\" in name or rel.is_absolute()
                or (rel.parts[0] not in FOLDERS and name not in OPTIONS)):
            raise ValueError(f"Invalid entry in {path}: {name}")
        result[name] = digest
    for asset in ("Titan.bin", "Finale.bin", "Studio.bin", "Audio.bin"):
        if "SoloGaia/" + asset not in result:
            raise ValueError(f"Missing {asset}")
    if dragoon:
        for asset in ("Scene.bin", "Audio.bin", "bgm_boss_last2.csb"):
            if "SoloGaia/Dragoon/" + asset not in result:
                raise ValueError(f"Missing Dragoon asset {asset}")
    if previews:
        # The optional pack also fixes the uncovered margins of the original
        # Dark Gaia background. Leave the base release manifest intact.
        names = {"mods/DayStageArcade/+WorldMap.ar.00", "mods/DayStageArcade/+WorldMap.arl",
                 "game/Loading/mat_loadinfo_bg_lb.dds",
                 "SoloGaia/PhoenixLoading.dds", "SoloGaia/DragoonLoading.dds"}
        for line in path.with_name("previews.sha256").read_text(encoding="ascii").splitlines():
            digest, name = line.split("  ", 1)
            if name not in names or len(digest) != 64 or len(bytes.fromhex(digest)) != 32:
                raise ValueError(f"Invalid boss preview entry: {name}")
            result[name] = digest
            names.remove(name)
        if names:
            raise ValueError("Incomplete boss preview manifest")
    return result


def check(source, destination=None, *, dragoon_pack=None):
    # The stage can be staged independently from the unmodified release.
    extra = dragoon_pack if dragoon_pack is not None else source
    previews = any((source / "SoloGaia" / f"{boss}Loading.dds").exists() for boss in ("Phoenix", "Dragoon"))
    content = entries(dragoon=dragoon_pack is not None or (source / "SoloGaia/Dragoon").exists(),
                      previews=previews)
    for name, expected in content.items():
        root = extra if name.startswith("SoloGaia/Dragoon/") else source
        path = root / name
        if path.is_symlink() or not path.resolve().is_relative_to(root.resolve()):
            raise ValueError(f"Expected a local file for {name}")
        if destination:
            target = destination / name
            target.parent.mkdir(exist_ok=True, parents=True)
            shutil.copyfile(path, target)
            path = target
        digest = hashlib.sha256()
        with path.open("rb") as stream:
            while block := stream.read(4 * 1024 * 1024):
                digest.update(block)
        if digest.hexdigest() != expected:
            raise ValueError(f"Expected the clean Windows archive version of {name}")
    print(f"Checked {len(content)} content files")


def stage_phoenix(pack: Path, destination: Path | None = None):
    """Check the optional local pack independently of the untouched Titan manifest."""
    if pack.is_symlink() or not pack.is_file():
        raise ValueError(f"Expected a regular Phoenix content file: {pack}")
    expected = (MANIFEST.parent / "phoenix.sha256").read_text(encoding="ascii").split()[0]
    if destination is not None:
        target = destination / "SoloGaia" / "Phoenix.bin"
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(pack, target)
        pack = target
    digest = hashlib.sha256()
    with pack.open("rb") as fp:
        while block := fp.read(4 * 1024 * 1024):
            digest.update(block)
    if digest.hexdigest() != expected:
        raise ValueError("Phoenix.bin differs from the checked playtest build")
    print("Verified SoloGaia/Phoenix.bin")


def check_boss_code(compiled_ipa, *, phoenix, dragoon):
    """Reject earlier binaries before staging gigabytes of game content."""
    if not phoenix and not dragoon:
        return
    with zipfile.ZipFile(compiled_ipa) as archive:
        prefix = validate_ios_bundle(archive)
        info = plistlib.loads(archive.read(prefix + "Info.plist"))
        code = archive.read(prefix + info["CFBundleExecutable"])
    for required, name, markers in (
        (phoenix, "Dark Gaia Phoenix", (b"GoToChinaBoss", b"Phoenix.bin")),
        (dragoon, "Egg Dragoon", (b"GoToEggManLandBoss", b"SoloGaia/Dragoon/Scene.bin", b"SoloGaia/Dragoon/Audio.bin")),
    ):
        if required and not all(marker in code for marker in markers):
            raise ValueError(f"The compiled iOS executable lacks {name} support")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("windows", type=Path)
    parser.add_argument("--dragoon-pack", type=Path, help="Root generated by build_dragoon.py")
    parser.add_argument("--compiled-ipa", type=Path)
    parser.add_argument("--output", type=Path)
    parser.add_argument("--phoenix", type=Path, help="Include the reviewed Phoenix.bin in SoloGaia")
    options = parser.parse_args()
    if not options.phoenix and (options.windows / "SoloGaia/Phoenix.bin").exists():
        options.phoenix = options.windows / "SoloGaia/Phoenix.bin"
    if not options.output and not options.compiled_ipa:
        check(options.windows, dragoon_pack=options.dragoon_pack)
        if options.phoenix:
            stage_phoenix(options.phoenix)
        return
    if not options.output or not options.compiled_ipa:
        parser.error("Provide both --compiled-ipa and --output to build for iLoader")
    check_boss_code(options.compiled_ipa, phoenix=options.phoenix is not None,
                    dragoon=options.dragoon_pack is not None or (options.windows / "SoloGaia/Dragoon").exists())
    with tempfile.TemporaryDirectory(prefix="arcade-") as temp:
        check(options.windows, Path(temp), dragoon_pack=options.dragoon_pack)
        if options.phoenix:
            stage_phoenix(options.phoenix, Path(temp))
        inject(options.compiled_ipa, Path(temp), options.output, 5)
    verify(options.output)


if __name__ == "__main__":
    main()
