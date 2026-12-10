#!/usr/bin/env python3
"""Authenticate a completed RAM root without putting signing keys on its builder.

The inherited, verified boot manifest is preserved byte for byte. The only
additional authority is one digest for the final outer boot/mfsroot.uzip.
"""
import argparse
import base64
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile

SCHEMA = 'daemonarchy/ram-root-manifest@1'
ENTRY = b'mfsroot.uzip'


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def stamp(path):
    info = path.stat()
    return (info.st_dev, info.st_ino, info.st_size, info.st_mtime_ns, info.st_ctime_ns)


def regular(path):
    if path.is_symlink() or not path.is_file():
        raise ValueError('Regular nonsymlink input required: ' + str(path))
    return path


def read(path, limit=4 * 1024**2):
    regular(path)
    if path.stat().st_size > limit:
        raise ValueError('Metadata exceeds bound: ' + str(path))
    return path.read_bytes()


def public_certificate(path):
    data = read(path, 65536)
    if b'PRIVATE KEY' in data or data.count(b'-----BEGIN CERTIFICATE-----') != 1:
        raise ValueError('One public signing certificate is required')
    return data


def verify(manifest, signature, certificate):
    armor = signature.splitlines()
    if (len(armor) < 3 or armor[0] != b'-----BEGIN SIGNATURE-----'
            or armor[-1] != b'-----END SIGNATURE-----'):
        raise ValueError('Expected armored boot-manifest signature')
    binary = base64.b64decode(b''.join(armor[1:-1]), validate=True)
    with tempfile.TemporaryDirectory(prefix='daemonarchy-ram-verify-') as temp:
        root = Path(temp)
        (root / 'certificate.pem').write_bytes(certificate)
        public = subprocess.check_output(['openssl', 'x509', '-in', str(root / 'certificate.pem'),
                                          '-pubkey', '-noout'])
        (root / 'public.pem').write_bytes(public)
        (root / 'manifest').write_bytes(manifest)
        (root / 'signature').write_bytes(binary)
        subprocess.run(['openssl', 'dgst', '-sha256', '-verify', str(root / 'public.pem'),
                        '-signature', str(root / 'signature'), str(root / 'manifest')],
                       check=True, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)


def extended(original, fingerprint):
    if not original or not original.endswith(b'\n'):
        raise ValueError('Inherited manifest must end with a newline')
    # Reject existing entries and path aliases rather than granting two digests
    # for one protected payload. Other already signed entries stay unchanged.
    for line in original.splitlines():
        name = line.split(b' ', 1)[0]
        if name.lstrip(b'./') == ENTRY or name.endswith(b'/' + ENTRY):
            raise ValueError('Inherited manifest already names the RAM root')
    if not re.fullmatch('[0-9a-f]{64}', fingerprint):
        raise ValueError('Invalid packed-root SHA-256')
    return original + ENTRY + b' sha256=' + fingerprint.encode() + b'\n'


def load_request(directory, certificate):
    request = json.loads(read(directory / 'request.json'))
    if request['schema'] != SCHEMA:
        raise ValueError('Unknown RAM-root signing request')
    original = read(directory / 'manifest.before')
    inherited_signature = read(directory / 'manifest.before.sig', 65536)
    candidate = read(directory / 'manifest')
    if public_certificate(directory / 'manifest.certs') != certificate:
        raise ValueError('Request changes the existing signing certificate')
    verify(original, inherited_signature, certificate)
    expected = extended(original, request['packed_root']['sha256'])
    size = request['packed_root']['bytes']
    if candidate != expected or type(size) is not int or size <= 0:
        raise ValueError('Request must add exactly the completed RAM-root digest')
    for key, data in [('inherited_manifest_sha256', original),
                      ('manifest_sha256', candidate), ('certificate_sha256', certificate)]:
        if request[key] != hashlib.sha256(data).hexdigest():
            raise ValueError('Signing request metadata changed: ' + key)
    return request, original, candidate


