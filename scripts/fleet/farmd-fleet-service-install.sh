#!/bin/sh
# Install (or remove) the farmd fleet web UI as a persistent systemd user service on THIS host.
#
#   farmd-fleet-service-install.sh install FARMCTL FARM-CONFIG [--listen HOST:PORT] [--port-base N] [-- FARMCTL-ARGS...]
#   farmd-fleet-service-install.sh uninstall
#   farmd-fleet-service-install.sh status
#
# FARMCTL is the farmctl binary to run (copied to ~/.local/farmd-fleet/bin so the service does not depend on a build tree);
# FARM-CONFIG is the farm.py-style config with the workers' ssh commands (read in place, never copied or printed). The service
# is `farmctl fleet monitor --supervise`: every worker is listed, an ssh tunnel to each farmd is kept up, the page is READ-ONLY
# and listens on the LAN (default 0.0.0.0:8099; give the LAN address, e.g. --listen 10.0.0.5:8099 --mdns-address 10.0.0.5 in the extra args, to keep other interfaces out), and it is announced over mDNS as _farmd-fleet._tcp. Extra FARMCTL-ARGS go to
# farmctl as they are (for example: --note arm64-lyf="farmd not deployed yet" --title "home farm").
# Stop it: systemctl --user stop farmd-fleet   (disable: systemctl --user disable --now farmd-fleet; remove: this script uninstall)
set -eu

UNIT=farmd-fleet.service
DIR="$HOME/.local/farmd-fleet"
UDIR="${XDG_CONFIG_HOME:-$HOME/.config}/systemd/user"

die() { echo "farmd-fleet-service-install: $*" >&2; exit 1; }
quote() { printf '"%s"' "$(printf '%s' "$1" | sed 's/\\/\\\\/g; s/"/\\"/g; s/%/%%/g')"; }

cmd=${1:-}
[ -n "$cmd" ] || die "usage: $0 install FARMCTL FARM-CONFIG [--listen HOST:PORT] [--port-base N] [-- FARMCTL-ARGS...] | uninstall | status"
shift

case "$cmd" in
  uninstall)
    systemctl --user disable --now "$UNIT" 2>/dev/null || true
    rm -f "$UDIR/$UNIT"
    systemctl --user daemon-reload 2>/dev/null || true
    rm -rf "$DIR/bin"
    echo "removed $UNIT (the directory $DIR and lingering are left as they were)"
    ;;
  status)
    systemctl --user --no-pager status "$UNIT" || true
    ;;
  install)
    [ $# -ge 2 ] || die "install needs FARMCTL and FARM-CONFIG"
    farmctl=$1; config=$2; shift 2
    listen=0.0.0.0:8099; base=28391
    while [ $# -gt 0 ]; do
      case "$1" in
        --listen) listen=${2:?}; shift 2 ;;
        --port-base) base=${2:?}; shift 2 ;;
        --) shift; break ;;
        *) die "unknown option $1" ;;
      esac
    done
    [ -x "$farmctl" ] || die "$farmctl is not an executable"
    [ -r "$config" ] || die "cannot read $config"
    case "$config" in /*) ;; *) config="$(pwd)/$config" ;; esac
    command -v systemctl >/dev/null || die "systemd is not available here"
    systemctl --user show-environment >/dev/null 2>&1 || die "no systemd user manager for this login (XDG_RUNTIME_DIR unset?)"
    port=${listen##*:}
    mkdir -p "$DIR/bin" "$UDIR"
    cp "$farmctl" "$DIR/bin/farmctl.new" && chmod 755 "$DIR/bin/farmctl.new" && mv "$DIR/bin/farmctl.new" "$DIR/bin/farmctl"
    name=$(hostname -s 2>/dev/null || hostname)
    exec_line="$DIR/bin/farmctl fleet monitor --farm-config $(quote "$config") --listen $listen --supervise --tunnel-base $base --mdns --name $(quote "$name")"
    for a in "$@"; do exec_line="$exec_line $(quote "$a")"; done
    cat > "$UDIR/$UNIT" <<UNITEOF
[Unit]
Description=farmd fleet web UI (read-only view of the build farm)
Documentation=file://$DIR
After=network-online.target

[Service]
ExecStart=$exec_line
Restart=always
RestartSec=5
KillMode=control-group

[Install]
WantedBy=default.target
UNITEOF
    systemctl --user daemon-reload
    systemctl --user enable "$UNIT" >/dev/null 2>&1 || true
    systemctl --user restart "$UNIT"
    # a user service stops at logout unless the user lingers
    if command -v loginctl >/dev/null && ! loginctl show-user "$(id -un)" -p Linger 2>/dev/null | grep -q yes; then
      loginctl enable-linger "$(id -un)" 2>/dev/null || echo "note: could not enable lingering; the service runs while you are logged in. As root: loginctl enable-linger $(id -un)" >&2
    fi
    sleep 3
    systemctl --user is-active "$UNIT" >/dev/null || { systemctl --user --no-pager status "$UNIT" >&2 || true; die "the service did not start"; }
    echo "$UNIT is active (read-only fleet page)."
    case "${listen%:*}" in 0.0.0.0|"") echo "  on this host:  http://127.0.0.1:$port/" ;; esac
    echo "  on the LAN:    http://$name:$port/   http://$name.local:$port/"
    host=${listen%:*}
    case "$host" in
      0.0.0.0|"") for ip in $(hostname -I 2>/dev/null || true); do case "$ip" in *:*) ;; *) echo "                 http://$ip:$port/" ;; esac; done
                  echo "  warning: listening on every interface (tailscale, docker and libvirt bridges too); prefer --listen LAN-ADDRESS:$port and --mdns-address LAN-ADDRESS" >&2 ;;
      *) echo "  listening only on $host (127.0.0.1 and other interfaces are refused)" ;;
    esac
    echo "  stop:          systemctl --user stop $UNIT      (remove: $0 uninstall)"
    ;;
  *) die "unknown command $cmd" ;;
esac
