"""Read the Sparkle records for Dragoon's cannons and Gaia's volcanic field.

The strings are byte-counted and padded to four bytes. These groups have a
single CParticle per emitter. Position and initial size are in asset units.
The two records named "smoke" in vulcan_imp00 have different materials.
"""
from pathlib import Path
import math
import re
import struct

GROUPS = (
    ("vulcan_bullet00", 1), ("vulcan_chage00", 8), ("vulcan_muzzle00", 25),
    ("vulcan_imp00", 6), ("ice_chage00", 8), ("ice_ball00", 12),
    ("ice_fire00", 8), ("ice_imp00", 8),
)


ATMOSPHERE = (
    ("prominence00", 7), ("prominence01", 6),
    ("particle00", 2), ("thunder00", 1),
)


def string_at(data, offset):
    end = offset + 1 + data[offset]
    if end > len(data):
        raise ValueError("Truncated particle string")
    return data[offset+1:end].decode("ascii"), (end+3) & ~3


def particles(raw: Path, group: str, prefix="boss_egb_"):
    data = (raw / f"{prefix}{group}.part-bin").read_bytes()
    if not data.startswith(b"\x07Sparkle\x07CEffect"):
        raise ValueError(f"Invalid Sparkle group {group}")
    offsets = [m.start() for m in re.finditer(b"\x0cEmitterChunk", data)] + [len(data)]
    for start, end in zip(offsets, offsets[1:]):
        name, record = string_at(data, start+20)
        count = struct.unpack_from("<I", data, record)[0]
        position = struct.unpack_from("<3f", data, record+20)
        chunk = data.index(b"\x0dParticleChunk", record, end)
        if data[chunk+16:chunk+26] != b"\x09CParticle":
            raise ValueError(f"Missing particle for {group} {name}")
        base = chunk+28
        life = struct.unpack_from("<f", data, base)[0]
        a, r, g, b = struct.unpack_from("<4I", data, base+92)
        size = struct.unpack_from("<3f", data, base+172)
        material, after = string_at(data, base+204)
        texture = ""
        if material == "spring":
            material, _ = string_at(data, after+128)
            source = (raw / (material+".p-mat-bin")).read_bytes()
            texture = re.search(rb"eff_[A-Za-z_0-9]+", source)[0].decode()
            if not (raw / (texture+".dds")).is_file():
                raise ValueError(f"Missing sprite {texture}")
        elif not (raw / (material+".model")).is_file():
            raise ValueError(f"Missing particle model {material}")
        if (not 0 < count <= 64 or not 0 < life <= 400000 or max(a, r, g, b) > 255
                or any(not math.isfinite(x) for x in (*position, *size))):
            raise ValueError(f"Invalid emitter {group} {name}")
        yield name, material, texture, (count, life, *position, *size, r/255, g/255, b/255, a/255)


def particle_pack(raw, textures, groups=GROUPS, prefix="boss_egb_"):
    result = bytearray()
    for group, count in groups:
        items = list(particles(raw, group, prefix))
        if len(items) != count:
            raise ValueError(f"Unexpected {group} layout")
        result += struct.pack("<I", count)
        for name, material, texture, values in items:
            if texture:
                textures[texture] = raw / (texture+".dds")
            key = ("ed/"+texture if texture else material).encode("ascii")
            result += struct.pack("<I", len(key)) + key + struct.pack("<I11f", *values)
    return result
