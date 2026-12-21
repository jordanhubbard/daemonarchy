"""Turn a configuration, the disks, the catalog and a verified set summary into a plan: an ordered list of steps.

``build_plan`` refuses (PlanError) before anything can be written: wrong architecture, too little memory or disk,
a set that is not the one the catalog names, a set whose signature was not verified, an unusable layout. A plan that
exists is safe to show and, when the person agrees, to run.

Phases and stages are those of ``progress-model.py`` (PHASES, STAGES), so the install screen shows them unchanged.
"""
from .bootentry import BootEntry, DEFAULT_FILE
from .catalog import CatalogError, select_profile
from .layout import ALTROOT as DEFAULT_ALTROOT, ESP_LABEL, SWAP_LABEL, ZFS_LABEL, LayoutError, part_dev, plan_layout
from . import source as srcmod
from .model import ARCHES, GIB, Plan, Step

LOADER_NAMES = {"amd64": "EFI/BOOT/BOOTX64.EFI", "aarch64": "EFI/BOOT/BOOTAA64.EFI"}
INTERIM_LOADER_SOURCE = "medium:/boot/loader.efi"   # the 1.6 loader on the install medium (INTERIM, until BOOT-001)


class PlanError(ValueError):
    pass


def _check(config, profile, set_info, arch, ram):
    if ram < profile.min_ram:
        raise PlanError("%d MiB of memory; the profile needs %d MiB" % (ram >> 20, profile.min_ram >> 20))
    if set_info.digest != profile.set_digest:
        raise PlanError("the set %s is not the one the catalog names for %s (%s)" % (
            set_info.digest[:12], profile.id, profile.set_digest[:12]))
    if set_info.arch != arch:
        raise PlanError("the set is for %s, this machine is %s" % (set_info.arch, arch))
    if profile.abi and set_info.abi and profile.abi != set_info.abi:
        raise PlanError("the set's ABI %s is not the profile's %s" % (set_info.abi, profile.abi))
    if profile.manifest and set_info.manifest != profile.manifest:
        raise PlanError("the set was not made from the manifest the catalog names for %s (%s): the set says %s" % (
            profile.id, profile.manifest[:12], set_info.manifest[:12] or "none"))
    notes = ["the set %s is PARTIAL (a development set that lacks packages of its manifest)" % set_info.name] if set_info.name.endswith("-partial") else []
    if set_info.signature == "verified":
        return notes
    if set_info.signature == "unsigned-dev" and config.allow_unsigned_dev:
        return notes + ["DEVELOPMENT INSTALL: the set is not signed; it is accepted only because allow_unsigned_dev is set"]
    raise PlanError("the set's signature was not verified (%s); install only a set signed by a trusted key%s" % (
        set_info.signature, "; allow_unsigned_dev permits an unsigned development set" if not config.allow_unsigned_dev else ""))


def _zfs_create(pool, ds):
    # -u: do not mount on creation; the mount steps below mount in order (the root first)
    argv = ["zfs", "create", "-u", "-o", "mountpoint=%s" % ds.mountpoint, "-o", "canmount=%s" % ds.canmount]
    for o in ds.options:
        argv += ["-o", o]
    return argv + ["%s/%s" % (pool, ds.name)]


