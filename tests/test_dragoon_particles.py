"""Exercise the two Sparkle namespaces without requiring a game install."""
from pathlib import Path
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from dragoon_particles import ATMOSPHERE, GROUPS, particle_pack


def string(value):
    return (bytes([len(value)]) + value).ljust((len(value) + 4) & ~3, b"@")


def sprite():
    emitter = bytearray(36)
    struct.pack_into("<I", emitter, 0, 6)
    struct.pack_into("<3f", emitter, 20, 0, 0, 20)
    particle = bytearray(204)
    struct.pack_into("<f", particle, 0, 1.0)
    struct.pack_into("<4I", particle, 92, 255, 255, 66, 14)
    struct.pack_into("<3f", particle, 172, -.75, .75, .75)
    return (b"\x07Sparkle\x07CEffect" + string(b"EmitterChunk").ljust(20, b"@") +
            string(b"near_particle") + emitter + string(b"ParticleChunk") +
            string(b"CParticle") + particle + string(b"spring") +
            bytes(128) + string(b"boss_dg_magma00"))


class DragoonParticles(unittest.TestCase):
    def test_environment_uses_its_own_materials_and_preserves_mirrored_size(self):
        self.assertEqual(sum(n for _, n in GROUPS), 76)
        self.assertEqual(sum(n for _, n in ATMOSPHERE), 16)
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            (root / "boss_dg1_map_particle00.part-bin").write_bytes(sprite())
            (root / "boss_egb_particle00.part-bin").write_bytes(b"wrong namespace")
            key = "eff_com_meltblock_pt04_00"
            (root / "boss_dg_magma00.p-mat-bin").write_bytes(string(key.encode()))
            path = root / (key + ".dds")
            path.touch()
            textures = {}
            data = particle_pack(root, textures, [("particle00", 1)], "boss_dg1_map_")
            name = ("ed/" + key).encode()
            self.assertEqual(textures, {key: path})
            self.assertEqual(data, struct.pack("<2I", 1, len(name)) + name + struct.pack(
                "<I11f", 6, 1, 0, 0, 20, -.75, .75, .75, 1, 66/255, 14/255, 1))
            with self.assertRaisesRegex(ValueError, "layout"):
                particle_pack(root, {}, [("particle00", 2)], "boss_dg1_map_")
            with self.assertRaisesRegex(ValueError, "Invalid Sparkle"):
                particle_pack(root, {}, [("particle00", 1)])
