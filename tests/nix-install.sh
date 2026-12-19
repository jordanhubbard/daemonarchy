#!/usr/bin/env bash
# The Nix package backend of the installer: installs a tiny hand-built package set onto a scratch directory and checks
# modes, closure completeness, safety and idempotence. No Nix, no network, no root.
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
tool=$here/overlay/usr/local/libexec/daemonarchy-installer/nix-install
work=$(mktemp -d "${TMPDIR:-/tmp}/daemonarchy-nix.XXXXXX")
trap 'chmod -R u+w "$work" 2>/dev/null || true; rm -rf "$work"' EXIT
fail() { echo "FAIL: $*" >&2; exit 1; }
mode_of() { local m; m=$(stat -c %a "$1" 2>/dev/null || stat -f "%Mp%Lp" "$1"); echo "${m#0}"; }
S=/nix/store
h() { printf "%${2:-32}s" '' | tr ' ' "$1"; }   # 32 characters of one letter: a valid nix base32 hash part
libfoo=$(h a)-libfoo-1 foo=$(h b)-foo-1 nixp=$(h c)-nix-2.37 conf=$(h d)-etc-1 orphan=$(h f)-orphan-1 gone=$(h g)-gone-1

# pkg SET BASE "requires" manifest-lines...: a store path with files named by the manifest (content = dest).
pkg() {
  local set=$1 base=$2 req=$3 line k a b c; shift 3
  local d=$set/store/$base
  mkdir -p "$d/nix-support"
  : >"$d/nix-support/install-manifest"
  for line in "$@"; do
    echo "$line" >>"$d/nix-support/install-manifest"
    read -r k a b c <<<"$line"
    if [[ $k == f ]]; then
      mkdir -p "$d/$(dirname "$c")"
      printf 'content of %s\n' "$c" >"$d/$c"
      chmod "$a" "$d/$c"
    fi
  done
  echo "$req" >"$d/nix-support/requires"
  chmod -R a-w "$d"   # as the Nix store holds it
}
mkset() {
  local set=$1
  rm -rf "$set"; mkdir -p "$set/store"
  pkg "$set" "$libfoo" "" "f 0555 0755 usr/lib/libfoo.so.1" "s usr/lib/libfoo.so libfoo.so.1"
  pkg "$set" "$foo" "$S/$libfoo" "f 0555 4755 usr/bin/foo" "f 0555 0555 usr/bin/foo-helper" "h usr/bin/foo2 usr/bin/foo" \
    "f 0444 0600 etc/foo.secret"
  pkg "$set" "$nixp" "$S/$libfoo" "f 0555 0755 usr/local/bin/nix" "f 0555 0755 usr/local/bin/nix-store"
  pkg "$set" "$conf" "" "f 0444 0644 etc/motd"
  pkg "$set" "$orphan" "" "f 0444 0644 usr/share/orphan"
  printf 'root %s/%s\nroot %s/%s\nnix %s/%s\nsystem x86_64-freebsd\n' "$S" "$foo" "$S" "$conf" "$S" "$nixp" >"$set/set.conf"
}
listing() { (cd "$1" && find . -path ./var/db -prune -o -print | sort | while read -r p; do
    if [[ -L $p ]]; then echo "$p l $(readlink "$p")"; elif [[ -d $p ]]; then echo "$p d"; else echo "$p f $(stat -c %a "$p" 2>/dev/null || stat -f "%Mp%Lp" "$p") $(cksum <"$p")"; fi; done); }

set1=$work/set1 t=$work/target
mkset "$set1"

# --- closure completeness
sh "$tool" check --set "$set1" | grep -q 'closure complete: 4 store paths' || fail "the closure is foo, etc, nix and libfoo (shared), not the orphan"
rm -rf "$work/set2"; cp -R "$set1" "$work/set2"; chmod -R u+w "$work/set2"
rm -rf "$work/set2/store/$libfoo"
if sh "$tool" check --set "$work/set2" 2>"$work/err"; then fail "a missing dependency was accepted"; fi
grep -q "missing or incomplete store path: $libfoo" "$work/err" || fail "the missing path is not named"
mkdir "$work/t2"
if sh "$tool" install --set "$work/set2" --target "$work/t2" 2>/dev/null; then fail "install of an incomplete closure succeeded"; fi
[[ -z $(ls -A "$work/t2") ]] || fail "an incomplete closure touched the target"

