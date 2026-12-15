"""Rebuild the M8_11_1 finale from extracted files, including seven original sound cues."""

import argparse
import base64
import hashlib
import io
import json
import re
import struct
import subprocess
import xml.etree.ElementTree as ET
from pathlib import Path

import imageio_ffmpeg
import numpy as np
from build_crossworlds_music import CueTable
from PIL import Image
from scipy.ndimage import gaussian_filter1d
from scipy.spatial.transform import Rotation


def sha(f):
    return hashlib.sha256(f.read_bytes()).hexdigest()


def bones(k):
    # The model stores a list of offsets to named bones in skeleton order.
    model = {
        "perfect": "BossFinalDarkGaia/em_boss_las2_body",
        "super": "SuperSonic/SuperSonicRoot",
        "ev": "ending/SuperSonicEVRoot",
    }[k]
    blob = (ex / (model + ".model")).read_bytes()
    pos = 32 if blob[7] == 4 else 16
    raw = blob[24:]

    def u(i):
        return struct.unpack_from(">I", raw, i)[0]

    def label(p):
        return raw[p : raw.index(0, p)].decode()

    return [label(u(u(i) + 4)) for i in range(u(pos + 4), u(pos + 4) + 4 * u(pos), 4)]


def pack(x):
    return base64.b64encode(x).decode()


def anim(f, names):
    b = f.with_suffix(".glb").read_bytes()
    sz = struct.unpack_from("<I", b, 12)[0]
    a = json.loads(b[20 : 20 + sz])
    bin = b[28 + sz :]

    def acc(i):
        ac = a["accessors"][i]
        view = a["bufferViews"][ac["bufferView"]]
        x = np.frombuffer(
            bin,
            {5126: "<f4", 5122: "<i2"}[ac["componentType"]],
            ac["count"] * {"SCALAR": 1, "VEC3": 3, "VEC4": 4}[ac["type"]],
            view.get("byteOffset", 0) + ac.get("byteOffset", 0),
        )
        return (x / 32767).astype("f") if ac["componentType"] == 5122 else x

    nodes = a["nodes"]
    tracks = []
    duration = 0
    raw = f.read_bytes()
    ref = raw.find(b"Reference\0", struct.unpack_from(">I", raw, 0xB4)[0])
    pairs = [
        (u.start(), u.group()[:-1].decode())
        for u in re.finditer(rb"[a-zA-Z_][A-Za-z_0-9@]+\0", raw)
        if u.start() % 16 == 0
    ]
    ri = next((i for i, u in enumerate(pairs) if u[0] == ref), None)
    if ri is not None:
        while ri > 0 and pairs[ri][0] - pairs[ri - 1][0] in (32, 48, 64):
            ri -= 1
    labels = [u[1] for u in pairs[ri:]] if ri is not None else []
    for nd in nodes:
        if nd["name"].replace("@LT", "") in names:
            nd["name"] = nd["name"].replace("@LT", "")
    an = a["animations"][0]
    for ch in an["channels"]:
        target = ch["target"]
        name = nodes[target["node"]]["name"] if target["node"] < len(nodes) else ""
        path = target["path"]
        if labels and "m8_11_1_" in f.name:
            j = target["node"]
            if j >= len(labels):
                continue
            name = labels[j]
            if name in ("Root", "em_boss_las1_body"):
                name = names[0]
            if name.replace("@LT", "") in names:
                name = name.replace("@LT", "")
        if name not in names:
            continue
        samp = an["samplers"][ch["sampler"]]
        time = acc(samp["input"])
        data = acc(samp["output"])
        duration = max(duration, float(time[-1]))
        tracks.append([names.index(name), path, pack(time), pack(data)])
    return nodes, dict(duration=duration, tracks=tracks)


def track(w, k):
    names = bones(w)
    nodes, clip = anim(root / ("m8_11_1_" + k + ".anm.hkx"), names)
    assert abs(clip["duration"] * 30 - 254) < 0.001
    parents = {j: i for i, x in enumerate(nodes) for j in x.get("children", [])}
    order = [
        next(i for i, x in enumerate(nodes) if x["name"] == name) for name in names
    ]
    parent = [order.index(parents[j]) if j in parents else -1 for j in order]
    frames = np.zeros((255, len(names), 10), "f")
    frames[:] = [
        nodes[j].get("translation", [0] * 3)
        + nodes[j].get("rotation", [0, 0, 0, 1])
        + nodes[j].get("scale", [1] * 3)
        for j in order
    ]
    arr = lambda x: np.frombuffer(base64.b64decode(x), "<f4")
    for i, kind, t, v in clip["tracks"]:
        off = {"translation": 0, "rotation": 3, "scale": 7}[kind]
        time = arr(t)
        vals = arr(v).reshape(len(time), -1).copy()
        if kind == "rotation":
            for j in range(1, len(time)):
                if vals[j] @ vals[j - 1] < 0:
                    vals[j] *= -1
        for h, y in enumerate(vals.T):
            frames[:, i, off + h] = np.interp(np.arange(255) / 30, time, y)
    worlds = np.zeros((255, len(names), 4, 4))
    worlds[:, :, :3, :3] = (
        Rotation.from_quat(frames[:, :, 3:7].reshape(-1, 4))
        .as_matrix()
        .reshape(255, -1, 3, 3)
        * frames[:, :, None, 7:]
    )
    worlds[:, :, 3, 3] = 1
    worlds[:, :, :3, 3] = frames[:, :, :3]
    for i, j in enumerate(parent):
        assert j < i
        if j >= 0:
            worlds[:, i] = worlds[:, j] @ worlds[:, i]
    return names, parent, frames, worlds


