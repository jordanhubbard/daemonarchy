#!/usr/bin/env bash
# A theme hook must not ask for privilege or touch Linux boot configuration.
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir "$work/bin"
for tool in sudo pkexec omarchy-theme-set-splash-colors; do
  cat >"$work/bin/$tool" <<'TOOL'
#!/bin/sh
printf '%s\n' "$0 $*" >>"$SPLASH_CALLS"
exit 97
TOOL
  chmod +x "$work/bin/$tool"
done
export SPLASH_CALLS=$work/calls
: >"$SPLASH_CALLS"
PATH="$work/bin:$PATH" bash "$here/freebsd-bin/omarchy-theme-set-splash"
[[ ! -s $SPLASH_CALLS ]]
if PATH="$work/bin:$PATH" bash "$here/freebsd-bin/omarchy-theme-set-splash" 1a1b26; then
  echo 'Unexpected arguments accepted by the internal theme hook' >&2; exit 1
fi
[[ ! -s $SPLASH_CALLS ]]
echo 'PASS: FreeBSD theme splash hook invokes no privileged or Linux boot writer'