def build_plan(config, disk, profiles, set_info, arch, ram_bytes, altroot=DEFAULT_ALTROOT, source_info=None):
    """Return the Plan. ``disk`` is the model.Disk named by ``config.disk``; ``altroot`` is where the target is mounted
    (tests use a scratch directory)."""
    ALTROOT, ESP_MOUNT = altroot, altroot + "/boot/efi"
    if arch not in ARCHES:
        raise PlanError("unsupported architecture %r; 1.7 supports %s" % (arch, " and ".join(ARCHES)))
    try:
        profile = select_profile(profiles, config.profile, arch)
        warnings = _check(config, profile, set_info, arch, ram_bytes)
        layout = plan_layout(config, disk, profile.min_disk)
    except (CatalogError, LayoutError) as e:
        raise PlanError(str(e))
    pool_room = disk.size - config.esp_mib * (1 << 20) - config.swap_mib * (1 << 20)
    if config.source == "set":
        if source_info is None:
            raise PlanError("source set requested but no source set was resolved (set source_set, or the profile's source_set)")
        if source_info.signature != "verified" and not (source_info.signature == "unsigned-dev" and config.allow_unsigned_dev):
            raise PlanError("the source set's signature was not verified (%s); install only a source set signed by a trusted key" % source_info.signature)
        if source_info.signature == "unsigned-dev":
            warnings.append("DEVELOPMENT INSTALL: the source set is not signed; it is accepted only because allow_unsigned_dev is set")
    elif config.source == "git":
        warnings.append("the monorepo is cloned from %s: git content is NOT signature-checked" % config.source_git)
    extra = source_info.nar_bytes if (config.source == "set" and source_info) else 0
    need = (set_info.nar_bytes + extra) * 2 + 4 * GIB
    if pool_room < need:
        raise PlanError("the set unpacks to %.1f GiB; with working space the pool needs %.1f GiB and %s leaves %.1f GiB"
                        % (set_info.nar_bytes / GIB, need / GIB, disk.name, pool_room / GIB))
    warnings = warnings + layout.warnings
    d, pool, be = disk.name, config.pool, config.boot_environment
    root_ds = "%s/ROOT/%s" % (pool, be)
    steps = []

    def add(*a, **k):
        steps.append(Step(*a, **k))

    add("preflight", "Check the machine, the disk and the set", "start", "partition", kind="action", name="preflight",
        params={"arch": arch, "disk": d, "profile": profile.id, "set": set_info.digest})
    add("capacity", "Check that the disk really has its stated size", "disk", "partition", kind="action",
        name="capacity-check", params={"disk": d, "size": disk.size}, destructive=True)
    add("gpart-destroy", "Erase the partition table of %s" % d, "disk", "partition", argv=["sh", "-c", 'if gpart show "$1" >/dev/null 2>&1; then gpart destroy -F "$1"; fi', "gpart-destroy", d],
        destructive=True)
    add("gpart-create", "Create a GPT on %s" % d, "disk", "partition", argv=["gpart", "create", "-s", "gpt", d],
        undo=[["gpart", "destroy", "-F", d]])
    for p in layout.partitions:
        argv = ["gpart", "add", "-i", str(p.index), "-t", p.type, "-a", "1m", "-l", p.label]
        if p.size:
            argv += ["-s", "%dm" % (p.size >> 20)]
        add("gpart-add-%d" % p.index, "Add partition %d (%s)" % (p.index, p.type), "disk", "partition", argv=argv + [d])
    add("esp-format", "Format the EFI system partition", "disk", "partition",
        argv=["newfs_msdos", "-F", "32", "-c", "1", "-L", "DAEMONARCHY", part_dev(d, 1)])
    zdev = part_dev(d, 3)
    add("pool", "Create the ZFS pool %s" % pool, "disk", "pool",
        argv=["zpool", "create", "-f", "-o", "altroot=" + ALTROOT, "-o", "autoexpand=on", "-o", "ashift=12",
              "-O", "compression=" + config.compression, "-O", "atime=off", "-O", "mountpoint=none", "-O", "canmount=off",
              pool, zdev],
        undo=[["zpool", "destroy", "-f", pool]])
    for ds in layout.datasets:
        add("zfs-" + ds.name.replace("/", "-").lower(), "Create %s/%s" % (pool, ds.name), "disk", "pool", argv=_zfs_create(pool, ds))
    add("bootfs", "Make %s the boot environment" % root_ds, "disk", "pool", argv=["zpool", "set", "bootfs=" + root_ds, pool])
    add("mount-root", "Mount the boot environment", "disk", "pool", argv=["zfs", "mount", root_ds],
        undo=[["zfs", "unmount", "-f", root_ds]])
    for ds in layout.datasets:       # one by one: never `zfs mount -a`, which would also mount other pools' datasets on a live system
        if ds.canmount == "on":
            full = "%s/%s" % (pool, ds.name)
            add("mount-" + ds.name.replace("/", "-").lower(), "Mount %s" % full, "disk", "pool", argv=["zfs", "mount", full],
                undo=[["zfs", "unmount", "-f", full]])
    add("esp-mountpoint", "Make the ESP mount point", "disk", "pool", argv=["mkdir", "-p", ESP_MOUNT])
    add("esp-mount", "Mount the EFI system partition", "disk", "pool",
        argv=["mount", "-t", "msdosfs", part_dev(d, 1), ESP_MOUNT], undo=[["umount", ESP_MOUNT]])
    add("fetch-set", "Fetch the manifests of %s %s and verify its signatures" % (set_info.name, set_info.version), "fetch", "fetch",
        kind="action",
        name="fetch-set", params={"set": set_info.digest, "sources": list(config.sources), "trusted_keys": list(config.trusted_keys),
                                  "allow_unsigned_dev": config.allow_unsigned_dev, "target": ALTROOT})
    add("unpack-set", "Download and unpack %d packages into /nix/store" % set_info.paths, "install", "packages", kind="action",
        name="unpack-set", params={"set": set_info.digest, "sources": list(config.sources), "target": ALTROOT,
                                   "paths": set_info.paths})
    add("layout-files", "Lay the packages out in the file system", "install", "packages", kind="action",
        name="layout-files", params={"set": set_info.digest, "target": ALTROOT})
    add("generation", "Create the system profile and generation 1", "install", "packages", kind="action",
        name="create-generation", params={"set": set_info.digest, "target": ALTROOT, "profile": profile.id, "generation": 1})
    if config.source != "none":
        srcmod.source_steps(config, pool, ALTROOT, source_info, add)
    entry = BootEntry(profile.id, 1, "%s (generation 1)" % profile.title, set_info.digest, "nix/gen-1/kernel", root_ds,
                      interim=True)
    add("boot-entry", "Write the boot entry for generation 1 (format provisional until BOOT-001 P0)", "loader", "loader",
        kind="action", name="write-boot-entry",
        params={"esp": ESP_MOUNT, "entry_path": entry.path, "entry": entry.render(), "default_file": DEFAULT_FILE,
                "default": entry.name, "target": ALTROOT, "kernel_required": True})
    add("interim-loader", "Install the 1.6 loader on the ESP (INTERIM until the BOOT-001 loader exists)", "loader", "loader",
        kind="action", name="install-interim-loader",
        params={"source": INTERIM_LOADER_SOURCE, "dest": ESP_MOUNT + "/" + LOADER_NAMES[arch], "bootfs": root_ds})
    add("configure", "Configure the system", "config", "config", kind="action", name="write-config",
        params={"target": ALTROOT, "hostname": config.hostname, "timezone": config.timezone, "locale": config.locale,
                "network": config.network.mode, "interface": config.network.interface,
                "swap": SWAP_LABEL if config.swap_mib else "", "esp": ESP_LABEL, "pool": pool,
                "record": {"format": "daemonarchy-distribution/1", "profile": profile.id, "set": set_info.digest,
                           "manifest": set_info.manifest, "name": set_info.name, "version": set_info.version}})
    add("crash-settings", "Record the crash-report choices (CRASH-001; nothing is filed)", "config", "config", kind="action",
        name="write-crash-settings",
        params={"target": ALTROOT, "install_failures": config.crash_reporting.install_failures,
                "platform_success": config.crash_reporting.platform_success})
    add("accounts", "Create the accounts", "user", "account", kind="action", name="create-accounts",
        params={"target": ALTROOT, "accounts": [a.name for a in config.accounts], "root_password": bool(config.root_password_hash)})
    add("verify", "Verify the installed system", "finish", "finish", kind="action", name="verify-install",
        params={"target": ALTROOT, "set": set_info.digest})
    add("esp-unmount", "Unmount the EFI system partition", "finish", "finish", argv=["umount", ESP_MOUNT])
    add("pool-export", "Export the pool", "finish", "finish", argv=["zpool", "export", pool])
    summary = {"disk": d, "arch": arch, "profile": profile.id, "set": set_info.digest, "set_signature": set_info.signature,
               "packages": set_info.paths, "unpacked_bytes": set_info.nar_bytes, "pool": pool, "boot_environment": be,
               "destructive": [s.id for s in steps if s.destructive], "steps": len(steps),
               "boot": "interim 1.6 loader; entry written for the BOOT-001 loader",
               "source": {"none": "none", "set": "monorepo from set %s" % (source_info.digest[:12] if source_info else ""),
                          "git": "monorepo cloned from %s" % config.source_git}[config.source]}
    return Plan(arch, profile, d, steps, warnings, summary)
