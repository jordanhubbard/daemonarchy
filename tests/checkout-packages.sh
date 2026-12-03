#!/usr/bin/env bash
# Native FreeBSD pkg round trip, shallow Git use, and preservation checks.
set -euo pipefail
[[ $(uname -s) == FreeBSD && $(id -u) == 0 ]] || { echo 'Run as root on FreeBSD' >&2; exit 1; }
here=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d /var/tmp/daemonarchy-checkout-test.XXXXXX)
trap 'rm -rf "$work"' EXIT
source "$here/overlay/usr/local/sbin/daemonarchy-checkouts"
source "$here/overlay/usr/local/libexec/daemonarchy-installer/checkout-options"
checkout_package_name_valid daemonarchy-ports-checkout-000-20261130.g811c5242c7e0
checkout_package_name_valid daemonarchy-src-checkout-001-20261130.ge63a89ed5d7a_1
for invalid in daemonarchy-ports-checkout-000-20261130.g811c5242c7e0_0 \
  daemonarchy-ports-checkout-000-20261130.g811c5242c7e0_1-extra; do
  if checkout_package_name_valid "$invalid"; then
    echo "Accepted invalid checkout package name: $invalid" >&2; exit 1
  fi
done
git init -q -b preflight/macbook-test "$work/repo"
git -C "$work/repo" config user.name Test
git -C "$work/repo" config user.email test@example.invalid
for value in one two three; do
  echo "$value" >"$work/repo/file"
  git -C "$work/repo" add file
  git -C "$work/repo" commit -qm "$value"
