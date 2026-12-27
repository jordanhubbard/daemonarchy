"""Install layouts of the bin/ components, drafted by nix/gen-components.py from their Makefiles and settled by hand."""
COMPONENTS = [
    {
        "dir": "bin/cat",
        "files": {
            "//pkgs/core/cat:cat": "bin:555",
        },
        "man": [
            "//pkgs/core/cat:cat.1",
        ],
    },
    {
        "dir": "bin/chflags",
        "files": {
            "//pkgs/sysutils/chflags:chflags": "bin:555",
        },
        "man": [
            "//pkgs/sysutils/chflags:chflags.1",
        ],
    },
    {
        "dir": "bin/chio",
        "files": {
            "//pkgs/sysutils/chio:chio": "bin:555",
        },
        "man": [
            "//pkgs/sysutils/chio:chio.1",
        ],
    },
    {
        "dir": "bin/chmod",
        "files": {
            "//pkgs/core/chmod:chmod": "bin:555",
        },
        "man": [
            "//pkgs/core/chmod:chmod.1",
        ],
    },
    {
        "dir": "bin/cp",
        "files": {
            "//pkgs/core/cp:cp": "bin:555",
        },
        "man": [
            "//pkgs/core/cp:cp.1",
        ],
    },
    {
        "dir": "bin/cpuset",
        "files": {
            "//pkgs/sysutils/cpuset:cpuset": "bin:555",
        },
        "man": [
            "//pkgs/sysutils/cpuset:cpuset.1",
        ],
        "symlinks": [
            "usr/bin/cpuset:../../bin/cpuset",
        ],
    },
    {
        "dir": "bin/csh",
        "files": {
            "//pkgs/shells/csh:csh": "bin:555",
            "//pkgs/shells/csh:csh.cshrc": "etc:644",
            "//pkgs/shells/csh:csh.login": "etc:644",
            "//pkgs/shells/csh:csh.logout": "etc:644",
            "//pkgs/shells/csh:dot.cshrc": "root:644",
            "//pkgs/shells/csh:dot.login": "root:644",
            "//pkgs/shells/tcsh:complete.tcsh": "usr/share/examples/tcsh:444",
            "//pkgs/shells/tcsh:csh-mode.el": "usr/share/examples/tcsh:444",
        },
        "renames": {"dot.cshrc": ".cshrc", "dot.login": ".login"},
        "man": [
            "//build/nix/world:csh.1",
        ],
        "mlinks": [
            "csh.1 tcsh.1",
        ],
        "links": [
            "bin/tcsh:bin/csh",
        ],
    },
    {
        "dir": "bin/date",
        "files": {
            "//pkgs/core/date:date": "bin:555",
        },
        "man": [
            "//pkgs/core/date:date.1",
        ],
    },
    {
        "dir": "bin/dd",
        "files": {
            "//pkgs/core/dd:dd": "bin:555",
        },
        "man": [
            "//pkgs/core/dd:dd.1",
        ],
    },
    {
        "dir": "bin/df",
        "files": {
            "//pkgs/core/df:df": "bin:555",
        },
        "man": [
            "//pkgs/core/df:df.1",
        ],
    },
    {
        "dir": "bin/domainname",
        "files": {
            "//pkgs/sysutils/domainname:domainname": "bin:555",
        },
        "man": [
            "//pkgs/sysutils/domainname:domainname.1",
        ],
    },
    {
        "dir": "bin/echo",
        "files": {
            "//pkgs/core/echo:echo": "bin:555",
        },
        "man": [
            "//pkgs/core/echo:echo.1",
        ],
    },
    {
        "dir": "bin/ed",
        "files": {
            "//pkgs/editors/ed:ed": "bin:555",
        },
        "man": [
            "//pkgs/editors/ed:ed.1",
        ],
        "mlinks": [
            "ed.1 red.1",
        ],
        "links": [
            "bin/red:bin/ed",
        ],
    },
    {
        "dir": "bin/expr",
        "files": {
            "//pkgs/core/expr:expr": "bin:555",
        },
        "man": [
            "//pkgs/core/expr:expr.1",
        ],
    },
    {
        "dir": "bin/freebsd-version",
        "files": {
            "//pkgs/sysutils/freebsd-version:freebsd-version": "bin:555",
        },
        "renames": {"freebsd-version.sh": "freebsd-version"},
        "man": [
            "//pkgs/sysutils/freebsd-version:freebsd-version.1",
        ],
    },
    {
        "dir": "bin/getfacl",
        "files": {
            "//pkgs/filesystems/getfacl:getfacl": "bin:555",
        },
        "man": [
            "//pkgs/filesystems/getfacl:getfacl.1",
        ],
    },
    {
        "dir": "bin/hostname",
        "files": {
            "//pkgs/core/hostname:hostname": "bin:555",
        },
        "man": [
            "//pkgs/core/hostname:hostname.1",
        ],
    },
    {
        "dir": "bin/kenv",
        "files": {
            "//pkgs/boot/kenv:kenv": "bin:555",
        },
        "man": [
            "//pkgs/boot/kenv:kenv.1",
        ],
    },
    {
        "dir": "bin/kill",
        "files": {
            "//pkgs/core/kill:kill": "bin:555",
        },
        "man": [
            "//pkgs/core/kill:kill.1",
        ],
    },
    {
        "dir": "bin/ln",
        "files": {
            "//pkgs/core/ln:ln": "bin:555",
        },
        "man": [
            "//pkgs/core/ln:ln.1",
            "//pkgs/core/ln:symlink.7",
        ],
        "mlinks": [
            "ln.1 link.1",
        ],
        "links": [
            "bin/link:bin/ln",
        ],
    },
    {
        "dir": "bin/ls",
        "files": {
            "//pkgs/core/ls:ls": "bin:555",
        },
        "man": [
            "//pkgs/core/ls:ls.1",
        ],
    },
    {
        "dir": "bin/mkdir",
        "files": {
            "//pkgs/core/mkdir:mkdir": "bin:555",
        },
        "man": [
            "//pkgs/core/mkdir:mkdir.1",
        ],
    },
    {
        "dir": "bin/mv",
        "files": {
            "//pkgs/core/mv:mv": "bin:555",
        },
        "man": [
            "//pkgs/core/mv:mv.1",
        ],
    },
    {
        "dir": "bin/nproc",
        "files": {
            "//pkgs/core/nproc:nproc": "bin:555",
        },
        "man": [
            "//pkgs/core/nproc:nproc.1",
        ],
    },
    {
        "dir": "bin/pax",
        "files": {
            "//pkgs/archivers/pax:pax": "bin:555",
        },
        "man": [
            "//pkgs/archivers/pax:pax.1",
        ],
    },
    {
        "dir": "bin/pkill",
        "files": {
            "//pkgs/sysutils/pkill:pkill": "bin:555",
        },
        "man": [
            "//pkgs/sysutils/pkill:pkill.1",
        ],
        "mlinks": [
            "pkill.1 pgrep.1",
        ],
        "links": [
            "bin/pgrep:bin/pkill",
        ],
        "symlinks": [
            "usr/bin/pkill:../../bin/pkill",
            "usr/bin/pgrep:../../bin/pgrep",
        ],
    },
    {
        "dir": "bin/pkill/tests",
        "tests": ["//pkgs/sysutils/pkill/tests:install", "//pkgs/sysutils/pkill/tests:data", "usr/tests/bin/pkill"],
    },
    {
        "dir": "bin/ps",
        "files": {
            "//pkgs/sysutils/ps:ps": "bin:555",
        },
        "man": [
            "//pkgs/sysutils/ps:ps.1",
        ],
    },
    {
        "dir": "bin/pwait",
        "files": {
            "//pkgs/sysutils/pwait:pwait": "bin:555",
        },
        "man": [
            "//pkgs/sysutils/pwait:pwait.1",
        ],
    },
    {
        "dir": "bin/pwait/tests",
        "tests": ["//pkgs/sysutils/pwait/tests:install", "//pkgs/sysutils/pwait/tests:data", "usr/tests/bin/pwait"],
    },
    {
        "dir": "bin/pwd",
        "files": {
            "//pkgs/core/pwd:pwd": "bin:555",
        },
        "man": [
            "//pkgs/core/pwd:pwd.1",
        ],
    },
    {
        "dir": "bin/realpath",
        "files": {
            "//pkgs/core/realpath:realpath": "bin:555",
        },
        "man": [
            "//pkgs/core/realpath:realpath.1",
        ],
    },
    {
        "dir": "bin/rm",
        "files": {
            "//pkgs/core/rm:rm": "bin:555",
        },
        "man": [
            "//pkgs/core/rm:rm.1",
        ],
        "mlinks": [
            "rm.1 unlink.1",
        ],
        "links": [
            "bin/unlink:bin/rm",
        ],
    },
    {
        "dir": "bin/rmdir",
        "files": {
            "//pkgs/core/rmdir:rmdir": "bin:555",
        },
        "man": [
            "//pkgs/core/rmdir:rmdir.1",
        ],
    },
    {
        "dir": "bin/setfacl",
        "files": {
            "//pkgs/filesystems/setfacl:setfacl": "bin:555",
        },
        "man": [
            "//pkgs/filesystems/setfacl:setfacl.1",
        ],
    },
    {
        "dir": "bin/sh",
        "files": {
            "//pkgs/shells/sh:dot.profile": "root:644",
            "//pkgs/shells/sh:dot.shrc": "root:644",
            "//pkgs/shells/sh:profile": "etc:644",
            "//pkgs/shells/sh:sh": "bin:555",
        },
        "renames": {"dot.profile": ".profile", "dot.shrc": ".shrc"},
        "man": [
            "//pkgs/shells/sh:sh.1",
        ],
    },
    {
        "dir": "bin/sleep",
        "files": {
            "//pkgs/core/sleep:sleep": "bin:555",
        },
        "man": [
            "//pkgs/core/sleep:sleep.1",
        ],
    },
    {
        "dir": "bin/stty",
        "files": {
            "//pkgs/core/stty:stty": "bin:555",
        },
        "man": [
            "//pkgs/core/stty:stty.1",
        ],
    },
    {
        "dir": "bin/sync",
        "files": {
            "//pkgs/core/sync:sync": "bin:555",
        },
        "man": [
            "//pkgs/core/sync:sync.8",
        ],
    },
    {
        "dir": "bin/test",
        "files": {
            "//pkgs/core/test:test": "bin:555",
        },
        "man": [
            "//pkgs/core/test:test.1",
        ],
        "mlinks": [
            "test.1 [.1",
        ],
        "links": [
            "bin/[:bin/test",
        ],
    },
    {
        "dir": "bin/timeout",
        "files": {
            "//pkgs/core/timeout:timeout": "bin:555",
        },
        "man": [
            "//pkgs/core/timeout:timeout.1",
        ],
        "symlinks": [
            "usr/bin/timeout:../../bin/timeout",
        ],
    },
    {
        "dir": "bin/uuidgen",
        "files": {
            "//pkgs/core/uuidgen:uuidgen": "bin:555",
        },
        "man": [
            "//pkgs/core/uuidgen:uuidgen.1",
        ],
    },
]
