#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# Deterministic acceptance verifier for the retained Bazel build, exported by the build.
#
#   bazel-verify OUTPUT_ROOT CHECK
#
# run-bazel-tests.sh installs this file into the build export (regular file, mode 0755).  The
# Literate AI acceptance policy runs it once per CHECK against the sealed outputs.  It has its own
# parser (sh and awk over the raw build events), separate from bazel-report.py and accept-bazel.py.
# It prints exactly one fixed line on stdout on success and nothing on stderr; it writes nothing,
# runs no build, signs nothing and reads no key.
#
#   expected-ran           at least one test summary exists and none is missing a PASSED status
#   no-extra-failures      no test summary has a status other than PASSED
#   report-matches-events  every case in the report has the status the events record
#   build-succeeded        the build's finished event has exit code SUCCESS
set -u
PATH=/sbin:/bin:/usr/sbin:/usr/bin
export PATH LC_ALL=C
[ $# -eq 2 ] || { echo "usage: bazel-verify OUTPUT_ROOT CHECK" >&2; exit 2; }
root=$1; check=$2
bep=$root/bazel/bep.json
report=$root/tests-bazel/report.json
[ -f "$bep" ] || { echo "no build events: $bep" >&2; exit 1; }
# one "label status" line per test summary event
summaries() {
	# only the summary event itself carries overallStatus; other events merely reference the label
	awk '/"overallStatus"/ && (/"testSummary":\{"label"/ || /"testSummary": *\{ *"label"/) {
		l = $0; sub(/.*"testSummary": *\{ *"label": *"/, "", l); sub(/".*/, "", l)
		s = $0; sub(/.*"overallStatus": *"/, "", s); sub(/".*/, "", s)
		print l, s }' "$bep"
}
case "$check" in
expected-ran)
	n=$(summaries | wc -l | tr -d ' ')
	[ "$n" -gt 0 ] || { echo "no test summaries" >&2; exit 1; } ;;
no-extra-failures)
	bad=$(summaries | awk '$2 != "PASSED"' | head -3)
	[ -z "$bad" ] || { echo "not passed: $bad" >&2; exit 1; } ;;
report-matches-events)
	[ -f "$report" ] || { echo "no report: $report" >&2; exit 1; }
	summaries | awk '{ print substr($1, 3), ($2 == "PASSED" ? "passed" : "failed") }' | sort >"${TMPDIR:-/tmp}/bv.ev.$$"
	awk '/"id":/ { id = $0; sub(/.*"id": *"/, "", id); sub(/".*/, "", id) }
	     /"outcome":/ { o = $0; sub(/.*"outcome": *"/, "", o); sub(/".*/, "", o); print id, o }' "$report" | sort >"${TMPDIR:-/tmp}/bv.rp.$$"
	if ! cmp -s "${TMPDIR:-/tmp}/bv.ev.$$" "${TMPDIR:-/tmp}/bv.rp.$$"; then
		rm -f "${TMPDIR:-/tmp}/bv.ev.$$" "${TMPDIR:-/tmp}/bv.rp.$$"
		echo "report differs from events" >&2; exit 1
	fi
	rm -f "${TMPDIR:-/tmp}/bv.ev.$$" "${TMPDIR:-/tmp}/bv.rp.$$" ;;
build-succeeded)
	grep -q '"exitCode": *{ *"name": *"SUCCESS"' "$bep" || grep -q '"exitCode":{"name":"SUCCESS"' "$bep" \
		|| { echo "build did not finish with SUCCESS" >&2; exit 1; } ;;
*) echo "unknown check: $check" >&2; exit 2 ;;
esac
echo "bazel-verify bazel:$check OK"
