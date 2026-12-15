"""Stage and verify self-contained Unleashed Recompiled iOS game data."""

from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import shutil
import zipfile


DIRECTORIES = ("game", "update", "dlc", "patched", "save")
REQUIRED_FILES = (
    "game/default.xex",
    "game/shader.ar",
    "update/default.xexp",
    "patched/default.xex",
    "save/SYS-DATA",
)
MANIFEST_NAME = "BundledGameData-manifest.json"


def digest_file(path: Path) -> str:
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def validate_source(source: Path) -> None:
    for directory in DIRECTORIES:
        if not (source / directory).is_dir():
            raise ValueError(f"Missing game-data directory: {source / directory}")
    for name in REQUIRED_FILES:
        if not (source / name).is_file():
            raise ValueError(f"Missing required game-data file: {source / name}")


def stage(source: Path, app: Path) -> None:
    source = source.resolve()
    app = app.resolve()
    validate_source(source)

    destination = app / "GameData"
    if destination.exists():
        raise ValueError(f"Refusing to overwrite existing bundled data: {destination}")

    manifest: dict[str, str] = {}
    for directory in DIRECTORIES:
        source_directory = source / directory
        for source_file in sorted(path for path in source_directory.rglob("*") if path.is_file()):
            relative = source_file.relative_to(source)
            destination_file = destination / relative
            destination_file.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(source_file, destination_file)
            manifest[relative.as_posix()] = digest_file(destination_file)

    if not manifest:
        raise ValueError("No game data was staged")

    (app / MANIFEST_NAME).write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"Bundled {len(manifest)} verified files in {destination}")


def verify_ipa(ipa: Path) -> None:
    with zipfile.ZipFile(ipa) as archive:
        app_roots = {
            name.split("/", 2)[1]
            for name in archive.namelist()
            if name.startswith("Payload/") and name.count("/") >= 2 and ".app/" in name
        }
        if len(app_roots) != 1:
            raise ValueError(f"Expected one app bundle in IPA, found: {sorted(app_roots)}")

        prefix = f"Payload/{next(iter(app_roots))}/"
        manifest = json.loads(archive.read(prefix + MANIFEST_NAME))
        if not manifest:
            raise ValueError("Bundled game-data manifest is empty")

        for name, expected in manifest.items():
            with archive.open(prefix + "GameData/" + name) as stream:
                actual = hashlib.file_digest(stream, "sha256").hexdigest()
            if actual != expected:
                raise ValueError(f"IPA game-data mismatch: {name}")

    print(f"IPA verified: {len(manifest)} bundled files match the SHA-256 manifest")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path)
    parser.add_argument("--app", type=Path)
    parser.add_argument("--verify-ipa", type=Path)
    args = parser.parse_args()

    if args.verify_ipa:
        verify_ipa(args.verify_ipa)
    elif args.source and args.app:
        stage(args.source, args.app)
    else:
        parser.error("Use --source with --app, or --verify-ipa")


if __name__ == "__main__":
    main()
