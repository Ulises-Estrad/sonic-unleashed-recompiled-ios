"""Sample the supplied boss title animation for the native 60 Hz arena."""

import struct
from pathlib import Path


def title_card(path: Path) -> bytes:
    # CPJ resource pointers are relative to its payload. Only read the
    # name_so scene and its Dragoon animation. Other scenes have different casts.
    data = path.read_bytes()
    if data[:4] != b"CPAF" or data[40:44] != b"nCPJ":
        raise ValueError("Expected the BossCommon name project")
    raw = data[40:]

    def word(pos):
        return struct.unpack_from(">I", raw, pos)[0]

    def num(pos):
        return struct.unpack_from(">f", raw, pos)[0]

    def lookup(table, count, key):
        for offset in range(table, table + 8*count, 8):
            if raw.startswith(key + b"\0", word(offset)):
                return word(offset + 4)
        raise ValueError(f"Missing title entry {key!r}")

    def track(addr, tick, alpha):
        count, keys = word(addr+4), word(addr+8)
        if not 0 < count <= 16:
            raise ValueError("Invalid boss title key count")
        first = keys
        while first < keys + 24*(count-1) and tick >= word(first+24):
            first += 24
        value = lambda p: (word(p+4) & 255)/255 if alpha else num(p+4)
        left = value(first)
        if tick <= word(first) or first == keys + 24*(count-1) or word(first+8) == 0:
            return left
        span = word(first+24) - word(first)
        u = (tick - word(first)) / span
        right = value(first+24)
        if word(first+8) == 1:
            return left + u*(right-left)
        # Hermite slopes in the name project are per frame.
        m0, m1 = num(first+16)*span, num(first+36)*span
        return left + u*u*(3-2*u)*(right-left) + u*(1-u)*((1-u)*m0-u*m1)

    index = lookup(word(0x28), word(0x20), b"name_so")
    scene = word(word(0x24) + 4*index)
    anim = lookup(word(scene+60), word(scene+52), b"04_Anim")
    groups = word(scene+40)
    motion = word(word(scene+56) + 8*anim + 4)
    if num(scene+8) != 60 or num(scene+16) != 180 or word(scene+36) != 3:
        raise ValueError("Unexpected title clock or hierarchy")

    def node(group, child):
        return word(word(groups+16*group+4) + 4*child)

    # Two sets of coloured streaks sandwich the silver letters and their glints.
    out = bytearray()
    for group, parts in enumerate(((1, 2, 3), (19, 20, 21, 22), (1, 2, 3))):
        parent = word(node(group, 0)+48)
        base_x, base_y = num(parent+4), num(parent+8)
        for child in parts:
            cast = node(group, child)
            sub = word(word(cast+64))
            if sub != (37 if child in (19, 20) else 45 if group == 1 else 28):
                raise ValueError("Wrong title artwork")
            uv = word(scene+32) + sub*20
            out += struct.pack("<II4f", word(uv), word(cast+56) & 1,
                               *struct.unpack_from(">4f", raw, uv+4))
            init = word(cast+48)
            layer = word(motion+8*group+4) + 8*child
            mask, cursor = word(layer), word(layer+4)
            tracks = {}
            for bit in (1, 5, 7):
                if mask & (1 << bit):
                    tracks[bit] = cursor
                    cursor += 12
            if mask not in (0x82, 0xa2, 0x80):
                raise ValueError("Unexpected title channels")
            for tick in range(181):
                # The glint is a child of the corresponding word. It only
                # appears while that word is stationary at its resting pose.
                anchor = word(node(group,child-1)+48) if child in (20,22) else init
                x = track(tracks[1], tick, False) if 1 in tracks else num(anchor+4)
                y = num(anchor+8)
                width = (num(cast+28)-num(cast+12))*num(init+16)
                sy = track(tracks[5], tick, False) if 5 in tracks else num(init+20)
                height = (num(cast+24)-num(cast+16))*sy
                opacity = track(tracks[7], tick, True)
                out += struct.pack("<5f", base_x+x+width*.5+num(cast+12)*num(init+16),
                                   base_y+y, width, height, opacity)
    return bytes(out)
