"""Native Bazel rules for the FreeBSD kernel (Daemonarchy 1.7, BAZEL-001, sys/).

See sys/conf/README.bazel.md.  Three rules, chained:

  kernel_gen   config(8) plus the generators of kern.post.mk: the kernel build directory without objects
               (opt_*.h, vnode_if.[ch], *_if.[ch], assym.inc, ...), one tree artifact.
  kernel_objs  one compile action per object of the plan that sys/conf/kplan.lua wrote from config(8)'s
               own Makefile (kplan_<arch>.bzl).
  kernel_link  the final ld(1) of kernel.full, kernel.debug and kernel, as make's ${FULLKERNEL} rules do.

The sources come from @ksys (sys/conf/ksrc.bzl), a repository that presents sys/ as one package.  Every action
declares what it reads: the object's source file, the headers (@ksys//:hdrs), the build directory and the flag
files.  A compile also writes a dependency file
and reports the headers it did not include as unused inputs, so a changed header reruns only the objects that
include it.  The actions run in the sandbox and are cacheable.

No action runs a program from the worker's /bin or /usr/bin.  The compiler is the cc toolchain's (the clang of this tree,
build/toolchain/native_cc.c); ld, objcopy, size, nm and cpp are the llvm tools of the same tree (native_ld, native_objcopy,
native_size, native_nm, native_cpp, which are links to the same wrapper); sh, awk, sed, grep, sort, comm, tr, mktemp, uudecode,
elfdump and the other commands the generator scripts call are //build/toolchain:toolbox, built from this tree, and are the
whole PATH of an action.
"""

load("@rules_cc//cc:find_cc_toolchain.bzl", "find_cpp_toolchain", "use_cc_toolchain")
load("//build/toolchain:toolbox.bzl", "ToolboxInfo")
load(":kplan_amd64.bzl", "KPLAN_AMD64")
load(":kplan_arm64.bzl", "KPLAN_ARM64")

_PLANS = {"amd64": KPLAN_AMD64, "arm64": KPLAN_ARM64}
_LD_EMULATION = {"amd64": "elf_x86_64_fbsd", "arm64": "aarch64elf"}

def _sub(s, gen, root):
    return s.replace("$S", root).replace("$GEN", gen.path)

def _rsp(ctx, name, flags, gen, root):
    f = ctx.actions.declare_file("%s_rsp/%s" % (ctx.label.name, name))
    ctx.actions.write(f, "\n".join([_sub(x, gen, root) for x in flags]) + "\n")
    return f

def _plan(ctx):
    return _PLANS[ctx.attr.arch]

def _root(ctx):
    return ctx.file._anchor.dirname

_COMMON = {
    "_anchor": attr.label(default = "@ksys//:anchor", allow_single_file = True),
    "_all": attr.label(default = "@ksys//:all"),
    "_hdrs": attr.label(default = "@ksys//:hdrs"),
    # The sysroot and compiler identity (//sysroot:fingerprint) is an input of every kernel action, so a changed toolchain
    # changes every action key and the cache key.
    "_sysroot": attr.label(default = "//build/sysroot:fingerprint"),
    # The commands (sh, awk, ...) and the llvm tools of this tree that an action runs; see the header.
    "_toolbox": attr.label(default = "//build/toolchain:toolbox", providers = [ToolboxInfo]),
    "_cmds": attr.label(default = "//build/toolchain:native_cmds"),
    "_ncpp": attr.label(default = "//build/toolchain:native_cpp", allow_single_file = True),
    "_nld": attr.label(default = "//build/toolchain:native_ld", allow_single_file = True),
    "_nnm": attr.label(default = "//build/toolchain:native_nm", allow_single_file = True),
    "_nobjcopy": attr.label(default = "//build/toolchain:native_objcopy", allow_single_file = True),
    "_nsize": attr.label(default = "//build/toolchain:native_size", allow_single_file = True),
}

