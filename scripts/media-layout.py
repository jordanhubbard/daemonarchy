#!/usr/bin/env python3
"""Record and compare the boot layout of a release image.

  media-layout.py manifest IMAGE [--out FILE]
  media-layout.py compare BASELINE.json CANDIDATE.json [--waivers FILE] [--require-pi4-esp]

`manifest` reads a raw image (or a .xz, streamed) without mounting or
writing anything. It records the protective MBR, every GPT entry, the
ISO 9660 El Torito boot catalogue and, for every EFI System Partition,
its size, FAT type, volume label and file list with SHA-256 digests.

`compare` fails when the candidate regresses against the baseline (the
previous release): a boot path disappears, an ESP shrinks, its FAT type
changes to a smaller one, or a file the baseline ESP carried is missing.
Each regression names a field; a waiver file may list fields that the
operator has explicitly accepted, as {"waive": {"field": "reason"}}.
A waiver without a reason is refused.

1.6.0 shipped an amd64 ESP that shrank from 10 MiB FAT16 to 2 MiB FAT12
and was ignored by Apple firmware; no gate compared media with 1.5.1.

--require-pi4-esp (the aarch64 release) additionally requires the primary
ESP to be FAT16 or larger and to carry the Raspberry Pi 4 UEFI first-stage
firmware beside the EFI loader. These are requirements, not regressions, and
cannot be waived. A larger ESP with more files is never a regression.
"""
import argparse, hashlib, io, json, lzma, struct, subprocess, sys, tempfile, uuid
from pathlib import Path

SECTOR = 512
ESP = 'c12a7328-f81f-11d2-ba4b-00a0c93ec93b'
FREEBSD_BOOT = '83bd6b9d-7f41-11dc-be0b-001560b84f0f'
FAT_RANK = {'FAT12': 12, 'FAT16': 16, 'FAT32': 32}
HEAD = 256 * 1024 * 1024  # GPT, ESPs and the El Torito catalogue live early


def read_head(image: Path) -> bytes:
    if image.suffix == '.xz':
        with lzma.open(image) as stream:
            return stream.read(HEAD)
    with image.open('rb') as stream:
        return stream.read(HEAD)


def fat_info(volume: bytes) -> dict:
    bpb = volume[:SECTOR]
    if bpb[510:512] != b'\x55\xaa':
        return {'fat_type': None}
    bps, spc, reserved, fats, roots, total16 = struct.unpack_from('<HBHBHH', bpb, 11)
    fatsz16, = struct.unpack_from('<H', bpb, 22)
    total32, = struct.unpack_from('<I', bpb, 32)
    fatsz32, = struct.unpack_from('<I', bpb, 36)
    if not bps or not spc:
        return {'fat_type': None}
    total = total16 or total32
    fatsz = fatsz16 or fatsz32
    rootsecs = (roots * 32 + bps - 1) // bps
    clusters = (total - reserved - fats * fatsz - rootsecs) // spc
    # Microsoft's definition: the cluster count alone selects the FAT type.
    kind = 'FAT12' if clusters < 4085 else 'FAT16' if clusters < 65525 else 'FAT32'
    label = bpb[71:82] if kind == 'FAT32' else bpb[43:54]
    return {'fat_type': kind, 'clusters': clusters, 'bytes_per_sector': bps,
            'volume_label': label.decode('ascii', 'replace').strip()}


def fat_files(volume: bytes) -> dict:
    """List files with digests using mtools on a private copy."""
    files = {}
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / 'esp.img'
        path.write_bytes(volume)
        listing = subprocess.run(['mdir', '-/', '-b', '-i', str(path), '::'],
                                 capture_output=True, text=True)
        if listing.returncode:
            return {'error': listing.stderr.strip()[:200]}
        for name in listing.stdout.splitlines():
            name = name.strip()
            if not name or name.endswith('/'):
                continue
            rel = name[3:] if name.startswith('::/') else name.lstrip(':/')
            body = subprocess.run(['mtype', '-i', str(path), '::/' + rel],
                                  capture_output=True)
            if body.returncode == 0 and not rel.endswith('/.') and not rel.endswith('/..'):
                files[rel.upper()] = {'bytes': len(body.stdout),
                                      'sha256': hashlib.sha256(body.stdout).hexdigest()}
    return files


