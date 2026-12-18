"""Bake the owner's extracted Chun-Nan night stage and Arcade rigs into a private runtime pack.

Input dirs: BossPhoenix, tg-*, game/SuperSonic, game/CmnChina, game/CmnAct_China.
Convert chn_boss_*.anm.hkx alongside their originals using em_boss_chn.skl.hkx,
Y up, +Z forward, right handed, meters, 30 Hz, no root or helper bones.
"""

import argparse
import io
import json
import math
import re
import struct
import subprocess
from collections import defaultdict
from pathlib import Path

import imageio_ffmpeg
import numpy as np
from PIL import Image
from scipy.ndimage import distance_transform_edt, gaussian_filter, label
from scipy.spatial.transform import Rotation
from build_crossworlds_music import CueTable
from phoenix_card import card_frames


def u(data, offset):
    return struct.unpack_from(">I", data, offset)[0]


def text(data, offset):
    return data[offset : data.index(0, offset)].decode()


def ptrs(data, offset):
    count, table = struct.unpack_from(">II", data, offset)
    return struct.unpack_from(f">{count}I", data, table)


def skeleton(path):
    data = path.read_bytes()[24:]
    bones = ptrs(data, 16)
    names = [text(data, u(data, i + 4)) for i in bones]
    parents = [struct.unpack_from(">i", data, i)[0] for i in bones]
    inv = np.frombuffer(data, ">f4", len(names) * 16, u(data, 24)).astype("f").reshape(-1, 4, 4)
    return names, parents, inv


def geometry(file):
    raw = file.read_bytes()
    version = u(raw, 4)
    assert version in (2, 4, 5), file
    data = raw[24:]
    for group in (ptrs(data, 0) if version == 5 else [0]):
        batches = [(slot, ptrs(data, group + slot * 8)) for slot in range(3)]
        # Version 5 stores special materials after the three ordinary slots.
        # The courtyard's entire water mesh lives in this named subtable.
        if version == 5 and file.suffix == ".terrain-model":
            for i, name in enumerate(ptrs(data, group + 24)):
                if text(data, name) != "water":
                    continue
                count = u(data, u(data, u(data, group + 32) + 4 * i))
                table = u(data, u(data, group + 36) + 4 * i)
                batches.append((1, struct.unpack_from(f">{count}I", data, table)))
        for slot, parts in batches:
            for part in parts:
                mat, count, indices, n, stride, vertex, elements, nb, remap = struct.unpack_from(
                    ">9I", data, part
                )
                attributes = {}
                while True:
                    _, offset, kind, _, usage, layer, _ = struct.unpack_from(">HHIBBBB", data, elements)
                    if kind == 0xFFFFFFFF:
                        break
                    elements += 12
                    if usage == 5 and layer == 1:
                        usage = 15
                    elif layer or usage not in [0, 1, 2, 3, 5]:
                        continue
                    if usage in [1, 2] and (file.suffix == ".terrain-model" or version != 5):
                        continue
                    if usage == 3 and kind == 0x2A2190:
                        packed = np.ndarray((n,), ">u4", data, vertex + offset, (stride,)).astype("i4")
                        attributes[usage] = np.column_stack(
                            [
                                ((packed << (32 - at - bits)) >> (32 - bits)) / float((1 << (bits - 1)) - 1)
                                for at, bits in [(0, 11), (11, 11), (22, 10)]
                            ]
                        )
                        continue
                    dtype, width = {
                        0x2A23B9: (">f4", 3),
                        0x2C23A5: (">f4", 2),
                        0x1A2386: ("u1", 4),
                        0x1A2086: ("u1", 4),
                        0x2C235F: (">f2", 2),
                    }[kind]
                    attributes[usage] = np.ndarray(
                        (n, width), dtype, data, vertex + offset, (stride, np.dtype(dtype).itemsize)
                    ).copy()
                ib = np.frombuffer(data, ">u2", count, indices)
                # Strips restart at 0xffff. Degenerate triangles have no surface.
                faces = []
                for strip in np.split(ib, np.flatnonzero(ib == 65535)):
                    strip = strip[strip != 65535]
                    if len(strip) < 3:
                        continue
                    f = np.lib.stride_tricks.sliding_window_view(strip, 3).copy()
                    f[1::2, :2] = f[1::2, 1::-1]
                    faces.append(f[(f[:, 0] != f[:, 1]) & (f[:, 1] != f[:, 2]) & (f[:, 0] != f[:, 2])])
                if not faces:
                    continue
                ib = np.concatenate(faces).astype("<u2")
                assert ib.max() < n
                bones = np.zeros((n, 4), "u1")
                weights = np.zeros_like(bones)
                weights[:, 0] = 255
                if nb and version == 5 and file.suffix == ".model":
                    palette = np.frombuffer(data, "u1", nb, remap)
                    local = attributes.get(2, bones)
                    bones = palette[np.where(local < nb, local, 0)]
                    weights = attributes.get(1, weights)
                    assert abs(weights.astype(int).sum(1) - 255).max() <= 4
                normals = attributes.get(3, np.tile([0, 1, 0], (n, 1)))
                yield text(data, mat), slot, attributes[0].astype("f"), normals.astype("f"), attributes[
                    5
                ].astype("f"), bones, weights, ib, attributes.get(15, np.zeros((n, 2))).astype("f")