def _kernel_gen_impl(ctx):
    plan = _plan(ctx)
    root = _root(ctx)
    gen = ctx.actions.declare_directory(ctx.label.name)
    rsp = ctx.actions.declare_file(ctx.label.name + ".cflags.rsp")
    ctx.actions.write(rsp, "\n".join([_sub(x, gen, root) for x in plan["base_cflags"]]) + "\n")
    mfiles = ctx.actions.declare_file(ctx.label.name + ".mfiles")
    ctx.actions.write(mfiles, "\n".join(plan["mfiles"]) + "\n")
    tb = ctx.attr._toolbox[ToolboxInfo]
    cc_toolchain = find_cpp_toolchain(ctx)
    ctx.actions.run(
        outputs = [gen],
        inputs = depset([rsp, mfiles, ctx.file._kgen] + ctx.files._sysroot + ctx.files._cmds, transitive = [ctx.attr._all[DefaultInfo].files, tb.files, cc_toolchain.all_files]),
        tools = [ctx.executable._config, ctx.executable._rpcgen, ctx.executable._file2c],
        executable = tb.sh,
        arguments = ["-c", "mkdir -p %s && sh %s" % (gen.path, ctx.file._kgen.path)],
        env = {
            "TOOLBIN": tb.bin,
            "CC": cc_toolchain.compiler_executable,
            "CPP": ctx.file._ncpp.path,
            "LD": ctx.file._nld.path,
            "NM": ctx.file._nnm.path,
            "OBJCOPY": ctx.file._nobjcopy.path,
            "S": root,
            "G": gen.path,
            "CONFIG": ctx.executable._config.path,
            "RPCGEN": ctx.executable._rpcgen.path,
            "FILE2C": ctx.executable._file2c.path,
            "CFRSP": rsp.path,
            "MFILES": mfiles.path,
            "MACHINE": plan["machine"],
            "MACHINE_ARCH": plan["machine_arch"],
            "IDENT": plan["ident"],
        },
        mnemonic = "KernelGen",
        progress_message = "Generating the %s/%s kernel build directory" % (plan["machine"], plan["ident"]),
    )
    return [DefaultInfo(files = depset([gen]))]

kernel_gen = rule(
    implementation = _kernel_gen_impl,
    toolchains = use_cc_toolchain(),
    fragments = ["cpp"],
    attrs = dict(_COMMON, **{
        "_cc_toolchain": attr.label(default = Label("@bazel_tools//tools/cpp:current_cc_toolchain")),
        "arch": attr.string(mandatory = True, values = ["amd64", "arm64"]),
        "_kgen": attr.label(default = "//pkgs/kernel/core/conf:kgen.sh", allow_single_file = True),
        "_config": attr.label(default = "//pkgs/sysutils/config:config", executable = True, cfg = "exec"),
        "_rpcgen": attr.label(default = "//pkgs/toolchain/rpcgen:rpcgen", executable = True, cfg = "exec"),
        "_file2c": attr.label(default = "//pkgs/toolchain/file2c:file2c", executable = True, cfg = "exec"),
    }),
)

# Runs after the compiler: turn the dependency file into the list of declared headers the object did not
# include (Bazel's unused_inputs_list), so changing one of those does not rerun this action.  $ALL is the sorted
# list of every declared header; the paths in the dependency file are normalised lexically ("a/b/../c" ->
# "a/c"), because that is how the declared files are named.
_UNUSED = (
    "tr -s ' \\\\\\n' '\\n\\n\\n' < \"$DEP\" | grep -v ':$' | " +
    "awk -F/ '{n=0; for(i=1;i<=NF;i++){if($i==\"\"||$i==\".\")continue; if($i==\"..\"&&n>0&&st[n]!=\"..\")n--; else st[++n]=$i} " +
    "s=st[1]; for(i=2;i<=n;i++) s=s\"/\"st[i]; print s}' | LC_ALL=C sort -u > \"$DEP.s\" && " +
    "LC_ALL=C comm -23 \"$ALL\" \"$DEP.s\" > \"$UNUSED\""
)

