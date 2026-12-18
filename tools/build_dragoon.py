"""Build the optional Egg Dragoon pack from extracted owner-supplied files.

See docs/Dragoon.md for the input tree. No game installation is opened.
"""
from __future__ import annotations

import argparse
import base64
import hashlib
from pathlib import Path
import struct
import subprocess
import xml.etree.ElementTree as ET

import imageio_ffmpeg
import numpy as np
from PIL import Image
from scipy.spatial.transform import Rotation

from build_crossworlds_music import CueTable
from dragoon_title import title_card
from dragoon_particles import ATMOSPHERE, particle_pack
from rebuild_finale import anim, cue


CLIPS = ("wait_l", "balkan_shot", "bazooka_pose", "bazooka_shot", "drill_s",
         "drill_swing_left", "tired", "damage_big", "destroy_s", "balkan_shot_move_l",
         "balkan_shot_move_r", "bazooka_s", "drill_swing_right", "drill_s_loop",
         "damage_small", "destroy_shot", "start", "balkan_s", "balkan_pose",
         "balkan_e", "bazooka_s_pose", "bazooka_e", "fall_return")
EFFECT_MESHES = ("drill_aura00", "drill_thunder00", "drill_slash00", "drill_wave00",
                 "ice_ball00", "ice_shock00", "jet00", "vulcan_bullet00",
                 "vulcan_aura00", "vulcan_pt00", "vulcan_slash00", "vulcan_smoke00",
                 "ice_line00", "ice_line01", "ice_aura00", "ice_aura01",
                 "ice_smoke00", "ice_impact00", "jet01", "jet02", "jet03", "jet04", "jet_pt00",
                 "drill_wind00", "drill_thunder07_01", "drill_thunder07_02", "drill_line00")
SPRITES = ("eff_boss_egb_ice_ball01", "eff_boss_col_ice_ball00", "eff_boss_egb_ice_pt02",
           "eff_boss_egb_vulcan_muzzle00", "eff_boss_egb_vulcan_pt01",
           "eff_boss_egb_pt00", "eff_boss_egb_ice_pt01", "eff_boss_egb_ice_light00",
           "eff_em_chse_exp_fire00", "eff_em_chse_exp_cloud00", "eff_em_chse_exp_light00",
           "eff_boss_egb_drill_thunder06", "eff_boss_egb_ice_shock01", "lava02_dif",
           "eff_boss_egb_smoke00", "eff_boss_col_breath00", "eff_common_cloud00",
           "eff_common_steam00", "eff_em_span_thunder_pt00", "eff_boss_egb_jet_pt01",
           "eff_em_chse_exp_fire01", "eff_boss_egb_drill_circle00", "eff_common_line_ring01",
           "eff_boss_egb_drill_light00", "eff_boss_egb_ice_ball02", "eff_common_circle05")
EFFECTS = ("fire", "ice_charge1", "ice_shoot", "ice_explsn", "iced", "ice_crush",
           "thndr_charge", "thndr_swing1", "drill_crush1", "damage_s1", "machinebreak",
           "body_hit2", "cockpit_throw", "explosion_flash", "explosion_death", "motor1",
           "napalm_charge", "bazooka_open", "explosionnaparm")


def integer(n):
    return struct.pack("<I", n)


def string(s):
    raw = s.encode("utf-8")
    return integer(len(raw)) + raw


def word(data, offset):
    return struct.unpack_from(">I", data, offset)[0]


def label(data, offset):
    return data[offset:data.index(0, offset)].decode()


def unpack_model(path, versions=(5,)):
    data = path.read_bytes()
    if word(data, 4) not in versions or word(data, 12) != 24:
        raise ValueError(f"Unexpected model version in {path}")
    return data[24:]


def read_rig(model):
    b = unpack_model(model)
    count, offsets, matrices = struct.unpack_from(">3I", b, 16)
    names, parents = [], []
    for i in range(count):
        p = word(b, offsets + i * 4)
        parents.append(struct.unpack_from(">i", b, p)[0])
        names.append(label(b, word(b, p + 4)))
        if not -1 <= parents[-1] < i:
            raise ValueError("Invalid skeleton hierarchy")
    inv = np.frombuffer(b, ">f4", count * 16, matrices).reshape(count, 4, 4)
    return names, parents, inv


