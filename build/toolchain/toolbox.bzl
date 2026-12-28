"""The programs an action may run as commands (sh, sed, awk, cp, ...), built from this tree.

toolbox(name, tools) makes <name>/bin/<command> for each entry of tools (command -> the target that builds it) and the provider
ToolboxInfo(bin = the directory relative to the execution root, files = every file of it). A rule that runs shell with commands
puts bin first in PATH (toolbox_path) and runs its shell script with <bin>/sh, so the action never reaches for the worker's
/bin and /usr/bin. A command that is a link to a multi-call program (uudecode of bintrans) is made by naming the same target
twice: the program picks its mode from argv[0].
"""

ToolboxInfo = provider(fields = ["bin", "files", "sh"])

def _impl(ctx):
    outs = []
    for name, t in ctx.attr.tools.items():
        o = ctx.actions.declare_file("%s/bin/%s" % (ctx.label.name, name))
        ctx.actions.symlink(output = o, target_file = t[DefaultInfo].files_to_run.executable, is_executable = True)
        outs.append(o)
    bin = outs[0].dirname
    sh = [o for o in outs if o.basename == "sh"][0]
    # The programs a tool needs to run (libraries of this tree) are in its runfiles.
    runfiles = ctx.runfiles(files = outs).merge_all([t[DefaultInfo].default_runfiles for t in ctx.attr.tools.values()])
    return [
        DefaultInfo(files = depset(outs), runfiles = runfiles),
        ToolboxInfo(bin = bin, files = depset(outs, transitive = [r.files for r in [runfiles]]), sh = sh),
    ]

toolbox = rule(
    implementation = _impl,
    attrs = {"tools": attr.string_keyed_label_dict(cfg = "exec")},
)

def toolbox_path(info):
    """A shell prefix that puts the toolbox first (and only) in PATH, from any directory below the execution root."""
    return 'R=$(pwd -P); PATH="$R/%s"; export PATH; ' % info.bin
