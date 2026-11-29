#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""Convert native EFI traced ISO media to separate-root USB media on FreeBSD.

The input is immutable. Native mkimg supplies a fresh GPT; the ESP and root
filesystem payload are retained, and only SLOTS.MAP changes within DATRACE.
This USB layout is not optical media and does not establish boot qualification.
"""
import argparse
import hashlib
import importlib.util
import json
from pathlib import Path
import stat
import subprocess
import uuid

ROOT = Path(__file__).resolve().parents[1]
ALIGN = 1 << 20


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


media = load('trace_media', ROOT/'scripts/make-install-trace.py')
policy = load('boot_medium', ROOT/'tools/boottrace/boot-medium.py')
fat = load('trace_fat', ROOT/'tools/boottrace/fat-volume.py')
stick = load('trace_stick', ROOT/'tools/boottrace/stick.py')


def node(path):
    info = path.lstat()
    if not stat.S_ISREG(info.st_mode):
        raise ValueError('regular nonsymlink input required')
    return info.st_dev, info.st_ino, info.st_size, info.st_mtime_ns, info.st_ctime_ns, info.st_mode


def raw_selection(path, gpt):
    entries = []
    for index in range(128):
        entry = gpt['table'][index*128:(index+1)*128]
        if entry[:16] == uuid.UUID(policy.BASIC_DATA).bytes_le:
            first = int.from_bytes(entry[32:40], 'little')
            last = int.from_bytes(entry[40:48], 'little')
            entries.append(dict(device='/dev/imagep'+str(index+1), disk='/dev/image',
                partition_uuid=str(uuid.UUID(bytes_le=entry[16:32])),start_lba=first,
                sectors=last-first+1,sector_bytes=512,disk_bytes=path.stat().st_size))
    if len(entries) != 1:
        raise ValueError('one raw trace partition required')
    return entries[0]


def region(source, source_offset, dest, dest_offset, count, compare=False):
    source.seek(source_offset)
    dest.seek(dest_offset)
    digest = hashlib.sha256()
    while count:
        data = source.read(min(count, ALIGN))
        if not data:
            raise ValueError('short retained image extent')
        if compare:
            if dest.read(len(data)) != data:
                raise ValueError('retained image extent changed')
        elif dest.write(data) != len(data):
            raise OSError('short image extent write')
        digest.update(data)
        count -= len(data)
    return digest.hexdigest()


def prepare(image, output, work):
    before = node(image)
    if output.exists() or output.is_symlink() or work.exists() or work.is_symlink():
        raise ValueError('output and work must be fresh')
    original_hash = media.digest(image)
    gpt = media.read_gpt(image)
    backup = media.read_gpt(image,gpt['backup'])
    if (len(gpt['table']) != 16384 or gpt['table'] != backup['table'] or
            len(gpt['entries']) != 2 or
            sorted(e['type'] for e in gpt['entries']) != sorted((media.EFI,uuid.UUID(policy.BASIC_DATA).bytes_le))):
        raise ValueError('only EFI plus DATRACE source layouts are supported')
    selection = raw_selection(image,gpt)
    esp = next(e for e in gpt['entries'] if e['type'] == media.EFI)
    esp_offset,esp_bytes = esp['start']*512,(esp['end']-esp['start']+1)*512
    with image.open('rb') as stream:
        def read(offset,length):
            stream.seek(offset)
            return stream.read(length)
        policy.validate_gpt(read,selection)
        filesystem = fat.validate_fat(read,selection,'NORMAL/0001.TXT')
        stream.seek(32768+40)
        label = stream.read(32).decode('ascii').rstrip(' ')
        bounds = policy.validate_iso_bounds(read,selection,label)
    volume = bounds['volume_bytes']
    if volume % 512 or not 32768 <= esp_offset < esp_offset+esp_bytes <= volume:
        raise ValueError('ESP must be wholly contained in the declared ISO payload')
    root_offset = ((ALIGN+esp_bytes+ALIGN-1)//ALIGN)*ALIGN
    trace_offset = ((root_offset+volume+ALIGN-1)//ALIGN)*ALIGN
    work.mkdir(mode=0o700)
    layout = work/'layout.img'
    subprocess.run(['mkimg','-s','gpt','-f','raw',
        '-p',f'efi::{esp_bytes}:{ALIGN}',
        '-p',f'freebsd-ufs/DA_LIVE::{volume}:{root_offset}',
        '-p',f'ms-basic-data/DATRACE::{selection["sectors"]*512}:{trace_offset}',
        '-o',str(layout)],check=True,timeout=120)
    generated = media.read_gpt(layout)
    generated_backup = media.read_gpt(layout,generated['backup'])
    expected = [(media.EFI,ALIGN,esp_bytes),
                (uuid.UUID(policy.ROOT_TYPE).bytes_le,root_offset,volume),
                (uuid.UUID(policy.BASIC_DATA).bytes_le,trace_offset,selection['sectors']*512)]
    if ([(e['type'],e['start']*512,(e['end']-e['start']+1)*512) for e in generated['entries']] != expected or
            generated['table'] != generated_backup['table'] or generated_backup['backup'] != 1 or
            generated['backup'] != layout.stat().st_size//512-1 or generated['table_lba'] != 2 or
            generated['guid'] == gpt['guid']):
        raise ValueError('native GPT differs from the requested USB layout')
    old_ids = {gpt['table'][i+16:i+32] for i in range(0,16384,128) if gpt['table'][i:i+16] != bytes(16)}
    new_ids = {generated['table'][i+16:i+32] for i in (0,128,256)}
    if len(new_ids) != 3 or bytes(16) in new_ids or new_ids & old_ids:
        raise ValueError('fresh distinct partition identities required')
    # Only metadata is copied from the placeholder image. Every intervening
    # output byte starts at zero, including the old ISO system area.
    tail_offset = generated_backup['table_lba']*512
    with output.open('xb') as dest,image.open('rb') as source,layout.open('rb') as native:
        dest.truncate(layout.stat().st_size)
        region(native,0,dest,0,32768)
        region(native,tail_offset,dest,tail_offset,layout.stat().st_size-tail_offset)
        region(source,esp_offset,dest,ALIGN,esp_bytes)
        region(source,32768,dest,root_offset+32768,volume-32768)
        dest.seek(root_offset+17*2048)
        dest.write(b'\xffCD001\x01'.ljust(2048,b'\0'))
        region(source,selection['start_lba']*512,dest,trace_offset,selection['sectors']*512)
    stick.write_map(str(output))
    mapping = stick.check_map(str(output))
    _,(map_offset,map_size) = stick.compute_map(str(output))
    with image.open('rb') as source,output.open('rb') as dest:
        esp_hash = region(source,esp_offset,dest,ALIGN,esp_bytes,True)
        region(source,32768,dest,root_offset+32768,2048,True)
        root_hash = region(source,18*2048,dest,root_offset+18*2048,volume-18*2048,True)
        region(source,selection['start_lba']*512,dest,trace_offset,map_offset,True)
        after_map = map_offset+map_size
        region(source,selection['start_lba']*512+after_map,dest,trace_offset+after_map,
               selection['sectors']*512-after_map,True)
        selected = raw_selection(output,generated)
        root_entry = generated['table'][128:256]
        root = dict(index=2,partition_uuid=str(uuid.UUID(bytes_le=root_entry[16:32])),
                    start_lba=root_offset//512,sectors=volume//512,iso_label=label)
        def read(offset,length):
            dest.seek(offset)
            return dest.read(length)
        proof = policy.validate_partitioned_root(read,selected,root)
        output_fat = fat.validate_fat(read,selected,'NORMAL/0001.TXT')
        # Allocation and identity extents stay identical within the moved FAT.
        if ({k:v for k,v in output_fat.items() if k != 'map_sha256'} !=
                {k:v for k,v in filesystem.items() if k != 'map_sha256'}):
            raise ValueError('trace filesystem allocation changed')
    if node(image) != before or media.digest(image) != original_hash:
        raise ValueError('input image changed during conversion')
    return dict(schema='daemonarchy/partitioned-root-USB-producer@1',
                input_sha256=original_hash,output_sha256=media.digest(output),output_bytes=output.stat().st_size,
                ESP_offset=ALIGN,ESP_bytes=esp_bytes,ESP_sha256=esp_hash,
                root_start_lba=root_offset//512,root_bytes=volume,trace_start_lba=trace_offset//512,
                retained_root_bytes_after_descriptors_sha256=root_hash,root_proof=proof,
                root_system_area_zeroed=True,obsolete_El_Torito_descriptor_replaced=True,
                all_other_root_and_ESP_bytes_preserved=True,trace_changed_only_within_map=True,
                mapped_files=len(mapping['files']),input_unchanged=True,
                boot_qualified=False,native_trace_payload_qualified=False,
                default_capture_qualified=False,physical_qualified=False)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('image','output','work'):
        parser.add_argument(name,type=Path)
    args = parser.parse_args()
    try:
        result = prepare(args.image,args.output,args.work)
    except (ValueError,OSError,subprocess.SubprocessError) as error:
        parser.exit(1,f'make-partitioned-root: {error}\n')
    print(json.dumps(result,sort_keys=True))


if __name__ == '__main__':
    main()