def animation(path, names, parents):
    # The Havok hierarchy is in a different order than the vertex palettes.
    # Ignore GLTF scene-axis conversion at node zero and place the root in game space.
    nodes, clip = anim(path, names)
    indices = {node["name"]: i for i, node in enumerate(nodes)}
    gltf_parents = {child: i for i, node in enumerate(nodes) for child in node.get("children", [])}
    frames = round(clip["duration"] * 30) + 1
    output = np.zeros((frames, len(names), 10), "<f4")
    output[:, :, 6:] = 1
    for i, name in enumerate(names[1:], 1):
        node = indices[name]
        if gltf_parents[node] != indices[names[parents[i]]]:
            raise ValueError(f"Different parent for {name}")
        output[:, i, :3] = nodes[node].get("translation", [0, 0, 0])
        output[:, i, 3:7] = nodes[node].get("rotation", [0, 0, 0, 1])
    for i, kind, times, values in clip["tracks"]:
        if i == 0:
            continue
        offset = {"translation": 0, "rotation": 3, "scale": 7}[kind]
        t = np.frombuffer(base64.b64decode(times), "<f4")
        vals = np.frombuffer(base64.b64decode(values), "<f4").reshape(len(t), -1).copy()
        if kind == "rotation":
            for j in range(1, len(vals)):
                if vals[j-1] @ vals[j] < 0:
                    vals[j] *= -1
        for j, component in enumerate(vals.T):
            output[:, i, offset+j] = np.interp(np.arange(frames) / 30, t, component)
    norms = np.linalg.norm(output[:, :, 3:7], axis=2)
    if frames < 2 or not np.isfinite(output).all() or norms.min() < .65:
        raise ValueError(f"Bad poses in {path}")
    output[:, :, 3:7] /= norms[:, :, None]
    return output


def triangles(strip):
    # Restart also resets winding. Drop degenerate strip connectors.
    result = []
    start = 0
    for i, c in enumerate(strip.tolist()):
        if c == 65535:
            start = i + 1
        elif i >= start + 2:
            a, b = int(strip[i-2]), int(strip[i-1])
            if len({a, b, c}) == 3:
                result.append((b, a, c) if (i-start) % 2 else (a, b, c))
    return np.array(result, "<u2")


def meshes(path, materials, textures):
    # Early effect meshes have the layer table embedded at offset zero.
    with path.open("rb") as stream:
        version = word(stream.read(8), 4)
    b = unpack_model(path, (4, 5))
    for j in range(1 if version == 4 else word(b, 0)):
        group = 0 if version == 4 else word(b, word(b, 4) + j*4)
        for layer in range(3):
            count, table = struct.unpack_from(">II", b, group + 8*layer)
            for i in range(count):
                m = word(b, table+4*i)
                mat, size, indices, n, stride, data, desc, bones, lut = struct.unpack_from(">9I", b, m)
                name = label(b, mat)
                texture = (materials / (name + "-0000.texture")).read_bytes()[24:]
                key = label(texture, word(texture, 0))
                textures[key] = materials / (key + ".dds")
                offsets = {}
                while word(b, desc + 4) != 0xffffffff:
                    _, off, fmt, _, usage, channel, _ = struct.unpack_from(">HHIBBBB", b, desc)
                    if not channel:
                        offsets[usage] = off, fmt
                    desc += 12

                def field(usage, dtype, components):
                    return np.ndarray((n, components), dtype, b, data + offsets[usage][0],
                                      (stride, np.dtype(dtype).itemsize))

                v = np.zeros((n, 16), "<f4")
                v[:, :3] = field(0, ">f4", 3)
                if offsets[3][1] == 0x2a2190:
                    # Signed 11/11/10 packed normals on the stage and Dragoon.
                    norm = field(3, ">u4", 1).flatten().astype(np.int64)
                    for k, (shift, width) in enumerate(((0,11), (11,11), (22,10))):
                        high = 1 << (width - 1)
                        v[:, 3+k] = (((norm >> shift) + high) % (2*high) - high) / high
                else:
                    v[:, 3:6] = field(3, ">f4", 3)
                v[:, 6:8] = field(5, ">f2" if offsets[5][1] == 0x2c235f else ">f4", 2)
                ids, weights = field(2, "u1", 4), field(1, "u1", 4)
                if not bones or (ids[weights > 0] >= bones).any() or not weights.sum(axis=1).all():
                    raise ValueError(f"Invalid skin {path}")
                v[:, 8:12] = np.frombuffer(b, "u1", bones, lut)[np.where(weights, ids, 0)]
                v[:, 12:] = weights / weights.sum(axis=1, keepdims=True)
                ib = triangles(np.frombuffer(b, ">u2", size, indices))
                if not np.isfinite(v).all() or ib.max() >= n:
                    raise ValueError(f"Invalid vertex data in {path}")
                # These glow strips share one white map. Their authored
                # intensity is in the high byte of the Xbox vertex colour.
                if name.startswith("em_boss_egb_") and name.endswith("glow") and key == "em_eday_egb_lenzglow01_dif":
                    v[:, 6] = field(10, "u1", 4)[:, 0] / 255.
                yield name, key, v, ib, layer


