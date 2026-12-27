#!/bin/sh
# The stage-1 toolchain (--//build/sysroot:native_cc): the clang, lld and llvm binutils built from this tree, staged by
# native_cc_tools (native.bzl). Bazel runs this file as the compiler, linker, archiver, nm, objdump and strip of the C toolchain,
# by the names native_cc.sh, native_ar, native_ranlib, native_nm, native_objdump and native_strip (the last ones are links to this file).
# The kernel and the genrules use the same file as native_ld (ld.lld), native_objcopy, native_size and native_cpp (the
# driver in its cpp mode, which is what /usr/bin/cpp of the installed system is).
# The action's inputs hold exactly one such tree; its configuration directory is not known here, so find it from the
# execution root: the current directory, or, when this file is run by an absolute path from another directory (kgen.sh),
# the directory above build/toolchain.
root=.
case "$0" in
/*) root="${0%/build/toolchain/*}" ;;
esac
d=$(cd "$root" && for t in bazel-out/*/bin/build/toolchain/native_tools; do
  [ -x "$t/bin/clang" ] && cd "$t" && pwd && break
done)
LD_LIBRARY_PATH="$d/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export LD_LIBRARY_PATH
case "${0##*/}" in
native_ar) exec "$d/bin/llvm-ar" "$@" ;;
native_ranlib) exec "$d/bin/llvm-ranlib" "$@" ;;
native_nm) exec "$d/bin/llvm-nm" "$@" ;;
native_objdump) exec "$d/bin/llvm-objdump" "$@" ;;
native_strip) exec "$d/bin/llvm-strip" "$@" ;;
native_ld) exec "$d/bin/ld.lld" "$@" ;;
native_objcopy) exec "$d/bin/llvm-objcopy" "$@" ;;
native_size) exec "$d/bin/llvm-size" "$@" ;;
native_cpp) exec "$d/bin/clang" --driver-mode=cpp -Qunused-arguments "$@" ;;
esac
exec "$d/bin/clang" --ld-path="$d/bin/ld.lld" -Qunused-arguments "$@"
