"""Boot entries: one per Nix system generation, on the ESP (BOOT-001).

PROVISIONAL FORMAT. The BOOT-001 loader specification (phase P0) has not been written; this is the installer's
proposal for it, kept small and line-oriented so that a freestanding loader can parse it. The loader reads
``EFI/daemonarchy/entries/<profile>-<generation>.conf`` and ``EFI/daemonarchy/default`` (the entry file name to boot).
Until that loader exists the system boots with the 1.6 loader, which ignores these files; the installer writes them
anyway so that the first generation is already described when the new loader arrives.

Format ``daemonarchy-boot-entry/1``: lines of ``key value``; ``#`` starts a comment; keys may repeat only for
``module`` and ``env``; ``env`` values are ``NAME=VALUE``. No line may contain a newline or a NUL.
"""
import re
from dataclasses import dataclass, field

FORMAT = "daemonarchy-boot-entry/1"
ENTRY_DIR = "EFI/daemonarchy/entries"
DEFAULT_FILE = "EFI/daemonarchy/default"
NAME = re.compile(r"^[a-z0-9][a-z0-9._-]*$")
ENVNAME = re.compile(r"^[A-Za-z_][A-Za-z0-9_.]*$")
PATH = re.compile(r"^[A-Za-z0-9._/+-]+$")
SINGLE = ("format", "title", "profile", "generation", "set", "kernel", "root", "dtb", "interim")


class EntryError(ValueError):
    pass


@dataclass
class BootEntry:
    profile: str
    generation: int
    title: str
    set_digest: str
    kernel: str                      # path on the ESP, relative, for example "nix/gen-1/kernel"
    root: str                        # the root dataset: "zroot/ROOT/default"
    modules: list = field(default_factory=list)   # paths on the ESP, in load order
    env: dict = field(default_factory=dict)       # kernel environment; vfs.root.mountfrom is derived from root
    dtb: str = ""                    # arm64 with a device tree
    interim: bool = False            # True while the 1.6 loader boots this system and the entry is not read yet

    def __post_init__(self):
        if not NAME.match(self.profile):
            raise EntryError("bad profile name %r" % self.profile)
        if not isinstance(self.generation, int) or self.generation < 1:
            raise EntryError("generation must be a positive integer")
        for key in ("title", "set_digest", "kernel", "root", "dtb"):
            v = getattr(self, key)
            if "\n" in v or "\r" in v or "\0" in v:
                raise EntryError("%s contains a line break or NUL" % key)
        if not re.fullmatch(r"[0-9a-f]{64}", self.set_digest):
            raise EntryError("set must be a SHA-256 hex digest")
        for p in [self.kernel] + list(self.modules) + ([self.dtb] if self.dtb else []):
            if not PATH.match(p) or p.startswith("/") or ".." in p.split("/"):
                raise EntryError("path %r must be relative to the ESP, without .." % p)
        if not re.fullmatch(r"[A-Za-z][A-Za-z0-9_.:-]*(/[A-Za-z0-9_.:-]+)+", self.root):
            raise EntryError("root must be a ZFS dataset such as zroot/ROOT/default")
        for k, v in self.env.items():
            if not ENVNAME.match(k) or "\n" in str(v) or "\0" in str(v):
                raise EntryError("bad environment entry %r" % k)

    @property
    def name(self):
        return "%s-%d.conf" % (self.profile, self.generation)

    @property
    def path(self):
        return "%s/%s" % (ENTRY_DIR, self.name)

    def render(self):
        env = dict(self.env)
        env.setdefault("vfs.root.mountfrom", "zfs:%s" % self.root)
        lines = ["# %s" % FORMAT, "format %s" % FORMAT, "title %s" % self.title, "profile %s" % self.profile,
                 "generation %d" % self.generation, "set %s" % self.set_digest, "kernel %s" % self.kernel,
                 "root %s" % self.root]
        lines += ["module %s" % m for m in self.modules]
        if self.dtb:
            lines.append("dtb %s" % self.dtb)
        lines += ["env %s=%s" % (k, env[k]) for k in sorted(env)]
        if self.interim:
            lines.append("interim yes")
        return "\n".join(lines) + "\n"


def parse(text):
    """The inverse of ``render``; used by tests and by tools that list entries."""
    got, modules, env = {}, [], {}
    for raw in text.splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        key, _, value = line.partition(" ")
        if key == "module":
            modules.append(value)
        elif key == "env":
            name, eq, val = value.partition("=")
            if not eq:
                raise EntryError("env line without =: %r" % line)
            env[name] = val
        elif key in SINGLE:
            if key in got:
                raise EntryError("%s given twice" % key)
            got[key] = value
        else:
            raise EntryError("unknown key %r" % key)
    if got.get("format") != FORMAT:
        raise EntryError("not a %s file" % FORMAT)
    for k in ("title", "profile", "generation", "set", "kernel", "root"):
        if k not in got:
            raise EntryError("missing %s" % k)
    root = got["root"]
    if env.get("vfs.root.mountfrom") == "zfs:%s" % root:
        del env["vfs.root.mountfrom"]    # derived from root by render()
    return BootEntry(got["profile"], int(got["generation"]), got["title"], got["set"], got["kernel"], root,
                     modules, env, got.get("dtb", ""), got.get("interim") == "yes")
