#!/bin/sh
# Run one repository test from the runfiles root, where overlay/, scripts/, tests/ and the other
# trees it reads exist at their repository paths: run-test.sh INTERPRETER TEST [ARGS...].
# The root is named after the workspace (WORKSPACE) or "_main" (MODULE.bazel).
set -eu
runfiles="${RUNFILES_DIR:-$0.runfiles}"
for root in "$runfiles/${TEST_WORKSPACE:-_main}" "$runfiles/_main" "$runfiles/daemonarchy"; do
	if [ -d "$root/tests" ]; then
		cd "$root"
		exec "$@"
	fi
done
echo "run-test: no runfiles root under $runfiles" >&2
exit 1
