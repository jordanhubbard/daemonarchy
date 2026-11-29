#!/usr/bin/env python3
"""Separate-root admission controls derived from native descriptor observations.

Synthetic identifiers and small regular-file fixtures; no device access.
"""
from contextlib import ExitStack
import copy
import importlib.util
from pathlib import Path
import stat
import struct
from types import SimpleNamespace
import unittest
from unittest.mock import patch
import uuid
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]

def load(name, path):
    spec = importlib.util.spec_from_file_location(name, ROOT/path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module

observer = load('root_observer', 'tools/boottrace/observe-medium.py')
medium = observer.medium
fixtures = load('selection_fixtures', 'tests/boot-medium.py')
gpt_fixtures = load('gpt_fixtures', 'tests/boot-medium-gpt.py')
iso_fixtures = load('iso_fixtures', 'tests/boot-medium-iso.py')
capture_fixtures = load('capture_fixtures', 'tests/boot-medium-capture.py')
ROOT_GUID = 'abcdef01-2345-6789-abcd-ef0123456789'


def topology(ownership='closed', alias=False):
    mesh = fixtures.fixture()
    part = mesh.find('class/geom')
    for key, value in (('last',8158),):
        part.find('config/'+key).text = str(value)
    trace = part.find('provider')
    for key, value in (('start',2048),('end',3071),('offset',1048576),('length',524288)):
        trace.find('config/'+key).text = str(value)
    trace.find('mediasize').text = '524288'
    mesh.findall('class')[1].find('geom/provider/mediasize').text = str(8192*512)
    root = copy.deepcopy(trace)
    root.set('id','12')
    root.find('name').text = 'vtbd0p2'
    root.find('mediasize').text = str(512*512)
    for key, value in dict(start=128,end=639,index=2,offset=65536,length=262144,
                           type='freebsd-ufs',label='DA_LIVE',rawtype=medium.ROOT_TYPE,
                           rawuuid=ROOT_GUID).items():
        root.find('config/'+key).text = str(value)
    part.append(root)
    mesh.append(ET.fromstring("""<class id="8"><name>LABEL</name><geom id="9">
<class ref="8"/><name>vtbd0p2</name><consumer id="11"><geom ref="9"/><provider ref="12"/></consumer>
<provider id="10"><geom ref="9"/><name>iso9660/LIVE</name><mediasize>262144</mediasize>
<sectorsize>512</sectorsize><config><offset>0</offset><secoffset>0</secoffset>
<length>262144</length><seclength>512</seclength></config></provider></geom></class>"""))
    mesh.append(ET.fromstring("""<class id="13"><name>VFS</name><geom id="14"><class ref="13"/>
<name>cd9660.iso9660/LIVE</name><consumer id="15"><geom ref="14"/><provider ref="10"/>
</consumer></geom></class>"""))
    mesh.append(ET.fromstring("""<class id="16"><name>DEV</name>
<geom id="17"><class ref="16"/><name>vtbd0</name><consumer id="18"><geom ref="17"/><provider ref="7"/></consumer></geom>
<geom id="19"><class ref="16"/><name>vtbd0p3</name><consumer id="20"><geom ref="19"/><provider ref="4"/></consumer></geom>
</class>"""))
    if alias:
        # An idle, whole-disk alias with a second GPT taste is allowed; its
        # consumers and every descendant must stay idle throughout admission.
        alias_mesh = fixtures.add_iso_alias(fixtures.fixture())
        extra_part = alias_mesh.find('class').findall('geom')[1]
        extra_part.find('config/last').text = '8158'
        for child in ('mediasize','config/start','config/end','config/offset','config/length'):
            extra_part.find('provider/'+child).text = trace.find(child).text
        part_class = mesh.find('class')
        part_class.append(extra_part)
        label_class = alias_mesh.findall('class')[-1]
        for node in label_class.iter():
            for attr in ('id','ref'):
                if node.get(attr) in ('8','9','10','11'):
                    node.set(attr, str(int(node.get(attr))+200))
        extra_part.find('consumer/provider').set('ref','210')
        for child in ('mediasize','config/length'):
            label_class.find('geom/provider/'+child).text = str(8192*512)
        label_class.find('geom/provider/config/seclength').text = '8192'
        mesh.append(label_class)
    for node in mesh.iter():
        if node.tag in ('provider','consumer') and node.get('id'):
            ET.SubElement(node,'mode').text = 'r0w0e0'
    modes = {'7':'r1w0e1','3':'r1w0e1','12':'r1w0e1','11':'r1w0e1','10':'r1w0e0','15':'r1w0e0'}
    if ownership == 'reader':
        modes.update({'7':'r2w0e1','18':'r1w0e0'})
    if ownership == 'writer':
        modes.update({'7':'r3w1e2','3':'r2w1e2','18':'r1w0e0','4':'r1w1e0','20':'r1w1e0'})
    for identity, mode in modes.items():
        mesh.find('.//*[@id="'+identity+'"]/mode').text = mode
    return mesh


def selected(mesh):
    return medium.resolve_partition(fixtures.encode(mesh), fixtures.GUID)


def context(mesh):
    return medium.partitioned_root_context(fixtures.encode(mesh),selected(mesh))


def check(mesh, root=None, ownership='closed'):
    return medium.require_partitioned_root(fixtures.encode(mesh),selected(mesh),root or context(mesh),
                                           own_reader=ownership=='reader',own_writer=ownership=='writer')


def raw_disk(table_change=None):
    table = bytearray(16384)
    for index, type_guid, guid, first, last, name in (
            (2,medium.ROOT_TYPE,ROOT_GUID,128,639,'DA_LIVE'),
            (3,medium.BASIC_DATA,fixtures.GUID,2048,3071,'DATRACE')):
        entry = bytearray(128)
        entry[:16] = uuid.UUID(type_guid).bytes_le
        entry[16:32] = uuid.UUID(guid).bytes_le
        struct.pack_into('<QQQ',entry,32,first,last,0)
        entry[56:] = name.ljust(36,'\0').encode('utf-16-le')
        table[(index-1)*128:index*128] = entry
    if table_change:
        table_change(table)
    disk = gpt_fixtures.disk(table)
    descriptors,_ = iso_fixtures.fixture(boot=False)
    for index, data in enumerate(descriptors):
        start = 65536+(16+index)*2048
        disk[start:start+2048] = data
    return disk


def raw_check(disk, root=None):
    mesh = topology()
    return medium.validate_partitioned_root(lambda off,n:bytes(disk[off:off+n]),
                                            selected(mesh),root or context(mesh))


class PartitionedRoot(unittest.TestCase):
    def test_closed_reader_writer_and_closed_again_preserve_context(self):
        for alias in (False,True):
            root = context(topology(alias=alias))
            for ownership in ('closed','reader','writer','closed'):
                mesh = topology(ownership,alias)
                self.assertEqual(context(mesh),root)
                check(mesh,root,ownership)
                with self.assertRaises(ValueError):
                    medium.require_idle(fixtures.encode(mesh),selected(mesh))

    def test_every_extra_provider_or_consumer_access_is_refused(self):
        for ownership in ('closed','reader','writer'):
            mesh = topology(ownership,alias=True)
            for node in mesh.iter():
                if node.tag not in ('provider','consumer') or not node.get('id'):
                    continue
                for mode in ('r9w0e0','r0w1e0','r0w0e1'):
                    altered = copy.deepcopy(mesh)
                    altered.find('.//*[@id="'+node.get('id')+'"]/mode').text = mode
                    with self.subTest(ownership=ownership,identity=node.get('id'),mode=mode), self.assertRaises(ValueError):
                        check(altered,context(mesh),ownership)

    def test_shifted_truncated_foreign_or_overlapping_root_is_refused(self):
        for field,value in (('config/offset','66048'),('config/start','129'),('config/end','2048'),
                            ('config/length','261632'),('mediasize','261632'),('sectorsize','4096'),
                            ('config/rawuuid',fixtures.GUID),('config/rawtype',medium.BASIC_DATA),
                            ('config/type','ms-basic-data'),('config/label','FOREIGN'),('config/index','3')):
            mesh = topology()
            mesh.find('.//*[@id="12"]/'+field).text = value
            with self.subTest(field=field), self.assertRaises(ValueError):check(mesh)
        for field,value in (('config/offset','512'),('config/secoffset','1'),('mediasize','261632'),
                            ('config/length','261632'),('config/seclength','511'),('sectorsize','2048')):
            mesh = topology()
            mesh.find('.//*[@id="10"]/'+field).text = value
            with self.subTest(field=field), self.assertRaises(ValueError):check(mesh)

    def test_missing_duplicated_or_rewired_admitted_objects_refused(self):
        for identity in ('11','15','18','20'):
            for fault in ('missing','duplicate','owner','provider'):
                mesh = topology()
                node = mesh.find('.//*[@id="'+identity+'"]')
                parent = next(p for p in mesh.iter() if node in list(p))
                if fault == 'missing':parent.remove(node)
                if fault == 'duplicate':
                    clone = copy.deepcopy(node);clone.set('id','900');parent.append(clone)
                if fault == 'owner':node.find('geom').set('ref','6')
                if fault == 'provider':
                    ref = node.find('provider')
                    ref.set('ref','7' if ref.get('ref') == '4' else '4')
                with self.subTest(identity=identity,fault=fault), self.assertRaises(ValueError):check(mesh)

    def test_context_identity_changes_and_ambiguous_ownership_refused(self):
        root = context(topology())
        mesh = topology()
        mesh.find('.//*[@id="12"]/config/rawuuid').text = 'ffffffff-ffff-ffff-ffff-ffffffffffff'
        with self.assertRaises(ValueError):check(mesh,root)
        with self.assertRaises(ValueError):
            medium.require_partitioned_root(fixtures.encode(topology()),selected(topology()),root,
                                             own_reader=True,own_writer=True)
        for key in ('disk_id','root_id','iso_id','trace_id','part_consumer','label_consumer','vfs_consumer','disk_dev','trace_dev'):
            altered = dict(root);altered[key]='changed'
            with self.subTest(key=key),self.assertRaises(ValueError):check(topology(),altered)

    def test_whole_disk_root_and_idle_legacy_path_do_not_qualify(self):
        mesh = fixtures.add_iso_alias(fixtures.fixture())
        self.assertIsNone(context(mesh))
        self.assertIsNone(context(fixtures.fixture()))
        with self.assertRaises(ValueError):
            medium.require_partitioned_root(fixtures.encode(mesh),selected(mesh),None)

    def test_both_raw_gpt_copies_root_entry_and_iso_are_checked(self):
        disk = raw_disk()
        result = raw_check(disk)
        self.assertEqual(result['volume_bytes'],262144)
        self.assertEqual(result['root_start_lba'],128)
        self.assertFalse(result['writes_admitted'])
        for offset in (512+16,8191*512+16,1024+128,8159*512+128,65536,
                       65536+16*2048,65536+17*2048):
            altered = bytearray(disk);altered[offset]^=1
            with self.subTest(offset=offset),self.assertRaises(ValueError):raw_check(altered)

    def test_valid_crc_wrong_root_entry_and_iso_overclaim_refused(self):
        for offset in (128,144,160,176,184):
            def change(table):table[offset]^=1
            with self.subTest(offset=offset),self.assertRaises(ValueError):raw_check(raw_disk(change))
        disk = raw_disk()
        # An internally consistent PVD still cannot extend beyond its partition.
        start = 65536+16*2048
        primary = bytearray(disk[start:start+2048])
        iso_fixtures.both(primary,80,4,129)
        disk[start:start+2048] = primary
        with self.assertRaises(ValueError):raw_check(disk)

    def test_root_mount_is_exact_readonly_cd9660_and_stable(self):
        root = context(topology())
        good = b'/dev/iso9660/LIVE / cd9660 ro 0 0\n'
        with patch.object(observer,'command',return_value=good):
            self.assertEqual(observer.root_mount(root),tuple(good.decode().split()))
        for data in (good.replace(b' ro ',b' rw '),good.replace(b' ro ',b' ro,rw '),
                     good.replace(b'LIVE',b'OTHER'),good.replace(b'cd9660',b'ufs'),good+good,
                     b'/dev/vtbd0p2 / cd9660 ro 0 0\n',b''):
            with self.subTest(data=data),patch.object(observer,'command',return_value=data),self.assertRaises(ValueError):
                observer.root_mount(root)

    def test_changed_header_cannot_expand_the_followup_read_budget(self):
        for offset, encoding, value in ((72,'<Q',2**63),(80,'<I',4097),(84,'<I',256)):
            disk = raw_disk()
            calls = []
            def read(off, length):
                calls.append((off,length))
                data = bytearray(disk[off:off+length])
                if off == 512 and calls.count((512,512)) == 2:
                    struct.pack_into(encoding,data,offset,value)
                return bytes(data)
            with self.subTest(offset=offset),self.assertRaises(ValueError):
                medium.validate_partitioned_root(read,selected(topology()),context(topology()))
            self.assertLessEqual(max(n for _,n in calls),16384)

    def run_observer(self, fault=None):
        disk = raw_disk()
        slot = capture_fixtures.original()
        disk[1048576+1024:1048576+1024+len(slot)] = slot
        environment,record = fixtures.session()
        identity = ('Daemonarchy installation trace identity v1\nimage_id='+record['image_id']+
                    '\narchive_sha256='+record['archive_sha256']+'\nmode=observe-only\n').encode()
        disk[1048576+512:1048576+512+len(identity)] = identity
        held = set()
        events = []
        def opened(path,flags):
            fd = 10 if path == '/dev/vtbd0' else 11
            held.add(fd);events.append(('open',fd));return fd
        def closed(fd):held.remove(fd);events.append(('close',fd))
        def snapshot():
            mesh = topology('writer' if 11 in held else ('reader' if 10 in held else 'closed'))
            if fault == 'consumer' and 11 in held:mesh.find('.//*[@id="12"]/mode').text='r2w0e1'
            return fixtures.encode(mesh)
        def mount():
            if fault == 'mount' and 11 in held:return b'/dev/iso9660/OTHER / cd9660 ro 0 0\n'
            return b'/dev/iso9660/LIVE / cd9660 ro 0 0\n'
        def env():
            return dict(environment,changed='yes') if fault == 'session' and 11 in held else environment
        device = SimpleNamespace(st_mode=stat.S_IFCHR|0o600,st_dev=1,st_ino=2,st_rdev=3)
        fs = dict(identity_extent=(512,len(identity)),selected_extent=(1024,len(slot)))
        with ExitStack() as stack:
            for target,name,value in ((observer.sys,'platform','freebsd16'),(observer.os,'geteuid',lambda:0),
                    (observer,'environment',env),(observer,'snapshot',snapshot),
                    (observer,'command',lambda argv:mount()),(observer.os,'lstat',lambda p:device),
                    (observer.os,'fstat',lambda fd:device),(observer.os,'open',opened),(observer.os,'close',closed),
                    (observer,'geometry',lambda *a,**k:None),
                    (observer,'bounded_read',lambda fd,off,n:bytes(disk[off:off+n])),
                    (observer.fat,'validate_fat',lambda *a:fs)):
                stack.enter_context(patch.object(target,name,value))
            stack.callback(lambda:self.assertEqual(held,set()))
            with observer.open_medium(writable=True) as observed:
                self.assertEqual(observed['fd'],11)
                self.assertIn('partitioned_root',observed['result'])
                events.append(('yield',11))
                if fault == 'root-bytes':disk[65536+16*2048+40]^=1
                if fault == 'fd':device.st_ino+=1
                observed['guard']()
        self.assertEqual(held,set())
        return events

    def test_native_observer_wires_root_proof_and_descriptor_cleanup(self):
        self.assertEqual(self.run_observer(),[('open',10),('open',11),('yield',11),('close',11),('close',10)])

    def test_native_observer_refuses_changed_mount_session_consumers_root_or_fd(self):
        for fault in ('mount','session','consumer','root-bytes','fd'):
            with self.subTest(fault=fault),self.assertRaises(ValueError):self.run_observer(fault)


if __name__ == '__main__':
    unittest.main()
