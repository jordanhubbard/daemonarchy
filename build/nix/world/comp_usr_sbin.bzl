"""Install layouts of the usr.sbin/ components, drafted by nix/gen-components.py from their Makefiles and settled by hand."""
COMPONENTS = [
    {
        "dir": "usr.sbin/rpc.umntall",
        "files": {
            "//pkgs/net/rpc.umntall:rpc.umntall": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/rpc.umntall:rpc.umntall.8",
        ],
    },
    {
        "dir": "usr.sbin/rpc.yppasswdd",
        "files": {
            "//pkgs/net/rpc.yppasswdd:rpc.yppasswdd": "usr/sbin:555",
            "//pkgs/net/rpc.yppasswdd:yppwupdate": "usr/libexec:555",
        },
        "man": [
            "//pkgs/net/rpc.yppasswdd:rpc.yppasswdd.8",
        ],
    },
    {
        "dir": "usr.sbin/rtsold",
        "files": {
            "//pkgs/net/rtsold:rtsold": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/rtsold:rtsold.8",
        ],
        "mlinks": [
            "rtsold.8 rtsol.8",
        ],
    },
]