def gpt(head: bytes) -> list:
    header = head[SECTOR:2 * SECTOR]
    if header[:8] != b'EFI PART':
        return []
    lba, count, size = struct.unpack_from('<QII', header, 72)
    entries = []
    for i in range(count):
        raw = head[lba * SECTOR + i * size: lba * SECTOR + (i + 1) * size]
        if len(raw) < 128 or raw[:16] == b'\0' * 16:
            continue
        first, last = struct.unpack_from('<QQ', raw, 32)
        entries.append({'index': i + 1, 'type': str(uuid.UUID(bytes_le=raw[:16])),
                        'start_lba': first, 'sectors': last - first + 1,
                        'name': raw[56:128].decode('utf-16-le', 'replace').rstrip('\0')})
    return entries


def el_torito(head: bytes) -> list:
    """Return the El Torito entries: platform and whether they are bootable."""
    for sector in range(16, 32):
        vd = head[sector * 2048:(sector + 1) * 2048]
        if len(vd) < 2048 or vd[1:6] != b'CD001':
            return []
        if vd[0] == 255:
            return []
        if vd[0] == 0 and vd[7:30].rstrip(b'\0') == b'EL TORITO SPECIFICATION':
            catalog, = struct.unpack_from('<I', vd, 0x47)
            data = head[catalog * 2048:catalog * 2048 + 2048]
            if len(data) < 64:
                return [{'error': 'catalogue beyond scanned head'}]
            entries = [{'platform': data[1], 'bootable': data[32] == 0x88,
                        'sectors': struct.unpack_from('<H', data, 32 + 6)[0]}]
            offset = 64
            while offset + 32 <= len(data) and data[offset] in (0x90, 0x91):
                platform, count = data[offset + 1], struct.unpack_from('<H', data, offset + 2)[0]
                for n in range(count):
                    e = data[offset + 32 * (n + 1): offset + 32 * (n + 2)]
                    entries.append({'platform': platform, 'bootable': e[0] == 0x88,
                                    'sectors': struct.unpack_from('<H', e, 6)[0]})
                last = data[offset] == 0x91
                offset += 32 * (count + 1)
                if last:
                    break
            return entries
    return []


def manifest(image: Path) -> dict:
    head = read_head(image)
    parts = gpt(head)
    mbr = [head[446 + 16 * i + 4] for i in range(4)] if head[510:512] == b'\x55\xaa' else []
    esps = []
    for part in parts:
        if part['type'] != ESP:
            continue
        start, length = part['start_lba'] * SECTOR, part['sectors'] * SECTOR
        if start + length > len(head):
            esps.append({'index': part['index'], 'error': 'ESP beyond scanned head'})
            continue
        volume = head[start:start + length]
        esps.append({'index': part['index'], 'bytes': length, **fat_info(volume),
                     'files': fat_files(volume)})
    catalogue = el_torito(head)
    boot_paths = set()
    if any(e.get('fat_type') for e in esps):
        boot_paths.add('gpt-efi')
    if any(p['type'] == FREEBSD_BOOT for p in parts):
        boot_paths.add('gpt-freebsd-boot')
    if any(e.get('platform') == 0 and e.get('bootable') for e in catalogue):
        boot_paths.add('el-torito-bios')
    if any(e.get('platform') == 0xEF and e.get('bootable') for e in catalogue):
        boot_paths.add('el-torito-efi')
    return {'schema': 'daemonarchy/media-layout@1', 'image': image.name,
            'mbr_partition_types': mbr, 'gpt': parts, 'el_torito': catalogue,
            'boot_paths': sorted(boot_paths),
            'esps': esps}


