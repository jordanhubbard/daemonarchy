"""Distribution manifests as first-class objects: where they come from, how they are chosen and what is checked.

A *manifest* names the profiles an installer can offer and the DIST-001 set digest each installs. A release engineer defines
any manifest; the installer consumes it at install time. Today a manifest is the profile catalog of ``catalog.py``
(``daemonarchy-profiles/1``) plus a ``name``, an optional ``title`` and ``signatures``. PROVISIONAL: the manifest schema and the
manifest-to-set tool belong to the closure/manifest work; when its schema lands only ``parse_manifest`` changes, not the sources or
the selection flow below.

Sources of manifests, in the order the installer looks at them:

* the media: ``<medium>/usr/local/share/daemonarchy-installer/manifests/``: ``*.json`` (the manifests shipped on the medium) and an
  optional ``default`` file holding the name of the one that is used when the user does not choose (zero or one default);
* a path or an ``http(s)`` URL given by the operator (``manifest`` in the configuration file);
* a download at install time from the same DIST-001 sources as the sets (local peers, S3, GitHub): ``manifests/index.json`` lists them,
  ``manifests/<name>.json`` is one.

Verification. A manifest is signed over ``daemonarchy-manifest/1 <digest>`` where the digest is the SHA-256 of the canonical JSON
without ``signatures`` (PROVISIONAL, pending SIGN-001; the same Ed25519 keys as sets). The status is ``verified`` (a trusted key
signed it), ``unverified`` (no signature, or only signatures by keys the installer does not trust): it installs only after an explicit
operator confirmation, which the UI states in words. A signature by a trusted key that does *not* verify means the manifest was
changed: it is refused outright, never offered with a confirmation.
"""
import hashlib
import json
import os
import re
import urllib.request

from . import catalog, verify

MEDIA_DIR = "usr/local/share/daemonarchy-installer/manifests"
MESSAGE = "daemonarchy-manifest/1 %s"
INDEX_FORMAT = "daemonarchy-manifest-index/1"
LIMIT = 1 << 20
NAME = re.compile(r"^[a-z0-9][a-z0-9._-]*$")
VERIFIED, UNVERIFIED = "verified", "unverified"


class ManifestError(ValueError):
    pass


class Manifest:
    def __init__(self, name, title, profiles, digest, status, origin, location, description=""):
        self.name, self.title, self.profiles, self.digest = name, title, profiles, digest
        self.status, self.origin, self.location, self.description = status, origin, location, description

    def __repr__(self):
        return "Manifest(%s, %s, %s)" % (self.name, self.status, self.origin)

    @property
    def needs_confirmation(self):
        return self.status != VERIFIED

    def warning(self):
        return ("manifest %s (%s) is NOT signed by a trusted key: its sets would be installed on trust. "
                "Install only if you know where it came from." % (self.name, self.origin))


def digest_of(data):
    body = {k: v for k, v in data.items() if k != "signatures"}
    return hashlib.sha256(json.dumps(body, sort_keys=True, separators=(",", ":"), ensure_ascii=False).encode()).hexdigest()


def parse_manifest(raw, origin, location, trusted_keys=(), default_name=""):
    """Parse and verify manifest bytes. Raises ManifestError for a malformed or tampered manifest."""
    try:
        data = json.loads(raw)
    except (ValueError, UnicodeDecodeError) as e:
        raise ManifestError("manifest %s: not JSON (%s)" % (location, e))
    if not isinstance(data, dict):
        raise ManifestError("manifest %s: not a JSON object" % location)
    name = data.get("name", default_name)
    if not isinstance(name, str) or NAME.match(name) is None:
        raise ManifestError("manifest %s: needs a name such as 'desktop' (got %r)" % (location, name))
    try:
        profiles = catalog.parse_catalog(data)
    except catalog.CatalogError as e:
        raise ManifestError("manifest %s: %s" % (location, e))
    digest = digest_of(data)
    keys = verify.trusted_keys(trusted_keys)
    sigs = [s for s in data.get("signatures", []) if isinstance(s, str)]
    message = (MESSAGE % digest).encode()
    if verify.any_valid(keys, sigs, message):
        status = VERIFIED
    elif any(s.partition(":")[0] in keys for s in sigs):
        raise ManifestError("manifest %s: a trusted key's signature does not match its content: it was changed after signing" % location)
    else:
        status = UNVERIFIED
    return Manifest(name, str(data.get("title", name)), profiles, digest, status, origin, location, str(data.get("description", "")))


class Media:
    """The manifests shipped on the installer medium."""

    def __init__(self, root, trusted_keys=()):
        self.dir = os.path.join(root, MEDIA_DIR)
        self.manifests, self.problems, self.default = {}, [], None
        if not os.path.isdir(self.dir):
            return
        for fn in sorted(os.listdir(self.dir)):
            if not fn.endswith(".json"):
                continue
            path = os.path.join(self.dir, fn)
            try:
                with open(path, "rb") as f:
                    m = parse_manifest(f.read(LIMIT), "media", path, trusted_keys, fn[:-5])
                self.manifests[m.name] = m
            except (ManifestError, OSError) as e:
                self.problems.append(str(e))         # a bad file on the medium is reported, never silently used
        try:
            with open(os.path.join(self.dir, "default"), "r", encoding="utf-8") as f:
                name = f.read().strip()
        except OSError:
            return
        if name in self.manifests:
            self.default = self.manifests[name]
        elif name:
            self.problems.append("the default manifest %r is not on the medium or is unusable" % name)

    def names(self):
        return sorted(self.manifests)


