"""Download Arcade for iLoader or Windows and verify every release part. Python 3.9+."""

import argparse
import hashlib
import json
from pathlib import Path
import re
import time
from urllib.request import urlopen


BASE = "https://github.com/Ulises-Estrad/sonic-unleashed-recompiled-ios/releases/download/"
RELEASES = {"ios": "v1.0.19-titan.3", "windows": "v1.0.19-titan.3"}
NAMES = {"ios": "Arcade-iOS-1.0.19-Titan.3.ipa", "windows": "Arcade-Windows-1.0.19-Titan.3.7z"}
BLOCK = 4 * 1024 * 1024


def read_manifest(folder, platform, offline):
    name = NAMES[platform]
    filename = name + ".manifest.json"
    local = folder / filename
    if local.exists() or offline:
        manifest = json.loads(local.read_bytes())
    else:
        with urlopen(f"{BASE}{RELEASES[platform]}/{filename}", timeout=45) as response:
            manifest = json.loads(response.read(65536))
    if manifest["original_name"] != name or not manifest["parts"]:
        raise ValueError("Wrong or empty manifest")
    if not re.fullmatch("[0-9a-f]{64}", manifest["sha256"]):
        raise ValueError("Invalid checksum")
    suffix = ".part" if platform == "ios" else "."
    for index, part in enumerate(manifest["parts"], 1):
        if part["name"] != f"{name}{suffix}{index:03d}" or not 0 < part["size"] < 2**31:
            raise ValueError(f"Invalid part {index}")
    if sum(part["size"] for part in manifest["parts"]) != manifest["size"]:
        raise ValueError("Incorrect total size")
    return manifest


def append_part(folder, platform, part, output, offline):
    path = folder / part["name"]
    local = path.exists() or offline
    start = output.tell()
    for attempt in range(3):
        output.seek(start)
        output.truncate()
        digest = hashlib.sha256()
        try:
            url = f"{BASE}{RELEASES[platform]}/{part['name']}"
            with (path.open("rb") if local else urlopen(url, timeout=120)) as stream:
                while chunk := stream.read(BLOCK):
                    if output.tell() + len(chunk) - start > part["size"]:
                        raise ValueError(f"Unexpected data in {path.name}")
                    output.write(chunk)
                    digest.update(chunk)
            if output.tell() - start != part["size"] or digest.hexdigest() != part["sha256"]:
                raise OSError(f"Checksum failed for {path.name}")
            return
        except OSError:
            if local or attempt == 2:
                raise
            time.sleep(2 ** attempt)


def download(folder, platform, offline=False):
    folder.mkdir(parents=True, exist_ok=True)
    destination = folder / NAMES[platform]
    if destination.exists():
        raise FileExistsError(f"Already exists: {destination}")
    manifest = read_manifest(folder, platform, offline)
    # Create exclusively. An interrupted operation never replaces a prior copy.
    with destination.open("xb+") as output:
        try:
            for part in manifest["parts"]:
                print("Checking" if offline else "Fetching", part["name"], flush=True)
                append_part(folder, platform, part, output, offline)
            output.seek(0)
            digest = hashlib.sha256()
            while chunk := output.read(BLOCK):
                digest.update(chunk)
            if output.tell() != manifest["size"] or digest.hexdigest() != manifest["sha256"]:
                raise ValueError("Final file does not match the release")
        except BaseException:
            output.close()
            destination.unlink()
            raise
    print("Verified", destination)
    print("Open the IPA in iLoader." if platform == "ios" else "Extract with 7-Zip into a new folder.")
    return destination


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("platform", nargs="?", choices=NAMES, default="ios")
    parser.add_argument("--folder", type=Path, default=Path(__file__).resolve().parent)
    parser.add_argument("--offline", action="store_true", help="Use downloaded release parts only")
    args = parser.parse_args()
    download(args.folder, args.platform, args.offline)