def pack_mesh(parts):
    data = bytearray(integer(len(parts)))
    for name, key, vertices, indices, layer in parts:
        data += string("ed/" + key)
        data += struct.pack("<3I", len(vertices), indices.size, layer)
        data += vertices.astype("<f4").tobytes()
        data += indices.astype("<u2").tobytes()
    return data


def arena(packed, raw, textures):
    groups = [[], [], [], []]
    for entry in sorted(packed.rglob("*.terrain-instanceinfo")):
        instance = unpack_model(entry)
        name = label(instance, word(instance, 0))
        model = entry.parent / (name + ".terrain-model")
        transform = np.frombuffer(instance, ">f4", 16, word(instance, 4)).reshape(4, 4)
        for part in meshes(model, raw, textures):
            _, tex, v, _, _ = part
            v[:, :3] = v[:, :3] @ transform[:3, :3].T + transform[:3, 3]
            # Positions are row vectors here. The inverse transpose of
            # the instance matrix preserves shading on stretched spires.
            v[:, 3:6] = v[:, 3:6] @ np.linalg.inv(transform[:3, :3])
            v[:, 3:6] /= np.maximum(np.linalg.norm(v[:, 3:6], axis=1, keepdims=True), 1e-7)
            # Rebase the last descent at its lava surface and preserve the
            # original backdrop. Keep a clear flight volume inside the rim.
            v[:, 1] += 3419.8
            v[:, :3] *= .031
            v[:, 1] -= 10
            if "night" in tex:
                groups[0].append(part)
            elif "lava" in tex:
                groups[1].append(part)
            elif "cloud" in tex:
                groups[3].append(part)
            else:
                r = np.linalg.norm(v[:, [0, 2]], axis=1).min()
                if r < 54:
                    center = v[:, [0, 2]].mean(axis=0)
                    v[:, [0, 2]] += center / max(.01, np.linalg.norm(center)) * (56-r)
                groups[2].append(part)
    if not all(groups):
        raise ValueError("Incomplete Dragoon terrain")
    return groups


def pilot(raw, textures):
    # Bake one frame of the original seated pilot pose into seat-local
    # coordinates. The cockpit's Seat joint drives his motion in the fight.
    model = raw / "EG_Root.model"
    names, parents, inv = read_rig(model)
    frame = animation(raw / "eggman_egb_boss_wait.anm.hkx", names, parents)[0]
    world = np.tile(np.eye(4), (len(names), 1, 1))
    world[:, :3, :3] = Rotation.from_quat(frame[:, 3:7]).as_matrix()
    world[:, :3, 3] = frame[:, :3]
    for i, parent in enumerate(parents):
        if parent >= 0:
            world[i] = world[parent] @ world[i]
    palette = world @ inv
    center = world[names.index("EG_Hips"), :3, 3]
    seat = np.array([[0, 0, -1], [0, 1, 0], [1, 0, 0]])
    for part in meshes(model, raw, textures):
        v = part[2]
        skin = np.einsum("nijk,ni->njk", palette[v[:, 8:12].astype(int)], v[:, 12:])
        pos = np.einsum("nij,nj->ni", skin[:, :3, :3], v[:, :3]) + skin[:, :3, 3]
        v[:, :3] = (pos-center) @ seat.T
        v[:, 3:6] = np.einsum("nij,nj->ni", skin[:, :3, :3], v[:, 3:6]) @ seat.T
        yield part


