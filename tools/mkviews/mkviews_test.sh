#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# Fixture tests for mkviews (collapse, mixed directories, renamed files, vanished files, native-import origins, refusal and swap), then
# a smoke test on the real monorepo: every link in both views resolves.
set -u
here=$(cd "$(dirname "$0")" && pwd)
T=$(mktemp -d) && trap 'rm -rf "$T"' EXIT
fail=0
check() { d=$1; shift; if "$@" >/dev/null 2>&1; then echo "ok   $d"; else echo "FAIL $d"; fail=1; fi; }
tab() { printf '%s\t%s\t\t\t100644\n' "$1" "$2"; }

R=$T/repo; mkdir -p $R/build/fetch/provenance/daemonarchy-src $R/build/fetch/provenance/daemonarchy-ports
for f in pkgs/core/ls/ls.c pkgs/core/ls/ls.1 pkgs/core/ls/BUILD.bazel pkgs/core/cat/cat.c pkgs/x/m/a.c pkgs/y/m/b.c pkgs/core/r/new.c \
         pkgs/libs/foo/BUILD.bazel pkgs/devel/git/BUILD.bazel pkgs/devel/git/SOURCE.json pkgs/net/old/BUILD.bazel; do
  mkdir -p "$R/$(dirname $f)"; : > "$R/$f"
done
echo '{"origin": "devel/git"}' > $R/pkgs/devel/git/SOURCE.json
{ echo "# new_path	old_path	blob	sha	mode"
  tab pkgs/core/ls/ls.c bin/ls/ls.c; tab pkgs/core/ls/ls.1 bin/ls/ls.1
  tab pkgs/core/cat/cat.c bin/cat/cat.c
  tab pkgs/x/m/a.c usr.bin/m/a.c; tab pkgs/y/m/b.c usr.bin/m/b.c
  tab pkgs/core/r/new.c bin/r/old.c
  tab pkgs/core/gone/x.c bin/gone/x.c
} > $R/build/fetch/provenance/daemonarchy-src/s.tsv
{ tab pkgs/libs/foo/BUILD.bazel misc/foo/BUILD.bazel
  tab pkgs/devel/git/BUILD.bazel devel/git/BUILD.bazel
} > $R/build/fetch/provenance/daemonarchy-ports/p.tsv
mkdir -p $R/pkgs/net/old; echo 'origin = "net/oldport"' > $T/x; printf 'x(\n    origin = "net/oldport",\n)\n' > $R/pkgs/net/old/BUILD.bazel

"$here/mkviews.sh" --root $R --src $T/src --ports $T/ports >$T/log 2>&1
check "builds both views" test -f $T/src/.daemonarchy-view -a -f $T/ports/.daemonarchy-view
check "a whole directory is a component directory: real, not a link" test -d $T/src/bin/ls -a ! -L $T/src/bin/ls
check "  ...with a link to each entry of the component" test "$(readlink $T/src/bin/ls/ls.1)" = "$R/pkgs/core/ls/ls.1"
check "  ...and a shim Makefile of its own" test -f $T/src/bin/ls/Makefile -a ! -L $T/src/bin/ls/Makefile
check "  ...that names its label" grep -q "^LABEL=.//pkgs/core/ls" $T/src/bin/ls/Makefile
check "  ...and writes nothing into the monorepo" test ! -e $R/pkgs/core/ls/Makefile
check "an unrelated sibling directory is a component on its own" test -f $T/src/bin/cat/Makefile -a -e $T/src/bin/cat/cat.c
check "a directory split over two places is a real directory" test -d $T/src/usr.bin/m -a ! -L $T/src/usr.bin/m
check "  ...with a link per file" test -e $T/src/usr.bin/m/a.c -a -e $T/src/usr.bin/m/b.c
check "a renamed file is linked under its old name" test "$(readlink $T/src/bin/r/old.c)" = "$R/pkgs/core/r/new.c"
check "a file no longer in the tree is skipped" test ! -e $T/src/bin/gone
check "no dangling links in the src view" test -z "$(find $T/src -xtype l)"
check "ports: provenance maps an old origin to its new category" test "$(readlink $T/ports/misc/foo/BUILD.bazel)" = "$R/pkgs/libs/foo/BUILD.bazel"
check "ports: its shim builds the port package" grep -q "build .{LABEL}:pkg" $T/ports/misc/foo/Makefile
check "ports: a native import is found by its SOURCE.json origin" test -e $T/ports/devel/git/BUILD.bazel
check "ports: ... or by the origin in its BUILD file" test "$(readlink $T/ports/net/oldport/BUILD.bazel)" = "$R/pkgs/net/old/BUILD.bazel"
check "no dangling links in the ports view" test -z "$(find $T/ports -xtype l)"

