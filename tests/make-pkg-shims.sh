#!/usr/bin/env bash
# The 1.7 make and pkg shims (overlay-1.7/): every command maps onto exactly one recorded
# Bazel or Nix argv. Mock bazel, nix-env, nix-store, nix-collect-garbage and nix-channel on
# PATH record their argv; a fixture profile and workspace live in a temp dir. No network, no root.
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
make_shim=$here/overlay-1.7/usr/bin/make
pkg_shim=$here/overlay-1.7/usr/sbin/pkg
gen=$here/scripts/gen-pkg-names.py
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
fail() { echo "FAIL: $*" >&2; exit 1; }

sh -n "$make_shim"; sh -n "$pkg_shim"
mkdir "$work/bin"
for m in bazel nix-env nix-store nix-collect-garbage nix-channel; do
	cat >"$work/bin/$m" <<EOF2
#!/bin/sh
echo "$m\${*:+ \$*}" >>"$work/log"
case "$m \$1" in
"nix-env -p")
	case "\$*" in
	*"-q --out-path"*) cat "$work/outpaths" ;;
	esac ;;
"bazel query") exit \${KERNEL_RC:-1} ;;
esac
exit 0
EOF2
	chmod +x "$work/bin/$m"
done
export PATH="$work/bin:$PATH"

# expect CMD... : run it, and the recorded argv must be exactly the given lines (one per line)
expect() {
	local want=$1; shift
	: >"$work/log"
	"$@" >"$work/out" 2>"$work/err" || fail "$* exited $?: $(cat "$work/err")"
	[ "$(cat "$work/log")" = "$want" ] || fail "$*: recorded
$(cat "$work/log")
wanted
$want"
}
# refuse CMD... : non-zero exit, a one-line message on stderr, nothing recorded
refuse() {
	: >"$work/log"
	if "$@" >"$work/out" 2>"$work/err"; then fail "$* should have failed"; fi
	[ -s "$work/err" ] || fail "$* printed no explanation"
	[ ! -s "$work/log" ] || fail "$* ran something: $(cat "$work/log")"
}

# ---- make: a src tree and a ports tree
src=$work/src; ports=$work/ports
mkdir -p "$src/bin/ls" "$src/nix/bin_ls/files/bin" "$src/bazel-bin/world/usr/src/amd64.amd64/bin/ls" "$src/bazel-bin/nix/bin_ls/files/bin"
touch "$src/MODULE.bazel" "$src/bazel-bin/world/usr/src/amd64.amd64/bin/ls/ls" "$src/bazel-bin/nix/bin_ls/files/bin/ls"
mkdir -p "$ports/bazel" "$ports/devel/libffi" "$ports/bazel-bin/devel/libffi/pkg.root/usr/local/lib"
touch "$ports/MODULE.bazel" "$ports/bazel/ports.list" "$ports/bazel-bin/devel/libffi/pkg.root/usr/local/lib/libffi.so"

cd "$src"
expect "bazel build //:world" "$make_shim" buildworld
expect "bazel build //:world" "$make_shim" world
expect "bazel build --jobs=8 //:world" "$make_shim" -j8 buildworld
expect "bazel build --jobs=4 --keep_going //:world" "$make_shim" -j 4 -k buildworld
expect "bazel build --symlink_prefix=$work/obj/bazel- //:world" "$make_shim" buildworld MAKEOBJDIRPREFIX="$work/obj"
expect "" "$make_shim" installworld DESTDIR="$work/root"
[ -f "$work/root/usr/src/amd64.amd64/bin/ls/ls" ] || fail "installworld did not copy bazel-bin/world onto DESTDIR"
expect "bazel clean" "$make_shim" clean
expect "bazel clean --expunge" "$make_shim" cleandir
expect "" "$make_shim" obj depend
# a kernel target that does not exist is a message, one that does is one build
: >"$work/log"
if "$make_shim" buildkernel 2>"$work/err"; then fail "buildkernel without a kernel target succeeded"; fi
grep -q "no kernel target" "$work/err" || fail "buildkernel message"
[ "$(cat "$work/log")" = "bazel query //sys:kernel" ] || fail "buildkernel only queries: $(cat "$work/log")"
KERNEL_RC=0 expect "bazel query //sys:kernel
bazel build //sys:kernel" "$make_shim" buildkernel
# -n prints the command and runs nothing
[ "$("$make_shim" -n buildworld)" = "bazel build //:world" ] || fail "-n output"
# unknown targets, options and variable evaluation
refuse "$make_shim" frobnicate
refuse "$make_shim" -V CFLAGS
refuse "$make_shim" -f Makefile.other all
"$make_shim" buildworld CC=cc 2>&1 | grep -q "CC: variable ignored" || fail "unmapped variable is not said"

# a component directory of src
cd "$src/bin/ls"
expect "bazel build :all" "$make_shim"
expect "bazel build :all" "$make_shim" all
expect "bazel build :all
bazel clean" "$make_shim" all clean
expect "bazel test :all" "$make_shim" check
expect "bazel build //nix:bin_ls" "$make_shim" install DESTDIR="$work/ls-root"
[ -f "$work/ls-root/bin/ls" ] || fail "install did not copy the nix_install files"
expect "bazel build :all" "$make_shim" -C "$src/bin/ls"
cd "$src"
expect "bazel build :all" "$make_shim" -C bin/ls all
refuse "$make_shim" install