def texture(folder, mat):
    p = folder / (mat + ".texset")
    result = {}
    if p.exists():
        blob = p.read_bytes()[24:]
        for offset in ptrs(blob, 0):
            t = folder / (text(blob, offset) + ".texture")
            if not t.exists():
                continue
            info = t.read_bytes()[24:]
            result[text(info, u(info, 8))] = text(info, u(info, 0))
    return result


def lightmaps(root):
    # GIA atlas slots use power-of-two extents and offsets in 1/256ths.
    slots = {}
    for path in sorted(root.glob("gia-*/atlasinfo")):
        blob = path.read_bytes()
        cursor = 3

        def string():
            nonlocal cursor
            n = blob[cursor]
            cursor += 1 + n
            return blob[cursor - n : cursor].decode()

        for _ in range(blob[1]):
            name = string()
            n = struct.unpack_from("<H", blob, cursor)[0]
            cursor += 2
            for _ in range(n):
                key = string()
                w, h, x, y = blob[cursor : cursor + 4]
                cursor += 4
                slots[key] = (
                    path.parent / (name + ".dds"),
                    np.array([2.0**-w, 2.0**-h]),
                    np.array([x / 256.0, y / 256.0]),
                )
        assert cursor == len(blob)
    return slots


def terrain(root):
    for p in sorted(root.glob("tg-*/*.terrain-instanceinfo")):
        b = p.read_bytes()[24:]
        model = p.parent / (text(b, u(b, 0)) + ".terrain-model")
        if not model.is_file():
            model = next(root.glob("tg-*/" + model.name))
        transform = np.frombuffer(b, ">f4", 16, u(b, 4)).reshape(4, 4)
        yield model, transform, p.stem


