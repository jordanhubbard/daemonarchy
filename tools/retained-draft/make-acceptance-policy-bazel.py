#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""Write verification/retained-project-acceptance.json for the retained Bazel build.

Run with the Literate AI runtime's interpreter from the project root, after any change to the
project's Component locks (the policy binds the complete lock tuple):

    python tools/retained-draft/make-acceptance-policy-bazel.py

One case per accept-action inventory entry runs the exported verifier (bazel-verify, installed
into the build export by run-bazel-tests.sh) with the check name.  Each case pins exit 0, empty
stderr and the single fixed stdout line the verifier prints on success.  Acceptance of a test
run, not of an image: this build produces no image.
"""
import json
import sys
from pathlib import Path

from literate_ai.adapters.component_lock_application import current_project_component_lock_identities
from literate_ai.contracts.retained_project_acceptance import (
    RetainedProjectAcceptanceCase as Case,
    RetainedProjectAcceptancePolicy as Policy,
)
from literate_ai.projects import LoadedProject, ProjectConfigurationStore

CHECKS = ("report-matches-events", "expected-ran", "no-extra-failures", "build-succeeded")
OUT = "verification/retained-project-acceptance.json"


def main():
    root = Path.cwd().resolve()
    snapshot = ProjectConfigurationStore(root).read()
    project = LoadedProject(snapshot.root, snapshot.definition)
    cases = tuple(
        Case("bazel:" + c, "accept-bazel", "bazel/bazel-verify",
             ("{output_root}", c), b"", 0,
             ("bazel-verify bazel:%s OK\n" % c).encode(), b"", 300)
        for c in CHECKS)
    policy = Policy(tuple(current_project_component_lock_identities(project)), cases)
    (root / OUT).write_text(json.dumps(policy.to_dict(), indent=2) + "\n")
    print(json.dumps({"policy": OUT, "component_locks": len(policy.component_locks), "cases": len(cases)}))


if __name__ == "__main__":
    sys.exit(main())
