"""Install layouts of the bin/ components, drafted by nix/gen-components.py from their Makefiles and settled by hand."""
COMPONENTS = [
    {
        "dir": "bin/echo",
        "files": {
            "//pkgs/core/echo:echo": "bin:555",
        },
        "man": [
            "//pkgs/core/echo:echo.1",
        ],
    },
]
