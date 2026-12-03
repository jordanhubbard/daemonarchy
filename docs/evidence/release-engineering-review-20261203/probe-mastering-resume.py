#!/usr/bin/env python3
"""Observe mastering stamp reuse with heavy external commands replaced by refusals."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[3]
script = root / 'scripts/master-release.sh'
shell = shutil.which('bash')
if shell is None:
    raise SystemExit('Bash is required for this local controller observation')
revisions = [subprocess.check_output(
    ['git', '-C', str(root), 'rev-parse', ref], text=True).strip()
    for ref in ['daemonarchy-1.5.1^{commit}', 'HEAD']]
cases = []
with tempfile.TemporaryDirectory(prefix='daemonarchy-master-resume-review-') as temporary:
    work = Path(temporary)
    state = work / 'state.tsv'
    state.write_text('packages\tok\t2026-10-30T00:00:00Z\n')
    stubs = work / 'bin'
    stubs.mkdir()
    for name in ['git', 'poudriere', 'sudo', 'pkg', 'ssh', 'env']:
        stub = stubs / name
        stub.write_text('#!/bin/sh\necho denied-external-command >&2\nexit 97\n')
        stub.chmod(0o755)
    for revision, architecture in zip(revisions, ['amd64', 'aarch64']):
        environment = dict(os.environ, PATH=str(stubs) + ':/usr/bin:/bin',
                           WORK=str(work / 'missing-work'), STATE=str(state),
                           MAIN_COMMIT=revision, RELEASE='1.6.0', ARCH=architecture,
                           MASTER_CONFIG='')
        result = subprocess.run([shell, str(script), 'packages'], env=environment,
                                capture_output=True, text=True, timeout=10)
        cases.append(dict(selected_commit=revision, architecture=architecture,
                          work_and_outputs_exist=(work / 'missing-work').exists(),
                          exit=result.returncode, stdout=result.stdout, stderr=result.stderr))
print(json.dumps(dict(
    schema='daemonarchy/mastering-resume-key-counterexample@1',
    script_blob_sha256=hashlib.sha256(script.read_bytes()).hexdigest(),
    scope='Local Bash controller with fetch/build/privilege/transport refusal stubs; no native build, signing or publication',
    cases=cases, original_source_unchanged=True), indent=2))
