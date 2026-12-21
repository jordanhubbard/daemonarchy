# SPDX-License-Identifier: BSD-2-Clause
"""farmd serve | selftest | token create. Run: python3 -I farmd/__main__.py ..."""
import argparse, os, signal, sys, tempfile, threading, time

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from farmd import __version__, auth, config, server, service, update  # noqa: E402


def self_test(state_dir):
    """Import everything and run a scheduler round trip with a stub utilization."""
    cfg = config.load({"state_dir": state_dir, "listen": "127.0.0.1:0", "kinds": {"echo": {"argv": ["/bin/echo"]}},
                       "start_settle": 0, "max_running": 1, "shutdown_tasks": "stop"})
    f = service.Farm(cfg, util_fn=lambda: {"cpu": 0.0, "mem": 0.0, "disk": 0.0, "max": 0.0})
    client = {"name": "selftest", "scopes": ["admin"], "kinds": ["*"]}
    t = f.submit(client, {"kind": "echo", "args": ["ok"]})
    if t["state"] not in ("queued", "running", "succeeded"):   # echo may already have finished
        raise RuntimeError("unexpected state %s" % t["state"])
    end = time.time() + 10
    while f.tasks[t["id"]]["state"] in ("queued", "running") and time.time() < end:
        time.sleep(0.02)                      # let the echo finish and the wrapper write its exit file
    if f.tasks[t["id"]]["state"] != "succeeded":
        raise RuntimeError("selftest task ended %s" % f.tasks[t["id"]]["state"])
    if "kinds" not in f.capabilities(client):
        raise RuntimeError("capabilities")
    f.shutdown()


def serve(a):
    cfg = config.load(a.config)
    if cfg["enforce_auth"] and not (cfg["tokens_file"] or cfg["shared_token_file"]):
        raise SystemExit("enforce_auth is set but neither tokens_file nor shared_token_file is")
    tokens = auth.Tokens(cfg["tokens_file"], cfg["shared_token_file"])
    td = tempfile.mkdtemp()
    try:
        self_test(td)
    finally:
        import shutil
        shutil.rmtree(td, ignore_errors=True)
    farm = service.Farm(cfg)
    ucfg = cfg["update"]
    ucfg["install_root"] = ucfg["install_root"] or os.environ.get("FARMD_INSTALL_ROOT")
    if ucfg["install_root"]:
        os.makedirs(ucfg["install_root"], exist_ok=True)
        farm.updater = update.Updater(ucfg, farm)
    farm.auth_open = tokens.open
    servers = server.make_servers(cfg, farm, tokens, verbose=a.verbose)
    for s in servers:
        threading.Thread(target=s.serve_forever, daemon=True).start()
    threading.Thread(target=farm.run_loop, daemon=True).start()
    stop = threading.Event()
    for sig in (signal.SIGTERM, signal.SIGINT):
        signal.signal(sig, lambda *_: stop.set())
    if ucfg.get("install_root") or os.environ.get("FARMD_INSTALL_ROOT"):
        update.mark_healthy(ucfg.get("install_root") or os.environ["FARMD_INSTALL_ROOT"])
    print("farmd %s serving" % __version__, flush=True)
    while not stop.wait(0.5):
        if farm.updater and farm.updater.restart.is_set():
            break
    code = update.RESTART_STATUS if farm.updater and farm.updater.restart.is_set() else 0
    for s in servers:
        s.shutdown()
    farm.shutdown()
    return code


def main(argv=None):
    p = argparse.ArgumentParser(prog="farmd")
    sub = p.add_subparsers(dest="cmd", required=True)
    s = sub.add_parser("serve"); s.add_argument("--config"); s.add_argument("-v", "--verbose", action="store_true")
    t = sub.add_parser("selftest"); t.add_argument("--state-dir", required=True)
    k = sub.add_parser("token"); k.add_argument("action", choices=["create", "shared"]); k.add_argument("name", nargs="?")
    k.add_argument("--tokens-file"); k.add_argument("--scopes", default="read,submit"); k.add_argument("--kinds", default="*")
    sub.add_parser("version")
    a = p.parse_args(argv)
    if a.cmd == "serve":
        return serve(a)
    if a.cmd == "selftest":
        self_test(a.state_dir)
        print("selftest ok", __version__)
        return 0
    if a.cmd == "token":
        if a.action == "shared":
            print(auth.create_shared_token(a.name))      # NAME is the file to write
            return 0
        print(auth.create_token(a.tokens_file, a.name, a.scopes.split(","), a.kinds.split(",")))
        return 0
    print(__version__)
    return 0


if __name__ == "__main__":
    sys.exit(main())
