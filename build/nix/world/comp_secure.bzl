"""Install layouts of the secure/ components, drafted by nix/gen-components.py from their Makefiles and settled by hand."""
COMPONENTS = [
    # review: includes ${.CURDIR:H:H:H}/lib/Makefile.inc
    {
        "dir": "secure/lib/libssh",
        "files": {
            "//pkgs/security/libssh:libprivatessh.so.5": "usr/lib:444",
        },
        "symlinks": [
            "usr/lib/libprivatessh.so:libprivatessh.so.5",
        ],
    },
    # review: MANDIR set
    # review: includes ${.CURDIR:H:H:H}/lib/Makefile.inc
    {
        "dir": "secure/lib/libssl",
        "files": {
            "//pkgs/security/libssl:libssl.so.35": "usr/lib:444",
        },
        "symlinks": [
            "usr/lib/libssl.so:libssl.so.35",
        ],
    },
]