def motion(path, rig):
    names, parents, inv = rig
    glb = path.read_bytes()
    size = int.from_bytes(glb[12:16], "little")
    doc = json.loads(glb[20 : 20 + size])

    def values(i):
        a = doc["accessors"][i]
        off = doc["bufferViews"][a["bufferView"]].get("byteOffset", 0) + a.get("byteOffset", 0) + 28 + size
        width = {"SCALAR": 1, "VEC3": 3, "VEC4": 4}[a["type"]]
        f = a["componentType"] == 5126
        assert f or a["componentType"] == 5122
        vals = np.frombuffer(glb, "<f4" if f else "<i2", a["count"] * width, off).reshape(-1, width)
        return vals if f else vals.astype("f") / 32767

    nodes = doc["nodes"]
    assert len(nodes) == len(names)
    assert [n["name"] for n in nodes[1:]] == names[1:]
    # These HKX tracks are in annotation order (Model_Body precedes Reference).
    # HavokLib writes numeric target IDs in that order even with a named skeleton.
    src = path.with_suffix(".hkx").read_bytes()
    labels = [
        m[0][:-1].decode()
        for m in re.finditer(rb"[a-zA-Z_][A-Za-z_0-9@]+\0", src)
        if m.start() % 16 == 0 and m.start() >= u(src, 180)
    ]
    labels = labels[next(i for i, name in enumerate(labels) if name.startswith("em_boss_chn")) :]
    labels[0] = names[0]
    assert set(labels) in (set(names), set(names) - {"fur"})
    remap = [names.index(k) for k in labels]
    anim = doc["animations"][0]
    times = np.arange(1 + round(30 * max(values(s["input"])[-1, 0] for s in anim["samplers"]))) / 30
    local = np.empty((len(times), len(names), 10), "f")
    local[:] = [
        n.get("translation", [0] * 3) + n.get("rotation", [0, 0, 0, 1]) + n.get("scale", [1] * 3)
        for n in nodes
    ]
    for channel in anim["channels"]:
        t = channel["target"]
        sam = anim["samplers"][channel["sampler"]]
        keys = values(sam["input"])[:, 0]
        curve = values(sam["output"])
        start = {"translation": 0, "rotation": 3, "scale": 7}[t["path"]]
        if start == 3:
            neg = (curve[:-1] * curve[1:]).sum(1) < 0
            curve[1:] *= np.cumprod(np.where(neg, -1, 1))[:, None]
        for k, column in enumerate(curve.T):
            local[:, remap[t["node"]], start + k] = np.interp(times, keys, column)
    # Store local TRS keys. Titan's Rig samples and blends quaternions at render time.
    local[:, :, 3:7] /= np.linalg.norm(local[:, :, 3:7], axis=2, keepdims=True)
    return local


def sounds(csb):
    elements = CueTable(CueTable(csb.read_bytes()).blob(3, "utf"))
    base = 8 + u(elements.bank, 12)
    for i in range(len(elements.rows)):
        name = text(elements.bank, base + elements.value(i, "name")).split("/")[-1]
        yield name, CueTable(elements.blob(i, "data"))


def decode(bank, row):
    src = bank.blob(row, "data")
    raw = subprocess.run(
        [
            imageio_ffmpeg.get_ffmpeg_exe(),
            "-v",
            "error",
            "-f",
            "adx",
            "-i",
            "pipe:0",
            "-ac",
            "2",
            "-ar",
            "48000",
            "-f",
            "s16le",
            "pipe:1",
        ],
        input=src,
        capture_output=True,
        check=True,
    ).stdout
    assert raw and len(raw) % 4 == 0
    return raw[: round(u(src, 12) * 48000 / u(src, 8)) * 4]


def soundtrack(folder, music, arcade):
    cues = set(
        "start flap1 flap2 storm1 towerbreak attack_sign barrier fire glide homing land explode damage1 damage2 dead2 breath attack whoosh stomp".split()
    )
    for name, bank in sounds(folder / "se_boss_darkgaiaphoenix.csb"):
        match = re.fullmatch(r"\d+_boss_chn_(\w+)_aif", name)
        if match and match[1] in cues:
            cues.remove(match[1])
            yield "bird/" + match[1], decode(bank, 0)
    assert not cues, cues
    assert music.name == "bgm_stg_e_chn.csb"
    [(source, bank)] = sounds(music)
    assert [bank.value(i, "lpflg") for i in range(len(bank.rows))] == [0, 1], source
    yield "night/intro", decode(bank, 0)
    yield "night/loop", decode(bank, 1)
    with (arcade / "Audio.bin").open("rb") as f:
        n = lambda: struct.unpack("<I", f.read(4))[0]
        assert n() == 48000
        for _ in range(n()):
            key = f.read(n()).decode()
            samples = f.read(n() * 2)
            if (
                key.split("/")[-1]
                in "boost rings throw wind swipe punch1 punch2 kick1 kick2 hurt1 hurt2 triangle triangle_growl triangle_fx parry shockwave impactS impactL impactXL slam".split()
            ):
                yield key, samples


