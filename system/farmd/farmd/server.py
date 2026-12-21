# SPDX-License-Identifier: BSD-2-Clause
"""HTTP/1.1 + JSON front end (stdlib only). Every endpoint except GET /v1/health needs a bearer token."""
import json, os, re, socket, socketserver, ssl, stat, sys, threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, unquote, urlsplit

from . import API_VERSION, __version__, auth, config, log, openapi, update
from .service import ApiError

MAX_BODY = 4 << 20
TID = r"(?P<tid>[0-9]{10}-[0-9a-f]{8})"


class Handler(BaseHTTPRequestHandler):
    server_version = "farmd"
    sys_version = ""
    protocol_version = "HTTP/1.1"
    timeout = 30

    def log_message(self, fmt, *a):                       # no request lines with secrets; terse
        if self.server.verbose:
            log.event("http", method=self.command, path=self.path.split("?")[0])

    # ---- plumbing ----
    def _send(self, status, obj=None, raw=None, headers=None, ctype="application/json"):
        body = raw if raw is not None else json.dumps(obj, sort_keys=True).encode()
        self.send_response(status)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("X-Farmd-API-Version", str(API_VERSION))
        for k, v in (headers or {}).items():
            self.send_header(k, str(v))
        self.end_headers()
        if self.command != "HEAD":
            self.wfile.write(body)

    def _error(self, e):
        h = {}
        if e.status in (429, 503) and "retry_after" in e.extra:
            h["Retry-After"] = e.extra["retry_after"]
        self._send(e.status, e.body(), headers=h)

    def _body(self):
        n = int(self.headers.get("Content-Length") or 0)
        if n > MAX_BODY:
            raise ApiError(413, "too_large", "body too large")
        if not n:
            return {}
        try:
            return json.loads(self.rfile.read(n))
        except ValueError:
            raise ApiError(400, "bad_request", "body is not JSON")

    def _dispatch(self):
        u = urlsplit(self.path)
        path, q = u.path, {k: v[-1] for k, v in parse_qs(u.query).items()}
        farm = self.server.farm
        try:
            if self.command == "GET" and path == "/v1/health":
                return self._send(200, {"status": "ok", "farmd_version": __version__, "api_version": API_VERSION})
            if self.command == "GET" and path == "/v1/openapi.json":
                return self._send(200, openapi.spec())
            if self.command == "GET" and path == "/v1/ready":
                ok, body = farm.ready()
                return self._send(200 if ok else 503, body)
            client = self.server.tokens.authenticate(self.headers.get("Authorization"))
            if not client:
                return self._send(401, {"error": "unauthorized", "message": "authentication required"},
                                  headers={"WWW-Authenticate": "Bearer"})
            m = self.command, path
            need = "read" if self.command == "GET" else "submit"
            if path.startswith("/v1/update") or path in ("/v1/drain", "/v1/undrain"):
                need = "admin"
            if not auth.has_scope(client, need):
                raise ApiError(403, "forbidden", "token lacks the %s scope" % need)
            if m == ("GET", "/v1/capabilities"):
                return self._send(200, farm.capabilities(client))
            if m == ("GET", "/v1/status"):
                return self._send(200, farm.status())
            if m == ("GET", "/v1/metrics"):
                return self._send(200, raw=farm.metrics().encode(), ctype="text/plain; version=0.0.4; charset=utf-8")
            if m in (("POST", "/v1/drain"), ("POST", "/v1/undrain")):
                return self._send(200, farm.drain(path == "/v1/drain"))
            if m == ("POST", "/v1/tasks"):
                body = self._body()
                key = self.headers.get("Idempotency-Key")
                if key and isinstance(body, dict):
                    body.setdefault("idempotency_key", key)
                t = farm.submit(client, body)
                if t.get("idempotent_replay"):
                    return self._send(200, t, headers={"Idempotent-Replay": "true"})
                return self._send(201, t)
            if m == ("POST", "/v1/update/push"):
                if not farm.updater:
                    raise ApiError(409, "disabled", "updates need update.install_root")
                n = int(self.headers.get("Content-Length") or 0)
                if n > update.MAX_BUNDLE:
                    raise ApiError(413, "too_large", "bundle too large")
                return self._send(200, farm.updater.push(self.rfile.read(n), self.headers.get("X-Farmd-Version", ""),
                                                          self.headers.get("X-Farmd-Signature")))
            if m == ("GET", "/v1/tasks"):
                return self._send(200, {"tasks": farm.list(client, q.get("state"), q.get("label"), int(q.get("limit", 200)))})
            if m == ("GET", "/v1/update"):
                return self._send(200, farm.updater.state() if farm.updater else {"enabled": False, "mode": "off"})
            if m == ("POST", "/v1/update/check"):
                if not farm.updater:
                    raise ApiError(409, "disabled", "auto-update has no verification material configured")
                return self._send(200, farm.updater.check_now())
            r = re.fullmatch(r"/v1/tasks/" + TID, path)
            if r:
                tid = r.group("tid")
                if self.command == "GET":
                    return self._send(200, farm.get(client, tid))
                if self.command == "PATCH":
                    return self._send(200, farm.update(client, tid, self._body()))
                if self.command == "DELETE":
                    farm.delete(client, tid)
                    return self._send(200, {"deleted": tid})
            r = re.fullmatch(r"/v1/tasks/" + TID + r"/(?P<op>cancel|heartbeat|logs|artifacts)", path)
            if r:
                tid, op = r.group("tid"), r.group("op")
                if op == "cancel" and self.command == "POST":
                    return self._send(200, farm.cancel(client, tid))
                if op == "heartbeat" and self.command == "POST":
                    return self._send(200, farm.heartbeat(client, tid))
                if op == "logs" and self.command == "GET":
                    data, size = farm.logs(client, tid, int(q.get("offset", 0)), int(q.get("limit", 1 << 20)))
                    return self._send(200, raw=data, ctype="text/plain; charset=utf-8", headers={"X-Farmd-Log-Size": size})
                if op == "artifacts" and self.command == "GET":
                    return self._send(200, {"artifacts": farm.artifacts(client, tid)})
            r = re.fullmatch(r"/v1/tasks/" + TID + r"/artifacts/(?P<rel>.+)", path)
            if r and self.command == "GET":
                p = farm.artifact_path(client, r.group("tid"), unquote(r.group("rel")))
                with open(p, "rb") as f:
                    return self._send(200, raw=f.read(), ctype="application/octet-stream")
            raise ApiError(404, "not_found", "no such endpoint")
        except ApiError as e:
            self._error(e)
        except (ValueError, TypeError) as e:
            self._error(ApiError(400, "bad_request", "bad request"))
        except BrokenPipeError:
            pass
        except Exception as e:
            log.event("internal.error", error=repr(e))
            self._send(500, {"error": "internal", "message": "internal error"})

    do_GET = do_POST = do_PATCH = do_DELETE = _dispatch