# a port directory
cd "$ports/devel/libffi"
expect "bazel build :pkg" "$make_shim" package
expect "bazel build :pkg" "$make_shim" install DESTDIR="$work/port-root"
[ -f "$work/port-root/usr/local/lib/libffi.so" ] || fail "port install did not copy pkg.root"
cd "$work"

# ---- pkg
cd "$work"
export DAEMONARCHY_PROFILE=$work/profile DAEMONARCHY_PKG_SET=$work/packages.nix DAEMONARCHY_PKG_NAMES=$work/names.tsv
# the name map is generated from the packages
mkdir -p "$work/gsrc/nix" "$work/gports/bazel" "$work/gports/devel/libffi"
cat >"$work/gsrc/nix/comp_bin.bzl" <<'EOF2'
COMPONENTS = [
    {
        "dir": "bin/ls",
        "files": {"//bin/ls:ls": "bin:555"},
    },
]
EOF2
printf '# ports\ndevel/libffi\n' >"$work/gports/bazel/ports.list"
cat >"$work/gports/devel/libffi/BUILD.bazel" <<'EOF2'
port(
    name = "pkg",
    portname = "libffi",
    plist_sub = {"PORTVERSION": "3.8.2"},
)
EOF2
python3 -I "$gen" --src "$work/gsrc" --ports "$work/gports" >"$DAEMONARCHY_PKG_NAMES"
want=$(printf 'bin-ls\tbin_ls\tbin-ls\t0\nbin/ls\tbin_ls\tbin-ls\t0\ndevel/libffi\tdevel_libffi\tlibffi\t3.8.2\nlibffi\tdevel_libffi\tlibffi\t3.8.2\nls\tbin_ls\tbin-ls\t0')
[ "$(cat "$DAEMONARCHY_PKG_NAMES")" = "$want" ] || fail "generated name map: $(cat "$DAEMONARCHY_PKG_NAMES")"

P="nix-env -p $work/profile"
expect "$P -f $work/packages.nix -iA devel_libffi" "$pkg_shim" install -y libffi
expect "$P -f $work/packages.nix -iA devel_libffi bin_ls" "$pkg_shim" install devel/libffi ls
expect "$P -f $work/packages.nix --dry-run -iA bin_ls" "$pkg_shim" install -n ls
mkdir -p "$work/store/h-x"
expect "$P -i $work/store/h-x" "$pkg_shim" add "$work/store/h-x"
printf 'closure' >"$work/closure.nar"
expect "nix-store --import" "$pkg_shim" add "$work/closure.nar"
expect "$P -e libffi" "$pkg_shim" remove -y libffi
expect "$P -e bin-ls" "$pkg_shim" delete ls
expect "$P -q" "$pkg_shim" list
expect "$P -q" "$pkg_shim" info
expect "nix-env -f $work/packages.nix -qa --description *libffi*" "$pkg_shim" search libffi
expect "nix-channel --update" "$pkg_shim" update
expect "$P -f $work/packages.nix -u" "$pkg_shim" upgrade
expect "$P -f $work/packages.nix --dry-run -u" "$pkg_shim" upgrade -n
expect "nix-collect-garbage" "$pkg_shim" autoremove
expect "nix-store --verify --check-contents" "$pkg_shim" check
expect "$P --delete-generations old" "$pkg_shim" clean
expect "$P -f $work/packages.nix -qc" "$pkg_shim" version
refuse "$pkg_shim" install nosuchpackage
refuse "$pkg_shim" fetch libffi
refuse "$pkg_shim" install -r /mnt libffi

# info reads the profile; -e is a status; -l and which read the store manifests
store=$work/store/h-bin-ls-0
mkdir -p "$store/nix-support"
printf 'f 0555 4555 bin/su\nf 0555 0555 bin/ls\nh bin/lsx bin/ls\ns bin/lsl ls\n' >"$store/nix-support/install-manifest"
printf 'bin-ls-0  %s\n' "$store" >"$work/outpaths"
: >"$work/log"
"$pkg_shim" info -e ls >/dev/null || fail "info -e of an installed package must succeed"
[ "$(cat "$work/log")" = "$P -q --out-path bin-ls" ] || fail "info -e recorded $(cat "$work/log")"
: >"$work/outpaths"
if "$pkg_shim" info -e ls >/dev/null 2>&1; then fail "info -e of a package not in the profile must fail"; fi
printf 'bin-ls-0  %s\n' "$store" >"$work/outpaths"
[ "$("$pkg_shim" info ls)" = "bin-ls-0  $store" ] || fail "info NAME output"
[ "$("$pkg_shim" info -l ls)" = "$(printf '/bin/su\n/bin/ls\n/bin/lsx\n/bin/lsl')" ] || fail "info -l: $("$pkg_shim" info -l ls)"
[ "$("$pkg_shim" which /bin/su)" = "/bin/su was installed by package bin-ls-0" ] || fail "which /bin/su"
[ "$("$pkg_shim" which /bin/lsl)" = "/bin/lsl was installed by package bin-ls-0" ] || fail "which link"
if "$pkg_shim" which /bin/nothing >/dev/null 2>&1; then fail "which of an unowned path must fail"; fi
# a Bazel nix_install output directory has install.list instead of nix-support
b=$work/bazel-out; mkdir -p "$b"
printf 'f 0555 0555 usr/bin/x\n' >"$b/install.list"
printf 'x-0  %s\n' "$b" >"$work/outpaths"
[ "$("$pkg_shim" which /usr/bin/x)" = "/usr/bin/x was installed by package x-0" ] || fail "which via install.list"

echo "ok: make and pkg shims"
