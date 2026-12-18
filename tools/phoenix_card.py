"""Sample BossCommon's Phoenix name scene for the native Chun-Nan stage."""

import struct
from pathlib import Path

import numpy as np


def card_frames(path: Path):
    # NYIF offsets are relative to nCPJ. All fields in the scene are big endian.
    blob = path.read_bytes()[0x28:]
    if blob[:4] != b"nCPJ":
        raise ValueError("Expected ui_boss_name.yncp")

    def word(p):
        return struct.unpack_from(">I", blob, p)[0]

    def scalar(p):
        return struct.unpack_from(">f", blob, p)[0]

    def string(p):
        start = word(p)
        return blob[start : blob.index(0, start)].decode()

    def lookup(count, target, stride):
        for i in range(word(count)):
            p = word(count + 8) + i * 8
            if string(p) == target:
                return word(count + 4) + stride * word(p + 4)
        raise ValueError(f"Missing boss title entry {target}")

    root = word(0x10)
    # A scene index points to a pointer table, while animation indices point
    # into a table of (node count, tracks) pairs.
    scene = word(lookup(root, "name_ev", 4))
    motion = lookup(scene + 0x34, "01_Anim", 8)
    if scalar(scene + 8) != 60 or scalar(scene + 16) != 180 or word(motion) != 3:
        raise ValueError("Unexpected Phoenix CSD timing")
    names = word(scene + 0x30)
    if not any(
        string(p) == "phoenix_shade" and word(p + 4) == 1 and word(p + 8) == 6
        for p in range(names, names + word(scene + 0x2C) * 12, 12)
    ):
        raise ValueError("Expected the Phoenix word group in name_ev/01_Anim")

    frames = np.arange(180)
    result = [bytearray() for _ in frames]

    def rgba(p):
        return np.frombuffer(blob, np.uint8, 4, p).astype(float) / 255

    def channel(p, color):
        # The blue fire repeats on individual staggered tracks. The text
        # uses independent fades on all four corners and a final slide.
        keys = word(p + 8) + 24 * np.arange(word(p + 4))
        times = np.array([word(k) for k in keys])
        values = np.array([rgba(k + 4) if color else scalar(k + 4) for k in keys])
        if len(keys) == 1:
            return values[0]
        time = frames
        if word(p) == 2:
            time = (time - times[0]) % (times[-1] - times[0]) + times[0]
        left = np.clip(np.searchsorted(times, time, side="right") - 1, 0, len(times) - 2)
        span = times[left + 1] - times[left]
        t = np.clip((time - times[left]) / span, 0, 1)
        a, b = values[left], values[left + 1]
        if color:
            return a + (b - a) * t[:, None]
        # The scalar channels in this motion use cubic Hermite keys.
        slope_out = np.array([scalar(k + 16) for k in keys])[left]
        slope_in = np.array([scalar(k + 12) for k in keys])[left + 1]
        return a + (b - a) * t**2 * (3 - 2 * t) + span * t * (1 - t) * (
            slope_out * (1 - t) - slope_in * t
        )

    size = np.array([1280, 720])
    for group in range(3):
        node = word(scene + 0x28) + group * 16
        casts, tree = word(node + 4), word(node + 12)
        tracks = word(word(motion + 4) + 8 * group + 4)

        def visit(index, parent, opacity):
            while index != 0xFFFFFFFF:
                # The siblings of '01' are the other night bosses.
                if group == 1 and index >= 8:
                    return
                cast = word(casts + index * 4)
                pose = word(cast + 0x30)
                mask, track = word(tracks + index * 8), word(tracks + index * 8 + 4)
                values = np.zeros((len(frames), 12, 4))
                for bit in range(1, 12):
                    color = bit >= 7
                    value = rgba(pose + bit * 4) if color else scalar(pose + bit * 4)
                    if mask & (1 << bit):
                        value = channel(track, color)
                        track += 12
                    values[:, bit, : 4 if color else 1] = value if color else np.expand_dims(value, -1)
                coords = values[:, :, 0]
                angle = np.deg2rad(coords[:, 3])
                c, s = np.cos(angle), np.sin(angle)
                local = np.zeros_like(parent)
                local[:, :2, 2] = coords[:, 1:3] * size
                local[:, 0, 0], local[:, 0, 1] = c * coords[:, 4], -s * coords[:, 5]
                local[:, 1, 0], local[:, 1, 1] = s * coords[:, 4], c * coords[:, 5]
                local[:, 2, 2] = 1
                matrix = parent @ local
                tint = values[:, 7].copy()
                if word(cast + 0x34) & 8:
                    tint[:, 3] *= opacity
                if word(cast + 4) == 1:
                    cell = word(word(cast + 0x40) + int(coords[0, 6]) * 4)
                    region = word(scene + 0x20) + 20 * cell
                    sheet = word(region)
                    if sheet != int(group == 1):
                        raise ValueError("Unexpected boss title sheet")
                    uv = np.array(struct.unpack_from(">4f", blob, region + 4))
                    rect = np.array(struct.unpack_from(">8f", blob, cast + 12)).reshape(4, 2)
                    pos = matrix[:, :2, :2] @ (rect * size).T + matrix[:, :2, 2:3]
                    corners = np.rint(np.clip(values[:, 8:] * tint[:, None], 0, 1) * 255).astype("u1")
                    for i in np.flatnonzero(np.any(corners[:, :, 3], axis=1)):
                        result[i] += struct.pack("<I", sheet)
                        for j in range(4):
                            result[i] += struct.pack(
                                "<4f4s", *pos[i, :, j], uv[j & 2], uv[1 + 2 * (j % 2)], corners[i, j].tobytes()
                            )
                child = word(tree + 8 * index)
                if child != 0xFFFFFFFF:
                    visit(child, matrix, tint[:, 3])
                index = word(tree + 8 * index + 4)

        visit(word(node + 8), np.tile(np.eye(3), (len(frames), 1, 1)), 1.0)

    return result
