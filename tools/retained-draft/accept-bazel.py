#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""DRAFT: accept a Bazel test run independently of the wrapper and of bazel-report.py.

Reads the raw build events (--bep) and the report (--report) and checks, with its own parser:

  report-matches-events   every case in the report has the outcome the build events record
  expected-ran            every --expect label has a PASSED test summary in the events
  no-extra-failures       no test summary in the events is anything but PASSED
  build-succeeded         the events end with a buildFinished exit code of SUCCESS

It never runs Bazel, builds, signs, or reads a key.  This is acceptance of a test run, not of an
image (no image is produced here).  Exit status is nonzero when a check fails; the report is
written regardless.
"""
import argparse
import json
import sys
from pathlib import Path


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--bep", required=True)
    ap.add_argument("--report", required=True)
    ap.add_argument("--output", required=True)
    ap.add_argument("--expect", action="append", default=[])
    args = ap.parse_args()
    summaries, finished = {}, None
    for line in Path(args.bep).read_text().splitlines():
        if not line.strip():
            continue
        ev = json.loads(line)
        lab = ev.get("id", {}).get("testSummary", {}).get("label")
        if lab and "testSummary" in ev:
            summaries[lab] = ev["testSummary"].get("overallStatus")
        if "finished" in ev:
            finished = ev["finished"].get("exitCode", {}).get("name")
    report = json.loads(Path(args.report).read_text())
    cases = {c["id"]: c["outcome"] for c in report["cases"]}
    checks = []

    def check(name, ok, detail=""):
        checks.append({"check": name, "ok": bool(ok), "detail": detail})

    mism = [k for k, v in cases.items()
            if (summaries.get("//" + k) == "PASSED") != (v == "passed")]
    check("report-matches-events", not mism, ",".join(mism[:5]))
    missing = [l for l in args.expect if summaries.get(l) != "PASSED"]
    check("expected-ran", not missing, ",".join(missing[:5]))
    bad = [k for k, v in summaries.items() if v != "PASSED"]
    check("no-extra-failures", not bad, ",".join(bad[:5]))
    check("build-succeeded", finished in ("SUCCESS", None) and finished is not None, str(finished))
    out = Path(args.output)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps({"schema": "daemonarchy/bazel-acceptance@1", "checks": checks,
                               "tests": len(summaries)}, indent=2) + "\n")
    return 0 if all(c["ok"] for c in checks) else 1


if __name__ == "__main__":
    sys.exit(main())