check "the view's top level has a Makefile with the world targets" grep -q "^all buildworld world:" $T/src/Makefile
check "the ports top level has a Makefile" test -f $T/ports/Makefile
# --as: read one root, link into another (an installer builds in a target root and links to the installed path)
"$here/mkviews.sh" --root $R --as /opt/daemonarchy --src $T/asrc >/dev/null 2>&1
check "--as: links point at the installed path" test "$(readlink $T/asrc/bin/ls/ls.c)" = "/opt/daemonarchy/pkgs/core/ls/ls.c"
check "--as: the shim's MONOREPO is the installed path" grep -q "^MONOREPO?=.*/opt/daemonarchy" $T/asrc/bin/ls/Makefile
# the shim run by a real make, with a recording stand-in for bazel
mkdir -p $T/bin; printf '#!/bin/sh\necho "bazel $*" >> %s/calls\n' $T/bin > $T/bin/bazel; chmod +x $T/bin/bazel
if command -v make >/dev/null 2>&1; then
  ( cd $T/src/bin/ls && MONOREPO=$R BAZEL=$T/bin/bazel make >/dev/null 2>&1 )
  check "make in a component directory runs bazel build on its label" grep -q "^bazel build //pkgs/core/ls:all" $T/bin/calls
  ( cd $T/src/bin/ls && MONOREPO=$R BAZEL=$T/bin/bazel make test >/dev/null 2>&1 )
  check "make test runs bazel test" grep -q "^bazel test //pkgs/core/ls:all" $T/bin/calls
fi

mkdir -p $T/mine; echo precious > $T/mine/file
check "refuses a directory that is not empty and not a view" sh -c "! $here/mkviews.sh --root $R --src $T/mine 2>/dev/null"
check "  ...and leaves it alone" test "$(cat $T/mine/file)" = precious
echo stale > $T/src/stale-marker-test; rm -f $T/src/stale-marker-test
"$here/mkviews.sh" --root $R --src $T/src >/dev/null 2>&1
check "rebuilds over its own previous view" test -e $T/src/bin/ls/ls.c
check "  ...leaving no temporary directories behind" test -z "$(ls -d $T/src.new.* $T/src.old.* 2>/dev/null)"
check "needs a destination" sh -c "! $here/mkviews.sh --root $R 2>/dev/null"

# smoke test on the real tree
REAL=$(cd "$here/../.." && pwd)
if [ -d "$REAL/build/fetch/provenance" ]; then
  "$here/mkviews.sh" --root "$REAL" --src $T/rsrc --ports $T/rports >$T/rlog 2>&1
  check "real tree: src view has no dangling links" test -z "$(find $T/rsrc -xtype l)"
  check "real tree: ports view has no dangling links" test -z "$(find $T/rports -xtype l)"
  check "real tree: bin/ls is a component directory of pkgs/core/ls" test "$(readlink $T/rsrc/bin/ls/BUILD.bazel)" = "$REAL/pkgs/core/ls/BUILD.bazel"
  check "real tree: bin/ls has its shim" test -f $T/rsrc/bin/ls/Makefile
  check "real tree: ftp/curl is present" test -e $T/rports/ftp/curl/BUILD.bazel
fi
[ $fail = 0 ] && echo PASS || { echo FAILED; exit 1; }