done
# Force multiple package chunks to test ordered assembly.
dd if=/dev/urandom of="$work/repo/payload" bs=1m count=2 status=none
mkdir "$work/repo/tools"
printf '#!/bin/sh\nprintf "checkout-mode-ok\\n"\n' >"$work/repo/tools/run"
chmod 755 "$work/repo/tools/run"
ln -s tools/run "$work/repo/run-link"
echo preserved >"$work/external"
ln -s "$work/external" "$work/repo/external-link"
git -C "$work/repo" add payload tools/run run-link external-link
git -C "$work/repo" commit -qm payload
(umask 077; python3.12 "$here/scripts/build-checkout-packages.py" --kind ports --repo "$work/repo" --revision HEAD --branch preflight/macbook-test --remote https://github.com/jordanhubbard/freebsd-ports.git --out "$work/packages" --chunk-mib 1) >"$work/build.log"
jq '{schema:1,trees:{ports:.}}' "$work/packages/ports.json" >"$work/catalog.json"
while IFS= read -r package; do
  checkout_package_name_valid "$package"
done < <(jq -r '.trees.ports.parts[].package' "$work/catalog.json")
mkdir -p "$work/root"
pkg -r "$work/root" -o ABI=FreeBSD:16:amd64 add "$work/packages"/*.pkg
jq '.trees.ports.branch = "bad..branch"' "$work/catalog.json" >"$work/invalid-branch.json"
if (checkout_materialize ports root "$work/invalid-branch.json" "$work/invalid" "$work/root"); then
  echo 'Accepted invalid checkout branch' >&2; exit 1
fi
[[ ! -e $work/invalid ]]
checkout_materialize ports root "$work/catalog.json" "$work/checkout" "$work/root"
[[ $(stat -f '%Lp' "$work/checkout") == 755 ]]
[[ $(stat -f '%Lp' "$work/checkout/file") == 644 ]]
[[ $(stat -f '%Lp' "$work/checkout/tools") == 755 ]]
[[ $(stat -f '%Lp' "$work/checkout/tools/run") == 755 ]]
# The temporary fixture contains only public test data. Permit traversal so
# the real unprivileged account can read source and execute its Git symlink.
chmod 755 "$work"
python3.12 - "$work/checkout" <<'PY'
import os
from pathlib import Path
import pwd
import subprocess
import sys

checkout = Path(sys.argv[1])
user = pwd.getpwnam('nobody')
assert user.pw_uid != 0
os.setgroups([user.pw_gid])
os.setgid(user.pw_gid)
os.setuid(user.pw_uid)
assert os.geteuid() == user.pw_uid
assert (checkout / 'file').read_text() == 'three\n'
assert subprocess.check_output([str(checkout / 'run-link')], text=True) == 'checkout-mode-ok\n'
PY
checkout_materialize ports nobody "$work/catalog.json" "$work/user-checkout" "$work/root"
[[ $(stat -f '%u' "$work/external") == 0 ]]
python3.12 - "$work/user-checkout" <<'PY'
import os
from pathlib import Path
import pwd
import subprocess
import sys

checkout = Path(sys.argv[1])
user = pwd.getpwnam('nobody')
for dirname, directories, files in os.walk(checkout, followlinks=False):
    for name in ['.'] + directories + files:
        item = (Path(dirname) / name).lstat()
        assert (item.st_uid, item.st_gid) == (user.pw_uid, user.pw_gid)
os.setgroups([user.pw_gid])
os.setgid(user.pw_gid)
os.setuid(user.pw_uid)
env = dict(os.environ, HOME='/nonexistent', XDG_CONFIG_HOME='/nonexistent',
           USER='nobody', LOGNAME='nobody')
assert subprocess.check_output(['git', '-C', str(checkout), 'status', '--porcelain'],
                               env=env, text=True) == ''
subprocess.run(['git', '-C', str(checkout), '-c', 'user.name=Test',
                '-c', 'user.email=test@example.invalid', 'commit', '--allow-empty',
                '-qm', 'unprivileged-owner-commit'], env=env, check=True)
PY
[[ $(git -C "$work/checkout" rev-list --count HEAD) == 1 ]]
[[ $(git -C "$work/checkout" status --porcelain) == '' ]]
[[ $(git -C "$work/checkout" remote get-url origin) == https://github.com/jordanhubbard/freebsd-ports.git ]]
[[ $(git -C "$work/checkout" remote get-url upstream) == https://github.com/freebsd/freebsd-ports.git ]]
git -C "$work/checkout" remote set-url origin "$work/repo"
[[ $(git -C "$work/checkout" symbolic-ref --short HEAD) == preflight/macbook-test ]]
git -C "$work/checkout" fetch --deepen=1 origin
[[ $(git -C "$work/checkout" rev-list --count HEAD) == 2 ]]
echo edited >>"$work/checkout/file"
if (checkout_materialize ports root "$work/catalog.json" "$work/checkout" "$work/root"); then echo 'Overwrote local edits' >&2; exit 1; fi
grep -q edited "$work/checkout/file"
git -C "$work/checkout" -c user.name=Test -c user.email=test@example.invalid commit -qam local-edit
pkg -r "$work/root" delete -ay
[[ $(git -C "$work/checkout" log -1 --format=%s) == local-edit ]]
# Reinstall payloads, then tamper with one. Failure precedes extraction.
pkg -r "$work/root" -o ABI=FreeBSD:16:amd64 add "$work/packages"/*.pkg
part=$(jq -r '.trees.ports.parts[0].file' "$work/catalog.json")
printf bad >>"$work/root$part"
if (checkout_materialize ports root "$work/catalog.json" "$work/corrupt" "$work/root"); then echo 'Accepted corrupt payload' >&2; exit 1; fi
[[ -z $(ls -A "$work/corrupt") ]]
install_ports=false install_src=false
checkout_options_prepare "$work/catalog.json"
[[ $MIN_INSTALL_BYTES == 21474836480 ]]
install_ports=true
checkout_options_prepare "$work/catalog.json"
((MIN_INSTALL_BYTES > 21474836480))
install_src=invalid
if checkout_options_prepare "$work/catalog.json"; then echo 'Accepted invalid option' >&2; exit 1; fi
echo 'PASS: native pkg round trip, shallow clone, deepen, commit, uninstall preservation, checksum rejection and option sizing'
