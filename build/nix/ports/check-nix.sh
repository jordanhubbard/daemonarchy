#!/bin/sh
# check-nix.sh [PORTSROOT]: every port of bazel/ports.list that has a BUILD.bazel must have a Nix package in nix/tables/, and
# every row of the tables must be a listed port. Prints the ports without a row and the counts; exit status 1 if any is missing
# or stale. The tables are written by Tools/bazel/nixports.py (it also has --check).
R=${1:-.}
sed -e 's/#.*//' -e 's/[[:space:]].*//' -e '/^$/d' "$R/bazel/ports.list" | sort -u > /tmp/nixp-list.$$
for o in $(cat /tmp/nixp-list.$$); do [ -f "$R/$o/BUILD.bazel" ] && echo "$o"; done > /tmp/nixp-members.$$
sed -n 's/^    "\([^|"]*\)|.*/\1/p' "$R"/nix/tables/*.bzl | sort -u > /tmp/nixp-rows.$$
comm -23 /tmp/nixp-members.$$ /tmp/nixp-rows.$$ > /tmp/nixp-missing.$$
comm -13 /tmp/nixp-members.$$ /tmp/nixp-rows.$$ > /tmp/nixp-extra.$$
echo "converted ports: $(wc -l < /tmp/nixp-members.$$)  with a Nix package: $(comm -12 /tmp/nixp-members.$$ /tmp/nixp-rows.$$ | wc -l)  rows in all: $(wc -l < /tmp/nixp-rows.$$)"
sed 's/^/missing: /' /tmp/nixp-missing.$$
sed 's/^/not listed: /' /tmp/nixp-extra.$$
rc=0; { [ -s /tmp/nixp-missing.$$ ] || [ -s /tmp/nixp-extra.$$ ]; } && rc=1
rm -f /tmp/nixp-list.$$ /tmp/nixp-members.$$ /tmp/nixp-rows.$$ /tmp/nixp-missing.$$ /tmp/nixp-extra.$$
exit $rc
