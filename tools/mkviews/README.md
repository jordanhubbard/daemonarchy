# mkviews

`mkviews.sh` builds the optional `/usr/src` and `/usr/ports` views of the monorepo: trees of symlinks (and shim
Makefiles) into the single source tree, for people used to the old layouts. The monorepo (`/opt/daemonarchy` on an
installed system) is the source of truth; a view is disposable and rebuilt from the import provenance. Design:
[usr-src-ports-views](../../docs/roadmap/usr-src-ports-views.md).

## Run

    tools/mkviews/mkviews.sh [--root MONOREPO] [--as INSTALLED-PATH] --src DIR --ports DIR

- At least one of `--src` and `--ports` is required; DIR is never defaulted, so nothing writes `/usr/src` or
  `/usr/ports` implicitly.
- DIR must be absent, empty, or a view made earlier (it carries a `.daemonarchy-view` marker); anything else is
  refused. The new view is built beside DIR and swapped in.
- `--as` names where the monorepo will be when the views are used (an installer builds views in a target root).
- `mkviews.sh` is a minimal launcher; the work is done by `mkviews` (`//tools/mkviews:mkviews`, C++17, no child processes and no Lua), shipped at `/usr/libexec/daemonarchy/mkviews`.

## Test

    bazel test //tools/mkviews:mkviews_test        # tagged local: it runs outside the sandbox
