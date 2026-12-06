from pathlib import Path
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))

from extend_arcade_data import Archives


class ArcadeArchivePackingTests(unittest.TestCase):
    def test_payload_alignment_does_not_add_padding_after_a_record(self):
        # Plain ARL/AR fixtures do not need the Xbox decompression library.
        archives = Archives.__new__(Archives)
        with tempfile.TemporaryDirectory() as temp:
            listing = Path(temp) / "Test.arl"
            split = listing.with_suffix(".ar.00")
            split.write_bytes(struct.pack("<4I", 0, 16, 20, 64))
            listing.write_bytes(b"ARL2" + struct.pack("<2I", 1, 16))

            payloads = {"First.xml": b"x", "Second.xml": b"abc"}
            archives.rewrite(listing, payloads)

            data = split.read_bytes()
            position = 16
            for payload in payloads.values():
                length, size, offset = struct.unpack_from("<3I", data, position)
                self.assertEqual((position + offset) % 64, 0)
                self.assertEqual(length, offset + size)
                self.assertEqual(data[position + offset:position + length], payload)
                position += length
            self.assertEqual(position, len(data))
            self.assertEqual(struct.unpack_from("<I", listing.read_bytes(), 8)[0], len(data))


if __name__ == "__main__":
    unittest.main()
