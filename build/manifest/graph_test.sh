#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# //build/manifest:example asks for its closure, so every member's file is here, and its index names what it was built from.
set -eu
cd "${TEST_SRCDIR}/${TEST_WORKSPACE}/build/manifest"
for f in example_member.txt example_base_member.txt example_base.release-index.json example.release-index.json; do
    test -s "$f" || { echo "missing: $f"; exit 1; }
done
for want in '"format": "daemonarchy-release-index/1"' '"//build/manifest:example_base"' '"build/manifest/example_member.txt"' '"port:lang/missing"'; do
    grep -qF "$want" example.release-index.json || { echo "index lacks $want"; cat example.release-index.json; exit 1; }
done
