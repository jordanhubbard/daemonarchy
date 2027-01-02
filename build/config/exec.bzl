"""The exec transition of native FreeBSD builds: cfg = "exec" is the target configuration itself.

Every farm build runs on a worker of the CPU being built, yet Bazel's own exec transition still makes a second configuration for
every genrule tool, toolbox program, kernel-module tool and recipe build tool.  The output directory of that configuration is part
of every command line, so the tool and everything it links (libc, libcrypto, clang ...) were compiled again.  .bazelrc selects
this transition for --config=freebsd with --experimental_exec_config: it changes no option, so a tool and the same program built as
a target are one set of actions and one set of cache entries.

Two Bazel 9.3.3 behaviours this depends on (check both on a Bazel upgrade, with `bazel config`):
  * after the transition Bazel sets platforms to the execution platform and platform_suffix to "exec", and because the transition
    returns the options it was given, both land on the target configuration as well.  .bazelrc therefore passes
    --platform_suffix=exec, so that the output directory (bazel-out/<cpu>-fastbuild-exec) is the same however analysis is ordered.
  * for the same reason --platforms cannot differ from --host_platform: the target platform is replaced by the host's.  The
    C toolchains (build/toolchain/toolchains.bzl) are native only, so no cross build is lost, but it is no longer refused.
"""

def _impl(settings, attr):
    return {}

native_exec_transition = transition(implementation = _impl, inputs = [], outputs = [])
