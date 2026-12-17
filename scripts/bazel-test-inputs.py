#!/usr/bin/env python3
"""Regenerate tests/inputs.bzl: the tracked files each //tests target reads.

Runs every test listed in tests/BUILD.bazel natively under strace and records the tracked files it opens or
stats. Run it from the repository root on a Linux host with strace after a test starts reading a new file,
then check with `bazel test //tests:all`. A directory that is only listed is not an input; a test that needs
a file it does not open (for example to count a directory) fails under Bazel and takes `extra_data`.
"""
import os
import re
import subprocess
import sys
import tempfile

INTERPRETERS = {"py": "python3", "sh": "bash", "lua": "lua5.4"}
OPEN = re.compile(r'\w+\((?:AT_FDCWD, )?"([^"]*)"')


def targets(root):
    """(target name, explicit source or None) for each repo_test in tests/BUILD.bazel."""
    text = open(os.path.join(root, "tests", "BUILD.bazel"), encoding="utf-8").read()
    return re.findall(r'^repo_test\("([a-z0-9_]+)"(?:, src = "([^"]+)")?', text, re.M)


def source(name, explicit=None):
    ext = name.rsplit("_", 1)[1]
    return explicit or name[: -len(ext) - 1].replace("_", "-") + "." + ext, ext


def trace(root, tracked, name, explicit):
    src, ext = source(name, explicit)
    with tempfile.NamedTemporaryFile("r", suffix=".strace") as log:
        subprocess.run(
            ["strace", "-f", "-qq", "-e", "trace=file,read", "-s", "0", "-o", log.name,
             "timeout", "300", INTERPRETERS[ext], "tests/" + src],
            cwd=root, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False)
        seen = set()
        for line in log:
            if "ENOENT" in line or "ENOTDIR" in line:
                continue
            match = OPEN.search(line)
            if not match:
                continue
            path = os.path.realpath(os.path.join(root, match.group(1)))
            rel = path[len(root) + 1:] if path.startswith(root + "/") else ""
            if rel in tracked:
                seen.add(rel)
    skip = {"tests/BUILD.bazel", "tests/defs.bzl", "tests/inputs.bzl", "tests/run-test.sh", "tests/" + src,
            "BUILD.bazel", "WORKSPACE"}
    return sorted(seen - skip)


def label(path):
    return ":" + path[len("tests/"):] if path.startswith("tests/") else "//:" + path


def main():
    root = os.path.realpath(os.getcwd())
    tracked = set(subprocess.check_output(["git", "ls-files"], cwd=root, text=True).split("\n")) - {""}
    out = ['"""Files each test reads, traced with strace on sparky (scripts/bazel-test-inputs.py); regenerate when a test changes."""',
           "", "TEST_INPUTS = {"]
    for name, explicit in sorted(targets(root)):
        files = trace(root, tracked, name, explicit)
        print(f"{name}: {len(files)} files", file=sys.stderr)
        out.append(f'    "{name}": [')
        out.extend(f'        "{label(f)}",' for f in files)
        out.append("    ],")
    out.append("}")
    with open(os.path.join(root, "tests", "inputs.bzl"), "w", encoding="utf-8") as handle:
        handle.write("\n".join(out) + "\n")


if __name__ == "__main__":
    main()
