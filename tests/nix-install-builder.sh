#!/usr/bin/env bash
# The path from a Nix build to an installed target: build three tiny packages the way //nix:install.bzl does (a
# derivation whose builder unpacks files.tar and records install.list as nix-support/install-manifest), export the set
# with scripts/nix-set-export.sh, install it with nix-install and check the real modes. Needs a FreeBSD host with Nix
# (builds run as root through sudo, no sandbox). Skips elsewhere and with NO_NIX=1, where nix-install.sh has the
# same checks on a hand-made set.
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
if [[ -n ${NO_NIX:-} || $(uname -s) != FreeBSD ]] || ! command -v nix-build >/dev/null 2>&1; then
  echo "nix-install-builder: skipped (needs FreeBSD with Nix, and NO_NIX unset)"; exit 0
fi
SUDO=${SUDO-"sudo -n"}; [[ $(id -u) -ne 0 ]] || SUDO=
tool=$here/overlay/usr/local/libexec/daemonarchy-installer/nix-install
work=$(mktemp -d "${TMPDIR:-/tmp}/daemonarchy-nixb.XXXXXX")
trap 'chmod -R u+w "$work" 2>/dev/null || true; rm -rf "$work"' EXIT
fail() { echo "FAIL: $*" >&2; exit 1; }
sys=$(uname -m | sed 's/amd64/x86_64/')-freebsd

# nix/builder.sh of daemonarchy-src, as it is
cat >"$work/builder.sh" <<'BUILDER'
set -e
PATH=$rescue
mkdir -p $out/nix-support
cp $manifest $out/nix-support/install-manifest
echo $requires > $out/nix-support/requires
tar -xf $files -C $out
while read -r k a b c; do
  case $k in
  h) mkdir -p $out/${a%/*}; ln -f $out/$b $out/$a ;;
  s) mkdir -p $out/${a%/*}; ln -sf $b $out/$a ;;
  esac
done < $manifest
BUILDER

pkg() { # NAME install.list-lines...; the files get their own name as content, at store modes
  local n=$1 d=$work/$1 line k a b c; shift
  mkdir -p "$d/files"; : >"$d/install.list"
  for line in "$@"; do
    echo "$line" >>"$d/install.list"; read -r k a b c <<<"$line"
    if [[ $k == f ]]; then mkdir -p "$d/files/$(dirname "$c")"; echo "$n:$c" >"$d/files/$c"; chmod "$a" "$d/files/$c"; fi
  done
  (cd "$d/files" && find . -type f | sort >../list && tar -cf ../files.tar --uid 0 --gid 0 -T ../list)
  cp "$work/builder.sh" "$d/builder.sh"
  cat >"$d/default.nix" <<NIX
{ deps ? [], rescue ? builtins.path { path = /rescue; name = "rescue"; } }:
derivation {
  name = "$n-1"; system = "$sys"; builder = "\${rescue}/sh"; args = [ ./builder.sh ];
  inherit rescue; files = ./files.tar; manifest = ./install.list; requires = deps;
}
NIX
}
pkg libfoo "f 0555 0755 usr/lib/libfoo.so.1" "s usr/lib/libfoo.so libfoo.so.1"
pkg foo "f 0555 4755 usr/bin/foo" "f 0444 0600 etc/foo.secret" "h usr/bin/foo2 usr/bin/foo"
pkg nix "f 0555 0755 usr/local/bin/nix" "f 0555 0755 usr/local/bin/nix-store"
cat >"$work/world.nix" <<NIX
{ system ? builtins.currentSystem }:
let self = {
  "libfoo" = import ./libfoo {};
  "foo" = import ./foo { deps = [ self."libfoo" ]; };
  "nix" = import ./nix {};
}; in self
NIX

SUDO=$SUDO sh "$here/scripts/nix-set-export.sh" "$work/world.nix" "$work/set" foo >/dev/null || fail "export"
sh "$tool" check --set "$work/set" >/dev/null || fail "the exported set is not complete"
mkdir "$work/target"
sh "$tool" install --set "$work/set" --target "$work/target" >/dev/null || fail "install of the exported set"
m=$(stat -f '%Mp%Lp' "$work/target/usr/bin/foo")
[[ $m == 4755 ]] || fail "setuid mode of an installed Nix-built file is $m"
[[ $(stat -f '%Lp' "$work/target/etc/foo.secret") == 600 ]] || fail "0600 mode"
[[ -L $work/target/usr/lib/libfoo.so && -f $work/target/usr/local/bin/nix ]] || fail "links or the Nix package"
[[ -s $work/target/var/db/daemonarchy/nix-install/registration ]] || fail "the Nix database registration was not carried"
sh "$tool" verify --target "$work/target" >/dev/null || fail "verify"
echo "nix-install-builder: ok"
