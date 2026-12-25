"""data_install: the installed files of a data package, as a DESTDIR tree (MONO-001; docs/roadmap/monorepo-data-packages.md).

Data packages (share/, etc/) have no program to build. A data_install target lays out what the Makefiles of the directory
install, relative to DESTDIR, in a tree artifact <name> and lists it in <name>.install.list:

    f <mode> <dest>            a file, as the mode its Makefile gives it
    h <dest> <target>          a hard link (LINKS, MLINKS), both DESTDIR-relative
    s <dest> <target>          a symbolic link, target as written (materialised in the tree only when its target is in the package:
                               a tree artifact cannot hold a dangling link, so such a link is only in the list)

It takes the attributes of the nix_install rule of //build/nix/world (files, renames, man, mlinks, links, symlinks), so the
install layouts of build/nix/world/comp_*.bzl are used as they are and the two cannot differ: man pages are gzip -cn9'd, as
bsd.man.mk does. The staged tree is what `//:world` collects for the target (build/gen_world_members.lua lists targets of this
kind), so a data package appears in the object tree as <package>/<name>/<DESTDIR-relative path>.

Further attributes for what the Makefiles of share/ install: `trees` (a filegroup installed with the paths it has under its
package, for examples/), `tars` (a tar extracted under a directory, for the zic output of share/zoneinfo) and `man_select` (the
basenames of the man pages to install, from the MAN and MLINKS of share/man read by the former build/fetch/gen_man_layout.py (retired: the share/man Makefiles are not in the monorepo; man_layout.bzl is the record); the pages of
`man` not named are not installed).
"""

def _data_install_impl(ctx):
    tree = ctx.actions.declare_directory(ctx.label.name)
    manifest = ctx.actions.declare_file(ctx.label.name + ".install.list")
    rows = []
    stg = []
    inputs = []
    seen = {}
    for target, spec in ctx.attr.files.items():
        parts = spec.split(":")
        dir = parts[0]
        mode = parts[1] if len(parts) > 1 else "444"
        for f in target[DefaultInfo].files.to_list():
            name = ctx.attr.renames.get(f.basename, f.basename)
            dest = dir + "/" + name
            if dest in seen:
                fail("%s: %s installed twice" % (ctx.label, dest))
            seen[dest] = True
            inputs.append(f)
            stg.append("cp\t%s\t%s\t%s" % (f.path, dest, mode))
            rows.append("f %s %s" % (mode, dest))
    only = {n: True for n in ctx.attr.tree_only}
    for target, spec in ctx.attr.trees.items():
        parts = spec.split(":")
        mode = parts[1] if len(parts) > 1 else "444"
        pre = target.label.package + "/"
        for f in target[DefaultInfo].files.to_list():
            sp = f.short_path
            if sp.startswith("../"):
                sp = sp[3:].split("/", 1)[1]
            rel = sp[len(pre):] if sp.startswith(pre) else f.basename
            if only and rel not in only:
                continue
            dest = parts[0] + "/" + rel
            if dest in seen:
                fail("%s: %s installed twice" % (ctx.label, dest))
            seen[dest] = True
            inputs.append(f)
            stg.append("cp\t%s\t%s\t%s" % (f.path, dest, mode))
            rows.append("f %s %s" % (mode, dest))
    tars = []
    for target, spec in ctx.attr.tars.items():
        parts = spec.split(":")
        mode = parts[1] if len(parts) > 1 else "444"
        for f in target[DefaultInfo].files.to_list():
            if f.path.endswith(".tar"):
                inputs.append(f)
                stg.append("tar\t%s\t%s\t%s" % (f.path, parts[0], mode))
                tars.append((parts[0], mode))
    select = {n: True for n in ctx.attr.man_select}
    for target in ctx.attr.man:
        for f in target[DefaultInfo].files.to_list():
            if select and f.basename not in select:
                continue
            nm = ctx.attr.renames.get(f.basename, f.basename)
            dest = "usr/share/man/man%s/%s.gz" % (nm.rpartition(".")[2], nm)
            if dest in seen:
                fail("%s: %s installed twice" % (ctx.label, dest))
            seen[dest] = True
            inputs.append(f)
            stg.append("gz\t%s\t%s\t444" % (f.path, dest))
            rows.append("f 444 " + dest)
    for pair in ctx.attr.mlinks:
        s, t = pair.split(" ")
        src = "usr/share/man/man%s/%s.gz" % (s.rpartition(".")[2], s)
        dst = "usr/share/man/man%s/%s.gz" % (t.rpartition(".")[2], t)
        if src in seen:
            seen[dst] = True
            stg.append("hl\t%s\t%s\t0" % (src, dst))
            rows.append("h %s %s" % (dst, src))
    for pair in ctx.attr.links:
        t, s = pair.split(":")
        if s in seen:
            seen[t] = True
            stg.append("hl\t%s\t%s\t0" % (s, t))
            rows.append("h %s %s" % (t, s))
    for pair in ctx.attr.symlinks:
        t, s = pair.split(":")
        seen[t] = True
        stg.append("sl\t%s\t%s\t0" % (s, t))
        rows.append("s %s %s" % (t, s))
    stage = ctx.actions.declare_file(ctx.label.name + ".stage.list")
    ctx.actions.write(stage, "\n".join(stg) + "\n")
    static = ctx.actions.declare_file(ctx.label.name + ".install.static")
    ctx.actions.write(static, "\n".join(sorted(rows)) + "\n")
    ctx.actions.run_shell(
        inputs = inputs + [stage, static],
        outputs = [tree, manifest],
        mnemonic = "DataInstall",
        progress_message = "Installing data package %s" % ctx.label,
        command = """set -e
T="$1"; mkdir -p "$T"; M="$3"; : > "$M.dyn"
while IFS="$(printf '\\t')" read -r kind src dest mode; do
  [ -n "$kind" ] || continue
  mkdir -p "$T/$(dirname "$dest")"
  case "$kind" in
    gz) gzip -cn9 "$src" > "$T/$dest"; chmod "$mode" "$T/$dest" ;;
    cp) cp "$src" "$T/$dest"; chmod u+w "$T/$dest"; chmod "$mode" "$T/$dest" ;;
    tar) mkdir -p "$T/$dest"; tar -xf "$src" -C "$T/$dest"; (cd "$T/$dest" && find . -type f | sed "s#^\\./#f $mode $dest/#") >> "$M.dyn" ;;
    hl) ln "$T/$src" "$T/$dest" ;;
    sl) # a tree artifact cannot hold a dangling link: it is only listed in install.list when its target is not in the package
       case "$src" in /*) t="$src" ;; *) t="$T/$(dirname "$dest")/$src" ;; esac
       if [ -e "$t" ]; then ln -s "$src" "$T/$dest"; fi ;;
  esac
done < "$2"
LC_ALL=C sort "$4" "$M.dyn" > "$M"; rm -f "$M.dyn"
""",
        arguments = [tree.path, stage.path, manifest.path, static.path],
    )
    return [DefaultInfo(files = depset([tree, manifest]))]

