#!/bin/sh
# Fail when build/world_members.bzl and the tree differ: a native program, library, kernel or module that is neither a
# member of //:world nor named (with a reason) in build/world_exclusions.txt, or a member that no longer exists.
# Run from anywhere with Bazel on PATH (BAZEL='bazel --output_user_root=DIR' to pass startup options; --query-arg for the rest).
# The fix is `build/gen_world_members.py`, which rewrites the lists from `bazel query`.
set -eu
exec python3 "$(dirname "$0")/gen_world_members.py" --check "$@"
