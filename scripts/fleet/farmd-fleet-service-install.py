#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""Install (or remove) the farmd fleet web UI as a persistent systemd user service on THIS host.

    farmd-fleet-service-install.py install FARMCTL FARM-CONFIG [--listen HOST:PORT] [--port-base N] [-- FARMCTL-ARGS...]
    farmd-fleet-service-install.py uninstall
    farmd-fleet-service-install.py status

FARMCTL is the farmctl binary to run (copied to ~/.local/farmd-fleet/bin so the service does not depend on a build tree); FARM-CONFIG is the
farm.py-style config with the workers' ssh commands (read in place, never copied or printed). The service is `farmctl fleet monitor --supervise`:
every worker is listed, an ssh tunnel to each farmd is kept up, the page is READ-ONLY and listens on the LAN (default 0.0.0.0:8099; give the LAN
address, e.g. --listen 10.0.0.5:8099 and --mdns-address 10.0.0.5 in the extra args, to keep other interfaces out), and it is announced over mDNS
as _farmd-fleet._tcp. Extra FARMCTL-ARGS go to farmctl as they are (for example: --note arm64-lyf="farmd not deployed yet" --title "home farm").
Stop it: systemctl --user stop farmd-fleet   (disable: systemctl --user disable --now farmd-fleet; remove: this script uninstall)
Standard library only.
"""
import os
import shutil
import socket
import subprocess
import sys
import time

UNIT = "farmd-fleet.service"
DIR = os.path.join(os.path.expanduser("~"), ".local", "farmd-fleet")
UDIR = os.path.join(os.environ.get("XDG_CONFIG_HOME") or os.path.join(os.path.expanduser("~"), ".config"), "systemd", "user")


def die(msg):
    sys.exit("farmd-fleet-service-install: " + msg)


def quote(s):
    """A systemd ExecStart word: double-quoted, with backslash, quote and percent escaped."""
    return '"%s"' % s.replace("\\", "\\\\").replace('"', '\\"').replace("%", "%%")


def render_unit(exec_line, directory):
    return ("[Unit]\nDescription=farmd fleet web UI (read-only view of the build farm)\nDocumentation=file://%s\nAfter=network-online.target\n\n"
            "[Service]\nExecStart=%s\nRestart=always\nRestartSec=5\nKillMode=control-group\n\n[Install]\nWantedBy=default.target\n") % (directory, exec_line)


def exec_line_for(farmctl_path, config, listen, base, name, extra):
    line = "%s fleet monitor --farm-config %s --listen %s --supervise --tunnel-base %s --mdns --name %s" % (
        farmctl_path, quote(config), listen, base, quote(name))
    for a in extra:
        line += " " + quote(a)
    return line


def sysctl(*a, check=False):
    return subprocess.run(["systemctl", "--user"] + list(a), capture_output=True, text=True)


def uninstall():
    sysctl("disable", "--now", UNIT)
    try:
        os.remove(os.path.join(UDIR, UNIT))
    except OSError:
        pass
    sysctl("daemon-reload")
    shutil.rmtree(os.path.join(DIR, "bin"), ignore_errors=True)
    print("removed %s (the directory %s and lingering are left as they were)" % (UNIT, DIR))


def install(args):
    if len(args) < 2:
        die("install needs FARMCTL and FARM-CONFIG")
    farmctl, config, rest = args[0], args[1], args[2:]
    listen, base, extra = "0.0.0.0:8099", "28391", []
    while rest:
        if rest[0] == "--listen" and len(rest) > 1:
            listen, rest = rest[1], rest[2:]
        elif rest[0] == "--port-base" and len(rest) > 1:
            base, rest = rest[1], rest[2:]
        elif rest[0] == "--":
            extra = rest[1:]
            break
        else:
            die("unknown option " + rest[0])
    if not (os.path.isfile(farmctl) and os.access(farmctl, os.X_OK)):
        die("%s is not an executable" % farmctl)
    if not os.access(config, os.R_OK):
        die("cannot read " + config)
    config = os.path.abspath(config)
    if shutil.which("systemctl") is None:
        die("systemd is not available here")
    if sysctl("show-environment").returncode != 0:
        die("no systemd user manager for this login (XDG_RUNTIME_DIR unset?)")
    port = listen.rsplit(":", 1)[-1]
    host = listen.rsplit(":", 1)[0] if ":" in listen else ""
    os.makedirs(os.path.join(DIR, "bin"), exist_ok=True)
    os.makedirs(UDIR, exist_ok=True)
    dst = os.path.join(DIR, "bin", "farmctl")
    shutil.copyfile(farmctl, dst + ".new")
    os.chmod(dst + ".new", 0o755)
    os.replace(dst + ".new", dst)
    name = socket.gethostname().split(".")[0]
    with open(os.path.join(UDIR, UNIT), "w", encoding="utf-8") as f:
        f.write(render_unit(exec_line_for(dst, config, listen, base, name, extra), DIR))
    sysctl("daemon-reload")
    sysctl("enable", UNIT)
    sysctl("restart", UNIT)
    user = os.environ.get("USER") or os.getlogin()
    linger = subprocess.run(["loginctl", "show-user", user, "-p", "Linger"], capture_output=True, text=True) if shutil.which("loginctl") else None
    if linger is not None and "yes" not in linger.stdout:   # a user service stops at logout unless the user lingers
        if subprocess.run(["loginctl", "enable-linger", user], capture_output=True).returncode != 0:
            print("note: could not enable lingering; the service runs while you are logged in. As root: loginctl enable-linger " + user, file=sys.stderr)
    time.sleep(3)
    if sysctl("is-active", UNIT).returncode != 0:
        sys.stderr.write(sysctl("--no-pager", "status", UNIT).stdout)
        die("the service did not start")
    print("%s is active (read-only fleet page)." % UNIT)
    if host in ("0.0.0.0", ""):
        print("  on this host:  http://127.0.0.1:%s/" % port)
    print("  on the LAN:    http://%s:%s/   http://%s.local:%s/" % (name, port, name, port))
    if host in ("0.0.0.0", ""):
        try:
            ips = subprocess.run(["hostname", "-I"], capture_output=True, text=True).stdout.split()
        except Exception:
            ips = []
        for ip in ips:
            if ":" not in ip:
                print("                 http://%s:%s/" % (ip, port))
        print("  warning: listening on every interface (tailscale, docker and libvirt bridges too); prefer --listen LAN-ADDRESS:%s and "
              "--mdns-address LAN-ADDRESS" % port, file=sys.stderr)
    else:
        print("  listening only on %s (127.0.0.1 and other interfaces are refused)" % host)
    print("  stop:          systemctl --user stop %s      (remove: %s uninstall)" % (UNIT, sys.argv[0]))


def main(argv=None):
    a = list(sys.argv[1:] if argv is None else argv)
    if not a:
        die("usage: install FARMCTL FARM-CONFIG [--listen HOST:PORT] [--port-base N] [-- FARMCTL-ARGS...] | uninstall | status")
    cmd, rest = a[0], a[1:]
    if cmd == "uninstall":
        uninstall()
    elif cmd == "status":
        r = sysctl("--no-pager", "status", UNIT)
        sys.stdout.write(r.stdout + r.stderr)
    elif cmd == "install":
        install(rest)
    else:
        die("unknown command " + cmd)
    return 0


if __name__ == "__main__":
    sys.exit(main())
