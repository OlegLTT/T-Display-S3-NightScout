"""Verify built applications and prepare the HTTPS OTA feeds for GitHub Pages."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import struct
import subprocess

ROOT = Path(__file__).resolve().parents[1]
BASE = 'https://olegltt.github.io/T-Display-S3-NightScout/'
BOARDS = {'tdisplay': ('lilygo-t-display-s3', 9), 'cores3': ('m5cores3', 9), 'm5stack': ('m5stack', 0)}


def verify(board, version):
    environment, chip = BOARDS[board]
    build = ROOT / '.pio/build' / environment
    data = (build / 'firmware.bin').read_bytes()
    assert len(data) >= 384 and data[0] == 0xE9 and data[23] == 1, 'Expected application with image SHA-256'
    assert int.from_bytes(data[12:14], 'little') == chip, 'Wrong chip'
    assert data[32:36] == b'\x32\x54\xcd\xab', 'Expected esp_app_desc_t'
    magic, image_board, image_version, _ = struct.unpack('<16s16s16s16s', data[288:352])
    assert magic == b'NSMONITOR-OTA1'.ljust(16, b'\0'), 'Missing fixed-offset OTA identity'
    assert image_board == board.encode().ljust(16, b'\0'), 'Wrong board identity'
    assert image_version == version.encode().ljust(16, b'\0'), 'Wrong firmware version'
    assert data[-32:] == hashlib.sha256(data[:-32]).digest(), 'Image SHA-256 mismatch'
    assert data[0xB0:0xD0] == hashlib.sha256((build / 'firmware.elf').read_bytes()).digest(), 'ELF mismatch'
    table = (build / 'partitions.bin').read_bytes()
    slots, nvs = {}, None
    for pos in range(0, len(table), 32):
        entry = table[pos:pos + 32]
        if len(entry) != 32 or entry[:2] != b'\xaa\x50':
            break
        _, kind, subtype, offset, size, _, _ = struct.unpack('<HBBII16sI', entry)
        if kind == 0:
            slots[subtype] = (offset, size)
        if kind == 1 and subtype == 2:
            nvs = (offset, size)
    assert set(slots) == {0x10, 0x11}, 'OTA requires two application slots'
    assert slots[0x10][0] == 0x10000
    assert slots[0x10][0] + slots[0x10][1] <= slots[0x11][0]
    assert nvs == (0x9000, 0x5000), 'Keep existing settings at the same address'
    assert all(len(data) <= size for _, size in slots.values()), 'Application does not fit both OTA slots'
    if board == 'm5stack':
        assert slots == {0x10: (0x10000, 0x1E0000), 0x11: (0x1F0000, 0x1E0000)}
    return {'schema': 1, 'version': version, 'board': board, 'size': len(data),
            'sha256': hashlib.sha256(data).hexdigest(),
            'url': BASE + f'firmware/v{version}/{board}-app.bin'}


def main():
    default = re.search(r'NS_FIRMWARE_VERSION "([^"]+)"',
                        (ROOT / 'src/firmware_version.h').read_text(encoding='utf-8')).group(1)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--version', default=default)
    parser.add_argument('--verify-only', action='store_true')
    args = parser.parse_args()
    if not re.fullmatch(r'\d{1,5}\.\d{1,5}\.\d{1,5}', args.version) or len(args.version) >= 16:
        parser.error('Invalid OTA firmware version')
    if not args.verify_only and subprocess.check_output(
            ['git', '-C', str(ROOT), 'status', '--porcelain', '--', 'src', 'include', 'platformio.ini']):
        parser.error('Commit verified firmware sources before publishing OTA images')
    # Validate every board before replacing any live-feed input.
    manifests = {board: verify(board, args.version) for board in BOARDS}
    for board, manifest in manifests.items():
        if not args.verify_only:
            target = ROOT / f'docs/firmware/v{args.version}/{board}-app.bin'
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(ROOT / '.pio/build' / BOARDS[board][0] / 'firmware.bin', target)
            directory = ROOT / 'docs/ota'
            directory.mkdir(exist_ok=True)
            # v1.1.0 uses a strict GSON container parser: keep '{' / '}' at the exact edges.
            (directory / f'{board}.json').write_text(json.dumps(manifest, separators=(',', ':')), encoding='utf-8')
        print(f'PASS OTA: {board}, {manifest["size"]} bytes, SHA-256 {manifest["sha256"]}')


if __name__ == '__main__':
    main()