data_install = rule(
    implementation = _data_install_impl,
    attrs = {
        "files": attr.label_keyed_string_dict(allow_files = True, doc = "Target -> 'dir[:mode]' (DESTDIR-relative dir, octal mode, default 444). Every file of the target goes there under its own name."),
        "renames": attr.string_dict(doc = "Basename of a file -> name it is installed under."),
        "man": attr.label_list(allow_files = True, doc = "Man pages, installed gzip'd in usr/share/man/man<section>."),
        "man_select": attr.string_list(doc = "Basenames of the pages of `man` to install (empty: all)."),
        "trees": attr.label_keyed_string_dict(allow_files = True, doc = "Target -> 'dir[:mode]': every file of the target installed under dir with its path relative to the target's package."),
        "tree_only": attr.string_list(doc = "Paths, relative to the package of a `trees` target, to install (empty: all)."),
        "tars": attr.label_keyed_string_dict(allow_files = True, doc = "Target -> 'dir[:mode]': the .tar of the target extracted under dir."),
        "mlinks": attr.string_list(doc = "MLINKS pairs 'a.1 b.1'."),
        "links": attr.string_list(doc = "LINKS as 'dest:target', both DESTDIR-relative (hard links)."),
        "symlinks": attr.string_list(doc = "SYMLINKS as 'dest:target', target as written."),
    },
    doc = "Lays out the files a data package installs as a DESTDIR tree.",
)

def data_components(components, skip_labels = []):
    """One data_install per component dict of a build/nix/world/comp_*.bzl list (keys of nix_component; `tests` entries are not data).

    skip_labels are files left out because the package that provides them is not imported yet (named at the call, with the reason)."""
    for c in components:
        data_install(
            name = c["dir"].replace("/", "_"),
            files = {k: v for k, v in c.get("files", {}).items() if k not in skip_labels},
            renames = c.get("renames", {}),
            man = c.get("man", []),
            mlinks = c.get("mlinks", []),
            links = c.get("links", []),
            symlinks = c.get("symlinks", []),
        )

def _man_db_impl(ctx):
    out = ctx.actions.declare_directory(ctx.label.name)
    mandoc = ctx.executable.mandoc
    src = [f for f in ctx.attr.tree[DefaultInfo].files.to_list() if f.is_directory][0]
    ctx.actions.run_shell(
        inputs = [src],
        tools = [mandoc],
        outputs = [out],
        mnemonic = "ManDb",
        progress_message = "Indexing %s with makewhatis" % src.short_path,
        command = """set -e
W="$(pwd)/$3.work"; mkdir -p "$W/bin" "$W/root"
cp -RL "$1/." "$W/root"
chmod -R u+w "$W/root"
ln -s "$(pwd)/$2" "$W/bin/makewhatis"
"$W/bin/makewhatis" "$W/root/usr/share/man"
mkdir -p "$3/usr/share/man"
cp "$W/root/usr/share/man/mandoc.db" "$3/usr/share/man/mandoc.db"
rm -rf "$W"
""",
        arguments = [src.path, mandoc.path, out.path],
    )
    return [DefaultInfo(files = depset([out]))]

man_db = rule(
    implementation = _man_db_impl,
    attrs = {
        "tree": attr.label(mandatory = True, doc = "A data_install target whose tree holds usr/share/man (its DESTDIR tree is the input)."),
        "mandoc": attr.label(executable = True, cfg = "exec", mandatory = True, doc = "mandoc, run as makewhatis (share/man/Makefile target makedb)."),
    },
    doc = "usr/share/man/mandoc.db, the index `makewhatis` writes over an installed man tree (share/man target makedb).",
)
