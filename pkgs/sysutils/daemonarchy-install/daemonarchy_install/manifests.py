"""Distribution manifests in the installer (INSTALL-001, DIST-002): where they come from, how one is chosen, what is trusted.

The schema, the composition rules and the manifest-to-set tool are DIST-002 (``build/closure``,
``docs/roadmap/distribution-manifests.md``); this module is the consumer. Two kinds of file are involved:

* the **choice list** (a *catalog*, ``daemonarchy-profiles/1``, written by ``mkdist.py catalog``): one profile per manifest and
  architecture: its set digest, its manifest digest, ``default``, size hints. ``catalog.py`` parses it;
* the **manifest** (``daemonarchy-manifest/1``): the human description (title, description, size hints, components). It is stored as
  ``manifests/<digest>.json`` next to the set's chunks (so peers, S3 and GitHub serve it like any DIST-001 object) and may also be
  shipped on the medium.

Sources. The medium: ``<medium>/usr/local/share/daemonarchy-installer/manifests/`` holds ``catalog.json`` and manifest files
(``*.json``). Download at install time: ``catalog.json`` (or ``profiles.json``) and ``manifests/<digest>.json`` at the DIST-001
sources. The operator can also give a catalog or manifest as a path or an ``http(s)`` URL.

Trust (the spec's model). **The root of trust is the signed set.** A manifest is shown, never believed: the catalog gives the manifest's
digest, the fetched bytes must hash to it, and the set must (1) carry a signature of a trusted key and (2) name that same digest in its
``manifest`` field (``plan._check``). A manifest that no verified set binds is *unverified* unless it carries its own signature
(``daemonarchy-dist-manifest/1 <digest>``, Ed25519, PROVISIONAL pending SIGN-001, optional); an unverified manifest needs the operator's
explicit confirmation, which the UI states in words. A trusted key's signature that does not match the content, or bytes that do not
hash to the digest asked for, mean the manifest was changed: refused, no confirmation offered.
"""
import hashlib
import json
import os
import re
import urllib.request

from . import catalog, verify

MEDIA_DIR = "usr/local/share/daemonarchy-installer/manifests"
FORMAT = "daemonarchy-manifest/1"
MESSAGE = "daemonarchy-dist-manifest/1 %s"
LIMIT = 1 << 20
NAME = re.compile(r"^[a-z0-9][a-z0-9._-]*$")
DIGEST = re.compile(r"^[0-9a-f]{64}$")
TOP_KEYS = {"format", "name", "version", "title", "description", "default", "arches", "includes", "installer", "roots", "optional",
            "components", "exclude", "build_dependencies", "signatures"}       # build/closure/manifest.schema.json
CATALOG_FILES = ("catalog.json", "profiles.json")
SIGNED, UNSIGNED, BOUND = "signed", "unsigned", "bound-by-set"


class ManifestError(ValueError):
    pass


def digest_of(data):
    """SHA-256 of the canonical JSON without ``signatures``: the same rule as ``dist.manifest_digest``."""
    body = {k: v for k, v in data.items() if k != "signatures"}
    return hashlib.sha256(json.dumps(body, sort_keys=True, separators=(",", ":"), ensure_ascii=False, allow_nan=False).encode()).hexdigest()


class Manifest:
    def __init__(self, data, digest, standalone, origin, location):
        self.data, self.digest, self.standalone, self.origin, self.location = data, digest, standalone, origin, location
        self.name, self.version = data["name"], data.get("version", "")
        self.title, self.description = data["title"], str(data.get("description", ""))
        self.arches, self.installer = list(data.get("arches", [])), dict(data.get("installer", {}))
        self.bound = False                 # set by ``bind`` once a verified set names this digest

    def __repr__(self):
        return "Manifest(%s %s, %s, %s)" % (self.name, self.digest[:12], self.trust, self.origin)

    @property
    def trust(self):
        return BOUND if self.bound else self.standalone

    @property
    def needs_confirmation(self):
        return not self.bound and self.standalone != SIGNED

    def warning(self):
        return ("manifest %s (%s) is not signed by a trusted key and no verified set names it: what it says about the distribution "
                "is taken on trust. Install only if you know where it came from." % (self.name, self.origin))

    def summary(self):
        ins = self.installer
        hints = ", ".join(x for x in ("%s GiB disk" % ins["min_disk_gib"] if "min_disk_gib" in ins else "",
                                      "%s MiB memory" % ins["min_ram_mib"] if "min_ram_mib" in ins else "") if x)
        return "%s %s: %s%s%s" % (self.title, self.version, self.description, " (" + hints + ")" if hints else "",
                                  "" if self.trust != UNSIGNED else "  [NOT SIGNED]")


