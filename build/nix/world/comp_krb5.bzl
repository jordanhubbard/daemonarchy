"""Install layouts of the krb5/ components, drafted by nix/gen-components.py from their Makefiles and settled by hand."""
COMPONENTS = [
    # review: INCS profile.h not found (generated?)
    {
        "dir": "krb5/include",
        "files": {
            "//pkgs/security/krb5-src:src/include/gssapi.h": "usr/include:444",
            "//pkgs/security/krb5-src:src/include/kdb.h": "usr/include:444",
            "//pkgs/security/krb5-src:src/include/krad.h": "usr/include:444",
            "//pkgs/security/krb5-src:src/include/krb5.h": "usr/include:444",
        },
    },
    {
        "dir": "krb5/lib/crypto",
        "files": {
            "//pkgs/security/krb5/lib/crypto:libk5crypto.so.122": "usr/lib:444",
        },
        "symlinks": [
            "usr/lib/libk5crypto.so:libk5crypto.so.122",
        ],
    },
    # review: INCS token ${GENI}
    {
        "dir": "krb5/lib/gssapi",
        "files": {
            "//pkgs/security/krb5/lib/gssapi:libgssapi_krb5.so.122": "usr/lib:444",
        },
        "symlinks": [
            "usr/lib/libgssapi_krb5.so:libgssapi_krb5.so.122",
        ],
    },
    # review: INCS token ${GENI}
    {
        "dir": "krb5/lib/kadm5clnt",
        "files": {
            "//pkgs/security/krb5-src:src/lib/kadm5/admin.h": "usr/include/kadm5:444",
            "//pkgs/security/krb5/lib/kadm5clnt:libkadm5clnt_mit.so.122": "usr/lib:444",
        },
        "symlinks": [
            "usr/lib/libkadm5clnt_mit.so:libkadm5clnt_mit.so.122",
        ],
    },
    {
        "dir": "krb5/lib/krb5",
        "files": {
            "//pkgs/security/krb5/lib/krb5:libkrb5.so.122": "usr/lib:444",
        },
        "symlinks": [
            "usr/lib/libkrb5.so:libkrb5.so.122",
        ],
    },
    {
        "dir": "krb5/lib/rpc",
        "files": {
            "//pkgs/security/krb5/lib/rpc:libgssrpc.so.122": "usr/lib:444",
        },
        "symlinks": [
            "usr/lib/libgssrpc.so:libgssrpc.so.122",
        ],
    },
    # review: script compile_et not found
    {
        "dir": "krb5/util/compile_et",
        "man": [
            "//pkgs/security/krb5-src:src/util/et/compile_et.1",
        ],
    },
    {
        "dir": "krb5/util/et",
        "files": {
            "//pkgs/security/krb5-src:src/util/et/com_err.h": "usr/include:444",
            "//pkgs/security/krb5/util/et:libcom_err.so.122": "usr/lib:444",
        },
        "man": [
            "//pkgs/security/krb5-src:src/util/et/com_err.3",
        ],
        "symlinks": [
            "usr/lib/libcom_err.so:libcom_err.so.122",
        ],
    },
    {
        "dir": "krb5/util/support",
        "files": {
            "//pkgs/security/krb5/util/support:libkrb5support.so.122": "usr/lib:444",
        },
        "symlinks": [
            "usr/lib/libkrb5support.so:libkrb5support.so.122",
        ],
    },
]