def cue(t, j, k="name"):
    p = struct.unpack_from(">I", t.bank, 12)[0] + 8 + t.value(j, k)
    return t.bank[p : t.bank.index(0, p)].decode(errors="replace")


def readSFX(index):
    wave = CueTable(elements.blob(index, "data"))
    raw = b""
    for i in range(len(wave.rows)):
        b = wave.blob(i, "data")
        pcm = subprocess.run(
            [
                imageio_ffmpeg.get_ffmpeg_exe(),
                "-loglevel",
                "error",
                "-f",
                "adx",
                "-i",
                "-",
                "-f",
                "f32le",
                "-ar",
                "48000",
                "-ac",
                "2",
                "-",
            ],
            input=b,
            stdout=subprocess.PIPE,
            check=True,
        ).stdout
        raw += pcm
    return np.frombuffer(raw, "<f4").reshape(-1, 2)


names = [
    "eff_boss_afr_circle1",
    "supersonic_forceaura01",
    "eff_boss_chn_shockwave",
    "eff_common_dot1",
    "eff_comon_circle01",
    "evrt_whitegrade",
]


def pixels():
    for name in names:
        f = root / (name + ".dds")
        im = Image.open(f).convert("RGBA")
        yield name, im


def textures():
    p = d / "Titan.bin"
    old = (ex / "Titan.bin").read_bytes()
    v, n = struct.unpack_from("<II", old)
    assert v == 108
    if all(k.encode() in old for k in names):
        return
    assert all(k.encode() not in old for k in names)
    data = bytearray(struct.pack("<II", v, n + len(names)))
    for name, im in pixels():
        data += (
            struct.pack("<I", len(name))
            + name.encode()
            + struct.pack("<II", *im.size)
            + im.tobytes()
        )
    p.write_bytes(data + old[8:])
    assert p.read_bytes().endswith(old[8:])
    print(n, p.stat().st_size, sha(p))


