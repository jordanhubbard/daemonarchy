#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# Make the farmd that farmd-deploy.sh installed start at boot, using the rc.d script and sudo -n (no password; stops with an
# error where sudo needs one). Replaces the hand-started daemon(8) with the rc service, keeping the same state directory.
#
#   farmd-rc-install.sh -- SSH-COMMAND...
set -eu
[ "$1" = "--" ] && shift
here=$(cd "$(dirname "$0")/../../system/farmd-cpp/etc" && pwd)
"$@" 'sudo -n true' || { echo "farmd-rc-install: passwordless sudo is not available there" >&2; exit 1; }
cat "$here/rc.d/farmd" | "$@" 'cat > /tmp/farmd.rc.$$ && sudo -n install -m 555 /tmp/farmd.rc.$$ /usr/local/etc/rc.d/farmd && rm -f /tmp/farmd.rc.$$'
"$@" 'set -e; d=$HOME/farmd; u=$(id -un)
sudo -n sysrc farmd_enable=YES farmd_user=$u farmd_dir=$d farmd_config=$d/etc/farmd.json >/dev/null
# stop the hand-started supervisor recorded in its pid file (only that one), then start the service
f=$d/farmd.pid; if [ -f $f ]; then p=$(cat $f); kill $p 2>/dev/null || true; for i in 1 2 3 4 5 6 7 8 9 10; do kill -0 $p 2>/dev/null || break; sleep 1; done; rm -f $f; fi
sudo -n service farmd start
sleep 2; sudo -n service farmd status; $d/bin/farmctl status'
