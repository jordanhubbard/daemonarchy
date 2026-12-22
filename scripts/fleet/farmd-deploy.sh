#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# Install or refresh farmd on one worker as the ssh user (no sudo), bound to 127.0.0.1:7391, and verify it.
#
#   farmd-deploy.sh NODE MAXRUN BINDIR -- SSH-COMMAND...
#
# BINDIR holds farmd, farmctl (built for the worker's ABI) and, optionally, VERSION (the release name farmd reports). SSH-COMMAND is the whole ssh invocation up to and
# excluding the remote command, e.g. "ssh -o BatchMode=yes HOST" or the jump-host form for a VM. Nothing about hosts or
# keys lives in the repository. farmd runs under daemon(8), which restarts it; its state stays in ~/farmd/state, so a
# running task survives a redeploy (shutdown_tasks=keep re-adopts it).
set -eu
node=$1 maxrun=$2 bindir=$3
shift 3
[ "$1" = "--" ] && shift
here=$(cd "$(dirname "$0")/../../system/farmd-cpp/etc" && pwd)

files="farmd farmctl"
# a VERSION file beside the binaries makes farmd report the release it is (otherwise the version built in)
[ -f "$bindir/VERSION" ] && files="$files VERSION"
tar cf - -C "$bindir" $files -C "$here" farmd-run | "$@" 'mkdir -p ~/farmd/bin ~/farmd/etc ~/farmd/state && tar xf - -C ~/farmd/bin && chmod 755 ~/farmd/bin/*'
sed -e "s|@NODE@|$node|g" -e "s|@MAXRUN@|$maxrun|g" "$here/farmd.worker.json" | "$@" 'sed "s|@HOME@|$HOME|g" > ~/farmd/etc/farmd.json.new && mv ~/farmd/etc/farmd.json.new ~/farmd/etc/farmd.json'
# Where the rc.d service is installed (farmd-rc-install.sh), refresh through it; otherwise use the hand-started daemon(8).
if "$@" 'test -x /usr/local/etc/rc.d/farmd && sudo -n true && [ "$(sysrc -n farmd_enable 2>/dev/null)" = YES ]'; then
  "$@" 'sudo -n service farmd restart >/dev/null; sleep 2; $HOME/farmd/bin/farmctl status'
  exit 0
fi
# Stop the farmd this script started before (its supervisor pid file), then start a fresh supervised one.
"$@" 'f=$HOME/farmd/farmd.pid; if [ -f $f ]; then p=$(cat $f); kill $p 2>/dev/null || true; for i in 1 2 3 4 5 6 7 8 9 10; do kill -0 $p 2>/dev/null || break; sleep 1; done; fi
cd $HOME/farmd && daemon -r -R 5 -P $f -o $HOME/farmd/farmd.log $HOME/farmd/bin/farmd-run $HOME/farmd $HOME/farmd/etc/farmd.json </dev/null >/dev/null 2>&1
sleep 2; $HOME/farmd/bin/farmctl status'