def _kernel_objs_impl(ctx):
    plan = _plan(ctx)
    root = _root(ctx)
    gen = ctx.attr.gen[DefaultInfo].files.to_list()[0]
    rsps = [_rsp(ctx, "fs%d.rsp" % i, fs, gen, root) for i, fs in enumerate(plan["flagsets"])]
    force_c = ctx.actions.declare_file(ctx.label.name + "_force-dynamic-hack.c")
    ctx.actions.write(force_c, "")
    base_rsp = _rsp(ctx, "base.rsp", plan["base_cflags"], gen, root)
    srcmap = {f.path: f for f in ctx.files._all}
    hdrs = ctx.attr._hdrs[DefaultInfo].files
    # The sorted list of declared headers, for the unused-input computation.
    hraw = ctx.actions.declare_file(ctx.label.name + ".hdrs.raw")
    args = ctx.actions.args()
    args.set_param_file_format("multiline")
    args.add_all(hdrs)
    ctx.actions.write(hraw, args)
    hlist = ctx.actions.declare_file(ctx.label.name + ".hdrs.txt")
    tb = ctx.attr._toolbox[ToolboxInfo]
    ctx.actions.run(
        outputs = [hlist],
        inputs = depset([hraw], transitive = [tb.files]),
        executable = tb.bin + "/sort",
        arguments = ["-u", "-o", hlist.path, hraw.path],
        env = {"LC_ALL": "C"},
        mnemonic = "KernelHdrList",
    )
    outs = []
    noctf = {x: True for x in plan["noctf"]}
    entries = list(plan["pre_objs"]) + list(plan["objs"]) + list(plan["post_objs"]) + [plan["vers_obj"]]
    cc_toolchain = find_cpp_toolchain(ctx)
    cc = cc_toolchain.compiler_executable
    # arm64: the compiler's generated headers (arm_neon.h for crypto/armv8) are not in the stage-1 toolchain's resource directory
    # (build/sysroot/BUILD.bazel: clang-tblgen makes them, and it is built by that toolchain), so the kernel adds them for itself.
    extra_hdrs = ctx.files.extra_includes
    extra_flags = ["-isystem", [f for f in extra_hdrs if f.basename == "arm_neon.h"][0].dirname] if extra_hdrs else []
    common_in = depset([hlist, gen] + ctx.files._sysroot + extra_hdrs, transitive = [hdrs, cc_toolchain.all_files, tb.files])
    for (obj, src, kind, fs) in entries:
        if kind == "special":
            continue  # made by kernel_gen (the vdso and firmware wrappers)
        o = ctx.actions.declare_file("%s/%s" % (ctx.label.name, obj))
        outs.append(o)
        extra = []
        if kind == "m":
            s = "%s/%s.c" % (gen.path, src.split("/")[-1][:-2])
        elif src.startswith("$GEN/"):
            s = gen.path + src[4:]
        else:
            s = root + "/" + src
            extra = [srcmap[s.replace("//", "/")]]  # some plan paths have a doubled slash (dev/pwm/controller//rockchip)
        unused = ctx.actions.declare_file("%s.unused/%s" % (ctx.label.name, obj))
        ctf = "" if obj in noctf else ' && VERSION=$(cat "$GEN/ctf.version") "$CTFCONVERT" -L VERSION -g "$OBJ"'
        ctx.actions.run(
            executable = tb.sh,
            arguments = ["-c", 'R=$(pwd -P); PATH="$R/$TOOLBIN"; export PATH; DEP=$(mktemp) && "$CC" "$@" "-ffile-prefix-map=$R=/usr/obj/sys" -MD -MF "$DEP" -MT "$OBJ"' + ctf + " && " + _UNUSED, "sh", "@" + rsps[fs].path] + extra_flags + ["-o", o.path, s],
            inputs = depset([rsps[fs]] + extra, transitive = [common_in]),
            outputs = [o, unused],
            tools = [ctx.executable._ctfconvert],
            env = {
                "TOOLBIN": tb.bin,
                "CTFCONVERT": ctx.executable._ctfconvert.path,
                "CC": cc,
                "OBJ": o.path,
                "GEN": gen.path,
                "ALL": hlist.path,
                "UNUSED": unused.path,
            },
            unused_inputs_list = unused,
            mnemonic = "KernelCc",
            progress_message = "Compiling kernel object %s" % obj,
        )
    # force-dynamic-hack.pico: an empty shared object that makes ld(1) keep the dynamic section.
    hack = ctx.actions.declare_file("%s/force-dynamic-hack.pico" % ctx.label.name)
    outs.append(hack)
    ctx.actions.run(
        executable = cc,
        arguments = ["-shared", "-Wl,-soname,force-dynamic-hack.pico", "@" + base_rsp.path, "-nostdlib", force_c.path, "-o", hack.path],
        inputs = depset([base_rsp, force_c, gen] + ctx.files._sysroot, transitive = [hdrs, cc_toolchain.all_files]),
        outputs = [hack],
        mnemonic = "KernelCc",
        progress_message = "Linking force-dynamic-hack.pico",
    )
    return [DefaultInfo(files = depset(outs))]

