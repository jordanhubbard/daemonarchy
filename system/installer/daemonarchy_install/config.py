"""The installation configuration: one JSON file, validated here, used by the unattended and the interactive front ends.

Secrets: the configuration never holds a plaintext password. An account has a password *hash* (crypt(3) form) or
none; ``redacted()`` is what dry-run output and logs show.
"""
import json
import re
from dataclasses import dataclass, field

FORMAT = "daemonarchy-install-config/1"
HOSTNAME = re.compile(r"^[A-Za-z0-9]([A-Za-z0-9-]{0,61}[A-Za-z0-9])?(\.[A-Za-z0-9]([A-Za-z0-9-]{0,61}[A-Za-z0-9])?)*$")
USER = re.compile(r"^[a-z_][a-z0-9_-]{0,31}$")
POOL = re.compile(r"^[A-Za-z][A-Za-z0-9_.:-]{0,63}$")
LABEL = re.compile(r"^[A-Za-z][A-Za-z0-9_.-]{0,62}$")
HASH = re.compile(r"^\$[0-9a-z]+\$[./A-Za-z0-9$,=+-]+$")
RESERVED_POOLS = {"mirror", "raidz", "raidz1", "raidz2", "raidz3", "spare", "log", "cache", "special", "dedup"}
TIMEZONE = re.compile(r"^[A-Za-z0-9_+-]+(/[A-Za-z0-9_+-]+){0,2}$")


class ConfigError(ValueError):
    """The configuration is not usable; the message names the field."""


@dataclass
class Account:
    name: str
    uid: int = 0                      # 0: let the system choose
    groups: tuple = ("wheel",)
    password_hash: str = ""           # crypt(3) hash, or empty for a locked password
    ssh_keys: tuple = ()              # public keys only
    shell: str = "/bin/sh"
    full_name: str = ""


@dataclass
class Network:
    mode: str = "dhcp"                # "dhcp" or "static"
    interface: str = ""               # empty: every ethernet interface uses DHCP
    address: str = ""
    gateway: str = ""
    dns: tuple = ()


@dataclass
class CrashReporting:
    """Opt-ins of CRASH-001. Off by default. Only the choices are stored; nothing is filed by the installer."""
    install_failures: bool = False
    platform_success: bool = False


@dataclass
class InstallConfig:
    disk: str                                   # device name, for example "nda0"
    profile: str                                # a profile id from the catalog ("" with a manifest: the catalog's profile for it)
    confirm_erase: str = ""                     # must equal ``disk`` for a whole-disk install
    hostname: str = "daemonarchy"
    timezone: str = "UTC"
    locale: str = "en_US.UTF-8"
    pool: str = "zroot"
    boot_environment: str = "default"
    esp_mib: int = 1024
    swap_mib: int = 4096                        # 0: no swap partition
    compression: str = "lz4"
    accounts: list = field(default_factory=list)
    root_password_hash: str = ""
    network: Network = field(default_factory=Network)
    sources: tuple = ()                         # DIST-001 sources, tried in order; "discover" asks local peers
    trusted_keys: tuple = ()                    # public verification keys: "name:base64"
    allow_unsigned_dev: bool = False            # development only; marks the install
    manifest: str = ""                          # a manifest digest, a name on the medium, or a path or http(s) URL of a manifest file
    confirm_unverified_manifest: bool = False   # the operator accepts a manifest that no trusted key signed
    source: str = "none"                        # the monorepo in /usr/src: "none", "set" (a signed DIST-001 set) or "git" (a clone)
    source_set: str = ""                        # digest of the set that carries the monorepo; "" with source "set": the profile's
    source_git: str = ""                        # the repository to clone with source "git" (https URL); not signature-checked
    crash_reporting: CrashReporting = field(default_factory=CrashReporting)

    def redacted(self):
        """The configuration as shown in dry-run output and logs: password hashes removed."""
        out = _plain(self)
        out["root_password_hash"] = "<set>" if self.root_password_hash else ""
        for a, plain in zip(out["accounts"], self.accounts):
            a["password_hash"] = "<set>" if plain.password_hash else ""
        return out


