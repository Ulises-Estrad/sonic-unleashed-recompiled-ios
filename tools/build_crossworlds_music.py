"""Build native stage cue banks from the three approved, loop-tagged FLACs."""

from __future__ import annotations

import argparse
import json
import math
from pathlib import Path
import re
import struct
import subprocess


TRACKS = {
    "bgm_stg_myk": "Windmill Isle - CrossWorlds - Full.flac",
    "bgm_stg_myk_act1": "Windmill Isle - CrossWorlds - Full.flac",
    "bgm_stg_euc": "Rooftop Run - CrossWorlds - Full.flac",
    "bgm_stg_chn": "Dragon Road - CrossWorlds - Full.flac",
}

# CRI UTF integer, float, string-address and data-reference field widths.
FIELD_WIDTHS = (1, 1, 2, 2, 4, 4, 8, 8, 4, 8, 4, 8)


class CueTable:
    def __init__(self, bank: bytes):
        self.bank = bank
        if bank[:4] != b"@UTF":
            raise ValueError("Expected a CRI UTF table")
        size, rows, strings, data, _, columns, stride, count = struct.unpack_from(
            ">IIIIIHHI", bank, 4
        )
        if size + 8 != len(bank) or not 24 <= rows <= strings <= data <= size:
            raise ValueError("Unexpected CRI UTF layout")
        self.data = data + 8
        self.rows: list[dict[str, tuple[int, int]]] = [{} for _ in range(count)]
        column = 32
        row_offset = 0
        for _ in range(columns):
            flags, name = struct.unpack_from(">BI", bank, column)
            column += 5
            name += strings + 8
            key = bank[name:bank.index(0, name, self.data)].decode("ascii")
            width = FIELD_WIDTHS[flags & 0x0F]
            storage = flags >> 4
            if storage == 3:
                column += width
            elif storage == 5:
                for index, row in enumerate(self.rows):
                    row[key] = (8 + rows + index * stride + row_offset, width)
                row_offset += width
            elif storage != 1:
                raise ValueError("Unsupported CRI UTF column storage")
        if column != rows + 8 or row_offset != stride:
            raise ValueError("Invalid CRI UTF column layout")

    def value(self, row: int, column: str) -> int:
        start, width = self.rows[row][column]
        return int.from_bytes(self.bank[start:start + width], "big")

    def blob(self, row: int, column: str) -> bytes:
        start, width = self.rows[row][column]
        if width != 8:
            raise ValueError("Expected a CRI UTF data reference")
        offset, size = struct.unpack_from(">II", self.bank, start)
        if self.data + offset + size > len(self.bank):
            raise ValueError("Data reference extends beyond the cue bank")
        return self.bank[self.data + offset:self.data + offset + size]

    def rebuild(
        self, blob_column: str, replacements: dict[int, bytes],
        values: dict[tuple[int, str], int] | None = None,
    ) -> bytes:
        encoded = bytearray(self.bank[:self.data])
        for row, fields in enumerate(self.rows):
            pos, _ = fields[blob_column]
            value = replacements[row] if row in replacements else self.blob(row, blob_column)
            struct.pack_into(">II", encoded, pos, len(encoded) - self.data, len(value))
            encoded.extend(value)
            encoded.extend(bytes((-len(encoded)) % 8))
        for (row, field), value in (values or {}).items():
            pos, width = self.rows[row][field]
            encoded[pos:pos + width] = value.to_bytes(width, "big")
        struct.pack_into(">I", encoded, 4, len(encoded) - 8)
        return bytes(encoded)


def decode_master(master: Path) -> tuple[bytes, int, int]:
    info = json.loads(subprocess.check_output([
        "ffprobe", "-v", "error", "-select_streams", "a:0",
        "-show_entries", "format_tags:stream=sample_rate,channels", "-of", "json", str(master),
    ]))
    tags = {key.upper(): value for key, value in info["format"]["tags"].items()}
    start, end = (int(tags[tag]) for tag in ("LOOPSTART", "LOOPEND"))
    stream = info["streams"][0]
    if (int(stream["sample_rate"]), stream["channels"]) != (48000, 2) or not 0 < start < end:
        raise ValueError(f"Invalid 48 kHz stereo loop master: {master}")
    pcm = subprocess.check_output([
        "ffmpeg", "-v", "error", "-i", str(master), "-f", "s16le", "-",
    ])
    if len(pcm) != end * 4:
        raise ValueError(f"Loop end does not match the last audio frame: {master}")
    return pcm, start, end


def prepare_stem(pcm: bytes, rate: int, channels: int) -> bytes:
    if (rate, channels) == (48000, 2):
        return pcm
    filters = ["-af", "lowpass=f=1700"] if channels == 1 else []
    # Process the complete stem before splitting it so the boost filter has
    # its normal history at the loop point, instead of starting from silence.
    return subprocess.check_output([
        "ffmpeg", "-v", "error", "-f", "s16le", "-ar", "48000", "-ac", "2", "-i", "-",
        *filters, "-ar", str(rate), "-ac", str(channels), "-f", "s16le", "-",
    ], input=pcm)


def measure_loudness(audio: bytes, input_format: list[str]) -> tuple[float, float]:
    result = subprocess.run([
        "ffmpeg", "-hide_banner", "-nostats", *input_format, "-i", "pipe:0",
        "-af", "ebur128=peak=true:framelog=verbose", "-f", "null", "-",
    ], input=audio, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, check=True)
    summary = result.stderr.decode().rsplit("Summary:", 1)[-1]
    integrated = re.search(r"\bI:\s*(-?[\d.]+) LUFS", summary)
    true_peak = re.search(r"\bPeak:\s*(-?[\d.]+) dBFS", summary)
    if not integrated or not true_peak:
        raise ValueError("Cannot measure loudness for a silent or invalid music stem")
    return float(integrated[1]), float(true_peak[1])


