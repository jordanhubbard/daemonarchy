#!/bin/sh
# usage: bundle_test.sh BUNDLE CERT.pem...   The bundle must be the certificates concatenated in C-locale name order.
set -eu
bundle="$1"; shift
[ "$#" -gt 100 ] || { echo "only $# trusted certificates"; exit 1; }
n=$(grep -c 'BEGIN CERTIFICATE' "$bundle")
want=$(cat "$@" | grep -c 'BEGIN CERTIFICATE')
[ "$n" = "$want" ] || { echo "bundle has $n certificates, store has $want"; exit 1; }
for f in "$@"; do echo "$f"; done | LC_ALL=C sort | while read -r f; do cat "$f"; done | cmp - "$bundle"
echo "ok: $n certificates"
