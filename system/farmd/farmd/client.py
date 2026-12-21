# SPDX-License-Identifier: BSD-2-Clause
"""Client library and CLI (farmc). Standard library only. Tokens come from a 0600 file or the environment, never argv."""
import argparse, base64, http.client, json, os, socket, ssl, stat, sys, urllib.parse



def _jload(path):
    with open(path) as f:
        return json.load(f)


class FarmError(Exception):
    def __init__(self, status, body):
        super().__init__("HTTP %s: %s" % (status, body.get("message") or body.get("error") if isinstance(body, dict) else body))
        self.status, self.body = status, body


class BackPressure(FarmError):
    def __init__(self, status, body, retry_after):
        super().__init__(status, body)
        self.retry_after = retry_after
        self.utilization = body.get("utilization") if isinstance(body, dict) else None
        self.code = body.get("error") if isinstance(body, dict) else None


class _UnixConn(http.client.HTTPConnection):
    def __init__(self, path, timeout):
        super().__init__("localhost", timeout=timeout)
        self._path = path

    def connect(self):
        self.sock = socket.socket(socket.AF_UNIX)
        self.sock.settimeout(self.timeout)
        self.sock.connect(self._path)


def read_token_file(path):
    st = os.stat(path)
    if not stat.S_ISREG(st.st_mode) or st.st_mode & 0o077:
        raise PermissionError("%s must be a regular file with mode 0600" % path)
    with open(path) as f:
        return f.read().strip()


class Client:
    def __init__(self, url=None, token=None, token_file=None, ca_file=None, cert_file=None, key_file=None,
                 unix_socket=None, timeout=30, name=None):
        self.url, self.unix_socket, self.timeout, self.name = url, unix_socket, timeout, name or url or unix_socket
        self.token = token or (read_token_file(token_file) if token_file else os.environ.get("FARMD_TOKEN"))
        self.ctx = None
        if url and url.startswith("https"):
            self.ctx = ssl.create_default_context(cafile=ca_file)
            if cert_file:
                self.ctx.load_cert_chain(cert_file, key_file)

    def _conn(self):
        if self.unix_socket:
            return _UnixConn(self.unix_socket, self.timeout)
        u = urllib.parse.urlsplit(self.url)
        if u.scheme == "https":
            return http.client.HTTPSConnection(u.hostname, u.port or 443, timeout=self.timeout, context=self.ctx)
        return http.client.HTTPConnection(u.hostname, u.port or 80, timeout=self.timeout)

    def request(self, method, path, body=None, raw=False, auth=True):
        c = self._conn()
        h = {"Accept": "application/json"}
        if auth and self.token:
            h["Authorization"] = "Bearer " + self.token
        data = None
        if body is not None:
            data, h["Content-Type"] = json.dumps(body).encode(), "application/json"
        try:
            c.request(method, path, body=data, headers=h)
            r = c.getresponse()
            payload = r.read()
            hdr = dict(r.getheaders())
        finally:
            c.close()
        if r.status >= 400:
            try:
                obj = json.loads(payload)
            except ValueError:
                obj = {"error": "http", "message": payload[:200].decode("utf-8", "replace")}
            if r.status in (429, 503) and ("Retry-After" in hdr or "retry_after" in obj):
                raise BackPressure(r.status, obj, int(hdr.get("Retry-After", obj.get("retry_after", 30))))
            raise FarmError(r.status, obj)
        if raw:
            return payload, hdr
        return json.loads(payload)

    # ---- API ----
    def health(self):
        return self.request("GET", "/v1/health", auth=False)

    def capabilities(self):
        return self.request("GET", "/v1/capabilities")

    def status(self):
        return self.request("GET", "/v1/status")

    def submit(self, kind, args=(), priority=0, labels=None, resources=None, inputs=None, request_id=None):
        body = {"kind": kind, "args": list(args), "priority": priority, "labels": labels or {}, "resources": resources or {}}
        if inputs:
            body["inputs"] = {k: base64.b64encode(v if isinstance(v, bytes) else v.encode()).decode() for k, v in inputs.items()}
        if request_id:
            body["request_id"] = request_id
        return self.request("POST", "/v1/tasks", body)

    def list(self, state=None, label=None):
        q = urllib.parse.urlencode({k: v for k, v in (("state", state), ("label", label)) if v})
        return self.request("GET", "/v1/tasks" + ("?" + q if q else ""))["tasks"]

    def get(self, tid):
        return self.request("GET", "/v1/tasks/" + tid)

    def update(self, tid, **fields):
        return self.request("PATCH", "/v1/tasks/" + tid, fields)

    def cancel(self, tid):
        return self.request("POST", "/v1/tasks/%s/cancel" % tid, {})

    def delete(self, tid):
        return self.request("DELETE", "/v1/tasks/" + tid)

    def logs(self, tid, offset=0, limit=1 << 20):
        data, hdr = self.request("GET", "/v1/tasks/%s/logs?offset=%d&limit=%d" % (tid, offset, limit), raw=True)
        return data, int(hdr.get("X-Farmd-Log-Size", 0))

    def artifacts(self, tid):
        return self.request("GET", "/v1/tasks/%s/artifacts" % tid)["artifacts"]

    def fetch(self, tid, path):
        return self.request("GET", "/v1/tasks/%s/artifacts/%s" % (tid, urllib.parse.quote(path)), raw=True)[0]

    def wait(self, tid, timeout=600, poll=0.5):
        import time
        end = time.time() + timeout
        while time.time() < end:
            t = self.get(tid)
            if t["state"] in ("succeeded", "failed", "cancelled"):
                return t
            time.sleep(poll)
        raise TimeoutError(tid)


