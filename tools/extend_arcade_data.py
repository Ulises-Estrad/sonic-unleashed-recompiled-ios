"""Extend a prepared Arcade IPA's data with the daytime bosses, Act 5 and CrossWorlds music."""

from __future__ import annotations

import argparse
import ctypes
from dataclasses import dataclass
import json
from pathlib import Path, PurePosixPath
import shutil
import struct
import tempfile
import xml.etree.ElementTree as ET
import zipfile

from build_arcade_mod import DEFAULT_CATALOG, create_select_xml, load_catalog, remove_collectible_layers, zero_experience_rewards
from build_crossworlds_music import build as build_music
from inject_userdata_into_ipa import app_prefix
from refine_arcade_gameplay_data import remove_life_objects


ACT5 = "ActD_MykonosAct5"
ACT5_SEQUENCE = "GoToMykonosActionAct5"
BOSSES = {
    "GoToAfricaBoss": ("BossEggBeetle", "SR_EnterAfricaDayBoss", "bFlag_StgClear_Africa_B1"),
    "GoToEUBoss": ("BossEggRayBird", "SR_EnterEUDayBoss", "bFlag_StgClear_EuropeanCity_B1"),
    "GoToBeachBoss": ("BossEggLancer", "SR_EnterBeachDayBoss", "bFlag_StgClear_SouthEastAsia_B1"),
}
BOSS_SOUND = ("bgm_boss_day.csb", "bgm_jingle_bossclear.csb", "bgm_jingle_bossclear.cpk")
ATTRACT_MOVIE = "game/movie/evmo_title_loop.sfd"


@dataclass
class ArchiveEntry:
    name: str
    data: bytes
    stamp: tuple[int, int]


class Archives:
    def __init__(self, decoder: Path):
        self.codec = ctypes.CDLL(str(decoder.resolve()))
        self.codec.msxca_decompress.argtypes = (
            ctypes.c_char_p, ctypes.c_size_t, ctypes.POINTER(ctypes.c_void_p),
            ctypes.POINTER(ctypes.c_size_t),
        )
        self.codec.msxca_free.argtypes = (ctypes.c_void_p,)
        self.codec.msxca_free.restype = None

    def expand(self, source: Path) -> bytes:
        data = source.read_bytes()
        if not data.startswith(b"\x0f\xf5\x12\xee"):
            return data
        result, size = ctypes.c_void_p(), ctypes.c_size_t()
        if self.codec.msxca_decompress(data, len(data), ctypes.byref(result), ctypes.byref(size)):
            raise ValueError(f"Unable to expand Xbox archive: {source}")
        try:
            return ctypes.string_at(result, size.value)
        finally:
            self.codec.msxca_free(result)

    def entries(self, source: Path) -> tuple[bytes, list[ArchiveEntry]]:
        data = self.expand(source)
        header = data[:16]
        if struct.unpack_from("<3I", header) != (0, 16, 20):
            raise ValueError(f"Unsupported AR header in {source}")
        position = 16
        entries = []
        while position < len(data):
            length, size, offset, lo, hi = struct.unpack_from("<5I", data, position)
            if not 20 <= offset <= offset + size <= length <= len(data) - position:
                raise ValueError(f"Invalid AR record at {position} in {source}")
            name_end = data.index(0, position + 20, position + offset)
            name = data[position + 20:name_end].decode("utf-8")
            entries.append(ArchiveEntry(name, data[position + offset:position + offset + size], (lo, hi)))
            position += length
        return header, entries

    def files(self, source: Path) -> dict[str, bytes]:
        return {entry.name: entry.data for entry in self.entries(source)[1]}

    def rewrite(self, listing: Path, edits: dict[str, bytes]) -> None:
        list_data = self.expand(listing)
        if list_data[:4] != b"ARL2":
            raise ValueError(f"Invalid ARL signature: {listing}")
        count = struct.unpack_from("<I", list_data, 4)[0]
        pending = dict(edits)
        splits: list[tuple[Path, bytes, list[ArchiveEntry], bool]] = []
        filenames: list[str] = []
        for index in range(count):
            path = listing.with_suffix(f".ar.{index:02d}")
            header, entries = self.entries(path)
            changed = False
            for entry in entries:
                if entry.name in pending:
                    entry.data = pending.pop(entry.name)
                    changed = True
            splits.append((path, header, entries, changed))
        if pending:
            path, header, entries, _ = splits[-1]
            entries.extend(ArchiveEntry(name, data, (0, 0)) for name, data in pending.items())
            splits[-1] = (path, header, entries, True)
        sizes = list(struct.unpack_from(f"<{count}I", list_data, 8))
        for index, (path, header, entries, changed) in enumerate(splits):
            filenames.extend(entry.name for entry in entries)
            if not changed:
                continue
            output = bytearray(header)
            alignment = struct.unpack_from("<I", header, 12)[0] or 4
            for entry in entries:
                name = entry.name.encode("utf-8") + b"\0"
                position = len(output)
                offset = 20 + len(name)
                offset += (-(position + offset)) % alignment
                # HedgeArcPack aligns the start of each payload only. The next
                # record begins immediately after this payload.
                length = offset + len(entry.data)
                output.extend(struct.pack("<5I", length, len(entry.data), offset, *entry.stamp))
                output.extend(name)
                output.extend(bytes(offset - 20 - len(name)))
                output.extend(entry.data)
            path.write_bytes(output)
            sizes[index] = len(output)
            if self.entries(path)[1] != entries:
                raise ValueError(f"Repacked archive failed verification: {path}")
        encoded = [name.encode("utf-8") for name in filenames]
        listing.write_bytes(
            b"ARL2" + struct.pack(f"<{count + 1}I", count, *sizes)
            + b"".join(bytes((len(name),)) + name for name in encoded)
        )