def _plain(obj):
    if hasattr(obj, "__dataclass_fields__"):
        return {k: _plain(getattr(obj, k)) for k in obj.__dataclass_fields__}
    if isinstance(obj, (list, tuple)):
        return [_plain(x) for x in obj]
    return obj


def _need(cond, field_name, why):
    if not cond:
        raise ConfigError("%s: %s" % (field_name, why))


def _str(d, key, default=""):
    v = d.get(key, default)
    _need(isinstance(v, str), key, "must be a string")
    return v


def _int(d, key, default):
    v = d.get(key, default)
    _need(isinstance(v, int) and not isinstance(v, bool) and v >= 0, key, "must be a non-negative integer")
    return v


def _bool(d, key, default=False):
    v = d.get(key, default)
    _need(isinstance(v, bool), key, "must be true or false")
    return v


def _strs(d, key):
    v = d.get(key, [])
    _need(isinstance(v, list) and all(isinstance(x, str) and x for x in v), key, "must be a list of non-empty strings")
    return tuple(v)


def parse_account(d):
    _need(isinstance(d, dict), "accounts", "each account must be an object")
    name = _str(d, "name")
    _need(USER.match(name) is not None, "accounts.name", "%r is not a valid account name" % name)
    _need(name != "root", "accounts.name", "root is configured by root_password_hash, not as an account")
    h = _str(d, "password_hash")
    _need(not h or HASH.match(h) is not None, "accounts.password_hash", "must be a crypt(3) hash, never a plain password")
    keys = _strs(d, "ssh_keys")
    for k in keys:
        _need(k.split(" ", 1)[0] in ("ssh-ed25519", "ssh-rsa", "ecdsa-sha2-nistp256", "ecdsa-sha2-nistp384",
                                      "ecdsa-sha2-nistp521", "sk-ssh-ed25519@openssh.com"),
              "accounts.ssh_keys", "not a public key line (a private key must never be placed here)")
    groups = _strs(d, "groups") or ("wheel",)
    for g in groups:
        _need(USER.match(g) is not None, "accounts.groups", "%r is not a valid group name" % g)
    shell = _str(d, "shell", "/bin/sh")
    _need(shell.startswith("/") and ".." not in shell.split("/"), "accounts.shell", "must be an absolute path")
    return Account(name, _int(d, "uid", 0), groups, h, keys, shell, _str(d, "full_name"))


def parse_network(d):
    _need(isinstance(d, dict), "network", "must be an object")
    mode = _str(d, "mode", "dhcp")
    _need(mode in ("dhcp", "static"), "network.mode", "must be dhcp or static")
    n = Network(mode, _str(d, "interface"), _str(d, "address"), _str(d, "gateway"), _strs(d, "dns"))
    if mode == "static":
        _need(n.interface and n.address and n.gateway, "network", "static needs interface, address and gateway")
    return n