def parse_manifest(raw, origin, location, trusted_keys=(), want_digest=""):
    """Parse manifest bytes. ``want_digest``: the digest the catalog (or the file name) promised; other bytes are a changed manifest."""
    try:
        data = json.loads(raw)
    except (ValueError, UnicodeDecodeError) as e:
        raise ManifestError("manifest %s: not JSON (%s)" % (location, e))
    if not isinstance(data, dict) or data.get("format") != FORMAT:
        raise ManifestError("manifest %s: expected format %s" % (location, FORMAT))
    extra = sorted(set(data) - TOP_KEYS)
    if extra:
        raise ManifestError("manifest %s: unknown key %s" % (location, extra[0]))
    if not isinstance(data.get("name"), str) or NAME.match(data["name"]) is None:
        raise ManifestError("manifest %s: needs a name such as 'desktop' (got %r)" % (location, data.get("name")))
    if not isinstance(data.get("title"), str) or not data["title"]:
        raise ManifestError("manifest %s: needs a title" % location)
    arches = data.get("arches", [])
    if not isinstance(arches, list) or not set(arches) <= set(catalog.ARCHES):
        raise ManifestError("manifest %s: arches must be among %s" % (location, ", ".join(catalog.ARCHES)))
    digest = digest_of(data)
    if want_digest and digest != want_digest:
        raise ManifestError("manifest %s: its digest is %s, not the %s that was asked for: it was changed" % (location, digest[:12], want_digest[:12]))
    keys = verify.trusted_keys(trusted_keys)
    sigs = [s for s in data.get("signatures", []) if isinstance(s, str)]
    if verify.any_valid(keys, sigs, (MESSAGE % digest).encode()):
        standalone = SIGNED
    elif any(s.partition(":")[0] in keys for s in sigs):
        raise ManifestError("manifest %s: a trusted key's signature does not match its content: it was changed after signing" % location)
    else:
        standalone = UNSIGNED
    return Manifest(data, digest, standalone, origin, location)


def bind(manifest, set_info):
    """A verified set that names this manifest's digest makes it trusted. A set that names another digest is refused."""
    if set_info.manifest and set_info.manifest != manifest.digest:
        raise ManifestError("the set was made from manifest %s, not the %s that was shown" % (set_info.manifest[:12], manifest.digest[:12]))
    manifest.bound = set_info.signature == "verified" and set_info.manifest == manifest.digest
    return manifest


class Media:
    """What the installer medium ships: the choice list (``catalog.json``) and manifest files, by digest and by name."""

    def __init__(self, root, trusted_keys=()):
        self.dir = os.path.join(root, MEDIA_DIR)
        self.profiles, self.by_digest, self.by_name, self.problems = [], {}, {}, []
        if not os.path.isdir(self.dir):
            return
        for fn in sorted(os.listdir(self.dir)):
            path = os.path.join(self.dir, fn)
            if fn == "catalog.json":
                try:
                    with open(path, "rb") as f:
                        self.profiles = catalog.parse_catalog(json.loads(f.read(LIMIT)))
                except (catalog.CatalogError, ValueError, OSError) as e:
                    self.problems.append("%s: %s" % (path, e))
            elif fn.endswith(".json"):
                try:
                    with open(path, "rb") as f:
                        m = parse_manifest(f.read(LIMIT), "media", path, trusted_keys)
                    self.by_digest[m.digest] = m
                    self.by_name[m.name] = m
                except (ManifestError, OSError) as e:
                    self.problems.append(str(e))          # a bad file on the medium is reported, never silently used


def _dist_sources(sources, dist):
    out = []
    for s in sources:
        out += dist.discover_peers("daemonarchy") if s == "discover" else [s]
    if not out:
        raise ManifestError("no source: none is configured and no peer was found")
    return dist.Sources(out)


def _read_file(path, limit=LIMIT):
    with open(path, "rb") as f:
        return f.read(limit)


def http_get(url, limit=LIMIT):
    with urllib.request.urlopen(url, timeout=30) as r:
        data = r.read(limit + 1)
    if len(data) > limit:
        raise ManifestError("%s: too large" % url)
    return data


def _catalog(raw, where):
    try:
        return catalog.parse_catalog(json.loads(raw))
    except (catalog.CatalogError, ValueError) as e:
        raise ManifestError("catalog %s: %s" % (where, e))


def fetch_catalog(sources, dist):
    """The choice list a source offers (``catalog.json``, else ``profiles.json``)."""
    src, errors = _dist_sources(sources, dist), []
    for name in CATALOG_FILES:
        try:
            return src.fetch(name, LIMIT, lambda raw, n=name: _catalog(raw, n))
        except Exception as e:
            errors.append("%s: %s" % (name, e))
    raise ManifestError("cannot download a catalog: %s" % "; ".join(errors))


def catalog_from_spec(spec, get=http_get):
    """A catalog given by path or URL."""
    try:
        raw = get(spec) if spec.startswith(("http://", "https://")) else _read_file(spec)
    except ManifestError:
        raise
    except Exception as e:
        raise ManifestError("cannot read catalog %s: %s" % (spec, e))
    return _catalog(raw, spec)