def primary_esp(m: dict):
    """The largest valid ESP is the one firmware should use."""
    valid = [e for e in m['esps'] if e.get('fat_type')]
    return max(valid, key=lambda e: e['bytes']) if valid else None


PI4_ESP_FILES = ('EFI/BOOT/BOOTAA64.EFI', 'RPI_EFI.FD', 'CONFIG.TXT', 'START4.ELF',
                 'FIXUP4.DAT', 'BCM2711-RPI-4-B.DTB')


def pi4_esp_problems(cand: dict) -> list:
    """What the Pi 4 EEPROM and pftf UEFI need on the medium's ESP."""
    c = primary_esp(cand)
    if not c:
        return [('pi4.esp.present', 'candidate has no readable ESP for the Raspberry Pi 4')]
    problems = []
    if FAT_RANK[c['fat_type']] < FAT_RANK['FAT16']:
        problems.append(('pi4.esp.fat_type', f"Pi 4 ESP is {c['fat_type']}, not FAT16 or FAT32"))
    files = c.get('files') if isinstance(c.get('files'), dict) else {}
    for name in PI4_ESP_FILES:
        if name not in files:
            problems.append((f'pi4.esp.file.{name}', f'Pi 4 ESP lacks {name}'))
    return problems


def compare(base: dict, cand: dict) -> list:
    problems = []
    for path in base['boot_paths']:
        if path not in cand['boot_paths']:
            problems.append((f'boot_path.{path}', f'boot path {path} is missing'))
    b, c = primary_esp(base), primary_esp(cand)
    if b and not c:
        problems.append(('esp.present', 'candidate has no readable ESP'))
    if b and c:
        if c['bytes'] < b['bytes']:
            problems.append(('esp.bytes', f"ESP shrank from {b['bytes']} to {c['bytes']} bytes"))
        if FAT_RANK[c['fat_type']] < FAT_RANK[b['fat_type']]:
            problems.append(('esp.fat_type', f"ESP changed from {b['fat_type']} to {c['fat_type']}"))
        if isinstance(b.get('files'), dict) and isinstance(c.get('files'), dict):
            for name in sorted(set(b['files']) - set(c['files'])):
                problems.append((f'esp.file.{name}', f'ESP lost {name}'))
    return problems


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest='command', required=True)
    m = sub.add_parser('manifest')
    m.add_argument('image', type=Path)
    m.add_argument('--out', type=Path)
    c = sub.add_parser('compare')
    c.add_argument('baseline', type=Path)
    c.add_argument('candidate', type=Path)
    c.add_argument('--waivers', type=Path)
    c.add_argument('--require-pi4-esp', action='store_true')
    args = parser.parse_args()
    if args.command == 'manifest':
        text = json.dumps(manifest(args.image), indent=2, sort_keys=True) + '\n'
        if args.out:
            args.out.write_text(text)
        else:
            sys.stdout.write(text)
        return 0
    waive = {}
    if args.waivers:
        waive = json.loads(args.waivers.read_text()).get('waive', {})
        for field, reason in waive.items():
            if not isinstance(reason, str) or not reason.strip():
                parser.error(f'waiver for {field} has no reason')
    problems = compare(json.loads(args.baseline.read_text()), json.loads(args.candidate.read_text()))
    failed = [(f, msg) for f, msg in problems if f not in waive]
    for field, msg in problems:
        print(('WAIVED ' if field in waive else 'REGRESSION ') + f'{field}: {msg}'
              + (f' ({waive[field]})' if field in waive else ''))
    missing = pi4_esp_problems(json.loads(args.candidate.read_text())) if args.require_pi4_esp else []
    for field, msg in missing:
        print(f'REQUIRED {field}: {msg}')
    if failed or missing:
        return 1
    print('No media-layout regression against the baseline.')
    if args.require_pi4_esp:
        print('The ESP carries the Raspberry Pi 4 UEFI first-stage firmware.')
    return 0


if __name__ == '__main__':
    sys.exit(main())
