#!/usr/bin/env python3
"""Exercise actual signatures and mutation refusals for post-pack RAM manifests."""
import base64
import hashlib
import importlib.util
import json
import os
import platform
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('ram_manifest', ROOT / 'secureboot/ram-manifest.py')
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)


class RAMManifest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.keys = tempfile.TemporaryDirectory()
        cls.authority = Path(cls.keys.name)
        for name in ['release', 'other']:
            subprocess.run(['openssl', 'req', '-x509', '-newkey', 'rsa:2048', '-nodes',
                            '-subj', '/CN=Disposable RAM fixture ' + name, '-days', '1',
                            '-keyout', str(cls.authority / (name + '.key')),
                            '-out', str(cls.authority / (name + '.pem'))],
                           check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    @classmethod
    def tearDownClass(cls):
        cls.keys.cleanup()

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.boot = self.root / 'boot'; self.boot.mkdir()
        self.cert = self.authority / 'release.pem'
        self.key = self.authority / 'release.key'
        self.original = b'kernel.secure/kernel sha256=' + b'a' * 64 + b'\n'
        self.packed = b'completed compressed RAM-root bytes\x00' * 100
        (self.boot / 'mfsroot.uzip').write_bytes(self.packed)
        (self.boot / 'manifest').write_bytes(self.original)
        signature = subprocess.check_output(['openssl', 'dgst', '-sha256', '-sign', str(self.key),
                                             str(self.boot / 'manifest')])
        (self.boot / 'manifest.sig').write_bytes(b'-----BEGIN SIGNATURE-----\n' +
            base64.encodebytes(signature) + b'-----END SIGNATURE-----\n')
        shutil.copyfile(self.cert, self.boot / 'manifest.certs')
        self.request, self.response = self.root / 'request', self.root / 'response'

    def prepare(self):
        return module.prepare(self.boot, self.request, self.cert)

    def signed(self):
        self.prepare(); module.sign(self.request, self.response, self.key, self.cert)

    def unchanged(self):
        self.assertEqual((self.boot / 'manifest').read_bytes(), self.original)

    def test_finished_root_is_signed_without_changing_existing_authority_or_payload(self):
        request = self.prepare()
        self.assertEqual(request['packed_root']['sha256'], hashlib.sha256(self.packed).hexdigest())
        self.unchanged()
        module.sign(self.request, self.response, self.key, self.cert)
        self.unchanged()
        module.apply(self.boot, self.request, self.response, self.cert)
        final = (self.boot / 'manifest').read_bytes()
        self.assertEqual(final, self.original + b'mfsroot.uzip sha256=' +
                         hashlib.sha256(self.packed).hexdigest().encode() + b'\n')
        self.assertEqual((self.boot / 'mfsroot.uzip').read_bytes(), self.packed)
        module.verify(final, (self.boot / 'manifest.sig').read_bytes(), self.cert.read_bytes())
        self.assertFalse(any('key' in p.name for p in self.request.iterdir()))
        self.assertFalse(any('key' in p.name for p in self.response.iterdir()))

    def test_changed_packed_root_is_refused_before_replacing_manifest(self):
        self.signed()
        (self.boot / 'mfsroot.uzip').write_bytes(self.packed[:-1] + b'!')
        with self.assertRaisesRegex(ValueError, 'different RAM-root bytes'):
            module.apply(self.boot, self.request, self.response, self.cert)
        self.unchanged()

    def test_hash_read_may_update_access_time_without_changing_payload(self):
        packed = self.boot / 'mfsroot.uzip'
        os.utime(packed, ns=(1, packed.stat().st_mtime_ns))
        self.signed()
        os.utime(packed, ns=(1, packed.stat().st_mtime_ns))
        module.apply(self.boot, self.request, self.response, self.cert)
        self.assertEqual(packed.read_bytes(), self.packed)

    def test_signer_cannot_change_an_inherited_kernel_digest(self):
        self.prepare()
        manifest = self.request / 'manifest'
        manifest.write_bytes(manifest.read_bytes().replace(b'a' * 64, b'b' * 64))
        with self.assertRaisesRegex(ValueError, 'exactly the completed RAM-root digest'):
            module.sign(self.request, self.response, self.key, self.cert)
        self.assertFalse(self.response.exists()); self.unchanged()

    def test_invalid_inherited_signature_cannot_be_extended(self):
        (self.boot / 'manifest').write_bytes(self.original.replace(b'a' * 64, b'b' * 64))
        with self.assertRaises(subprocess.CalledProcessError):
            self.prepare()
        self.assertFalse(self.request.exists())

    def test_old_signature_does_not_authenticate_the_added_root(self):
        self.signed()
        shutil.copyfile(self.boot / 'manifest.sig', self.response / 'manifest.sig')
        with self.assertRaises(subprocess.CalledProcessError):
            module.apply(self.boot, self.request, self.response, self.cert)
        self.unchanged()

    def test_other_private_key_cannot_produce_an_admitted_response(self):
        self.prepare()
        with self.assertRaises(subprocess.CalledProcessError):
            module.sign(self.request, self.response, self.authority / 'other.key', self.cert)
        self.assertFalse(self.response.exists()); self.unchanged()

    def test_other_certificate_cannot_replace_existing_firmware_trust(self):
        self.prepare()
        with self.assertRaisesRegex(ValueError, 'changes the existing signing certificate'):
            module.sign(self.request, self.response, self.authority / 'other.key', self.authority / 'other.pem')
        self.assertFalse(self.response.exists()); self.unchanged()

    def test_changed_outer_manifest_is_preserved_and_refused(self):
        self.signed(); changed = self.original + b'other sha256=' + b'c' * 64 + b'\n'
        (self.boot / 'manifest').write_bytes(changed)
        with self.assertRaisesRegex(ValueError, 'changed since the signing request'):
            module.apply(self.boot, self.request, self.response, self.cert)
        self.assertEqual((self.boot / 'manifest').read_bytes(), changed)

    def test_existing_response_is_never_overwritten(self):
        self.signed(); before = {p.name:p.read_bytes() for p in self.response.iterdir()}
        with self.assertRaisesRegex(ValueError, 'Preserve the existing signing response'):
            module.sign(self.request, self.response, self.key, self.cert)
        self.assertEqual({p.name:p.read_bytes() for p in self.response.iterdir()}, before)

    def test_packed_root_symlink_and_duplicate_or_alias_entries_are_refused(self):
        packed = self.boot / 'mfsroot.uzip'; packed.rename(self.root / 'retained-root')
        packed.symlink_to(self.root / 'retained-root')
        with self.assertRaisesRegex(ValueError, 'Regular nonsymlink'):
            self.prepare()
        for name in [b'mfsroot.uzip', b'./mfsroot.uzip', b'/boot/mfsroot.uzip']:
            with self.subTest(name=name), self.assertRaisesRegex(ValueError, 'already names the RAM root'):
                module.extended(self.original + name + b' sha256=' + b'a' * 64 + b'\n', 'c' * 64)

    def test_invalid_root_size_is_refused_before_key_access(self):
        self.prepare(); path = self.request / 'request.json'
        request = json.loads(path.read_text())
        for size in [True, 0, -1, '100']:
            with self.subTest(size=size):
                request['packed_root']['bytes'] = size
                path.write_text(json.dumps(request))
                with self.assertRaises(ValueError):
                    module.sign(self.request, self.response, self.root/'nonexistent-key', self.cert)
                self.assertFalse(self.response.exists())


class FinalizerBoundary(unittest.TestCase):
    def invoke(self, root):
        return subprocess.run(['sh',str(ROOT/'scripts/finalize-ram-iso.sh'),str(root/'old.iso.ram.json'),
                               str(root/'retained'),str(root/'request'),str(root/'response'),
                               'RAMTEST',str(root/'new.iso'),str(root/'work')],capture_output=True,text=True)

    def test_existing_output_and_compressed_evidence_are_preserved(self):
        for name in ['new.iso','new.iso.ram.json','new.iso.sha256','new.iso.xz','new.iso.xz.sha256','work']:
            with self.subTest(name=name),tempfile.TemporaryDirectory() as directory:
                root=Path(directory);sentinel=root/name;sentinel.write_bytes(b'original evidence')
                result=self.invoke(root)
                self.assertNotEqual(result.returncode,0)
                self.assertIn('Preserve existing image evidence',result.stderr)
                self.assertEqual(sentinel.read_bytes(),b'original evidence')
                self.assertEqual(list(root.iterdir()),[sentinel])

    @unittest.skipIf(platform.system()=='FreeBSD','This assertion targets foreign-host refusal')
    def test_foreign_host_cannot_start_filesystem_authoring(self):
        with tempfile.TemporaryDirectory() as directory:
            root=Path(directory);result=self.invoke(root)
            self.assertNotEqual(result.returncode,0)
            self.assertIn('Native FreeBSD root',result.stderr)
            self.assertEqual(list(root.iterdir()),[])


if __name__ == '__main__':
    unittest.main()