kernel_objs = rule(
    implementation = _kernel_objs_impl,
    toolchains = use_cc_toolchain(),
    fragments = ["cpp"],
    attrs = dict(_COMMON, **{
        "_cc_toolchain": attr.label(default = Label("@bazel_tools//tools/cpp:current_cc_toolchain")),
        "arch": attr.string(mandatory = True, values = ["amd64", "arm64"]),
        "gen": attr.label(mandatory = True),
        "extra_includes": attr.label_list(allow_files = True, doc = "Compiler headers the toolchain's resource directory lacks; the directory of arm_neon.h is put on the include path (arm64)."),
        "_ctfconvert": attr.label(default = "//pkgs/sysutils/ctfconvert:ctfconvert", executable = True, cfg = "exec"),
    }),
)

def _kernel_link_impl(ctx):
    plan = _plan(ctx)
    root = _root(ctx)
    srcmap = {f.path: f for f in ctx.files._all}
    ldscript = srcmap[root + "/conf/ldscript." + plan["machine"]]
    dbgscript = srcmap[root + "/conf/debuginfo.ldscript"]  # INCLUDEd by ldscript.<machine>
    gen = ctx.attr.gen[DefaultInfo].files.to_list()[0]
    objs = {f.basename: f for f in ctx.attr.objs[DefaultInfo].files.to_list()}
    order = []
    for (obj, _, kind, _) in list(plan["pre_objs"]) + list(plan["objs"]) + list(plan["post_objs"]):
        order.append(gen.path + "/" + obj if kind == "special" else objs[obj].path)
    order.append(objs["force-dynamic-hack.pico"].path)
    order.append(objs["vers.o"].path)
    out = ctx.actions.declare_directory(ctx.label.name)
    rsp = ctx.actions.declare_file(ctx.label.name + ".link.rsp")
    ctx.actions.write(rsp, "\n".join(order) + "\n")
    machine = plan["machine"]
    ld = [ctx.file._nld.path, "-m", _LD_EMULATION[machine], "-Bdynamic", "-L", root + "/conf",
          "-T", ldscript.path, "--build-id=sha1"]
    if machine == "amd64":
        ld += ["-z", "max-page-size=2097152", "-z", "notext", "-z", "ifunc-noplt"]
    else:
        # bsd.cpu.mk: MACHINE_CPU defaults to cortexa53, so LDFLAGS gets --fix-cortex-a53-843419 (erratum veneers).
        ld += ["--fix-cortex-a53-843419", "-zbti-report=error", "--defsym=text_start=kernbase + SIZEOF_HEADERS"]
    ld += ["--no-warn-mismatch", "--warn-common", "--export-dynamic", "--dynamic-linker", "/red/herring", "-X",
           "-o", out.path + "/kernel.full", "@" + rsp.path]
    script = " ".join(["'%s'" % a for a in ld])
    if machine == "arm64":
        # Strip the ARM mapping symbols ($a.0, $d.2 ...), as Makefile.arm64's SYSTEM_LD does.
        script += " && %s --wildcard --strip-symbol='$[adtx]*' %s/kernel.full" % (ctx.file._nobjcopy.path, out.path)
    # kern.post.mk, MK_CTF: ${CTFMERGE} ${CTFFLAGS} -o ${.TARGET} ${SYSTEM_OBJS} vers.o (CTFFLAGS=-L VERSION -g).
    script += " && VERSION=$(cat %s/ctf.version) '%s' -L VERSION -g -o %s/kernel.full $(cat %s)" % (gen.path, ctx.executable._ctfmerge.path, out.path, rsp.path)
    script += " && %s %s/kernel.full && chmod 755 %s/kernel.full" % (ctx.file._nsize.path, out.path, out.path)
    # kern.post.mk, DEBUG defined: kernel.debug holds the debug info, kernel is stripped with a debuglink.
    script += " && {oc} --only-keep-debug {d}/kernel.full {d}/kernel.debug".format(oc = ctx.file._nobjcopy.path, d = out.path)
    script += " && {oc} --strip-debug --add-gnu-debuglink={d}/kernel.debug {d}/kernel.full {d}/kernel".format(oc = ctx.file._nobjcopy.path, d = out.path)
    tb = ctx.attr._toolbox[ToolboxInfo]
    ctx.actions.run(
        outputs = [out],
        inputs = depset([rsp, gen, ldscript, dbgscript] + ctx.files._sysroot + ctx.files._cmds + objs.values(), transitive = [tb.files]),
        tools = [ctx.executable._ctfmerge],
        executable = tb.sh,
        arguments = ["-c", 'R=$(pwd -P); PATH="$R/$TOOLBIN"; export PATH; mkdir -p %s && %s' % (out.path, script)],
        env = {"TOOLBIN": tb.bin},
        mnemonic = "KernelLink",
        progress_message = "Linking the %s kernel" % machine,
    )
    return [DefaultInfo(files = depset([out]))]

