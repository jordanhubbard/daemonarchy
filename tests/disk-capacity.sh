#!/usr/bin/env bash
# Portable: check_disk_capacity against a file standing in for the disk, with
# the three disk primitives replaced. A genuine disk passes; a counterfeit that
# drops writes past its real size, and a disk whose size can't be read, fail.
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
source "$here/overlay/usr/local/libexec/daemonarchy-installer/disk-layout"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

claimed_mib=64 real_mib=$claimed_mib
disk_bytes() { echo $((claimed_mib * 1048576)); }
disk_write_mib() {
  if (($2 < real_mib)); then
    dd of="$work/$1" bs=1048576 seek="$2" count=1 conv=notrunc 2>/dev/null
  else
    cat >/dev/null
  fi
}
disk_read_mib() {
  if (($2 < real_mib)); then
    dd if="$work/$1" bs=1048576 skip="$2" count=1 2>/dev/null
  else
    head -c 1048576 /dev/zero
  fi
}

truncate -s $((claimed_mib * 1048576)) "$work/genuine"
check_disk_capacity genuine 2>"$work/err" || { cat "$work/err"; echo 'FAIL: a genuine disk was refused'; exit 1; }
# The last whole MiB holds a marker.
dd if="$work/genuine" of="$work/last" bs=1048576 skip=$((claimed_mib - 1)) count=1 2>/dev/null
[[ $(head -c 26 "$work/last") == 'daemonarchy capacity check' ]] || { echo 'FAIL: no marker in the last MiB'; exit 1; }
echo 'PASS: a genuine disk is accepted and marked to its last MiB'

real_mib=24
truncate -s $((real_mib * 1048576)) "$work/fake"
if check_disk_capacity fake 2>"$work/err"; then echo 'FAIL: a counterfeit disk was accepted'; exit 1; fi
grep -q 'did not read back. It is probably counterfeit' "$work/err" || { cat "$work/err"; echo 'FAIL: wrong message'; exit 1; }
echo 'PASS: a disk that drops writes past 24 of 64 MiB is refused'

real_mib=$claimed_mib
disk_bytes() { echo ''; }
if check_disk_capacity genuine 2>"$work/err"; then echo 'FAIL: an unreadable size was accepted'; exit 1; fi
grep -q 'Cannot read the size' "$work/err" || { cat "$work/err"; echo 'FAIL: wrong message'; exit 1; }
echo 'PASS: a disk whose size cannot be read is refused'