BOSS_CLIPS = (
    "wait_l_A",
    "fly_l_A",
    "glide_l_A",
    "landing_storm",
    "storm",
    "fly_tired_l_A",
    "tired_l",
    "tired_damage",
    "dead",
    "start_game",
    "tired_landing_s",
    "glide_s",
    "glide_e",
    "damage",
)


# Only the raised stepping platforms and their attachments. The flat center
# medallion, paving, courtyard foliage and background architecture stay in place.
PLATFORM_INSTANCES = frozenset(
    ["chnboss_ter_hh_stand" + k for k in ("A", "B", "C", "C02")]
    + ["chnboss_ter_hh_standedge_" + k for k in "ABCD"]
    + ["chnboss_ter_hh_accentA_0" + k for k in "012"]
    + ["evil_chn02_ter_dml_plant" + k + "_00" for k in "ABC"]
)
COURTYARD = "chnboss_ter_hh_floor"


def courtyard_lighting(atlas):
    """Replace only the three platform occlusions in the floor's dedicated level-0 GIA map."""
    # The continuous original floor already carries the correct tile UVs. The old
    # platforms cast a near-black footprint into *both* irradiance and occlusion.
    rgba = np.asarray(atlas, dtype=np.float64)
    if rgba.shape != (512, 512, 4):
        raise ValueError("Unexpected Chun-Nan courtyard lighting layout")
    regions, _ = label(rgba[:, :, 1] < 53)
    # Interior probes at stand A, B and the two-tier C in this stage's GI chart.
    ids = {regions[y, x] for x, y in ((124, 174), (401, 167), (261, 406))}
    if len(ids) != 3 or 0 in ids or any(not 5000 < np.count_nonzero(regions == i) < 8000 for i in ids):
        raise ValueError("Cannot isolate the three platform shadows")
    footprint = np.isin(regions, list(ids))
    distance = distance_transform_edt(~footprint)
    # Normalized convolution of nearby lit stone samples preserves the night
    # gradient. Reject covered floor under paths, planters and the central ring.
    lit = (distance >= 10) & (rgba[:, :, 1] >= 75) & (rgba[:, :, 2] >= 90)
    weights = gaussian_filter(lit.astype(float), 22)
    local = gaussian_filter(rgba * lit[:, :, None], (22, 22, 0)) / np.maximum(weights[:, :, None], 1e-6)
    blend = np.clip((16 - distance) / 11, 0, 1)
    blend[(distance > 3) & (rgba[:, :, 1] < 59)] = 0
    blend *= blend * (3 - 2 * blend)
    fixed = rgba + (local - rgba) * blend[:, :, None]
    return Image.fromarray(np.clip(np.rint(fixed), 0, 255).astype("u1"))


