#!/bin/sh
# Run a Lua test from the runfiles root, where the overlay/ and tests/ paths it reads exist.
# The root is named after the workspace (WORKSPACE) or "_main" (MODULE.bazel).
set -eu
runfiles="${RUNFILES_DIR:-$0.runfiles}"
for root in "$runfiles/${TEST_WORKSPACE:-_main}" "$runfiles/_main" "$runfiles/daemonarchy"; do
	if [ -d "$root/tests" ]; then
		cd "$root"
		exec lua5.4 "$@"
	fi
done
echo "run-lua-test: no runfiles root under $runfiles" >&2
exit 1
