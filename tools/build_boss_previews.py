"""Build the optional preview pack from local, HUD-free game captures.

Compile boss_preview.cpp using the engine thirdparty/stb directory as an
include path. Supply the clean mod, both captures and the extracted DDS
files (WorldMap atlases and Loading/mat_loadinfo_bg_lb.dds) in --textures.
This tool writes a separate directory for local staging.
"""

import argparse
from pathlib import Path
import struct
import subprocess
import tempfile


def install_tile(atlas: bytes, tile: bytes) -> bytes:
    """Replace PicIndex 8, the 270 x 135 rectangle at (542,272)."""
    if (atlas[:4] != b"DDS " or atlas[84:88] != b"DXT1" or
            struct.unpack_from("<II", atlas, 12) != (512, 1024) or
            len(atlas) != 128 + 256 * 128 * 8 or len(tile) != 68 * 34 * 8):
        raise ValueError("Expected 1024x512 BC1 atlas and 272x136 BC1 tile")
    data = bytearray(atlas)
    for y in range(34):
        start = 128 + (256 * (68 + y) + 135) * 8
        # The first two texels share a BC1 block with the previous act.
        # Keep its endpoints, left texel and separator intact. Extend the
        # dark edge over the two remaining placeholder texels on each row.
        a, b = struct.unpack_from("<HH", atlas, start)
        dark = int(a > b)
        for line in range(4):
            i = start + 4 + line
            data[i] = (data[i] & 15) | (dark * 0x50)
        # 67 full blocks finish at x=811. Leave the next gutter alone.
        data[start + 8:start + 68 * 8] = tile[y * 544:y * 544 + 536]
    return bytes(data)


def cover_gaia_edges(texture: bytes) -> bytes:
    """Extend the original 916px LCD treatment through both 4px margins."""
    if (len(texture) != 128 + 231 * 130 * 8 or texture[:4] != b"DDS " or
            texture[84:88] != b"DXT1" or struct.unpack_from("<II", texture, 12) != (520, 924)):
        raise ValueError("Expected the decompressed 924x520 BC1 Dark Gaia background")
    data = bytearray(texture)
    for row in range(130):
        # Mirror the nearest dimmed BC1 block, including the tutorial fade.
        # Only the four 2-bit selectors on each line need to change order.
        for edge, neighbor in ((0, 1), (230, 229)):
            base = 128 + row * 231 * 8
            dst, src = base + edge * 8, base + neighbor * 8
            data[dst:dst+4] = texture[src:src+4]
            for k in range(4, 8):
                v = texture[src+k]
                data[dst+k] = (v >> 6) | ((v >> 2) & 12) | ((v << 2) & 48) | ((v & 3) << 6)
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
    gaia = opt.output / "game/Loading/mat_loadinfo_bg_lb.dds"
    gaia.parent.mkdir(parents=True)
    gaia.write_bytes(cover_gaia_edges((opt.textures / gaia.name).read_bytes()))
    rows = [("Phoenix", "031", opt.phoenix, opt.phoenix_start),
            ("Dragoon", "091", opt.dragoon, opt.dragoon_start)]
    with tempfile.TemporaryDirectory() as temp:
        work = Path(temp)
        for name, slot, video, timestamp in rows:
            for size in ("924x520", "272x136"):
                scale = ("scale=268:135:flags=lanczos,format=rgba,pad=272:136:0:0:black"
                         if size == "272x136" else "scale=924:520:flags=lanczos")
                subprocess.run([opt.ffmpeg, "-v", "error", "-y", "-ss", timestamp, "-threads", "2",
                                "-i", video, "-an", "-vf", scale,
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
