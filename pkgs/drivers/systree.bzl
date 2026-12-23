"""@systree: every file below sys/ in one Bazel package, whatever BUILD.bazel files sys/ has.

sys/ has many export-only packages (sys/dev/usb/controller, sys/fs/cd9660, sys/contrib/openzfs ...), and more
appear as src components are converted, so a glob in any one package misses files. The kernel modules need
headers and sources from nearly everywhere below sys/ (and the .PATH search of a module Makefile reaches any of
them), so this repository rule makes a symlink forest of sys/ without its BUILD files:
  :all      every file;
  :SYSROOT  a marker file at the top, for the rule to find the directory.
"""

# sys/compat/linux and sys/compat/linuxkpi live in kernel/linuxabi and kernel/linuxdrv in the monorepo; the kernel
# sources see them where the kernel includes them from (compat/linux, compat/linuxkpi).
_OVERLAYS = [("pkgs/kernel/linuxabi", "compat/linux"), ("pkgs/kernel/linuxdrv", "compat/linuxkpi"), ("pkgs/drivers", "modules")]  # what is left in pkgs/drivers (shared kmod rules, tests); the modules come from driver-classes.tsv

def _module_overlays(rctx, ws):
    """Each regrouped kernel module as sys/modules/<name>: (package dir, destination) pairs from build/fetch/driver-classes.tsv.

    The modules live in pkgs/<category>/<name> (drivers-net/em, filesystems/zfs-kmod ...), but a module's make-style sources are
    named relative to its own sys/modules/<name> directory (../../dev/x.c), so the forest has to show them there."""
    f = ws.get_child("build", "fetch", "driver-classes.tsv")
    out = []
    if not f.exists:
        return out
    for line in rctx.read(f).split("\n"):
        if not line or line.startswith("#") or line.startswith("name\t"):
            continue
        p = line.split("\t")
        if len(p) >= 3:
            out.append(("pkgs/%s/%s" % (p[2], p[1]), "modules/" + p[0]))
    return out

def _overlay(rctx, ws):
    for src, dst in _OVERLAYS + _module_overlays(rctx, ws):
        keep = dst == "modules" or dst.startswith("modules/")   # the directory must exist: sources are named ../../dev/x.c from it
        if keep:
            rctx.file(dst + "/.keep", "")
        work = [(ws.get_child(*src.split("/")), dst)]
        for _ in range(1000000):
            if not work:
                break
            d, rel = work.pop()
            for e in d.readdir():
                r = rel + "/" + e.basename
                if e.is_dir:
                    work.append((e, r))
                    if keep:
                        rctx.file(r + "/.keep", "")
                elif e.basename not in ("BUILD.bazel", "BUILD") and not e.basename.endswith(".bzl"):
                    rctx.symlink(e, r)

def _impl(rctx):
    top = rctx.path(Label("//:BUILD.bazel")).dirname.get_child("pkgs", "kernel", "core")
    work = [(top, "")]
    n = 0
    for _ in range(1000000):
        if not work:
            break
        d, rel = work.pop()
        for e in d.readdir():
            name = e.basename
            r = rel + name
            if e.is_dir:
                work.append((e, r + "/"))
            elif name not in ("BUILD.bazel", "BUILD") and not name.endswith(".bzl"):
                rctx.symlink(e, r)
                n += 1
    _overlay(rctx, rctx.path(Label("//:BUILD.bazel")).dirname)
    rctx.file("SYSROOT", "")
    rctx.file("BUILD.bazel", 'filegroup(name = "all", srcs = glob(["**"], exclude = ["BUILD.bazel"]), visibility = ["//visibility:public"])\nexports_files(["SYSROOT"], visibility = ["//visibility:public"])\n')

systree = repository_rule(
    implementation = _impl,
    local = True,
)