kernel_link = rule(
    implementation = _kernel_link_impl,
    attrs = dict(_COMMON, **{
        "arch": attr.string(mandatory = True, values = ["amd64", "arm64"]),
        "gen": attr.label(mandatory = True),
        "objs": attr.label(mandatory = True),
        "_ctfmerge": attr.label(default = "//pkgs/sysutils/ctfmerge:ctfmerge", executable = True, cfg = "exec"),
    }),
)

def kernel_build(name, arch, tags = []):
    """The three rules chained: <name>_gen, <name>_objs and <name> (bazel-bin/<pkg>/<name>/{kernel,kernel.debug,kernel.full})."""
    vis = ["//visibility:public"]
    kernel_gen(name = name + "_gen", arch = arch, visibility = vis, tags = tags)
    hdrs = ["//pkgs/toolchain/clang/headers:generated"]
    if type(arch) != "string":
        extra = select({"@platforms//cpu:aarch64": hdrs, "//conditions:default": []})  # //pkgs/kernel/core:kernel: the architecture of the machine
    else:
        extra = hdrs if arch == "arm64" else []
    kernel_objs(name = name + "_objs", arch = arch, gen = ":" + name + "_gen", extra_includes = extra, visibility = vis, tags = tags)
    kernel_link(name = name, arch = arch, gen = ":" + name + "_gen", objs = ":" + name + "_objs", visibility = vis, tags = tags)

def kplan_check(name, arch, ident = "GENERIC"):
    """Fails when kplan_<arch>.bzl is not what kplan.lua makes from config(8)'s output ."""
    native.genrule(
        name = name,
        srcs = ["//pkgs/kernel/core/conf:kplan_%s.bzl" % arch, "//pkgs/kernel/core/conf:kplan.lua", "@ksys//:all", "@ksys//:anchor"],
        outs = [name + ".ok"],
        tools = ["//pkgs/sysutils/config:config", "//pkgs/kernel/core/conf:kplan_check.sh", "//pkgs/lang/lua:lua54_interp", "//build/toolchain:toolbox"],
        cmd = "SH=$$(for f in $(locations //build/toolchain:toolbox); do case $$f in */bin/sh) echo $$f;; esac; done); TOOLBIN=$$(dirname $$SH) LUA=$(location //pkgs/lang/lua:lua54_interp) $$SH $(location //pkgs/kernel/core/conf:kplan_check.sh) $(location //pkgs/sysutils/config:config) %s %s $(location //pkgs/kernel/core/conf:kplan_%s.bzl) $@ $$(dirname $(location @ksys//:anchor))" % (arch, ident, arch),
        visibility = ["//visibility:public"],
    )