def prepare(boot, output, certificate_path):
    certificate = public_certificate(certificate_path)
    original = read(boot / 'manifest')
    signature = read(boot / 'manifest.sig', 65536)
    if public_certificate(boot / 'manifest.certs') != certificate:
        raise ValueError('Inherited manifest uses another certificate')
    verify(original, signature, certificate)
    packed = regular(boot / 'mfsroot.uzip')
    before = stamp(packed)
    fingerprint = digest(packed)
    if stamp(packed) != before:
        raise ValueError('Packed RAM root changed while preparing its request')
    candidate = extended(original, fingerprint)
    request = {'schema': SCHEMA, 'packed_root': {'bytes': before[2], 'sha256': fingerprint},
               'inherited_manifest_sha256': hashlib.sha256(original).hexdigest(),
               'manifest_sha256': hashlib.sha256(candidate).hexdigest(),
               'certificate_sha256': hashlib.sha256(certificate).hexdigest()}
    output.mkdir(mode=0o700, exist_ok=False)
    for name, data in [('manifest.before', original), ('manifest.before.sig', signature),
                       ('manifest', candidate), ('manifest.certs', certificate)]:
        (output / name).write_bytes(data)
    (output / 'request.json').write_text(json.dumps(request, indent=2) + '\n')
    return request


def sign(request_dir, output, key, certificate_path):
    certificate = public_certificate(certificate_path)
    request, _, candidate = load_request(request_dir, certificate)
    if output.exists() or output.is_symlink():
        raise ValueError('Preserve the existing signing response')
    regular(key)
    with tempfile.TemporaryDirectory(prefix='daemonarchy-sign-ram-') as temp:
        root = Path(temp)
        (root / 'manifest').write_bytes(candidate)
        subprocess.run(['openssl', 'dgst', '-sha256', '-sign', str(key), '-out',
                        str(root / 'signature'), str(root / 'manifest')], check=True)
        armor = (b'-----BEGIN SIGNATURE-----\n' + base64.encodebytes((root / 'signature').read_bytes())
                 + b'-----END SIGNATURE-----\n')
        verify(candidate, armor, certificate)
    output.mkdir(mode=0o700, exist_ok=False)
    for name, data in [('manifest', candidate), ('manifest.sig', armor), ('manifest.certs', certificate)]:
        (output / name).write_bytes(data)
    (output / 'request.json').write_text(json.dumps(request, indent=2) + '\n')


def apply(boot, request_dir, response, certificate_path):
    certificate = public_certificate(certificate_path)
    request, original, candidate = load_request(request_dir, certificate)
    if read(boot / 'manifest') != original or public_certificate(boot / 'manifest.certs') != certificate:
        raise ValueError('Outer boot tree changed since the signing request')
    verify(original, read(boot / 'manifest.sig', 65536), certificate)
    packed = regular(boot / 'mfsroot.uzip')
    before = stamp(packed)
    if before[2] != request['packed_root']['bytes'] or digest(packed) != request['packed_root']['sha256']:
        raise ValueError('Signed request belongs to different RAM-root bytes')
    if stamp(packed) != before:
        raise ValueError('Packed RAM root changed during response admission')
    if read(response / 'manifest') != candidate or public_certificate(response / 'manifest.certs') != certificate:
        raise ValueError('Signing response changes requested authority')
    if json.loads(read(response / 'request.json')) != request:
        raise ValueError('Signing response belongs to another request')
    signature = read(response / 'manifest.sig', 65536)
    verify(candidate, signature, certificate)
    # This is a private, unpublished outer tree. Finish all checks before any
    # replacement; the immutable input image and packed filesystem are retained.
    for name, data in [('manifest', candidate), ('manifest.sig', signature), ('manifest.certs', certificate)]:
        fd, temp = tempfile.mkstemp(prefix='.ram-manifest-', dir=boot)
        try:
            with os.fdopen(fd, 'wb') as stream:
                stream.write(data); stream.flush(); os.fsync(stream.fileno())
            os.chmod(temp, 0o644)
            os.replace(temp, boot / name)
        finally:
            if os.path.exists(temp):
                os.unlink(temp)
    return request


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='operation', required=True)
    for operation in ['prepare', 'sign', 'apply']:
        command = commands.add_parser(operation)
        command.add_argument('--certificate', required=True, type=Path)
        if operation != 'prepare': command.add_argument('--request', required=True, type=Path)
        if operation != 'sign': command.add_argument('--boot', required=True, type=Path)
        if operation != 'apply': command.add_argument('--out', required=True, type=Path)
        if operation == 'sign': command.add_argument('--key', required=True, type=Path)
        if operation == 'apply': command.add_argument('--response', required=True, type=Path)
    args = parser.parse_args()
    if args.operation == 'prepare':
        result = prepare(args.boot, args.out, args.certificate)
    elif args.operation == 'sign':
        sign(args.request, args.out, args.key, args.certificate); result = {'signed': True}
    else:
        result = apply(args.boot, args.request, args.response, args.certificate)
    print(json.dumps(result, indent=2))


if __name__ == '__main__':
    main()