def xml_bytes(root: ET.Element) -> bytes:
    return ET.tostring(root, encoding="utf-8", xml_declaration=True)


def launch_sequence(entry: str, clear_flag: str) -> bytes:
    root = ET.Element("MicroSequence")
    for action, fields in (
        ("MicroSequence", {"FileName": entry}),
        ("RegisterClearFlag", {"FlagName": clear_flag}),
        ("WaitStageEnd", {"WhenTerminate": "GoToWorldMapWithSave", "WhenAbort": "GoToWorldMap"}),
        ("AutoSave", {}),
        ("MicroSequence", {"FileName": "GoToWorldMap"}),
    ):
        unit = ET.SubElement(root, "SequenceUnit")
        ET.SubElement(unit, "type").text = action
        params = ET.SubElement(unit, "param")
        for key, value in fields.items():
            ET.SubElement(params, key).text = value
    return xml_bytes(root)


def patch_application(root: Path, archives: Archives, author: dict[str, bytes]) -> None:
    author_stage_list = ET.fromstring(author["StageList.xml"])
    act5 = author_stage_list.find("./Mykonos/day/ActD_SubMykonos_03")
    if act5 is None or act5.findtext("main/SeqId") != ACT5_SEQUENCE:
        raise ValueError("The Act 5 mod does not define the expected additional stage slot")
    act5_row = act5.find("main")
    assert act5_row is not None
    for gate in act5_row.findall("EnableFlag"):
        act5_row.remove(gate)

    for listing in sorted(root.glob("*/#Application.arl")) + sorted(root.glob("dlc/*/#Application.arl")):
        members = archives.files(listing.with_suffix(".ar.00"))
        stages = ET.fromstring(members["StageList.xml"])
        apotos = stages.find("./Mykonos/day")
        if apotos is None:
            raise ValueError(f"Missing Apotos stage table: {listing}")
        placeholder = apotos.find(act5.tag)
        if placeholder is not None:
            if placeholder.findtext("main/SeqId") != "PlayMykonosActionSub03":
                raise ValueError(f"Unexpected Apotos Act 5 placeholder: {listing}")
            apotos.remove(placeholder)
        apotos.append(act5)
        found = set()
        for group in stages.iter("dayBoss"):
            row = group.find("main")
            if row is None or (sequence := row.findtext("SeqId")) not in BOSSES:
                continue
            found.add(sequence)
            # Only the retail normal battle is a playable Arcade entry.
            for variant in list(group):
                if variant is not row:
                    group.remove(variant)
            for gate in row.findall("EnableFlag"):
                row.remove(gate)
            for medal in ("MaxSunMedalNum", "MaxMoonMedalNum"):
                row.find(medal).text = "0"
        if found != BOSSES.keys():
            raise ValueError(f"Native stage table is missing a daytime boss: {listing}")
        tree = ET.fromstring(members["ArchiveTree.xml"])
        family = next(element for element in tree.findall("DefArchive")
                      if element.findtext("Name") == "ActD_Sub_Mykonos")
        if not any(element.text == ACT5 for element in family.findall("Archive")):
            ET.SubElement(family, "Archive").text = ACT5

        edits = {
            "StageList.xml": xml_bytes(stages),
            "ArchiveTree.xml": xml_bytes(tree),
            "SR_EnterMykonosDayActionAct5.seq.xml": author["SR_EnterMykonosDayActionAct5.seq.xml"],
            f"{ACT5_SEQUENCE}.seq.xml": launch_sequence("SR_EnterMykonosDayActionAct5", "bFlag_StgClear_Mykonos_SD3"),
        }
        for sequence, (_, entry, flag) in BOSSES.items():
            if f"{entry}.seq.xml" not in members:
                raise ValueError(f"Missing retail stage entry {entry} in {listing}")
            edits[f"{sequence}.seq.xml"] = launch_sequence(entry, flag)
        archives.rewrite(listing, edits)