def parse(data):
    """Validate a configuration object (the parsed JSON) and return an InstallConfig."""
    _need(isinstance(data, dict), "config", "must be a JSON object")
    _need(data.get("format", FORMAT) == FORMAT, "format", "unsupported; expected %s" % FORMAT)
    known = {"format", "disk", "profile", "confirm_erase", "hostname", "timezone", "locale", "pool", "boot_environment",
             "esp_mib", "swap_mib", "compression", "accounts", "root_password_hash", "network", "sources", "trusted_keys",
             "allow_unsigned_dev", "crash_reporting", "manifest", "confirm_unverified_manifest", "source", "source_set", "source_git"}
    extra = sorted(set(data) - known)
    _need(not extra, extra[0] if extra else "config", "unknown field")
    disk = _str(data, "disk")
    _need(re.fullmatch(r"[a-z]+[0-9]+", disk) is not None, "disk", "must be a device name such as nda0, not a path")
    profile = _str(data, "profile")
    _need(re.fullmatch(r"[a-z0-9][a-z0-9._-]*", profile) is not None or (profile == "" and data.get("manifest")), "profile",
          "must be a profile id (it may be left out only when a manifest is named)")
    hostname = _str(data, "hostname", "daemonarchy")
    _need(len(hostname) <= 253 and HOSTNAME.match(hostname) is not None, "hostname", "%r is not a valid host name" % hostname)
    tz = _str(data, "timezone", "UTC")
    _need(TIMEZONE.match(tz) is not None and ".." not in tz, "timezone", "%r is not a zone name" % tz)
    pool = _str(data, "pool", "zroot")
    _need(POOL.match(pool) is not None and pool not in RESERVED_POOLS, "pool", "%r is not a usable pool name" % pool)
    be = _str(data, "boot_environment", "default")
    _need(LABEL.match(be) is not None, "boot_environment", "%r is not a usable name" % be)
    esp, swap = _int(data, "esp_mib", 1024), _int(data, "swap_mib", 4096)
    _need(esp >= 260, "esp_mib", "the ESP must hold the loader, kernel and modules: at least 260 MiB")
    comp = _str(data, "compression", "lz4")
    _need(comp in ("off", "lz4", "zstd", "zstd-3"), "compression", "must be off, lz4, zstd or zstd-3")
    rh = _str(data, "root_password_hash")
    _need(not rh or HASH.match(rh) is not None, "root_password_hash", "must be a crypt(3) hash, never a plain password")
    accounts = [parse_account(a) for a in data.get("accounts", [])]
    names = [a.name for a in accounts]
    _need(len(set(names)) == len(names), "accounts", "duplicate account name")
    cr = data.get("crash_reporting", {})
    _need(isinstance(cr, dict) and set(cr) <= {"install_failures", "platform_success"}, "crash_reporting", "unknown field")
    sources = _strs(data, "sources")
    for s in sources:
        _need(s == "discover" or s.startswith(("http://", "https://", "/")), "sources", "%r is not a directory, URL or 'discover'" % s)
    manifest = _str(data, "manifest")
    _need(not manifest or manifest.startswith(("http://", "https://", "/", "./")) or re.fullmatch(r"[a-z0-9][a-z0-9._-]*", manifest) is not None,
          "manifest", "must be a manifest digest or name, a path or an http(s) URL")
    source = _str(data, "source", "none")
    _need(source in ("none", "set", "git"), "source", "must be none, set or git")
    source_set, source_git = _str(data, "source_set"), _str(data, "source_git")
    _need(not source_set or re.fullmatch(r"[0-9a-f]{64}", source_set) is not None, "source_set", "must be a SHA-256 hex digest")
    _need(source == "git" or not source_git, "source_git", "is only for source git")
    _need(source != "git" or source_git.startswith("https://"), "source_git", "source git needs an https URL")
    _need(source == "set" or not source_set, "source_set", "is only for source set")
    keys = _strs(data, "trusted_keys")
    for k in keys:
        _need(re.fullmatch(r"[A-Za-z0-9_.@:-]+:[A-Za-z0-9+/=]+", k) is not None, "trusted_keys", "not a name:base64 public key")
    return InstallConfig(
        disk=disk, profile=profile, confirm_erase=_str(data, "confirm_erase"), hostname=hostname, timezone=tz,
        locale=_str(data, "locale", "en_US.UTF-8"), pool=pool, boot_environment=be, esp_mib=esp, swap_mib=swap,
        compression=comp, accounts=accounts, root_password_hash=rh, network=parse_network(data.get("network", {})),
        sources=sources, trusted_keys=keys, allow_unsigned_dev=_bool(data, "allow_unsigned_dev"),
        manifest=manifest, confirm_unverified_manifest=_bool(data, "confirm_unverified_manifest"),
        source=source, source_set=source_set, source_git=source_git,
        crash_reporting=CrashReporting(_bool(cr, "install_failures"), _bool(cr, "platform_success")))


def load(path):
    with open(path, "r", encoding="utf-8") as f:
        try:
            data = json.load(f)
        except json.JSONDecodeError as e:
            raise ConfigError("config: not valid JSON: %s" % e)
    return parse(data)
