"""Repositories the kernel rules read (Daemonarchy 1.7, BAZEL-001, sys/).

ksys        the kernel sources, @ksys//:all and @ksys//:hdrs.  sys/ holds dozens of Bazel sub-packages
            (sys/kern, sys/dev/usb/net, ...), so its files cannot be globbed from the main repository.  This
            repository links the same files into one package without the BUILD files: directories that contain
            no BUILD file are linked whole, directories that do are linked file by file.  sys/modules is left
            out (it belongs to the modules work and the kernel does not read it).  watch_tree() makes Bazel
            look at the tree again when anything under sys/ changes; per-file digests then decide what reruns.

"""

# Source files that other kernel files #include as text.

# sys/compat/linux and sys/compat/linuxkpi live in kernel/linuxabi and kernel/linuxdrv in the monorepo; the kernel
# sources see them where the kernel includes them from (compat/linux, compat/linuxkpi).
_OVERLAYS = [("pkgs/kernel/linuxabi", "compat/linux"), ("pkgs/kernel/linuxdrv", "compat/linuxkpi")]

def _overlay(rctx, ws):
    for src, dst in _OVERLAYS:
        work = [(ws.get_child(*src.split("/")), dst)]
        for _ in range(1000000):
            if not work:
                break
            d, rel = work.pop()
            for e in d.readdir():
                r = rel + "/" + e.basename
                if e.is_dir:
                    work.append((e, r))
                elif e.basename not in ("BUILD.bazel", "BUILD") and not e.basename.endswith(".bzl"):
                    rctx.symlink(e, r)

def _ksys_impl(rctx):
    ws = rctx.path(Label("//:MODULE.bazel")).dirname
    sysdir = ws.get_child("pkgs", "kernel", "core")
    rctx.watch_tree(sysdir)
    r = rctx.execute(["/usr/bin/find", str(sysdir), "-name", "BUILD.bazel", "-not", "-path", str(sysdir) + "/modules/*"])
    if r.return_code != 0:
        fail("cannot list the BUILD files under sys/: " + r.stderr)
    prefix = str(sysdir) + "/"
    split = {}  # relative directory -> True: has a BUILD file or has one below it
    for line in r.stdout.splitlines():
        d = line[len(prefix):].rpartition("/")[0] if line.startswith(prefix) else ""
        parts = d.split("/") if d else []
        for i in range(len(parts) + 1):
            split["/".join(parts[:i])] = True
    stack = [""]
    for _ in range(100000):
        if not stack:
            break
        d = stack.pop()
        here = sysdir if d == "" else sysdir.get_child(*d.split("/"))
        for e in here.readdir():
            rel = (d + "/" + e.basename) if d else e.basename
            if e.is_dir:
                if rel == "modules":
                    continue
                if rel in split:
                    stack.append(rel)
                else:
                    rctx.symlink(e, rel)
            elif e.basename not in ("BUILD.bazel", "BUILD") and not e.basename.endswith(".bzl"):
                rctx.symlink(e, rel)
    _overlay(rctx, ws)
    # The .c/.S files that other kernel files #include as text count as headers: found by scanning, so a new one
    # needs no list.  (Bazel sandboxes only declared files.)
    g = rctx.execute(["/usr/bin/grep", "-rhoE", "--include=*.c", "--include=*.h", "--include=*.S", "--include=*.inc", "--exclude-dir=modules",
                      "#[[:space:]]*include[[:space:]]+[\"<][^\">]*\\.(c|S)[\">]", str(sysdir), str(ws.get_child("pkgs", "kernel", "linuxabi")), str(ws.get_child("pkgs", "kernel", "linuxdrv"))])
    text_includes = {}
    for line in g.stdout.splitlines():
        n = (line.split('"')[1] if '"' in line else line.split("<")[1].rstrip(">")).split("/")[-1]
        text_includes[n] = True
    rctx.file("anchor", "")
    rctx.file("REPO.bazel", "")
    rctx.file("BUILD.bazel", """package(default_visibility = ["//visibility:public"])

exports_files(["anchor"])

# Everything: what config(8), the generators and the link read.
filegroup(
    name = "all",
    srcs = glob(["**"], exclude = ["BUILD.bazel", "REPO.bazel", "anchor"]),
)

# What a compile may include: headers, .ini tables, and the .c/.S files that other files include as text
# (found by scanning sys/ for '#include "x.c"').  The object's own source is a separate input.
filegroup(
    name = "hdrs",
    srcs = glob(["**/*.h", "**/*.inc", "**/*.def", "**/*.ini"] + %s, allow_empty = True),
)
""" % repr(["**/" + n for n in sorted(text_includes)]))

ksys = repository_rule(implementation = _ksys_impl, local = True)
