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


class Tokens:
    def __init__(self, path):
        self.path, self._mtime, self._recs, self._lock = path, None, [], threading.Lock()
        self.failures = 0
        self._load()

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
        if not header or not header.startswith("Bearer ") or len(header) > 300:
            self.failures += 1
            return None
        try:
            self._load()
        except (OSError, ValueError, PermissionError):
            return None                       # fail closed if the file becomes unsafe
        d = digest(header[7:].strip())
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
