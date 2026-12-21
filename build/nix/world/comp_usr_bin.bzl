"""Install layouts of the usr.bin/ components, drafted by nix/gen-components.py from their Makefiles and settled by hand."""
COMPONENTS = [
    {
        "dir": "usr.bin/clang/clang-tblgen",
        "files": {
            "//pkgs/dev/clang/clang-tblgen:clang-tblgen": "usr/bin:555",
        },
    },
    {
        "dir": "usr.bin/clang/lldb-tblgen",
        "files": {
            "//pkgs/dev/clang/lldb-tblgen:lldb-tblgen": "usr/bin:555",
        },
    },
    {
        "dir": "usr.bin/clang/llvm-min-tblgen",
        "files": {
            "//pkgs/dev/clang/llvm-min-tblgen:llvm-min-tblgen": "usr/bin:555",
        },
    },
    {
        "dir": "usr.bin/clang/llvm-tblgen",
        "files": {
            "//pkgs/dev/clang/llvm-tblgen:llvm-tblgen": "usr/bin:555",
        },
    },
    {
        "dir": "usr.bin/printf",
        "files": {
            "//pkgs/core/printf:printf": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/printf:printf.1",
        ],
    },
    {
        "dir": "usr.bin/rpcgen",
        "files": {
            "//pkgs/core/rpcgen:rpcgen": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/rpcgen:rpcgen.1",
        ],
    },
]
