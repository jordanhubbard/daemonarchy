#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""Turn a Bazel build event log (bep.json) into a literate-ai retained test report.

Report producer only: one case per test label, with the status Bazel recorded for it.  It never
defaults or invents an outcome; a label with no recorded result is "failed".  Exit status is
nonzero when any case did not pass, after the report has been written.
"""
import argparse
import json
import sys
from pathlib import Path

PASSED = {"PASSED"}
SKIPPED = {"NO_STATUS"}


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--bep", required=True)
    ap.add_argument("--action", required=True)
    ap.add_argument("--output", required=True)
    ap.add_argument("--expect", action="append", default=[], help="test label that must have a result")
    args = ap.parse_args()
    status = {}
    for line in Path(args.bep).read_text().splitlines():
        if not line.strip():
            continue
        event = json.loads(line)
        summary = event.get("testSummary")
        label = event.get("id", {}).get("testSummary", {}).get("label")
        if summary is not None and label:
            status[label] = summary.get("overallStatus", "NO_STATUS")
    for label in args.expect:
        status.setdefault(label, "NO_RESULT")
    cases = []
    for label, st in sorted(status.items()):
        case_id = label.lstrip("/")
        if st in PASSED:
            cases.append({"id": case_id, "outcome": "passed", "reason": None})
        else:
            cases.append({"id": case_id, "outcome": "failed", "reason": "bazel status " + st})
    out = Path(args.output)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps({
        "schema": "literate-ai/retained-project-test-report@1",
        "action": args.action,
        "cases": cases,
    }, indent=2) + "\n")
    return 1 if any(c["outcome"] != "passed" for c in cases) else 0


if __name__ == "__main__":
    sys.exit(main())
