"""Exercise the OTA publisher against real builds without modifying those files."""
import importlib.util
import re
from pathlib import Path
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('package_ota', ROOT / 'scripts/package_ota.py')
package_ota = importlib.util.module_from_spec(spec)
spec.loader.exec_module(package_ota)


class PackageTests(unittest.TestCase):
    def setUp(self):
        self.board = 'm5stack'
        self.build = ROOT / '.pio/build/m5stack'
        self.firmware = self.build / 'firmware.bin'
        self.table = self.build / 'partitions.bin'
        self.version = re.search(r'NS_FIRMWARE_VERSION "([^"]+)"',
                                 (ROOT / 'src/firmware_version.h').read_text(encoding='utf-8')).group(1)

    def verify_modified(self, target, content):
        original = Path.read_bytes

        def read(path):
            return content if path == target else original(path)

        with patch.object(Path, 'read_bytes', read):
            with self.assertRaises(AssertionError):
                package_ota.verify(self.board, self.version)

    def test_all_current_images(self):
        for board in package_ota.BOARDS:
            image = package_ota.verify(board, self.version)
            self.assertEqual(image['board'], board)
            self.assertEqual(image['version'], self.version)
            self.assertEqual(len(image['sha256']), 64)

    def test_corrupt_application(self):
        data = bytearray(self.firmware.read_bytes())
        data[-100] ^= 1
        self.verify_modified(self.firmware, bytes(data))

    def test_wrong_board_and_version(self):
        for offset in (304, 320):
            data = bytearray(self.firmware.read_bytes())
            data[offset] ^= 1
            self.verify_modified(self.firmware, bytes(data))

    def test_legacy_single_slot(self):
        data = bytearray(self.table.read_bytes())
        for pos in range(0, len(data), 32):
            if data[pos:pos + 2] == b'\xaa\x50' and data[pos + 2:pos + 4] == b'\x00\x11':
                data[pos + 2] = 1
                break
        self.verify_modified(self.table, bytes(data))

    def test_moved_settings(self):
        data = bytearray(self.table.read_bytes())
        self.assertEqual(data[2:4], b'\x01\x02')
        data[4:8] = (0xA000).to_bytes(4, 'little')
        self.verify_modified(self.table, bytes(data))


if __name__ == '__main__':
    unittest.main()
