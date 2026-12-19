#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# DRAFT retained-build wrapper (LITAI-152, operator decision 2026-12-18): build Nix packages with Bazel
# on a base-image worker, then build each staged package with Nix when `nix-build` is on PATH.
#
#   sh tools/retained-draft/run-bazel-nix-build.sh SRCDIR OUTDIR TARGET...
#
# SRCDIR is a daemonarchy-src tree (sparse is fine), OUTDIR an absolute directory, and each TARGET a
# `nix_package` label such as //bin:bin_nix.  No make, no poudriere, no pkg, no signing key and no root.
# Output: OUTDIR/bep.json (Bazel build events), OUTDIR/staged.sha256 (every staged file),
# OUTDIR/nix-store-paths (one store path per package, only when Nix ran) and OUTDIR/receipt.txt.
# The receipt states what ran; it is not an acceptance of anything.
set -eu
[ $# -ge 3 ] || { echo 'usage: run-bazel-nix-build.sh SRCDIR OUTDIR TARGET...' >&2; exit 2; }
src=$1; out=$2; shift 2
case "$out" in /*) ;; *) echo 'OUTDIR must be absolute' >&2; exit 2 ;; esac
[ -d "$src" ] || { echo "no such source tree: $src" >&2; exit 2; }
if [ -z "${JAVA_HOME:-}" ]; then
	JAVA_HOME=$(ls -d /usr/local/openjdk* 2>/dev/null | sort | tail -1)
fi
[ -n "$JAVA_HOME" ] && [ -d "$JAVA_HOME" ] || { echo 'JAVA_HOME not found' >&2; exit 2; }
export JAVA_HOME
root=${TMPDIR:-$HOME/.cache}/retained-bazel-out
mkdir -p "$out" "$root"
cd "$src"
bazel --output_user_root="$root" build --config=freebsd \
	--repo_env=JAVA_HOME="$JAVA_HOME" --jobs="${BAZEL_JOBS:-8}" \
	--build_event_json_file="$out/bep.json" -- "$@"
: >"$out/staged.sha256"
: >"$out/nix-store-paths"
nix=no
# NIX_BUILD names the command that runs nix-build (for example `sudo -n env LD_LIBRARY_PATH=... nix-build`):
# the /nix store is root-owned in a single-user install.
nb=${NIX_BUILD:-nix-build}
set -- "$@"
command -v ${nb%% *} >/dev/null 2>&1 && nix=yes
for t in "$@"; do
	files=$(bazel --output_user_root="$root" cquery --config=freebsd --repo_env=JAVA_HOME="$JAVA_HOME" \
		--output=files -- "$t" 2>/dev/null)
	for f in $files; do sha256 -r "$f" >>"$out/staged.sha256" 2>/dev/null || sha256sum "$f" >>"$out/staged.sha256"; done
	if [ "$nix" = yes ]; then
		d=$(dirname "$(printf '%s\n' "$files" | grep 'default\.nix$' | head -1)")
		$nb --option sandbox "${NIX_SANDBOX:-true}" --no-out-link "$d/default.nix" >>"$out/nix-store-paths"
	fi
done
{
	echo "targets: $*"
	echo "source: $(git -C "$src" rev-parse HEAD 2>/dev/null || echo unknown)"
	echo "bazel: $(bazel --output_user_root="$root" version 2>/dev/null | sed -n "s/^Build label: //p")"
	echo "staged files: $(wc -l <"$out/staged.sha256" | tr -d ' ')"
	echo "nix-build: $nix; store paths: $(wc -l <"$out/nix-store-paths" | tr -d ' ')"
} >"$out/receipt.txt"
cat "$out/receipt.txt"
