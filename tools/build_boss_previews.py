"""Build the optional preview pack from local, HUD-free game captures.

Compile boss_preview.cpp using the engine thirdparty/stb directory as an
include path. Supply the clean mod, extracted WorldMap DDS files, and the
two video files. This tool writes a separate directory for local staging.
"""

import argparse
from pathlib import Path
import struct
import subprocess
import tempfile


def install_tile(atlas: bytes, tile: bytes) -> bytes:
    """Replace only PicIndex 8 at (544,272) in the day atlas."""
    if (atlas[:4] != b"DDS " or atlas[84:88] != b"DXT1" or
            struct.unpack_from("<II", atlas, 12) != (512, 1024) or
            len(atlas) != 128 + 256 * 128 * 8 or len(tile) != 68 * 34 * 8):
        raise ValueError("Expected 1024x512 BC1 atlas and 272x136 BC1 tile")
    data = bytearray(atlas)
    for y in range(34):
        start = 128 + (256 * (68 + y) + 136) * 8
        data[start:start + 68 * 8] = tile[y * 68 * 8:(y + 1) * 68 * 8]
    return bytes(data)


def main():
    parser = argparse.ArgumentParser()
    for arg in ("windows", "textures", "encoder", "phoenix", "dragoon", "output"):
        parser.add_argument("--" + arg, type=Path, required=True)
    parser.add_argument("--ffmpeg", default="ffmpeg")
    parser.add_argument("--phoenix-start", default="3.85")
    parser.add_argument("--dragoon-start", default="0.10")
    opt = parser.parse_args()
    base = Path("mods/DayStageArcade/+WorldMap")
    archive = bytearray((opt.windows / base.with_suffix(".ar.00")).read_bytes())
    listing = (opt.windows / base.with_suffix(".arl")).read_bytes()
    if (listing[:12] != struct.pack("<4sII", b"ARL2", 1, len(archive)) or
            listing[12:].lower() != b"\x14mat_stage_ss_011.dds"):
        raise ValueError("Expected the unmodified day arcade selector mod")
    table = bytearray(listing[12:])
    opt.output.mkdir(parents=True, exist_ok=False)
    folder = opt.output / "SoloGaia"
    folder.mkdir()
    rows = [("Phoenix", "031", opt.phoenix, opt.phoenix_start),
            ("Dragoon", "091", opt.dragoon, opt.dragoon_start)]
    with tempfile.TemporaryDirectory() as temp:
        work = Path(temp)
        for name, slot, video, timestamp in rows:
            for size in ("924x520", "272x136"):
                subprocess.run([opt.ffmpeg, "-v", "error", "-y", "-ss", timestamp, "-threads", "2",
                                "-i", video, "-an", "-vf", f"scale={size}:flags=lanczos",
                                "-frames:v", "1", "-pix_fmt", "rgba", "-f", "rawvideo",
                                work / f"{size}.rgba"], check=True)
            subprocess.run([opt.encoder, work / "924x520.rgba", folder / f"{name}Loading.dds",
                            work / "272x136.rgba", work / "tile.bc1"], check=True)
            filename = f"mat_stage_ss_{slot}.dds"
            data = install_tile((opt.textures / filename).read_bytes(), (work / "tile.bc1").read_bytes())
            key = filename.encode("ascii")
            offset = (len(archive) + 20 + len(key) + 1 + 63) // 64 * 64 - len(archive)
            head = struct.pack("<5I", len(data) + offset, len(data), offset, 0, 0) + key + b"\0"
            archive += head.ljust(offset, b"\0") + data
            table += bytes([len(key)]) + key
    (opt.output / base.parent).mkdir(parents=True)
    (opt.output / base.with_suffix(".ar.00")).write_bytes(archive)
    (opt.output / base.with_suffix(".arl")).write_bytes(struct.pack("<4sII", b"ARL2", 1, len(archive)) + table)


if __name__ == "__main__":
    main()