# --- install
mkdir "$t"
sh "$tool" install --set "$set1" --target "$t" >/dev/null
[[ $(mode_of "$t/usr/bin/foo") == 4755 ]] || fail "setuid mode not restored: $(mode_of "$t/usr/bin/foo")"
[[ $(mode_of "$t/etc/foo.secret") == 600 ]] || fail "0600 not restored"
[[ $(mode_of "$t/usr/bin/foo-helper") == 555 ]] || fail "0555 not restored"
[[ $(mode_of "$t/usr/lib/libfoo.so.1") == 755 ]] || fail "library mode"
[[ $(mode_of "$t$S/$foo/usr/bin/foo") == 555 ]] || fail "the store copy must keep the store mode, got $(mode_of "$t$S/$foo/usr/bin/foo")"
[[ -L $t/usr/lib/libfoo.so && $(readlink "$t/usr/lib/libfoo.so") == libfoo.so.1 ]] || fail "symlink"
[[ $(stat -c %h "$t/usr/bin/foo" 2>/dev/null || stat -f %l "$t/usr/bin/foo") == 2 ]] || fail "hard link"
[[ -f $t/usr/local/bin/nix ]] || fail "Nix itself is not installed from the set"
[[ ! -e $t/usr/share/orphan && ! -e $t$S/$orphan ]] || fail "a package outside the closure was installed"
[[ -d $t$S/$libfoo ]] || fail "a dependency was not copied"
[[ $(cat "$t/etc/motd") == "content of etc/motd" ]] || fail "file content"
sys=$(readlink "$t/nix/var/nix/profiles/system-1-link")
[[ $sys == $S/*-daemonarchy-system && -d $t$sys && $(readlink "$t/nix/var/nix/profiles/system") == system-1-link ]] || fail "system generation 1"
grep -q "$S/$libfoo" "$t$sys/nix-support/closure" || fail "system closure list"
[[ $(readlink "$t/nix/var/nix/profiles/default-1-link") == $S/$nixp ]] || fail "default profile does not point at the Nix package"
sh "$tool" verify --target "$t" >/dev/null || fail "verify of a good install"

# --- idempotence: the same set again changes nothing, adds no generation
listing "$t" >"$work/before"
sh "$tool" install --set "$set1" --target "$t" >/dev/null
listing "$t" >"$work/after"
diff "$work/before" "$work/after" >/dev/null || fail "a second install changed the target"
[[ ! -e $t/nix/var/nix/profiles/system-2-link ]] || fail "a second install made a generation"

# --- a different set is a new generation and the old one stays
sed -i.bak "/^root .*$conf/d" "$set1/set.conf" 2>/dev/null || { grep -v "$conf" "$set1/set.conf" >"$set1/set.conf.n"; mv "$set1/set.conf.n" "$set1/set.conf"; }
sh "$tool" install --set "$set1" --target "$t" >/dev/null
[[ -L $t/nix/var/nix/profiles/system-2-link && -L $t/nix/var/nix/profiles/system-1-link ]] || fail "generation 2 beside 1"
[[ $(readlink "$t/nix/var/nix/profiles/system") == system-2-link ]] || fail "system points at the new generation"

# --- verify notices damage
chmod 0755 "$t/usr/bin/foo"
if sh "$tool" verify --target "$t" 2>/dev/null; then fail "verify missed a changed mode"; fi

# --- refusals: path traversal, a bad mode, two packages with one file, a link out of the target
bad() { # NAME manifest-line: a one-package set with one bad line must be refused
  local s=$work/bad-$1
  rm -rf "$s"; mkdir -p "$s/store"
  pkg "$s" "$conf" "" "f 0444 0644 etc/motd" "$2"
  printf 'root %s/%s\n' "$S" "$conf" >"$s/set.conf"
  mkdir -p "$work/bt-$1"
  if sh "$tool" install --set "$s" --target "$work/bt-$1" 2>/dev/null; then fail "accepted: $2"; fi
  [[ -z $(ls -A "$work/bt-$1") ]] || fail "refusal of '$2' touched the target"
}
mkdir -p "$work/esc"
bad dotdot "f 0444 0644 ../escape"
bad abs "f 0444 0644 /abs"
bad mode "f 0444 0999 etc/x"
bad kind "x etc/x"
bad empty "s  x"
[[ ! -e $work/escape ]] || fail "a destination escaped the target"
s=$work/dup; rm -rf "$s"; mkdir -p "$s/store"
pkg "$s" "$conf" "" "f 0444 0644 etc/motd"
pkg "$s" "$orphan" "" "f 0444 0644 etc/motd"
printf 'root %s/%s\nroot %s/%s\n' "$S" "$conf" "$S" "$orphan" >"$s/set.conf"
mkdir "$work/dupt"
if sh "$tool" install --set "$s" --target "$work/dupt" 2>"$work/err"; then fail "a file installed by two packages was accepted"; fi
grep -q 'installed by both' "$work/err" || fail "the collision is not reported"
mkdir "$work/dupo"
sh "$tool" install --set "$s" --target "$work/dupo" --allow-overwrite >/dev/null 2>&1 || fail "--allow-overwrite"
s=$work/lnk; rm -rf "$s"; mkdir -p "$s/store" "$work/outside"
pkg "$s" "$conf" "" "s etc/out $work/outside" "f 0444 0644 etc/out/pwned"
printf 'root %s/%s\n' "$S" "$conf" >"$s/set.conf"
mkdir "$work/lnkt"
if sh "$tool" install --set "$s" --target "$work/lnkt" 2>/dev/null; then fail "a file below a symbolic link was accepted"; fi
[[ ! -e $work/outside/pwned ]] || fail "a file was written through a symbolic link"

# --- a live system without Nix or coreutils: only the static /rescue programs (FreeBSD hosts only)
if [[ -x /rescue/sh ]]; then
  set3=$work/set3 t3=$work/target-rescue
  mkset "$set3"; mkdir "$t3"
  env -i PATH=/rescue /rescue/sh "$tool" install --set "$set3" --target "$t3" >/dev/null 2>"$work/err" || { cat "$work/err" >&2; fail "install with only /rescue tools"; }
  [[ $(mode_of "$t3/usr/bin/foo") == 4755 ]] || fail "/rescue install: setuid mode"
  t4=$work/target-normal; mkdir "$t4"; sh "$tool" install --set "$set3" --target "$t4" >/dev/null
  diff <(listing "$t3" | sed -e '/profiles/d' -e '/daemonarchy-system/d') <(listing "$t4" | sed -e '/profiles/d' -e '/daemonarchy-system/d') >&2 || fail "/rescue and normal installs differ"
fi

# --- the installer wiring: the 1.6 pkg path is still there and the backend is chosen explicitly
inst=$here/overlay/usr/local/libexec/daemonarchy-installer/install
bash -n "$inst" || fail "install does not parse"
grep -q 'pkg_fetch_measured install -y "${packages\[@\]}"' "$inst" || fail "the pkg install transaction is gone"
grep -q 'package_backend' "$inst" || fail "install does not know package_backend"

echo "nix-install: ok"
