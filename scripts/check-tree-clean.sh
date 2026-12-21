#!/bin/sh
# Fail if the working tree has untracked or modified files: a build must leave the source tree exactly as it found it
# (build products go to the Bazel output root and /usr/obj, never into the checkout).  Run after a build in CI.
set -eu
cd "$(git rev-parse --show-toplevel)"
dirty=$(git status --porcelain --untracked-files=all)
if [ -n "$dirty" ]; then
    echo "check-tree-clean: the build left files in the source tree:" >&2
    echo "$dirty" | head -50 >&2
    exit 1
fi
echo "check-tree-clean: source tree is clean"
