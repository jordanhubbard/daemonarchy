#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# Make this host a farm of one: install farmd as a service on a local unix socket, with the shim kinds, enabled at boot.
# Run by the image build with --root ALTROOT --no-start, or on a live host. Idempotent; keeps an existing config.
#
#   farmd-local-setup.sh --bindir DIR [--root DIR] [--prefix /usr] [--node NAME] [--max-running N]
#                        [--listen HOST:PORT] [--force] [--no-start]
#
# DIR holds farmd, farmctl and farmd-run. Joining a farm stays opt-in: --listen opens a TCP address that a controller's registry
# (or `farmctl fleet discover`) can use; without it nothing listens on the network.
set -eu
root=/ prefix=/usr bindir= node= maxrun= listen= force=0 start=1
while [ $# -gt 0 ]; do
  case "$1" in
    --root) root=$2; shift 2 ;;
    --prefix) prefix=$2; shift 2 ;;
    --bindir) bindir=$2; shift 2 ;;
    --node) node=$2; shift 2 ;;
    --max-running) maxrun=$2; shift 2 ;;
    --listen) listen=$2; shift 2 ;;
    --force) force=1; shift ;;
    --no-start) start=0; shift ;;
    *) echo "farmd-local-setup: unknown argument $1" >&2; exit 2 ;;
  esac
done
[ -n "$bindir" ] && [ -x "$bindir/farmd" ] && [ -x "$bindir/farmctl" ] && [ -x "$bindir/farmd-run" ] || { echo "farmd-local-setup: --bindir must hold farmd, farmctl and farmd-run" >&2; exit 2; }
here=$(cd "$(dirname "$0")" && pwd)
R=${root%/}
[ "$R" = "" ] || [ -d "$R" ] || { echo "farmd-local-setup: $root is not a directory" >&2; exit 2; }
[ -n "$node" ] || node=$(hostname -s 2>/dev/null || hostname)
if [ -z "$maxrun" ]; then
  maxrun=$( (sysctl -n hw.ncpu 2>/dev/null || nproc 2>/dev/null || echo 2) | head -1)
  [ "$maxrun" -gt 1 ] 2>/dev/null || maxrun=1
fi
fdir=$prefix/lib/farmd
install -d -m 0755 "$R$fdir/bin" "$R$prefix/bin" "$R$prefix/share/farmd/kinds.d" "$R/etc/farmd" "$R/etc/rc.conf.d" "$R/etc/rc.d"
for f in farmd farmd-run; do install -m 0755 "$bindir/$f" "$R$fdir/bin/$f"; done
[ -f "$bindir/VERSION" ] && install -m 0644 "$bindir/VERSION" "$R$fdir/bin/VERSION"
install -m 0755 "$bindir/farmctl" "$R$prefix/bin/farmctl"
ln -sf farmctl "$R$prefix/bin/farmc"
for k in "$here"/kinds.d/*.json; do install -m 0644 "$k" "$R$prefix/share/farmd/kinds.d/$(basename "$k")"; done
if [ ! -f "$R/etc/farmd/farmd.json" ] || [ "$force" = 1 ]; then
  line=
  [ -n "$listen" ] && line="\"listen\": \"$listen\","
  sed -e "s|@NODE@|$node|" -e "s|@MAXRUN@|$maxrun|" -e "s|@PREFIX@|$prefix|" -e "s|  @LISTEN@|  $line|" "$here/farmd.system.json" > "$R/etc/farmd/farmd.json.new"
  chmod 0644 "$R/etc/farmd/farmd.json.new"
  mv "$R/etc/farmd/farmd.json.new" "$R/etc/farmd/farmd.json"
fi
install -m 0555 "$here/rc.d/farmd" "$R/etc/rc.d/farmd"
cat > "$R/etc/rc.conf.d/farmd" <<RC
farmd_enable="YES"
farmd_user="root"
farmd_dir="$fdir"
farmd_config="/etc/farmd/farmd.json"
farmd_rundir="/var/run/farmd"
RC
if [ "$start" = 1 ] && [ "$R" = "" ]; then
  service farmd start 2>/dev/null || service farmd restart
  sleep 1
  "$prefix/bin/farmctl" status
fi
echo "farmd-local-setup: farm of one ready (node $node, socket /var/run/farmd/farmd.sock)"
