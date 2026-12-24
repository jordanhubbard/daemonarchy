#!/bin/sh
# Index this monorepo with codegraph so code can be searched by symbol (operator, 2026-12-23).
#
#   tools/codegraph/setup.sh            make sure codegraph is the pinned version, then build the index or sync it
#   tools/codegraph/setup.sh --install  also install the pinned version with npm when it is missing or different
#   tools/codegraph/setup.sh --status   print the index status and change nothing
#
# codegraph is a developer tool, not part of the product: it is not imported into the monorepo (a 286 MB Node tree, and pkgs/ has no Node
# runtime), only pinned here. The index (.codegraph/) is local to each host and git-ignored; it is not committed or shared.
# This script does not touch codegraph's telemetry setting (codegraph telemetry status|on|off).
set -eu
CODEGRAPH_VERSION=${CODEGRAPH_VERSION:-1.6.2}
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
mode=${1:-}

have=$(codegraph --version 2>/dev/null || true)
if [ "$have" != "$CODEGRAPH_VERSION" ]; then
    if [ "$mode" = "--install" ]; then
        command -v npm >/dev/null 2>&1 || { echo "setup.sh: npm is needed to install codegraph" >&2; exit 2; }
        npm install -g "@colbymchenry/codegraph@$CODEGRAPH_VERSION"
        have=$(codegraph --version 2>/dev/null || true)
    fi
    if [ "$have" != "$CODEGRAPH_VERSION" ]; then
        echo "setup.sh: codegraph ${have:-not found}, want $CODEGRAPH_VERSION; run: npm install -g @colbymchenry/codegraph@$CODEGRAPH_VERSION (or pass --install)" >&2
        exit 2
    fi
fi

cd "$ROOT"
case "$mode" in
--status) exec codegraph status "$ROOT" ;;
esac
if [ -f .codegraph/codegraph.db ]; then
    codegraph sync "$ROOT"
else
    codegraph init -y "$ROOT"
fi
codegraph status "$ROOT"