def _dist_sources(sources, dist):
    out = []
    for s in sources:
        out += dist.discover_peers("daemonarchy") if s == "discover" else [s]
    if not out:
        raise ManifestError("no source to download a manifest from: none is configured and no peer was found")
    return dist.Sources(out)


def remote_index(sources, dist):
    """``[(name, title)]`` the sources offer. Raises ManifestError if none can be read."""
    def check(raw):
        d = json.loads(raw)
        if d.get("format") != INDEX_FORMAT:
            raise ValueError("not a manifest index")
        return [(m["name"], str(m.get("title", m["name"]))) for m in d["manifests"] if NAME.match(str(m.get("name", "")))]
    try:
        return _dist_sources(sources, dist).fetch("manifests/index.json", LIMIT, check)
    except ManifestError:
        raise
    except Exception as e:
        raise ManifestError("cannot list the manifests to download: %s" % e)


def fetch_remote(name, sources, dist, trusted_keys=()):
    if NAME.match(name) is None:
        raise ManifestError("bad manifest name %r" % name)
    try:
        return _dist_sources(sources, dist).fetch("manifests/%s.json" % name, LIMIT,
                                                    lambda raw: parse_manifest(raw, "download", "manifests/%s.json" % name, trusted_keys, name))
    except ManifestError:
        raise
    except Exception as e:
        raise ManifestError("cannot download manifest %s: %s" % (name, e))


def http_get(url, limit=LIMIT):
    with urllib.request.urlopen(url, timeout=30) as r:
        data = r.read(limit + 1)
    if len(data) > limit:
        raise ManifestError("%s: too large for a manifest" % url)
    return data


def from_spec(spec, media, sources, dist, trusted_keys=(), get=http_get):
    """Unattended: ``spec`` is a name (on the medium, else downloaded from the sources), a path, or an http(s) URL."""
    if spec.startswith(("http://", "https://")):
        try:
            raw = get(spec)
        except ManifestError:
            raise
        except Exception as e:
            raise ManifestError("cannot download %s: %s" % (spec, e))
        return parse_manifest(raw, "download", spec, trusted_keys, os.path.basename(spec).rsplit(".", 1)[0].lower())
    if "/" in spec or spec.endswith(".json"):
        try:
            with open(spec, "rb") as f:
                raw = f.read(LIMIT)
        except OSError as e:
            raise ManifestError("cannot read manifest %s: %s" % (spec, e))
        return parse_manifest(raw, "file", spec, trusted_keys, os.path.basename(spec).rsplit(".", 1)[0].lower())
    if spec in media.manifests:
        return media.manifests[spec]
    if sources:
        return fetch_remote(spec, sources, dist, trusted_keys)
    raise ManifestError("no manifest %r on the medium (have: %s) and no source to download it from" % (spec, ", ".join(media.names()) or "none"))


DOWNLOAD = "(download)"


def choose(p, media, sources, dist, trusted_keys=(), allow_download=True):
    """Interactive selection. With a default on the medium it is used unless the user asks for another; with none, the user
    picks from the medium's manifests or chooses to download one. Returns a Manifest (not yet confirmed if unverified)."""
    if media.default is not None:
        p.say("Using the default manifest %s: %s" % (media.default.name, media.default.title))
        if not p.yesno("Use another manifest instead", False):
            return media.default
    for prob in media.problems:
        p.say("Not offered: " + prob)
    while True:
        items = [(m.name, "%s%s" % (m.title, "" if m.status == VERIFIED else "  [NOT SIGNED]")) for m in
                 (media.manifests[n] for n in media.names())]
        if allow_download and sources:
            items.append((DOWNLOAD, "download a manifest from the distribution sources"))
        if not items:
            raise ManifestError("the medium has no manifest and no source to download one from")
        pick = p.choose("Which distribution manifest do you want to install", items)
        if pick != DOWNLOAD:
            return media.manifests[pick]
        try:
            remote = remote_index(sources, dist)
            if not remote:
                p.say("The sources list no manifest.")
                continue
            name = p.choose("Manifest to download", remote)
            return fetch_remote(name, sources, dist, trusted_keys)
        except ManifestError as e:
            p.say("Download failed: %s" % e)      # back to the list: the user may pick one from the medium


def confirm(m, p=None, confirmed=False):
    """An unverified manifest installs only after the operator says so. Unattended: ``confirmed`` comes from the configuration.
    Returns True if the manifest may be used; raises ManifestError otherwise."""
    if not m.needs_confirmation:
        return True
    if confirmed:
        return True
    if p is not None:
        p.say("WARNING: " + m.warning())
        if p.yesno("Install from this unsigned manifest anyway", False):
            return True
        raise ManifestError("the unsigned manifest %s was not confirmed" % m.name)
    raise ManifestError("manifest %s is not signed by a trusted key; set confirm_unverified_manifest to install it anyway" % m.name)