def match_loudness(
    stem: bytes, start: int, end: int, rate: int, channels: int, stock_loop: bytes,
) -> tuple[bytes, float]:
    pcm_format = ["-f", "s16le", "-ar", str(rate), "-ac", str(channels)]
    stock_level, _ = measure_loudness(stock_loop, ["-f", "adx"])
    frame_bytes = channels * 2
    loop = slice(start * frame_bytes, end * frame_bytes)
    loop_level, _ = measure_loudness(stem[loop], pcm_format)
    _, peak = measure_loudness(stem, pcm_format)
    ceiling_db = -1.5
    gain = stock_level - loop_level
    for _ in range(6):
        volume = f"volume={gain:.4f}dB"
        if peak + gain > ceiling_db:
            # Use a look-ahead limiter only when linear gain would clip.
            # Oversampling and headroom account for true peaks and ADX rounding.
            limit = math.pow(10, ceiling_db / 20)
            volume = (f"aresample=192000,{volume},alimiter=limit={limit:.6f}:"
                      f"attack=5:release=50:level=false:latency=true,aresample={rate}")
        normalized = subprocess.check_output([
            "ffmpeg", "-v", "error", *pcm_format, "-i", "-", "-af", volume,
            "-f", "s16le", "-",
        ], input=stem)
        if len(normalized) != len(stem):
            raise ValueError("Loudness matching changed the frame count of a music stem")
        measured, _ = measure_loudness(normalized[loop], pcm_format)
        error = stock_level - measured
        if abs(error) <= 0.25:
            return normalized, stock_level
        gain += error
    raise ValueError(f"Could not match the music stem to {stock_level:.1f} LUFS")


def encode_adx(pcm: bytes, start: int, end: int, rate: int, channels: int) -> tuple[bytes, int]:
    frame_size = channels * 2
    pcm = pcm[start * frame_size:end * frame_size]
    if len(pcm) != (end - start) * frame_size:
        raise ValueError("ADX segment extends beyond the prepared stem")
    adx = subprocess.check_output([
        "ffmpeg", "-v", "error", "-f", "s16le", "-ar", str(rate), "-ac", str(channels),
        "-i", "-", "-c:a", "adpcm_adx", "-f", "adx", "-",
    ], input=pcm)
    if adx[:2] != b"\x80\x00" or adx[7] != channels:
        raise ValueError("Encoder produced an unexpected ADX stream")
    count = end - start
    # FFmpeg cannot seek back to write the sample count on stdout. Supply
    # the real count so the native decoder skips final ADPCM block padding.
    return adx[:12] + struct.pack(">I", count) + adx[16:], count


def replace_music(bank: bytes, master: tuple[bytes, int, int], cue: str) -> bytes:
    top = CueTable(bank)
    sound_row = 3
    if top.value(sound_row, "ttype") != 4:
        raise ValueError("Cue bank has no expected sound-element table")
    elements = CueTable(top.blob(sound_row, "utf"))
    pcm, start, end = master
    if len(elements.rows) != 2:
        raise ValueError("Expected normal and boost stems in the stage bank")
    replacements = {}
    counts = {}
    for index in range(2):
        rate = elements.value(index, "sfreq")
        channels = elements.value(index, "nch")
        aax = CueTable(elements.blob(index, "data"))
        if [aax.value(row, "lpflg") for row in range(len(aax.rows))] != [0, 1]:
            raise ValueError("Expected an intro followed by a repeatable ADX segment")
        stem = prepare_stem(pcm, rate, channels)
        stem_start = round(start * rate / 48000)
        stem_end = round(end * rate / 48000)
        stem, stock_level = match_loudness(stem, stem_start, stem_end, rate, channels, aax.blob(1, "data"))
        intro, intro_count = encode_adx(stem, 0, stem_start, rate, channels)
        loop, loop_count = encode_adx(stem, stem_start, stem_end, rate, channels)
        measured, peak = measure_loudness(loop, ["-f", "adx"])
        if abs(measured - stock_level) > 0.5 or peak > -0.2:
            raise ValueError(f"Encoded {cue} stem {index} misses the loudness or peak target")
        print(f"{cue} {'normal' if index == 0 else 'boost'} loop: "
              f"stock {stock_level:.2f}, CrossWorlds {measured:.2f} LUFS, peak {peak:.2f} dBTP")
        replacements[index] = aax.rebuild("data", {0: intro, 1: loop})
        counts[index, "nsmpl"] = intro_count + loop_count
    return top.rebuild("utf", {sound_row: elements.rebuild("data", replacements, counts)})


def build(sound: Path, masters: Path, output: Path) -> None:
    output.mkdir(parents=True, exist_ok=True)
    for cue, filename in TRACKS.items():
        replaced = replace_music((sound / f"{cue}.csb").read_bytes(), decode_master(masters / filename), cue)
        target = output / f"{cue}.csb"
        target.write_bytes(replaced)
        print(f"{target.name}: {len(replaced):,} bytes")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for option in ("sound", "masters", "output"):
        parser.add_argument(f"--{option}", required=True, type=Path)
    args = parser.parse_args()
    build(args.sound, args.masters, args.output)