def fetch_manifest(digest, media, sources, dist, trusted_keys=()):
    """The manifest with this digest: from the medium, else from the sources (``manifests/<digest>.json``). The bytes must hash to it."""
    if not DIGEST.match(digest):
        raise ManifestError("bad manifest digest %r" % digest)
    if digest in media.by_digest:
        return media.by_digest[digest]
    if not sources:
        raise ManifestError("manifest %s is not on the medium and there is no source to download it from" % digest[:12])
    rel = "manifests/%s.json" % digest
    try:
        return _dist_sources(sources, dist).fetch(rel, LIMIT, lambda raw: parse_manifest(raw, "download", rel, trusted_keys, digest))
    except ManifestError:
        raise
    except Exception as e:
        raise ManifestError("cannot download manifest %s: %s" % (digest[:12], e))


def manifest_from_spec(spec, media, sources, dist, trusted_keys=(), get=http_get):
    """An operator's ``manifest``: a digest, a name on the medium, or a path or URL of a manifest file."""
    if DIGEST.match(spec):
        return fetch_manifest(spec, media, sources, dist, trusted_keys)
    if spec.startswith(("http://", "https://")) or "/" in spec or spec.endswith(".json"):
        try:
            raw = get(spec) if spec.startswith(("http://", "https://")) else _read_file(spec)
        except ManifestError:
            raise
        except Exception as e:
            raise ManifestError("cannot read manifest %s: %s" % (spec, e))
        return parse_manifest(raw, "download" if spec.startswith("http") else "file", spec, trusted_keys)
    if spec in media.by_name:
        return media.by_name[spec]
    raise ManifestError("no manifest named %r on the medium (have: %s)" % (spec, ", ".join(sorted(media.by_name)) or "none"))


def profile_for(profiles, arch, manifest=None, name="", digest=""):
    """The profile of this architecture made from a manifest (by object, name or digest)."""
    digest = digest or (manifest.digest if manifest else "")
    name = name or (manifest.name if manifest else "")
    hits = [p for p in profiles if p.arch == arch and ((digest and p.manifest == digest) or (not digest and name and p.id in (name, "%s-%s" % (name, arch))))]
    if len(hits) != 1:
        raise ManifestError("the catalog has %s profile for %s on %s (it lists: %s)" % (
            "no" if not hits else "several", name or digest[:12], arch, ", ".join(p.id for p in profiles if p.arch == arch) or "none"))
    return hits[0]


def default_profile(profiles, arch):
    """The rule of the spec: one profile: it; one marked default: it; else None (the user must choose)."""
    mine = [p for p in profiles if p.arch == arch]
    if len(mine) == 1:
        return mine[0]
    d = [p for p in mine if p.default]
    return d[0] if len(d) == 1 else None


DOWNLOAD, OTHER = "(download)", "(other)"


def choose_profile(p, media, arch, sources, dist, trusted_keys=(), allow_download=True, get=http_get):
    """Interactive. Returns ``(profile, profiles)``: the choice and the list it came from. One profile: used. A default: preselected, the
    user may change it. Several and no default: the user picks. None (or the user asks): download a catalog from the sources, or
    name one by path or URL; a failed download returns to the menu."""
    for prob in media.problems:
        p.say("Not offered: " + prob)
    profiles = media.profiles
    while True:
        mine = [x for x in profiles if x.arch == arch]
        if mine:
            pre = default_profile(profiles, arch)
            if pre is not None:
                p.say("Using %s%s" % (pre.title, " (the default)" if len(mine) > 1 else ""))
                if len(mine) == 1 or not p.yesno("Use another distribution instead", False):
                    return pre, profiles
            items = [(x.id, "%s: %s" % (x.title, x.description or x.id)) for x in mine]
        else:
            items = []
        if allow_download:
            items.append((DOWNLOAD, "download the list from the distribution sources") if sources else (OTHER, "give a catalog path or URL"))
        if not items:
            raise ManifestError("the medium offers no distribution for %s and there is no source to download one from" % arch)
        pick = p.choose("Which distribution do you want to install", items)
        if pick not in (DOWNLOAD, OTHER):
            return next(x for x in mine if x.id == pick), profiles
        try:
            profiles = fetch_catalog(sources, dist) if pick == DOWNLOAD else catalog_from_spec(p.ask("Catalog path or URL"), get)
            if not any(x.arch == arch for x in profiles):
                p.say("That list has no distribution for %s." % arch)
        except ManifestError as e:
            p.say("Download failed: %s" % e)
            profiles = media.profiles


def confirm(m, p=None, confirmed=False):
    """An unverified manifest installs only after the operator says so. Unattended: ``confirmed`` comes from the configuration."""
    if not m.needs_confirmation or confirmed:
        return True
    if p is not None:
        p.say("WARNING: " + m.warning())
        if p.yesno("Install from this unsigned manifest anyway", False):
            return True
        raise ManifestError("the unsigned manifest %s was not confirmed" % m.name)
    raise ManifestError("manifest %s is not signed by a trusted key and no verified set names it; set confirm_unverified_manifest to install it anyway" % m.name)