class _TCP(ThreadingHTTPServer):
    daemon_threads = True
    allow_reuse_address = True
    request_queue_size = 64

    def handle_error(self, request, client_address):
        sys.stderr.write("farmd: connection error: %s\n" % (sys.exc_info()[1],))


class _Unix(socketserver.ThreadingMixIn, socketserver.UnixStreamServer):
    daemon_threads = True

    def get_request(self):
        c, _ = super().get_request()
        return c, ("unix", 0)

    def server_bind(self):
        old = os.umask(0o177)
        try:
            super().server_bind()
        finally:
            os.umask(old)
        self.server_name, self.server_port = "unix", 0


def make_servers(cfg, farm, tokens, verbose=False):
    """Create the configured listeners. Returns a list of servers (not yet serving)."""
    out = []
    if cfg["listen"]:
        host, port = config.split_listen(cfg["listen"])
        tls = cfg["tls"]
        if cfg["require_tls"] and not tls["cert"]:
            raise SystemExit("require_tls is set but tls.cert is not")
        srv = _TCP((host, port), Handler)
        if tls["cert"]:
            ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
            ctx.minimum_version = ssl.TLSVersion.TLSv1_2
            ctx.load_cert_chain(tls["cert"], tls["key"])
            if tls["client_ca"]:
                ctx.load_verify_locations(tls["client_ca"])
                ctx.verify_mode = ssl.CERT_REQUIRED
            srv.socket = ctx.wrap_socket(srv.socket, server_side=True, do_handshake_on_connect=False)
        out.append(srv)
    if cfg["unix_socket"]:
        p = cfg["unix_socket"]
        if os.path.exists(p):
            if not stat.S_ISSOCK(os.lstat(p).st_mode):
                raise SystemExit("unix_socket path exists and is not a socket")
            os.unlink(p)
        out.append(_Unix(p, Handler))
    for s in out:
        s.farm, s.tokens, s.verbose = farm, tokens, verbose
    return out
