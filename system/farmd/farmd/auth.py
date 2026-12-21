# SPDX-License-Identifier: BSD-2-Clause
"""Bearer-token authentication. Tokens are stored only as SHA-256; the token file must be mode 0600."""
import hashlib, hmac, json, os, secrets, threading

from . import config

SCOPES = ("read", "submit", "admin")


def digest(token):
    return hashlib.sha256(token.encode()).hexdigest()



def _jload(path):
    with open(path) as f:
        return json.load(f)


ANON = {"name": "anonymous", "scopes": ["admin"], "kinds": ["*"]}
SHARED = {"name": "admin", "scopes": ["admin"], "kinds": ["*"]}


class Tokens:
    """No token files configured means an open farm (trusted LAN): every caller is an admin.
    With tokens_file (per-client scopes and kinds) and/or shared_token_file (one admin token), every call must authenticate."""

    def __init__(self, path=None, shared_file=None):
        self.path, self.shared_file, self._mtime, self._recs, self._lock = path, shared_file, None, [], threading.Lock()
        self.failures = 0
        self.open = not path and not shared_file
        if path:
            self._load()
        if shared_file:
            config.check_secret_file(shared_file)

    def _load(self):
        config.check_secret_file(self.path)
        st = os.stat(self.path)
        with self._lock:
            if self._mtime == (st.st_mtime_ns, st.st_size):
                return
            data = _jload(self.path)
            recs = data.get("tokens", [])
            for r in recs:
                if not set(r.get("scopes", [])) <= set(SCOPES) or len(r.get("sha256", "")) != 64:
                    raise ValueError("bad token record %r" % r.get("name"))
            self._recs, self._mtime = recs, (st.st_mtime_ns, st.st_size)

    def authenticate(self, header):
        """Return the client record for an Authorization header, or None."""
        if self.open:
            return ANON
        if not header or not header.startswith("Bearer ") or len(header) > 300:
            self.failures += 1
            return None
        tok = header[7:].strip()
        if self.shared_file:
            try:
                config.check_secret_file(self.shared_file)
                with open(self.shared_file) as f:
                    if hmac.compare_digest(f.read().strip(), tok):
                        return SHARED
            except (OSError, PermissionError):
                return None
        if not self.path:
            self.failures += 1
            return None
        try:
            self._load()
        except (OSError, ValueError, PermissionError):
            return None                       # fail closed if the file becomes unsafe
        d = digest(tok)
        found = None
        for r in self._recs:                 # no early exit: constant work per request
            if hmac.compare_digest(r["sha256"], d):
                found = r
        if not found:
            self.failures += 1
        return found


def has_scope(client, scope):
    s = set(client["scopes"])
    return "admin" in s or scope in s or (scope == "read" and "submit" in s)


def kind_allowed(client, kind):
    ks = client.get("kinds", ["*"])
    return "*" in ks or kind in ks


def create_token(path, name, scopes, kinds=("*",)):
    """Append a record and return the new token (shown once). Creates the file 0600."""
    for s in scopes:
        if s not in SCOPES:
            raise ValueError("bad scope %r" % s)
    token = secrets.token_urlsafe(32)
    data = {"tokens": []}
    if os.path.exists(path):
        config.check_secret_file(path)
        data = _jload(path)
    else:
        os.close(os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600))
    if any(r["name"] == name for r in data["tokens"]):
        raise ValueError("token name exists")
    data["tokens"].append({"name": name, "sha256": digest(token), "scopes": list(scopes), "kinds": list(kinds)})
    tmp = path + ".new"
    fd = os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
    with os.fdopen(fd, "w") as f:
        json.dump(data, f, indent=1)
    os.rename(tmp, path)
    return token


def create_shared_token(path):
    """Write a new shared admin token to path (mode 0600) and return it."""
    token = secrets.token_urlsafe(32)
    fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
    with os.fdopen(fd, "w") as f:
        f.write(token + "\n")
    return token
