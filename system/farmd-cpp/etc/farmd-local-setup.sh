#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# Make this host a farm of one: install farmd as a service on a local unix socket, with the shim kinds, enabled at boot.
# Run by the image build with --root ALTROOT --no-start, or on a live host. Idempotent; keeps an existing config.
#
#   farmd-local-setup.sh --bindir DIR [--root DIR] [--prefix /usr] [--node NAME] [--max-running N]
#                        [--listen HOST:PORT] [--init rc|systemd] [--group NAME] [--force] [--no-start]
#
# --init picks the service manager (default: systemd on Linux, rc.d elsewhere). --group is the group that may use the socket
# (default wheel; on Linux the first of wheel and sudo that exists; none means the socket is 0600, root only).
#
# DIR holds farmd, farmctl and farmd-run. Joining a farm stays opt-in: --listen opens a TCP address that a controller's registry
# (or `farmctl fleet discover`) can use; without it nothing listens on the network.
set -eu
root=/ prefix=/usr bindir= node= maxrun= listen= force=0 start=1 init= group=
while [ $# -gt 0 ]; do
  case "$1" in
    --root) root=$2; shift 2 ;;
    --prefix) prefix=$2; shift 2 ;;
    --bindir) bindir=$2; shift 2 ;;
    --node) node=$2; shift 2 ;;
    --max-running) maxrun=$2; shift 2 ;;
    --listen) listen=$2; shift 2 ;;
    --init) init=$2; shift 2 ;;
    --group) group=$2; shift 2 ;;
    --force) force=1; shift ;;
    --no-start) start=0; shift ;;
    *) echo "farmd-local-setup: unknown argument $1" >&2; exit 2 ;;
  esac
done
[ -n "$bindir" ] && [ -x "$bindir/farmd" ] && [ -x "$bindir/farmctl" ] && [ -x "$bindir/farmd-run" ] || { echo "farmd-local-setup: --bindir must hold farmd, farmctl and farmd-run" >&2; exit 2; }
[ -n "$init" ] || { [ "$(uname -s)" = Linux ] && init=systemd || init=rc; }
case "$init" in rc | systemd) ;; *) echo "farmd-local-setup: --init is rc or systemd" >&2; exit 2 ;; esac
here=$(cd "$(dirname "$0")" && pwd)
R=${root%/}
[ "$R" = "" ] || [ -d "$R" ] || { echo "farmd-local-setup: $root is not a directory" >&2; exit 2; }
[ -n "$node" ] || node=$(hostname -s 2>/dev/null || hostname)
if [ -z "$maxrun" ]; then
  maxrun=$( (sysctl -n hw.ncpu 2>/dev/null || nproc 2>/dev/null || echo 2) | head -1)
  [ "$maxrun" -gt 1 ] 2>/dev/null || maxrun=1
fi
fdir=$prefix/lib/farmd
if [ "$init" = systemd ]; then
  statedir=/var/lib/farmd
  if [ -z "$group" ]; then for g in wheel sudo; do getent group "$g" >/dev/null 2>&1 && { group=$g; break; }; done; fi
else
  statedir=/var/db/farmd
  [ -n "$group" ] || group=wheel
fi
if [ -n "$group" ]; then socket="\"unix_socket_mode\": \"0660\", \"unix_socket_group\": \"$group\","; else socket='"unix_socket_mode": "0600",'; fi
install -d -m 0755 "$R$fdir/bin" "$R$prefix/bin" "$R$prefix/share/farmd/kinds.d" "$R/etc/farmd"
for f in farmd farmd-run; do install -m 0755 "$bindir/$f" "$R$fdir/bin/$f"; done
[ -f "$bindir/VERSION" ] && install -m 0644 "$bindir/VERSION" "$R$fdir/bin/VERSION"
install -m 0755 "$bindir/farmctl" "$R$prefix/bin/farmctl"
ln -sf farmctl "$R$prefix/bin/farmc"
for k in "$here"/kinds.d/*.json; do install -m 0644 "$k" "$R$prefix/share/farmd/kinds.d/$(basename "$k")"; done
if [ ! -f "$R/etc/farmd/farmd.json" ] || [ "$force" = 1 ]; then
  line=
  [ -n "$listen" ] && line="\"listen\": \"$listen\","
  sed -e "s|@NODE@|$node|" -e "s|@MAXRUN@|$maxrun|" -e "s|@PREFIX@|$prefix|" -e "s|  @LISTEN@|  $line|" -e "s|@STATE_DIR@|$statedir|" -e "s|  @SOCKET@|  $socket|" "$here/farmd.system.json" > "$R/etc/farmd/farmd.json.new"
  chmod 0644 "$R/etc/farmd/farmd.json.new"
  mv "$R/etc/farmd/farmd.json.new" "$R/etc/farmd/farmd.json"
fi
if [ "$init" = systemd ]; then
  install -d -m 0755 "$R/etc/systemd/system/multi-user.target.wants"
  sed -e "s|@FARMD_DIR@|$fdir|g" "$here/farmd-system.service" > "$R/etc/systemd/system/farmd.service"
  chmod 0644 "$R/etc/systemd/system/farmd.service"
  ln -sf ../farmd.service "$R/etc/systemd/system/multi-user.target.wants/farmd.service"
  if [ "$start" = 1 ] && [ "$R" = "" ]; then
    systemctl daemon-reload
    systemctl enable farmd.service >/dev/null 2>&1 || true
    systemctl restart farmd.service
    sleep 1
    "$prefix/bin/farmctl" status
  fi
else
  install -d -m 0755 "$R/etc/rc.conf.d" "$R/etc/rc.d"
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
fi
echo "farmd-local-setup: farm of one ready (node $node, socket /var/run/farmd/farmd.sock)"