def attachments(raw, names, inv, textures):
    sources = {"Canopy": "Canopy_normal", "Seat": "EG_Root",
               "Belly1Motor": "Belly1Motor", "Belly3Motor": "Belly3Motor"}
    for side in ("_L", "_R"):
        sources["ShoulderCone"+side] = "ShoulderCone"+side
        sources["ShoulderMotor"+side] = "ShoulderMotor"
        sources["ChestWeekpoint"+side] = "ChestWeekpoint"
        for motor in ("ElbowMotorL", "ElbowMotorR"):
            sources[motor+side] = "ElbowMotor"
    for bone, source in sources.items():
        i = names.index(bone)
        bind = np.linalg.inv(inv[i])
        parts = pilot(raw, textures) if bone == "Seat" else meshes(raw / (source+".model"), raw, textures)
        for part in parts:
            v = part[2]
            v[:, :3] = v[:, :3] @ bind[:3, :3].T + bind[:3, 3]
            v[:, 3:6] = v[:, 3:6] @ bind[:3, :3].T
            v[:, 8:12] = i
            v[:, 12:] = [1, 0, 0, 0]
            yield part


def scene(source):
    raw = source / "raw"
    super_root = source / "SuperSonic.ar"
    textures = {name: raw / (name + ".dds") for name in SPRITES}
    boss = raw / "em_boss_egb.model"
    names, parents, inv = read_rig(boss)
    rig = bytearray(integer(len(names)))
    for name, parent in zip(names, parents):
        rig += string(name) + integer(parent + 1)
    rig += inv.astype("<f4").tobytes()
    rig += integer(len(CLIPS))
    for key in CLIPS:
        samples = animation(raw / f"egb_{key}.anm.hkx", names, parents)
        rig += string(key) + integer(len(samples)) + samples.tobytes()
    parts = list(meshes(boss, raw, textures))
    parts.extend(attachments(raw, names, inv, textures))
    # Preserve the material identity. Several emitters on the animated
    # attachments use the same diffuse with different colours.
    lamps = ("lenzout", "eyelenzglow", "canopy", "yellowglow", "iceglow",
             "gleenglow", "blueglow", "coreglow", "teethglow")
    panels = []
    for mat, key, vertices, indices, layer in parts:
        if not layer:
            continue
        kind = mat.removeprefix("em_boss_egb_")
        tag = lamps.index(kind)+1 if kind in lamps else 0
        if kind == "coreglow":
            # The fins on the two arms even share a single draw.
            for bone in np.unique(vertices[:, 8].astype(int)):
                joint = names[bone]
                group = (1 if joint.startswith("Drill") else 2 if joint.startswith("MachineGun")
                         else 3 if joint.startswith("Belly") else 4)
                vertices[vertices[:, 8] == bone, 7] = group
        panels.append((mat, key, vertices, indices, tag))
    for prefix in ("em_boss_egb_main01", "em_boss_egb_main02", "em_boss_egb_mbl",
                   "em_boss_egb_lens_in", "em_boss_egb_lens_out", "em_boss_egb_lens01"):
        for kind in ("nrm", "spc"):
            key = prefix + "_" + kind
            textures[key] = raw / (key + ".dds")
    for key in ("egbboss_stone_hh_skycriff01_dif", "egbboss_stone_hh_skycriff01_nrm",
                "em_boss_egb_mbl_spp", "em_boss_egb_lens01_spp", "em_boss_egb_lens_out_spp"):
        textures[key] = raw / (key + ".dds")
    # The translucent glass and illuminated panels share the base model.
    player_parts = []
    variant = {"body": 1, "mouth_duble": 2, "nose": 3, "cloth": 4, "eyeL": 5,
               "eyeR": 5, "shoes_belt": 6, "shoes_red": 6, "shoes_ring": 7}
    for name, key, vertices, indices, layer in meshes(super_root / "SuperSonicRoot.model", super_root, textures):
        tag = variant[name.removeprefix("super_sonic_gm_")]
        player_parts.append((name, key, vertices, indices, tag))
    groups = [[p for p in parts if not p[-1]], panels, player_parts]
    groups += arena(source / "packed", raw, textures)
    for key in ("egbboss_stone_sk_criff01_nrm", "egbboss_stone_sk_criff01_pow",
                "lava_nrm", "lava_nrm02", "lava_nrm03", "em_enve_boke", "em_enve_pin"):
        textures[key] = raw / (key + ".dds")
    for key in ("chr_supersonic_body01_spc", "chr_supersonic_body01_fal",
                "chr_sonic_cloth_nrm", "chr_sonic_cloth_spc",
                "chr_sonic_eye_nrm", "chr_sonic_eye_spc", "chr_sonic_shoes_spc",
                "chr_sonic_red_ref", "chr_sonic_ring_ref", "chr_sonic_white_ref"):
        textures[key] = super_root / (key + ".dds")
    for key in EFFECT_MESHES:
        groups.append(list(meshes(raw / f"boss_egb_{key}.model", raw, textures)))
    # The two green core glows in this model belong to the weak points.
    # Keep the authored blue shell as a separate, joint-attached pass.
    barrier = [p for p in meshes(raw / "em_boss_egb_baria.model", raw, textures)
               if p[0] == "em_boss_egb_bodyeff"]
    if not barrier:
        raise ValueError("Missing cockpit barrier")
    groups.append(barrier)
    for key in ("common_line_pt00", "common_line_ring", "common_line_ring01",
                "boss_col_ice_wind00", "boss_col_slash00", "boss_egb_ice_shock01"):
        groups.append(list(meshes(raw / (key + ".model"), raw, textures)))
    # Original player freeze, separate from the ice projectile. Both the
    # sustained loop and its break emitter reference the same chunk mesh.
    player = source / "EvilSonic.ar"
    for group in ("00", "01"):
        frozen = (player / f"evil_damage_ice{group}.part-bin").read_bytes()
        if b"ice_model_loop" not in frozen or b"boss_col_ice_break01" not in frozen:
            raise ValueError("Missing player freeze binding")
    groups.append(list(meshes(player / "boss_col_ice_break01.model", player, textures)))
    textures["eff_cmn_cold_dust"] = player / "eff_cmn_cold_dust.dds"
    gaia = source / "Gaia"
    groups.append(list(meshes(gaia / "eff_boss_dg_promi01.model", gaia, textures)))
    particles = particle_pack(raw, textures)
    particles += particle_pack(gaia, textures, ATMOSPHERE, "boss_dg1_map_")
    title = source / "title"
    for key in ("mat_boss_en_001", "mat_result_comon_001"):
        textures[key] = title / (key + ".dds")
    # Keep the host's Perfect Dark Gaia colour pipeline and Super Sonic
    # materials. Dragoon's lights belong to its own pre-resolve draws.
    out = bytearray(integer(110) + integer(len(textures)))
    for name, path in sorted(textures.items()):
        with Image.open(path) as image:
            pixels = np.array(image.convert("RGBA"))
        # Preserve diffuse and material channels unchanged. The scene
        # shader applies the light field and highlights in the same pass.
        out += string("ed/" + name) + struct.pack("<2I", image.width, image.height) + pixels.tobytes()
    out += rig
    for group in groups:
        out += pack_mesh(group)
    out += particles
    out += title_card(title / "ui_boss_name.yncp")
    return out


