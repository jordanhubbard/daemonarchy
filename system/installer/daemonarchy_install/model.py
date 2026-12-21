"""Plain data for the installer. No behaviour beyond construction and simple derived values."""
from dataclasses import dataclass, field

ARCHES = ("amd64", "aarch64")
MIB = 1 << 20
GIB = 1 << 30


@dataclass(frozen=True)
class Partition:
    name: str            # device name, for example "nda0p1"
    size: int            # bytes
    kind: str = ""       # a gpart type such as "efi" or "freebsd-zfs"; empty if unknown
    mountpoint: str = ""  # where it is mounted now; empty if it is not


@dataclass(frozen=True)
class Disk:
    """One block device as the installer's environment reports it."""
    name: str                       # "nda0", "da1", "vtbd0"
    size: int                       # bytes
    model: str = ""
    removable: bool = False
    is_install_medium: bool = False  # the disk the installer itself booted from
    partitions: tuple = ()

    @property
    def in_use(self):
        return any(p.mountpoint for p in self.partitions)


@dataclass(frozen=True)
class SetInfo:
    """What the plan needs to know about a distribution set (DIST-001). Obtained with dist.stat_set and the
    signature check; the plan itself never reads a source."""
    digest: str                 # SHA-256 of the set manifest: the distribution's identity
    name: str
    version: str
    paths: int                  # store paths in the set
    nar_bytes: int              # total size of the unpacked store paths
    arch: str
    abi: str = ""
    signature: str = "unverified"   # "verified" (a trusted key signed it), "unsigned-dev" or "unverified"
    manifest: str = ""          # digest of the manifest the set was made from (the set manifest's "manifest" field), "" if none


@dataclass(frozen=True)
class Profile:
    """An installable choice: a name for a set, with the limits the installer checks before touching a disk."""
    id: str
    title: str
    arch: str
    set_digest: str
    abi: str = ""
    min_disk: int = 16 * GIB
    min_ram: int = 2048 * MIB
    desktop: bool = False
    description: str = ""
    manifest: str = ""          # digest of the distribution manifest this profile was made from ("" in a catalog that has none)
    default: bool = False       # the manifest's ``default``: preselected when it is the only default for the architecture
    source_set: str = ""        # optional: digest of the set that carries the monorepo source tree for this profile


@dataclass
class Step:
    """One action of a plan.

    kind "exec" runs ``argv`` (a list, never a shell string); kind "action" is performed by the installer library
    under ``name`` with ``params``. ``phase`` is one of the install progress phases (progress-model.py PHASES) and
    ``stage`` the timeline stage it belongs to."""
    id: str
    title: str
    phase: str
    stage: str
    kind: str = "exec"
    argv: list = field(default_factory=list)
    name: str = ""
    params: dict = field(default_factory=dict)
    destructive: bool = False   # changes or erases something that existed before the install
    undo: list = field(default_factory=list)   # argv lists that return the target to its previous state, in order


@dataclass
class Plan:
    arch: str
    profile: Profile
    disk: str
    steps: list
    warnings: list = field(default_factory=list)
    summary: dict = field(default_factory=dict)
