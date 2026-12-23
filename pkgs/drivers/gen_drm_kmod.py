#!/usr/bin/env python3
"""Writes pkgs/drivers-gpu/drm-612-kmod/BUILD.bazel (kmod() calls) from the Makefiles of the pinned freebsd/drm-kmod tree, without running make.

    gen_drm_kmod.py SYSROOT DRMTREE MODULE... > BUILD.bazel
    gen_drm_kmod.py SYSROOT DRMTREE --show MODULE...

SYSROOT is a directory that holds sys/ (pkgs/kernel/core linked as sys), DRMTREE the unpacked drm-kmod tree (the reference component
pkgs/drivers-gpu/drm-612-kmod). It reuses gen_kmod.py's static reader of make (.if/.for/.include, :M/:S/:C modifiers) with the drm-kmod tree
mounted at the virtual path /usr/drm-kmod; sources found there become `x:<path below the tree>` entries and flags name it as $XT.
Only amd64 is generated (the drm-612-kmod port builds the full KMS set on amd64 only). What it cannot read it reports as unsupported.
"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gen_kmod as gk  # noqa: E402
from gen_kmod import *  # noqa: E402,F401,F403

DRM = "/usr/drm-kmod"
ARCH = "amd64"


class DMake(gk.Make):
    drmroot = None

    def real(self, p):
        if p == DRM or p.startswith(DRM + "/"):
            return os.path.join(self.drmroot, p[len(DRM) + 1:])
        return gk.Make.real(self, p)


def drm_make(root, drmroot, arch, kern_opts, rel):
    gk.KHEADERS.clear()
    gk.KHEADERS.update({h: [l.split(None, 1)[1] if " " in l else l for l in ls] for h, ls in gk.KHEADERS_BY_ARCH[arch].items()})
    mk = DMake(root, arch, kern_opts)
    mk.drmroot = drmroot
    mk.v[".CURDIR"] = DRM + "/" + rel
    return mk


def drm_spec_of(root, drmroot, arch, rel, kern_opts, mfiles):
    mk = drm_make(root, drmroot, arch, kern_opts, rel)
    mk.v["KMOD"] = ""
    mk.v["CPP"] = "cpp"
    mk.run_file(os.path.join(drmroot, rel, "Makefile"))
    if mk.errors:
        raise Unsupported("; ".join(mk.errors))
    if not mk.kmod_included:
        raise Unsupported("no bsd.kmod.mk include")
    V = mk.val
    kmod = V("KMOD").split()
    if not kmod:
        raise Unsupported("no KMOD")
    if len(kmod) > 1:
        raise Unsupported("several KMOD")
    # SRCS.<opt> for each KERN_OPT, as kmod.mk
    srcs = V("SRCS").split()
    for o in V("KERN_OPTS").split():
        srcs += V("SRCS." + o).split()
    mod_dir = DRM + "/" + rel
    bad = []
    gen_rules = {}
    file_copts_rules = {}
    mapflags_early = lambda x: x.replace(TOP + "/sys", "$S").replace(DRM, "$XT").replace("@OBJ@", "$W")
    firmws = V("FIRMWS").split()
    fwfiles = {w.split(":")[0] for w in firmws}
    srcset = set(srcs) | fwfiles
    for t, rec in mk.recipes.items():
        if not rec:
            continue
        if t in srcset:
            lines = []
            for ln in rec:
                mk.v[".TARGET"] = esc(t)
                mk.v["@"] = esc(t)
                deps = []
                for d in mk.rule_deps.get(t, []):
                    found = [(x or mod_dir) + "/" + d for x in mk.path if mk.exists((x or mod_dir) + "/" + d)]
                    deps.append(found[0] if found else d)
                mk.v[".ALLSRC"] = esc(" ".join(deps))
                mk.v[".IMPSRC"] = esc(deps[0] if deps else "")
                mk.v[">"] = mk.v[".ALLSRC"]
                mk.v["<"] = mk.v[".IMPSRC"]
                lines.append(mk.expand(ln).replace(TOP + "/sys", "$S").replace(DRM, "$XT").replace("@OBJ@", "."))
            gen_rules[t] = "\n".join(lines)
        elif t.endswith(".o") and t[:-2] + ".S" in srcset | set(x[:-2] + ".S" for x in []) or (t.endswith(".o") and t[:-2] + ".c" in srcset):
            stem = t[:-2]
            srcname = stem + ".S" if stem + ".S" in srcset else stem + ".c"
            raw = " ".join(rec)
            if "${CFLAGS:" in raw or len(rec) > 2 or (len(rec) == 2 and "CTFCONVERT_CMD" not in rec[1]):
                bad.append(t)
                continue
            mk.v["CFLAGS@@"] = "x"
            saved = {k: mk.v.get(k) for k in ("CFLAGS", ".IMPSRC", ".TARGET", "WERROR", "PROF")}
            mk.v["CFLAGS"] = "@@CFLAGS@@"
            mk.v[".IMPSRC"] = "@@SRC@@"
            mk.v[".TARGET"] = "@@OBJ@@"
            mk.v["PROF"] = ""
            words = shl(mk.expand(rec[0]))
            for k2, v2 in saved.items():
                if v2 is None:
                    mk.v.pop(k2, None)
                else:
                    mk.v[k2] = v2
            mk.v.pop("CFLAGS@@", None)
            if not words or words[0] != "cc":
                bad.append(t)
                continue
            extra = [w for w in words[1:] if w not in ("-c", "-o", "@@CFLAGS@@", "@@SRC@@", "@@OBJ@@", "-Werror")]
            file_copts_rules[srcname] = [mapflags_early(w) for w in extra]
        elif t.startswith(".") or t in ("all", "clean", "cleanall", "cscope", "clean_cscope") or t.endswith(".ko"):
            if t.endswith(".ko"):
                bad.append(t)
        else:
            bad.append(t)
    for k in ("BLOB_OBJS", "DTS", "DTSO", "OBJS", "SRCS_IN"):
        if V(k).strip():
            raise Unsupported("uses " + k)
    mod_dir = DRM + "/" + rel

    # resolve sources
    items = []
    seen = set()
    dps = [d for d in V("DPSRCS").split() if d != "offset.inc"]
    for s, isdp in [(x, False) for x in srcs] + [(x, True) for x in dps]:
        if s in seen:
            continue
        seen.add(s)
        if s == "assym.inc":
            items.append("g:assym.inc")
            continue
        if s in gen_rules:
            items.append("g:" + s)
            continue
        real_path = None
        for d in mk.path:
            if mk.exists((d or mod_dir) + "/" + s):
                real_path = (d or mod_dir) + "/" + s
                break
        if GEN_RE.match(s) and not (real_path and s.endswith(".c")):
            if re.match(r"^\w+_if\.[ch]$", s) and not s.startswith("vnode_if") and s[:-2] not in mfiles:
                raise Unsupported("no .m for " + s)
            items.append("g:" + s)
            continue
        if s.endswith(".h"):
            # a real header listed in SRCS only for dependency tracking
            found = [d for d in mk.path if mk.exists((d or mod_dir) + "/" + s)]
            if found:
                continue
            raise Unsupported("generated header %s" % s)
        if not s.endswith((".c", ".S")):
            if isdp:
                raise Unsupported("DPSRCS entry " + s)
            raise Unsupported("source type " + s)
        found = None
        for d in mk.path:
            dd = d or mod_dir
            if mk.exists(dd + "/" + s):
                found = dd + "/" + s
                break
        if not found:
            if s.endswith(".c") and s in mk.rules:
                raise Unsupported("generated source " + s)
            raise Unsupported("source not found: " + s)
        if found.startswith(DRM + "/"):
            if isdp:
                raise Unsupported("DPSRCS entry " + s)
            items.append("x:" + os.path.normpath(found)[len(DRM) + 1:])
        else:
            assert found.startswith(TOP + "/sys/")
            items.append(("d:" if isdp else "s:") + found[len(TOP + "/sys/"):] + ("=" + s if "/" in s else ""))
    fw_paths = {}
    for w in firmws:
        f = w.split(":")[0]
        if f in gen_rules:
            fw_paths[f] = "$W/" + f
            continue
        found = [(x or mod_dir) + "/" + f for x in mk.path if mk.exists((x or mod_dir) + "/" + f)]
        if not found:
            raise Unsupported("firmware file not found: " + f)
        raise Unsupported("firmware in a drm module: " + f)
    if firmws:
        items.append("g:%s.c" % kmod[0])
    if not items:
        raise Unsupported("no sources")

    # flags
    def mapflags(s):
        s = s.replace(TOP + "/sys", "$S").replace(DRM, "$XT").replace("@OBJ@", "$W")
        if TOP in s or DRM in s:
            raise Unsupported("flag outside sys: " + s)
        return s

    pre_cflags = (mk.snap or {"CFLAGS": V("CFLAGS")})["CFLAGS"]
    post_cflags = V("CFLAGS")
    # post-include additions are those after the snapshot value
    snap_cf = shl(pre_cflags)
    all_cf = shl(post_cflags)
    post = all_cf[len(snap_cf):] if all_cf[:len(snap_cf)] == snap_cf else []
    flags = [mapflags(f) for f in snap_cf]
    pre = [f for f in flags if not f.startswith("-I")]
    incs = [f for f in flags if f.startswith("-I")]
    postf = [mapflags(f) for f in post]

    # CWARNFLAGS / CWARNEXTRA as kern.mk leaves them
    cw_before = "CWARNFLAGS" in mk.defined_override
    cwe_before = "CWARNEXTRA" in mk.defined_override
    cw_mod = shl(V("CWARNFLAGS"))
    cwe_mod = shl(V("CWARNEXTRA"))
    cwarn = None
    if cw_mod or cwe_mod:
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        base = [
            "-Wall", "-Wstrict-prototypes", "-Wmissing-prototypes", "-Wpointer-arith", "-Wcast-qual", "-Wundef",
            "-Wno-pointer-sign", "-D__printf__=__freebsd_kprintf__", "-Wmissing-include-dirs", "-fdiagnostics-show-option",
            "-Wno-unknown-pragmas", "-Wswitch"]
        extra_default = ["-Wno-error=tautological-compare", "-Wno-error=empty-body", "-Wno-error=parentheses-equality",
                         "-Wno-error=unused-function", "-Wno-error=pointer-sign"]
        always = ["-Wno-error=shift-negative-value", "-Wno-address-of-packed-member"]
        if cwe_before:
            cwextra = cwe_mod[:]  # ?= default lost; module's flags come first, the += of kern.mk after
            idx = 0
            cwextra = cwe_mod + always
        else:
            cwextra = extra_default + always + cwe_mod
        if cw_before:
            cwf = cw_mod + ["-Wno-format-zero-length"]
        else:
            cwf = base + cwextra + ["-Wno-format-zero-length"] + cw_mod
        default = base + extra_default + always + ["-Wno-format-zero-length"]
        if cwf != default:
            cwarn = cwf
    file_copts = {}
    for k in list(mk.v):
        m = re.match(r"^(CFLAGS|CWARNFLAGS)\.(.+\.[cS])$", k)
        if m:
            fl = [mapflags(f) for f in shl(V(k))]
            file_copts.setdefault(m.group(2), []).extend(fl)
    for k, vv in file_copts_rules.items():
        file_copts.setdefault(k, []).extend(vv)
    es = (mk.snap or {}).get("EXPORT_SYMS", "NO").strip()
    es_kind, es_items = "no", []
    if es == "YES":
        es_kind = "yes"
    elif es == "NO" or es == "":
        es_kind = "no"
    else:
        words = es.split()
        if len(words) == 1 and mk.exists(mod_dir + "/" + words[0]):
            es_kind, es_items = "file", [words[0]]
        elif len(words) == 1 and mk.exists(TOP + "/sys/" + words[0]) and "/" in words[0]:
            es_kind, es_items = "file", [words[0]]
        else:
            es_kind, es_items = "list", words
    unk = [r for r in bad]
    if unk:
        raise Unsupported("Makefile rules: " + " ".join(unk[:4]))
    gens_m = {}
    for it in items:
        if it.startswith("g:") and re.match(r"^\w+_if\.[ch]$", it[2:]) and not it.startswith("g:vnode_if"):
            gens_m[it[2:-2]] = mfiles[it[2:-2]]
    return dict(
        kmod=kmod[0], rel=rel, srcs=items, copts_pre=pre, incs=incs, copts=postf, cwarn=cwarn, file_copts=file_copts,
        acflags=[mapflags(f) for f in shl(V("ACFLAGS"))], gen_rules=gen_rules, firmws=firmws, firmw_paths=fw_paths, license=V("FIRMWARE_LICENSE").strip(), export_kind=es_kind, export_items=es_items, prefix_syms=(mk.snap or {}).get("PREFIX_SYMS", "").strip(), m_files=gens_m,
        warnings=mk.warnings,
    )



# modules built on both architectures: the core and the VirtIO GPU driver; amdgpu, radeon and i915 are amd64 only (as the port)
BOTH = ("dmabuf", "ttm", "drm", "virtio")


def main():
    args = sys.argv[1:]
    root, drmroot = args[0], args[1]
    show = args[2] == "--show"
    mods = args[3:] if show else args[2:]
    kopts, mfiles = {}, {}
    for a in ("amd64", "arm64"):
        gk.KHEADERS_BY_ARCH[a], _ = gk.load_kernel_opts(root, a)
        kopts[a] = gk.kern_opts_of(gk.KHEADERS_BY_ARCH[a])
        mfiles[a] = gk.find_m_files(root, a)
    out = ['# Generated by gen_drm_kmod.py from the drm-kmod %s tree. Do not edit.' % "drm_v6.12.110_1",
           'load("//build/rules:pkg.bzl", "daemonarchy_pkg")', 'load("//pkgs/drivers:kmod.bzl", "kmod")', "",
           'package(default_visibility = ["//visibility:public"])', "",
           'DRM = "@source_refs//:pkgs_drivers_drm_612_kmod"', ""]
    names = {}
    for rel in mods:
        name = rel.rsplit("/", 1)[-1]
        specs = {}
        try:
            for a in (("amd64", "arm64") if name in BOTH else ("amd64",)):
                specs[a] = drm_spec_of(root, drmroot, a, rel, kopts[a], mfiles[a])
        except gk.Unsupported as e:
            print("UNSUPPORTED", rel, e, file=sys.stderr)
            continue
        if show:
            print(rel, specs)
            continue
        names[name] = specs["amd64"]["kmod"]
        b = gk.render(name, specs)
        lines = [l for l in b.split("\n") if not l.startswith("load(")]
        txt = "\n".join(lines).strip("\n")
        assert txt.endswith(")")
        txt = txt[:-1] + "    firmw_srcs = [DRM],\n)"
        out.append(txt)
        out.append("")
        for sp in specs.values():
            for w in sp["warnings"]:
                print("warning", rel, w, file=sys.stderr)
    if not show:
        def files(sel):
            return "".join('            ":%s": "boot/modules:0555",\n' % n for n in names if sel(n))
        out.append('daemonarchy_pkg(\n    name = "drm-612-kmod",\n    files = select({\n        "@platforms//cpu:aarch64": {\n' + files(lambda n: n in BOTH)
                   + '        },\n        "//conditions:default": {\n' + files(lambda n: True) + '        },\n    }),\n'
                   '    kbi_requires = ["//pkgs/kernel/core:kbi"],\n    origin = "pkgs/drivers-gpu/drm-612-kmod",\n'
                   '    owner = "x11@FreeBSD.org",\n    pname = "drm-612-kmod",\n    stratum = "kernel",\n    version = "6.12.110",\n)\n')
        sys.stdout.write("\n".join(out))


if __name__ == "__main__":
    main()