def clean_stage(game: Path, stage: str, archives: Archives, scratch: Path) -> None:
    listing = game / f"#{stage}.arl"
    edits = {}
    count = struct.unpack_from("<I", archives.expand(listing), 4)[0]
    for index in range(count):
        for name, contents in archives.files(listing.with_suffix(f".ar.{index:02d}")).items():
            original = contents
            if name.endswith(".stg.xml"):
                source, target = scratch / "stage.xml", scratch / "filtered.xml"
                source.write_bytes(contents)
                remove_collectible_layers(source, target)
                contents = target.read_bytes()
            elif name.endswith(".set.xml"):
                contents, _ = remove_life_objects(contents)
            elif name == "EnemySonic.prm.xml":
                source, target = scratch / "enemy.xml", scratch / "filtered.xml"
                source.write_bytes(contents)
                zero_experience_rewards(source, target)
                contents = target.read_bytes()
            if contents != original:
                edits[name] = contents
    if edits:
        archives.rewrite(listing, edits)


def prepare(baseline: Path, boss_data: Path, apotos: Path, masters: Path, decoder: Path, output: Path) -> None:
    if output.exists():
        raise ValueError(f"Output already exists: {output}")
    archives = Archives(decoder)
    catalog = load_catalog(DEFAULT_CATALOG)
    day = apotos / "TimeOfDay" / "Day"
    main = apotos / "Main"
    author = archives.files(main / "+#Application.ar.00")
    with tempfile.TemporaryDirectory(prefix="arcade-extension-", dir=output.parent) as working:
        root = Path(working) / "GameData"
        root.mkdir()
        with zipfile.ZipFile(baseline) as ipa:
            prefix = app_prefix(ipa) + "GameData/"
            for record in ipa.infolist():
                if not record.filename.startswith(prefix) or record.is_dir():
                    continue
                relative = record.filename[len(prefix):]
                # The Arcade title patch disables the retail idle attract movie.
                if relative in {ATTRACT_MOVIE, "BundledGameData-manifest.json"}:
                    continue
                parts = PurePosixPath(relative)
                if parts.is_absolute() or ".." in parts.parts:
                    raise ValueError(f"Invalid GameData path: {relative}")
                target = root.joinpath(*parts.parts)
                target.parent.mkdir(parents=True, exist_ok=True)
                with ipa.open(record) as source, target.open("wb") as destination:
                    shutil.copyfileobj(source, destination)

        game = root / "game"
        mod = root / "mods" / "DayStageArcade"
        for archive in ["BossCommon", *(boss[0] for boss in BOSSES.values())]:
            for prefix in ("", "#"):
                for entry in (boss_data / "game").glob(f"{prefix}{archive}.*"):
                    shutil.copy2(entry, game / entry.name)
            packed = boss_data / "game" / "Packed" / archive
            if archive != "BossCommon":
                shutil.copytree(packed, game / "Packed" / archive, dirs_exist_ok=True)
        for cue in BOSS_SOUND:
            shutil.copy2(boss_data / "game" / "Sound" / cue, game / "Sound" / cue)

        for prefix in ("", "#"):
            for entry in day.glob(f"{prefix}{ACT5}.*"):
                shutil.copy2(entry, game / entry.name)
        shutil.copytree(day / "Packed" / ACT5, game / "Packed" / ACT5)
        shutil.copytree(day / "work" / ACT5, mod / "work" / ACT5, dirs_exist_ok=True)
        # The stage's PicIndex already selects the author's daytime thumbnail.
        for filename in ("+WorldMap.arl", "+WorldMap.ar.00"):
            shutil.copy2(day / filename, mod / filename)
        for family in ("+SonicActionCommon_Mykonos", "+#SonicActionCommon_Mykonos", "+#SystemCommon", "+Application"):
            for entry in main.glob(f"{family}.*"):
                shutil.copy2(entry, mod / entry.name)
        # Retain the author's new-stage enemy dependencies alongside the base
        # game's archive tree. The retail extensions carry additional stage data.
        for path in [game / "#Application.arl", *sorted(root.glob("dlc/*/#Application.arl"))]:
            native = archives.files(path.with_suffix(".ar.00"))
            src = ET.fromstring(author["EnemyArchiveTree.xml"])
            dst = ET.fromstring(native["EnemyArchiveTree.xml"])
            name = "ActD_Sub_Mykonos"
            old = next(node for node in dst if node.findtext("Name") == name)
            new = next(node for node in src if node.findtext("Name") == name)
            for entry in new:
                if entry.tag != "Name" and not any(ET.tostring(entry).strip() == ET.tostring(node).strip() for node in old):
                    old.append(entry)
            archives.rewrite(path, {"EnemyArchiveTree.xml": xml_bytes(dst)})
        patch_application(root, archives, author)
        create_select_xml(catalog, mod / "work" / "SelectStage" / "Select.xml")
        for stage in (ACT5, *(boss[0] for boss in BOSSES.values())):
            clean_stage(game, stage, archives, Path(working))
        build_music(game / "Sound", masters, root / "ArcadeMusic")

        for filename in ("ArcadeBuild-manifest.json", "PreparedArcadeData-manifest.json"):
            path = root / filename
            manifest = json.loads(path.read_text(encoding="utf-8"))
            manifest["stage_count"] = catalog["expected_stage_count"]
            if "countries" in manifest:
                manifest["countries"] = {c["name"]: len(c["stages"]) for c in catalog["countries"]}
            if "uncompressed_bytes" in manifest:
                files = [p for p in root.rglob("*") if p.is_file() and p != path]
                manifest["file_count"] = len(files)
                manifest["uncompressed_bytes"] = sum(p.stat().st_size for p in files)
            path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")

        root.rename(output)
    print(f"Prepared {catalog['expected_stage_count']} entries in {output}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for option in ("baseline", "boss-data", "apotos", "masters", "decoder", "output"):
        parser.add_argument(f"--{option}", required=True, type=Path)
    options = vars(parser.parse_args())
    prepare(**options)
