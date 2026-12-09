#!/bin/sh
# Re-master retained RAM media with its post-pack signed outer manifest.
# No package build, filesystem regeneration or signing-key access occurs here.
set -eu
usage='usage: finalize-ram-iso.sh original.iso retained-ram-work request-dir response-dir LABEL output.iso new-work-dir'
[ "$#" -eq 7 ] || { echo "$usage" >&2; exit 2; }
original=$1 retained=$2 request=$3 response=$4 label=$5 output=$6 work=$7
here=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
. "$here/iso-stage.sh"
iso_stage_require_fresh_outputs "$work" "$output" "$output.ram.json" \
    "$output.sha256" "$output.xz" "$output.xz.sha256"
[ "$(uname -s)" = FreeBSD ] && [ "$(id -u)" -eq 0 ] || {
    echo 'Native FreeBSD root is required to preserve retained outer-tree ownership' >&2; exit 1;
}
py=$(command -v python3.12 || command -v python3) || exit 1
[ -d "$retained/outer" ] && [ ! -L "$retained/outer" ] || {
    echo 'A retained nonsymlink outer tree is required' >&2; exit 1;
}
# Bind the operation to the already constructed filesystem. Never unpack or
# recreate it to obtain a different digest after the signing request.
selection=$("$py" - "$original" "$request/request.json" <<'CHECK'
import json,sys
from pathlib import Path
image=Path(sys.argv[1]);record=Path(str(image)+'.ram.json')
if image.is_symlink() or not image.is_file() or record.is_symlink():
    raise ValueError('Regular retained image and RAM metadata required')
old=json.loads(record.read_text());request=json.loads(Path(sys.argv[2]).read_text())
if old['schema']!='daemonarchy/ram-live-image@1' or old['packed_root']!=request['packed_root']:
    raise ValueError('Request belongs to a different retained RAM root')
if image.stat().st_size!=old['image']['bytes']:
    raise ValueError('Retained source image size changed')
if (old['boot_file'],old['boot_mode']) not in [('BOOTX64.EFI','bios'),('BOOTX64.EFI','efi'),('BOOTAA64.EFI','efi')]:
    raise ValueError('Unsupported retained boot selection')
print(old['boot_file'],old['boot_mode'])
CHECK
)
boot_file=${selection% *} boot_mode=${selection#* }
mkdir -m 0700 "$work"
cp -Rp "$retained/outer" "$work/outer"
"$py" "$here/../secureboot/ram-manifest.py" apply --boot "$work/outer/boot" \
    --request "$request" --response "$response" \
    --certificate "$retained/outer/boot/manifest.certs" > "$work/manifest-applied.json"
tar -cf "$work/outer.tar" -C "$work/outer" .
sh "$here/make-efi-iso.sh" "$work/outer.tar" "$label" "$output" "$work/iso" "$boot_file" "$boot_mode"
"$py" - "$original.ram.json" "$output" "$work" <<'RECORD'
import hashlib,json,sys
from pathlib import Path
old,output,work=map(Path,sys.argv[1:]);record=json.loads(old.read_text())
def artifact(path):
    with path.open('rb') as stream: h=hashlib.file_digest(stream,'sha256').hexdigest()
    return {'bytes':path.stat().st_size,'sha256':h}
record['original_image']=record['image']
record['image']=artifact(output)
record['outer_archive']=artifact(work/'outer.tar')
record['outer_manifest_authentication']={
    'request':json.loads((work/'manifest-applied.json').read_text()),
    'manifest':artifact(work/'outer/boot/manifest'),
    'signature':artifact(work/'outer/boot/manifest.sig'),
    'certificate':artifact(work/'outer/boot/manifest.certs'),
    'inherited_entries_preserved':True,'packed_root_unchanged':True}
for gate in ['vm_boot','installation','desktop','recovery','physical','signing']:
    record['qualification'][gate]=False
with Path(str(output)+'.ram.json').open('x') as stream:
    json.dump(record,stream,indent=2);stream.write('\n')
print(json.dumps({'image':record['image'],'outer_manifest_authenticated':True,
                  'native_acceptance_pending':True}))
RECORD