def main():
    global ex, root, d, elements
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("source", type=Path)
    ap.add_argument("output", type=Path)
    args = ap.parse_args()
    ex = args.source
    root = ex / "ending"
    d = args.output
    d.mkdir(parents=True, exist_ok=True)
    if any((d / n).exists() for n in ("Titan.bin", "Finale.bin")):
        ap.error("Choose an empty output folder")
    textures()
    xml = ET.parse(next(root.glob("*_se.inspire_resource.xml")))
    triggers = {
        int(c.findtext("ResourceID")): (
            float(c.findtext("Frame/Start")),
            float(c.findtext("Frame/End")),
        )
        for c in xml.findall(".//Trigger")
    }
    rawcam = next(root.glob("*.cam-anim")).read_bytes()[24:]
    cams = [struct.unpack_from(">18f", rawcam, i) for i in (44, 124)]
    assert (
        [(c[1], c[2]) for c in cams]
        == [triggers[5], triggers[6]]
        == [(0, 75), (75, 254)]
    )
    bank = CueTable((root / "ev_m8_11_1.csb").read_bytes())
    cues, synth, elements = [CueTable(bank.blob(i, "utf")) for i in (1, 2, 3)]
    mix = np.zeros((254 * 1600, 2), "f")
    ids = {
        c.findtext("ID"): list(c.find("Param").itertext())
        for c in xml.findall(".//Resource")
        if c.findtext("Type") == "CriAudioData"
    }
    # Cue indices and wave indices are separate tables in the original CRI event bank.
    waves = {
        "m8_11_1_02": 10,
        "m8_11_1_02b": 11,
        "00_magmaamb": 6,
        "m811_1_drkg_mv": 8,
        "m811_1_parapara": 9,
        "m8_11_1_04": 12,
        "super_fly_stedy": 4,
    }
    for key, params in ids.items():
        name = params[1]
        ix = waves[name]
        assert cue(cues, int(params[2])) == name
        assert name in cue(elements, ix) or name == "00_magmaamb"
        start, end = triggers[int(key)]
        pcm = readSFX(ix)
        n = round(1600 * start)
        if end:
            frames = int(1600 * (end - start))
            if len(pcm) < frames and name in ("00_magmaamb", "super_fly_stedy"):
                # Use a crossfade on looping ambience.
                pad = pcm
                while len(pcm) < frames:
                    ramp = np.linspace(0, 1, 2400)[:, None]
                    pcm = np.concatenate(
                        [
                            pcm[:-2400],
                            pcm[-2400:] * (1 - ramp) + pad[:2400] * ramp,
                            pad[2400:],
                        ]
                    )
            pcm = pcm[:frames]
        pcm = pcm[: len(mix) - n]
        gain = 0.45 * 0.209 * 0.829 if name == "00_magmaamb" else 1.0
        mix[n : n + len(pcm)] += gain * pcm
        print(
            key,
            name,
            start,
            ix,
            round(len(pcm) / 48000, 3),
            round(float(np.max(np.abs(pcm))), 3),
        )
    mix[:3200] *= np.linspace(0, 1, 3200)[:, None]
    mix[-24000:] *= np.linspace(1, 0, 24000)[:, None]
    mix *= min(2.0, 0.95 / max(0.001, np.max(abs(mix))))
    assert np.max(np.abs(mix)) > 0.15
    print("event rms", 20 * np.log10(np.mean(mix**2) ** 0.5))
    pcm = np.rint(mix * 32767).astype("<i2").tobytes()
    f = io.BytesIO()

    def num(*v):
        f.write(struct.pack("<" + "I" * len(v), *v))

    def text(x):
        num(len(x.encode()))
        f.write(x.encode())

    num(8111, 255)
    for c in cams:
        f.write(struct.pack("<8f", *c[4:7], *c[10:13], c[13], c[16]))
    for w, k, target in [("perfect", "DGB", "perfect"), ("ev", "SS", "super")]:
        names, par, frames, worlds = track(w, k)
        targetnames = bones(target)
        if w == "ev":
            # Close shot. The compressed root has small alternating errors which are
            # magnified when the camera is one unit away. Filter world translation
            # only, then express the correction in the animated parent's frame.
            hip = names.index("Hips")
            position = worlds[:, hip, :3, 3]
            delta = (
                gaussian_filter1d(position[75:], 1.15, axis=0, mode="nearest")
                - position[75:]
            )
            weight = np.clip((np.arange(75, 255) - 140) / 12, 0, 1)
            frames[75:, hip, :3] += (
                np.linalg.solve(worlds[75:, par[hip], :3, :3], delta[:, :, None])[
                    :, :, 0
                ]
                * weight[:, None]
            )
            # Keep the playable variant's facial bind pose for its different face rig.
            nodes, _ = anim(ex / "SuperSonic/SSonic_idle.anm.hkx", targetnames)
            jnames = [x["name"] for x in nodes]
            order = [jnames.index(name) for name in targetnames]
            parents = {j: i for i, x in enumerate(nodes) for j in x.get("children", [])}
            mapping = {
                "SuperSonicRoot": "SuperSonicEVRoot",
                "Sonic_body": "Model_Body",
                "Sonic_Cloth": "Model_Cloth",
                "Sonic_Foot": "Model_Foot",
                "Sonic_Eyelid": "Model_Eyelid",
                "Sonic_Mouth": "Model_Mouth",
                "BrowA_C@LT": "Brow_C",
                "BrowA_L@LT": "Brow1_L",
                "BrowA_R@LT": "Brow1_R",
            }
            targets = np.zeros((255, len(order), 10), "f")
            for i, j in enumerate(order):
                name = targetnames[i]
                ev = mapping.get(name, name)
                nd = nodes[j]
                targets[:, i] = (
                    nd.get("translation", [0] * 3)
                    + nd.get("rotation", [0, 0, 0, 1])
                    + nd.get("scale", [1] * 3)
                )
                if ev not in names:
                    continue
                index = names.index(ev)
                parent = nodes[parents[j]]["name"] if j in parents else None
                old = names[par[index]] if par[index] >= 0 else None
                if mapping.get(parent, parent) != old:
                    print("retarget", name, parent, old)
                    continue
                targets[:, i] = frames[:, index]
            frames = targets
        else:
            assert names == targetnames
        assert (
            np.isfinite(frames).all()
            and np.min(np.linalg.norm(frames[:, :, 3:7], axis=2)) > 0.95
        )
        num(len(targetnames))
        for name in targetnames:
            text(name)
        f.write(frames.astype("<f4").tobytes())
    num(len(pcm) // 2)
    f.write(pcm)
    file = d / "Finale.bin"
    file.write_bytes(f.getvalue())
    print("Finale.bin", sha(file))


if __name__ == "__main__":
    main()