# ---- worker lists ----
def load_workers(path):
    """JSON: {"workers": [{"name", "url" | "unix_socket", "token_file", "ca_file", "cert_file", "key_file"}]}"""
    out = []
    for w in _jload(path)["workers"]:
        out.append(Client(url=w.get("url"), token_file=w.get("token_file"), ca_file=w.get("ca_file"), cert_file=w.get("cert_file"),
                          key_file=w.get("key_file"), unix_socket=w.get("unix_socket"), name=w.get("name"),
                          timeout=w.get("timeout", 10)))
    return out


def pick_worker(workers, arch=None, kind=None):
    """Probe each worker's status; return the best (Client, status): 'run' before 'backlog', skipping 'reject', unreachable,
    wrong arch or unsupported kind. Returns None when nobody accepts."""
    best = {"run": None, "backlog": None}
    for w in workers:
        try:
            st = w.status()
            if arch or kind:
                cap = w.capabilities()
                if (arch and cap["arch"] != arch) or (kind and kind not in [k["name"] for k in cap["kinds"]]):
                    continue
        except (OSError, FarmError, ValueError):
            continue
        a = st["accepting"]
        if a in best and best[a] is None:
            best[a] = (w, st)
    return best["run"] or best["backlog"]


def submit_any(workers, kind, **kw):
    """Walk the list in order; move on when a worker applies back-pressure or is unreachable. Returns (worker, task).
    Raises BackPressure (the last one seen) if every reachable worker refused, or OSError if none was reachable."""
    last = None
    for w in workers:
        try:
            return w, w.submit(kind, **kw)
        except BackPressure as e:
            last = e
        except OSError as e:
            last = last or e
        except FarmError as e:
            if e.status in (422, 403):        # this worker cannot run it; another may
                last = last or e
                continue
            raise
    if last:
        raise last
    raise OSError("no workers")


# ---- CLI ----
def _client(a):
    if a.workers and not (a.url or a.unix_socket):
        ws = load_workers(a.workers)
        if a.worker:
            ws = [w for w in ws if w.name == a.worker]
        if not ws:
            raise SystemExit("no such worker")
        return ws[0]
    return Client(a.url, token_file=a.token_file, ca_file=a.ca_file, unix_socket=a.unix_socket)


def main(argv=None):
    p = argparse.ArgumentParser(prog="farmc")
    p.add_argument("--url"); p.add_argument("--unix-socket"); p.add_argument("--token-file"); p.add_argument("--ca-file")
    p.add_argument("--workers", help="worker list JSON"); p.add_argument("--worker", help="name within --workers")
    sub = p.add_subparsers(dest="cmd", required=True)
    s = sub.add_parser("submit"); s.add_argument("kind"); s.add_argument("args", nargs="*")
    s.add_argument("--priority", type=int, default=0); s.add_argument("--label", action="append", default=[])
    s.add_argument("--request-id"); s.add_argument("--any", action="store_true", help="fail over across --workers")
    s.add_argument("--wait", action="store_true")
    l = sub.add_parser("list"); l.add_argument("--state"); l.add_argument("--label")
    for n in ("get", "cancel", "delete"):
        sub.add_parser(n).add_argument("id")
    u = sub.add_parser("update"); u.add_argument("id"); u.add_argument("--priority", type=int); u.add_argument("--label", action="append")
    lg = sub.add_parser("logs"); lg.add_argument("id")
    f = sub.add_parser("fetch"); f.add_argument("id"); f.add_argument("path", nargs="?"); f.add_argument("-o", "--output")
    sub.add_parser("capabilities"); sub.add_parser("status")
    pw = sub.add_parser("pick-worker"); pw.add_argument("--arch"); pw.add_argument("--kind")
    a = p.parse_args(argv)
    labels = lambda ls: dict(x.split("=", 1) for x in ls or [])
    try:
        if a.cmd == "pick-worker":
            r = pick_worker(load_workers(a.workers), a.arch, a.kind)
            if not r:
                print("no worker is accepting work", file=sys.stderr)
                return 3
            print(json.dumps({"worker": r[0].name, "accepting": r[1]["accepting"], "utilization": r[1]["utilization"]}))
            return 0
        if a.cmd == "submit" and a.any:
            w, t = submit_any(load_workers(a.workers), a.kind, args=a.args, priority=a.priority, labels=labels(a.label),
                              request_id=a.request_id)
            t["worker"] = w.name
            out = t
        else:
            c = _client(a)
            if a.cmd == "submit":
                out = c.submit(a.kind, a.args, a.priority, labels(a.label), request_id=a.request_id)
                if a.wait:
                    out = c.wait(out["id"])
            elif a.cmd == "list":
                out = c.list(a.state, a.label)
            elif a.cmd in ("get", "cancel", "delete"):
                out = getattr(c, a.cmd)(a.id)
            elif a.cmd == "update":
                f_ = {}
                if a.priority is not None: f_["priority"] = a.priority
                if a.label is not None: f_["labels"] = labels(a.label)
                out = c.update(a.id, **f_)
            elif a.cmd == "logs":
                data, _ = c.logs(a.id)
                sys.stdout.buffer.write(data)
                return 0
            elif a.cmd == "fetch":
                if a.path:
                    data = c.fetch(a.id, a.path)
                    if a.output:
                        with open(a.output, "wb") as f_:
                            f_.write(data)
                    else:
                        sys.stdout.buffer.write(data)
                    return 0
                out = c.artifacts(a.id)
            else:
                out = getattr(c, a.cmd)()
        print(json.dumps(out, indent=1, sort_keys=True))
        return 0
    except BackPressure as e:
        print("back-pressure %s (%s); retry after %ss; utilization %s" % (e.status, e.code, e.retry_after, e.utilization), file=sys.stderr)
        return 2
    except (FarmError, OSError) as e:
        print("farmc: %s" % e, file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
