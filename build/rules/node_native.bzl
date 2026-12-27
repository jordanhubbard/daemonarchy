"""Node native bindings (napi-rs cdylibs) built from source with the monorepo Rust toolchain.

The npm packages of a frontend ship their native code as prebuilt per-platform binaries (@rolldown/binding-*, @tailwindcss/oxide-*,
lightningcss-*), and the registry has none for FreeBSD arm64.  A component built with this macro compiles the binding from the
upstream source tree (SOURCE.json, a hash-pinned tarball with `cargo_vendor`: every crate of Cargo.lock by its checksum) and installs
the shared object as usr/share/node-native/<pname>/<node_file>, which a frontend build copies into the npm package directory that
the JavaScript loader looks in.  No prebuilt binary is fetched.
"""

load("//build/rules:pkg.bzl", "upstream_build")

_CMD = """
set -eu
PATH="/usr/bin:/bin:/usr/sbin:/sbin:/usr/local/bin:$PATH"; export PATH
OUT="$(cd "$STAGE_OUT" && pwd)"
here="$(pwd)"
. build/rules/dep_env.sh
W="$(mktemp -d "${TMPDIR:-/tmp}/node-native.XXXXXX")"
trap 'rm -rf "$W"' EXIT
export TMPDIR="$W"
R=""
for d in $(echo "$TOOL_ROOTS" | tr ':' ' '); do
  [ -x "$d/usr/bin/cargo" ] && R="$(cd "$d/usr" && pwd)"
done
[ -n "$R" ] || { echo "no Rust tool root" >&2; exit 1; }
T=
for f in $SRCS; do case $f in */archive.tar.gz) T="$here/$f" ;; esac; done
[ -n "$T" ] || { echo "source archive not found" >&2; exit 1; }
LC_ALL=C.UTF-8 tar -xzf "$T" -C "$W"
mkdir -p "$W/cargo"
cat >"$W/cargo/config.toml" <<CFG
[source.crates-io]
replace-with = "vendored-sources"
[source.vendored-sources]
directory = "$W/vendor"
[net]
offline = true
CFG
export CARGO_HOME="$W/cargo" LD_LIBRARY_PATH="$R/lib:${LD_LIBRARY_PATH:-}" PATH="$R/bin:$PATH"
export CARGO_PROFILE_RELEASE_LTO=thin CARGO_PROFILE_RELEASE_CODEGEN_UNITS=16 CARGO_PROFILE_RELEASE_STRIP=symbols
cd "$W/tree"
cargo build --release --offline --locked -j"${JOBS:-4}" -p @CRATE@ >"$W/build.log" 2>&1 || { tail -60 "$W/build.log"; exit 1; }
so=target/release/lib@LIB@.so
[ -f "$so" ] || { echo "no $so" >&2; ls target/release >&2; exit 1; }
install -d "$OUT/usr/share/node-native/@PNAME@" "$OUT/usr/share/doc/@PNAME@"
install -m 0555 "$so" "$OUT/usr/share/node-native/@PNAME@/@NODE@"
install -m 0444 @LICENSE@ "$OUT/usr/share/doc/@PNAME@/"
"""

def node_native_rust(name, archive, crate, lib, node_file, version, origin, license_file = "LICENSE", **kwargs):
    """crate: the cargo package built (-p); lib: its library name (lib<lib>.so); node_file: the file name the npm loader looks for."""
    upstream_build(
        name = name,
        build_system = "custom",
        cmd = _CMD.replace("@CRATE@", crate).replace("@LIB@", lib).replace("@PNAME@", name).replace("@NODE@", node_file).replace("@LICENSE@", license_file),
        origin = origin,
        owner = "desktop",
        pname = name,
        srcs = [archive, "//build/rules:dep_env.sh"],
        stratum = "app",
        tools = ["//pkgs/lang/rust:rust"],
        version = version,
        **kwargs
    )
