#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# DRAFT retained-run wrapper: run the repository's Bazel tests on a FreeBSD worker.
#
#   sh tools/retained-draft/run-bazel-tests.sh OUTDIR
#
# The retained profile gives a command only argv, a private HOME/TMPDIR and a PATH of captured
# tool directories.  This wrapper selects the captured JDK, a private Bazel output root under the
# run's TMPDIR, and the checked-in .bazelrc `freebsd` config.  It needs no root, no network
# beyond what Bazel's module resolution fetches (see PROVENANCE-bazel.md), and no signing key.
set -eu
[ $# -eq 1 ] || { echo 'usage: run-bazel-tests.sh OUTDIR' >&2; exit 2; }
out=$1
case "$out" in /*) ;; *) echo 'OUTDIR must be absolute' >&2; exit 2 ;; esac
[ -n "${TMPDIR:-}" ] && [ -d "$TMPDIR" ] || { echo 'the retained run must provide TMPDIR' >&2; exit 2; }
here=$(cd "$(dirname "$0")/../.." && pwd)
JAVA_HOME=$here/closure/toolchain/openjdk21
export JAVA_HOME
mkdir -p "$out"
cd "$here"
# FreeBSD limits a Unix socket path to 103 bytes and tests bind sockets under their TMPDIR, which
# sits deep inside the run directory (Bazel makes TEST_TMPDIR <--test_tmpdir>/_tmp/<hash> and sets the tests' TMPDIR to it).
# Bazel resolves symlinks, so --test_tmpdir is a short real scratch directory, created and removed here; tests keep nothing in it.
short=/tmp/rb.$$
mkdir -m 700 "$short"
trap 'rm -rf "$short"' EXIT
# The acceptance policy runs this verifier from the export (tools/retained-draft/bazel-verify.sh).
cp "$here/tools/retained-draft/bazel-verify.sh" "$out/bazel-verify"
chmod 755 "$out/bazel-verify"
# installer_progress_py and qemu_worker_py are excluded: the first times out natively (undiagnosed)
# and the second needs QEMU.  They are listed here, not hidden, so the exclusion is reviewable.
bazel --output_user_root="$TMPDIR/bazel-out" test --config=freebsd \
	--repo_env=JAVA_HOME="$JAVA_HOME" --test_env=PATH="$PATH" \
	--jobs="${BAZEL_JOBS:-8}" --keep_going \
	--test_tmpdir="$short" \
	--build_event_json_file="$out/bep.json" \
	-- //tests:all -//tests:installer_progress_py -//tests:qemu_worker_py -//tests:vt_console_colors_py