def pcm(blob):
    wave = CueTable(blob)
    data = bytearray()
    for i in range(len(wave.rows)):
        data += subprocess.run([imageio_ffmpeg.get_ffmpeg_exe(), "-loglevel", "error",
                               "-f", "adx", "-i", "-", "-ar", "48000", "-ac", "2",
                               "-f", "s16le", "-"], input=wave.blob(i, "data"),
                               stdout=subprocess.PIPE, check=True).stdout
    if not data or len(data) % 4 or not np.frombuffer(data, "<i2").any():
        raise ValueError("Empty or invalid clip")
    return data


def embedded(path):
    table = CueTable(CueTable(path.read_bytes()).blob(3, "utf"))
    return {cue(table, i).split("/")[-1]: table.blob(i, "data") for i in range(len(table.rows))}


def eggman(path):
    bank = path.read_bytes()
    start = bank.index(b"TOC ") + 16
    toc = CueTable(bank[start:start+8+word(bank, start+4)])
    result = {}
    for i in range(len(toc.rows)):
        name = cue(toc, i, "FileName")
        start = 2048 + toc.value(i, "FileOffset")
        result[name] = bank[start:start+toc.value(i, "FileSize")]
    return result


def audio(source):
    raw = source / "raw"
    files = embedded(raw / "se_boss_eggdragoon.csb")
    clips = {}
    for key in EFFECTS:
        sample = next(v for k, v in files.items() if f"boss_egb_{key}_aif" in k)
        clips[key] = pcm(sample)
    # The retail shot includes a 3.8-second mechanical tail. Stack only
    # its attack during the continuous stream. Leave the full recording
    # on the final shot, with headroom for the freeze and dialogue.
    stream = np.frombuffer(clips["fire"], "<i2").reshape(-1, 2)[:40*800].astype(np.float32)
    stream[-20*800:] *= np.linspace(1, 0, 20*800)[:, None]
    clips["vulcan"] = stream.astype("<i2").tobytes()
    candidates = {}
    for event in sorted(raw.glob("evqt_egb_*.inspire_resource.xml")):
        xml = ET.parse(event)
        for resource in xml.findall(".//Resource"):
            code = resource.findtext("Param/CueName", "")
            if code.startswith(("V_EGG_", "V_WHG_")):
                trigger = xml.find(f".//Trigger[ResourceID='{resource.findtext('ID')}']")
                timing = trigger.findtext("Frame/Start")
                candidates.setdefault(code, []).append(f"{event.name.split('.')[0]}@{timing}")
    # Keep general boss-bank speech distinct from confirmed event bindings.
    for number in (12, 21, 22, 27, 29, 38, 41, 42, 52):
        candidates[f"V_EGG_{number:03}"] = ["vs_boss_eggman_robo (combat)"]
    for number in range(82, 86):
        candidates[f"V_WHG_{number:03}"] = ["vs_boss_evil (candidate only)"]
    for language, suffix, prefix in (("English","e",""), ("Japanese","j","ja/")):
        voices = eggman(source / "full" / f"vs_boss_eggman_robo_{suffix}.cpk")
        voices.update(eggman(source / "full" / f"vs_boss_evil_{suffix}.cpk"))
        voices.update(embedded(source / language / "se_player_evil_vo.csb"))
        for code in sorted(candidates):
            data = next(v for k, v in voices.items() if code + "_" in k and "Reverb" not in k)
            clips[prefix+code] = pcm(data)
    log = ["cue\tEnglish_ms\tJapanese_ms\tDragoon_event@frame"]
    for code, matches in sorted(candidates.items()):
        log.append(f"{code}\t{len(clips[code])//192}\t{len(clips['ja/'+code])//192}\t{', '.join(matches)}")
    out = bytearray(integer(48000) + integer(len(clips)))
    for name, data in sorted(clips.items()):
        out += string(name) + integer(len(data)//2) + data
    return out, "\n".join(log)+"\n"


def music(source):
    # The resident Super Sonic director asks for the boss_last2 cue. Preserve
    # all stream data and offsets, replacing just the shorter lookup name.
    original = (source / "full/bgm_boss_night_egg.csb").read_bytes()
    before = b"\0boss_night_egg\0"
    if original.count(before) != 1:
        raise ValueError("Unexpected Egg Dragoon music bank")
    result = original.replace(before, b"\0boss_last2\0".ljust(len(before), b"\0"))
    if cue(CueTable(CueTable(result).blob(1, "utf")), 0) != "boss_last2":
        raise ValueError("Music cue mismatch")
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    if args.output.exists():
        parser.error("Choose a new staging directory")
    geometry = scene(args.source)
    bank, log = audio(args.source)
    assets = {"Scene.bin": geometry, "Audio.bin": bank, "bgm_boss_last2.csb": music(args.source)}
    target = args.output / "SoloGaia/Dragoon"
    target.mkdir(parents=True)
    for name, data in assets.items():
        (target/name).write_bytes(data)
        print(hashlib.sha256(data).hexdigest(), " SoloGaia/Dragoon/" + name)
    (args.output/"dragoon-voices.tsv").write_text(log, encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