def build(root, arcade, music, dest):
    b = root / "BossPhoenix"
    s = root / "game/SuperSonic"
    folders = [
        b,
        s,
        root / "game/CmnChina",
        root / "game/CmnAct_China",
        root / "CmnActN_Terrain_China",
        root / "BossCommon",
    ]
    dds = {p.stem: p for folder in folders for p in folder.glob("*.dds")}
    materials = {p.stem: texture(p.parent, p.stem) for folder in folders for p in folder.glob("*.texset")}
    maps = lightmaps(root)
    floor_map, extent, offset = maps[COURTYARD + "-level0"]
    if not (np.all(extent == 1) and np.all(offset == 0)):
        raise ValueError("Expected an unshared Chun-Nan floor lighting map")
    for name in (
        "eff_com_thunder_00",
        "eff_spsonic_tail",
        "eff_com_ray_ring05",
        "eff_com_flash00",
        "eff_boss_dg_shockwave00",
    ):
        dds[name] = root / "game/BossFinalDarkGaia" / (name + ".dds")
    meshes = defaultdict(list)
    tex = set()

    def scroll(name):
        # The pond, waterfall and valley mist use linear UV tracks, in
        # cycles per second. Preserve both channels of the mist animation.
        blob = (b / (name + "-0000.uv-anim")).read_bytes()[24:]
        start = u(blob, 8)
        rate, _, _, tracks = struct.unpack_from(">fffI", blob, 44)
        speed = np.zeros(2)
        for i in range(tracks):
            axis, count, first = struct.unpack_from(">III", blob, 60 + 12 * i)
            a, v0 = struct.unpack_from(">ff", blob, start + first * 8)
            end, v1 = struct.unpack_from(">ff", blob, start + (first + count - 1) * 8)
            speed[axis >> 24] = rate * (v1 - v0) / (end - a)
        return speed

    def insert(key, src, matrix=None, instance=None):
        for mat, slot, pos, norm, uv, bones, weights, ib, gi_uv in geometry(src):
            maps_for_mat = materials[mat]
            t = maps_for_mat["diffuse"]
            normal = maps_for_mat.get("normal", "") if key in ("lit", "bird", "feather", "flat_feather") else ""
            glow = maps_for_mat.get("displacement", "") if key in ("lit", "feather", "flat_feather") else ""
            # The Chun-Nan light masks occupy the displacement slot just
            # like the boss glare maps. Water uses this slot for its detail.
            stage_emission = maps_for_mat.get("displacement", "")
            if key == "arena" and stage_emission.endswith("_lmi"):
                glow = stage_emission
            if glow == t:
                glow = ""
            gi = ""
            if mat == "chn_ik_lotus":
                # Colour + authored cutout mask. The transmission map has no alpha.
                t = maps_for_mat["opacity"]
            if matrix is not None:
                pos = pos @ matrix[:3, :3].T + matrix[:3, 3]
                pos = (pos - [0, 0.34821, 0]) * [2.6, 1.5, 2.6]
                norm = norm @ np.linalg.inv(matrix[:3, :3]) / [2.6, 1.5, 2.6]
                norm /= np.maximum(np.linalg.norm(norm, axis=1, keepdims=True), 1e-6)
                if mat == "chn_water_basic":
                    # Both scroll layers use the same semantic in this texset.
                    # The water pass uses the normal, detail and environment samplers.
                    normal, glow, gi = "nyc_water_st_basic1_nrm", "myk_water_st_basic2_nrm", maps_for_mat["reflection"]
                elif mat.startswith("chn_water_fall") or mat == "chn_yr_mist01_motion":
                    # Use the spare secondary UV for the animated layer.
                    normal = maps_for_mat.get("normal", "")
                elif instance:
                    path, extent, offset = next(
                        maps[instance + "-level" + str(k)]
                        for k in range(3)
                        if instance + "-level" + str(k) in maps
                    )
                    gi = path.parent.name + "_" + path.stem
                    dds[gi] = path
                    gi_uv = gi_uv * extent + offset
            if mat.startswith("chn_water_") or mat == "chn_yr_mist01_motion":
                gi_uv = np.tile(scroll(mat), (len(pos), 1))
            if key == "sky":
                pos *= 0.52
            for layer in (t, normal, glow, gi):
                if layer:
                    if layer not in dds:
                        raise ValueError((src, mat, layer))
                    tex.add(layer)
            meshes[key, t, normal, glow, gi, slot].append(
                (np.column_stack((pos, norm, uv, gi_uv)), np.column_stack((bones, weights)), ib)
            )

    insert("sky", b / "chn_sky_night.model")
    insert("bird", b / "em_boss_chn_noglare.model")
    insert("lit", b / "em_boss_chn_glare.model")
    insert("feather", b / "em_boss_chh.model")
    insert("flat_feather", b / "em_boss_chb.model")
    omitted = set()
    for m, matrix, name in terrain(root):
        if name in PLATFORM_INSTANCES:
            omitted.add(name)
            continue
        insert("arena", m, matrix, name)
    if omitted != PLATFORM_INSTANCES:
        raise ValueError(f"Missing Phoenix stage instances: {sorted(PLATFORM_INSTANCES - omitted)}")
    insert("arena", b / "tpl_obj_kt3_door_root.model", np.eye(4))
    import xml.etree.ElementTree as ET

    def placement(obj):
        transform = np.eye(4)
        transform[:3, :3] = Rotation.from_quat(
            [float(obj.findtext("Rotation/" + c)) for c in "xyzw"]
        ).as_matrix()
        transform[:3, 3] = [float(obj.findtext("Position/" + c)) for c in "xyz"]
        return transform

    # Design props are separate from the terrain placement table. Retain
    # the original transforms relative to the enlarged mosaic and waterline.
    lotus = {"ChinaLotusFlower": "flower", "ChinaLotusLeafL": "leafL", "ChinaLotusLeafS": "leafS"}
    for obj in ET.parse(root / "#BossPhoenix/Design.set.xml").getroot():
        if obj.tag in lotus:
            insert("arena", b / ("chn_obj_sk2_lotus_" + lotus[obj.tag] + ".model"), placement(obj))
    if not any(k[1] == "myk_water_st_common_dif" for k in meshes):
        raise ValueError("Missing Chun-Nan courtyard water")

    # This is the original rigid-body break set. Each piece is authored
    # in the same coordinates as the intact tower, including both finials.
    physics = (root / "#BossPhoenix/chnboss_obj_tower_brk.phy.hkx").read_bytes()
    pieces = [f"chn_obj_soc_tower_brk_{j:02d}" for j in range(15)]
    if any(name.encode() not in physics for name in pieces):
        raise ValueError("Incomplete Chun-Nan tower break set")
    towers = 0
    for obj in ET.parse(root / "#BossPhoenix/Set.set.xml").iterfind("ObjectPhysics"):
        # Only the three towers participate in this encounter. Do not bake
        # Werehog breakables into the render, collision or shadow geometry.
        if obj.findtext("Type") != "chn_obj_soc_tower":
            continue
        transform = placement(obj)
        key = f"tower{towers}"
        insert(key, b / "chn_obj_soc_tower_000.model", transform)
        for index, piece in enumerate(pieces):
            insert(f"{key}/{index}", b / (piece + ".model"), transform)
        towers += 1
    if towers != 3:
        raise ValueError("Expected all three destructible towers")
    # Read the emitter cells from their Sparkle material records. The gameplay
    # controller owns timing and positions for the new dive and counter windows.
    effects = [
        "fire_chn01",
        "fire_01",
        "boss_chn_fire_pt00",
        "fire_dust",
        "firebelt_chn",
        "shockwave_chn",
        "dust_chn",
        "debris_chn1",
        "smoke_chn2",
        # Original boss_chn_feathertrail emitters.
        "fire1",
        "shock1_afr",
        "common_exprosion01",
        "firecircle",
        "smoke_chn1",
        "muzzle_chn2",
        "spark01_chn",
    ]
    for key in effects:
        record = (b / (key + ".p-mat-bin")).read_bytes()
        cell = re.search(rb"eff_[a-zA-Z0-9_]+", record)[0].decode()
        assert cell in dds
        tex.add(cell)
    torches = []
    for obj in ET.parse(root / "#BossPhoenix/Effect.set.xml").iterfind("StageEffect"):
        if obj.findtext("EffectType") == "cmn_stg_torch":
            pos = np.array([float(obj.findtext("Position/" + c)) for c in "xyz"])
            torches.append((pos - [0, 0.34821, 0]) * [2.6, 1.5, 2.6])
    assert torches
    tex.update(
        [
            "eff_boss_chn_muzzle1",
            "eff_supersonic_forceaura02",
            "mat_boss_en_001",
            "mat_result_comon_001",
            "eff_com_thunder_00",
            "eff_spsonic_tail",
            "eff_com_ray_ring05",
            "eff_com_flash00",
            "eff_boss_dg_shockwave00",
            "eff_boss_chn_fire_b01",
            "eff_boss_chn_firespark01",
            "eff_boss_chn_shockwave",
            "eff_common_cross_ray00",
            "eff_boss_chn_dust",
        ]
    )

    def batches():
        for (key, t, normal, glow, gi, slot), parts in meshes.items():
            vertices = []
            indices = []
            base = 0
            for v, extra, ib in parts:
                if base + len(v) > 65535:
                    yield key, t, normal, glow, gi, slot, b"".join(vertices), b"".join(indices)
                    vertices = []
                    indices = []
                    base = 0
                indices.append((ib + base).astype("<u2").tobytes())
                vertices.append(np.hstack((v.astype("<f4").view("u1"), extra)).tobytes())
                base += len(v)
            yield key, t, normal, glow, gi, slot, b"".join(vertices), b"".join(indices)

    def textures():
        for t in sorted(tex):
            with Image.open(dds[t]) as img:
                pixels = img.convert("RGBA")
                yield t, courtyard_lighting(pixels) if dds[t] == floor_map else pixels

    rig = skeleton(b / "em_boss_chn_glare.model")
    other = skeleton(b / "em_boss_chn_noglare.model")
    assert rig[0][1:] == other[0][1:] and np.array_equal(rig[2], other[2])
    assert all(k < i for i, k in enumerate(rig[1]))
    dest.parent.mkdir(parents=True, exist_ok=True)
    with dest.with_suffix(".partial").open("wb") as out:

        def write(*numbers):
            out.write(struct.pack("<" + "I" * len(numbers), *numbers))

        def string(name):
            encoded = name.encode()
            write(len(encoded))
            out.write(encoded)

        out.write(b"PHX8")
        profile = (root / "#BossPhoenix/SceneEffect.prm.xml").read_bytes()
        profile = re.sub(rb">\s+<", b"><", profile.strip())
        assert len(profile) <= (root / "game/#BossFinalDarkGaia/SceneEffect.prm.xml").stat().st_size
        out.write(struct.pack("<I", len(profile)))
        out.write(profile)
        write(len(tex))
        for key, img in textures():
            string(key)
            write(*img.size)
            out.write(img.tobytes())
        print("Textures", len(tex), out.tell())
        parts = list(batches())
        write(len(parts))
        for key, t, normal, glow, gi, slot, v, i in parts:
            for k in (key, t, normal, glow, gi):
                string(k)
            write(slot, len(v) // 48, len(i) // 2)
            out.write(v)
            out.write(i)
        print("Parts", len(parts), out.tell())
        audio = list(soundtrack(b, music, arcade))
        write(len(audio))
        for key, raw in audio:
            string(key)
            write(len(raw) // 2)
            out.write(raw)
        print("Sounds", len(audio), out.tell())
        write(len(torches))
        out.write(np.asarray(torches, "<f4").tobytes())
        # Contact samples only. The live game supplies the player draw packets.
        # UV seams, normals, indices, and materials are unnecessary for support.
        points = []
        for _, _, pos, _, _, joints, weights, _, _ in geometry(s / "SuperSonicRoot.model"):
            points.append(np.column_stack((pos.astype("<f4").view("u1"), joints, weights)))
        support = np.unique(np.vstack(points), axis=0)
        assert support.shape[1] == 20 and support[:, 12:16].max() < 111
        write(len(support))
        out.write(support.tobytes())
        print("Contact samples", len(support))
        cards = card_frames(root / "BossCommon/ui_boss_name.yncp")
        write(len(cards))
        for frame in cards:
            assert len(frame) % 84 == 0 and len(frame) // 84 <= 102
            write(len(frame) // 84)
            out.write(frame)
        names, parents, inv = rig
        write(len(names))
        for name, parent in zip(names, parents):
            string(name)
            write(parent + 1)
        out.write(inv.astype("<f4").tobytes())
        write(len(BOSS_CLIPS))
        for k in BOSS_CLIPS:
            clip = motion(b / ("chn_boss_" + k + ".anm.glb"), rig)
            assert np.isfinite(clip).all()
            string(k)
            write(len(clip))
            out.write(clip.astype("<f4").tobytes())
            print(k, len(clip))
        print("Bones", len(names), out.tell())
    dest.with_suffix(".partial").replace(dest)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ["extracted", "arcade", "music", "output"]:
        parser.add_argument(name, type=Path)
    arg = parser.parse_args()
    build(arg.extracted, arg.arcade, arg.music, arg.output)
