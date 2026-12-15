"""Package the exact Arcade data from a fresh Windows release into the device IPA.

Run with Python 3.10+. The allowlist deliberately excludes PC settings, personal
saves, debug files and playtest recordings. A used profile fails the seed check.
"""

import argparse
import hashlib
from pathlib import Path, PurePosixPath
import shutil
import tempfile

from inject_userdata_into_ipa import inject, verify

MANIFEST = Path(__file__).resolve().parents[1] / "arcade" / "content.sha256"
FOLDERS = {"game", "update", "dlc", "patched", "save", "mods", "ArcadeMusic", "SoloGaia"}
OPTIONS = {"ModsDB.ini", "cpkredir.ini", "ArcadeCountryNames.dds"}


def entries(path=MANIFEST):
    result = {}
    for line in path.read_text(encoding="utf-8").splitlines():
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
    return result


def check(source, destination=None):
    content = entries()
    for name, expected in content.items():
        path = source / name
        if path.is_symlink() or not path.resolve().is_relative_to(source.resolve()):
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


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("windows", type=Path)
    parser.add_argument("--compiled-ipa", type=Path)
    parser.add_argument("--output", type=Path)
    options = parser.parse_args()
    if not options.output and not options.compiled_ipa:
        check(options.windows)
        return
    if not options.output or not options.compiled_ipa:
        parser.error("Provide both --compiled-ipa and --output to build for iLoader")
    with tempfile.TemporaryDirectory(prefix="arcade-") as temp:
        check(options.windows, Path(temp))
        inject(options.compiled_ipa, Path(temp), options.output, 5)
    verify(options.output)


if __name__ == "__main__":
    main()
