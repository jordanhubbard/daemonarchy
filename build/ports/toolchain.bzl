"""The build tools a port's build runs, as ports (BAZEL-PORTS-001 step 2).

A tool is a port built by Bazel like any other: its package contents are put on PATH (and its libraries on
LD_LIBRARY_PATH) of the build action, in a root of their own that does not feed the compiler's include and
library paths. The build then needs only the FreeBSD base: no host gmake, cmake, ninja, meson, python or cargo.

Ports are named here once converted. A build system whose tools are all listed is "hermetic": its actions run
with the FreeBSD base PATH only (BASE_ENV) and a missing tool is an error. For the others (cmake, meson,
python_pep517, cargo) the action still sees the --action_env PATH and the driver logs every host tool it uses
("note: host tool ..."); move the build system into HERMETIC when its tools are converted.
"""

# build system (the `system` attribute of port_build) -> tool ports
TOOLCHAIN = {
    "stage": [],
    "make": ["//pkgs/devel/gmake:pkg"],
    "gnu_configure": ["//pkgs/devel/gmake:pkg"],
    "cmake": [],
    "meson": [],
    "python_pep517": [],
    "python_distutils": [],
    "go": [],
    "qmake": ["//pkgs/devel/gmake:pkg"],
    "perl_mm": ["//pkgs/devel/gmake:pkg"],
    "cargo": [],
}

# What a build system takes from the worker when no toolchain port provides it (the host_packages of every port of that system).
HOST_PACKAGES = {
    "cargo": ["rust"],  # cargo and rustc from the PATH of the action
}

def toolchain_for(system):
    return TOOLCHAIN.get(system, [])

# Build systems whose tools are all toolchain ports (none yet: perl, python3.12 and m4 are still host tools).
# meson, python, cargo) from the host PATH of the action; the driver says so in the log when it does.
HERMETIC = []

def hermetic(system):
    return system in HERMETIC

# The FreeBSD base PATH: what an action sees when every tool of its build system is a toolchain port.
BASE_ENV = {"PATH": "/usr/bin:/bin:/usr/sbin:/sbin"}

# The plist checker is C++ (//build/tools:nixtool plist). The PEP 517 installer (driver/pyinstall.py) runs only for python_pep517 ports,
# on the python312 those ports build with.
