"""Install layouts of the stand/ components: the amd64 UEFI loader (pkgs/boot/stand), its Lua files and defaults, with the Daemonarchy brand and verified-boot hook."""
COMPONENTS = [
    {
        "dir": "stand/efi/loader",
        "files": {
            "//pkgs/boot/stand/efi/loader:loader.efi": "boot:444",
            "//pkgs/boot/stand/efi/loader:loader.help.efi": "boot:444",
        },
    },
    {
        "dir": "stand/lua",
        "files": {
            "//pkgs/boot/stand/lua:" + f + ".lua": "boot/lua:444"
            for f in ["boottrace", "cli", "color", "config", "core", "drawer", "gfx-beastie", "gfx-beastiebw", "gfx-fbsdbw", "gfx-install", "gfx-orb", "gfx-orbbw", "hook", "loader", "menu", "netdebug", "password", "screen", "splash"]
        } | {
            "//secureboot:brand-daemonarchy.lua": "boot/lua:444",
            "//secureboot:boot/local.lua": "boot/lua:444",
        },
        "man": [
            "//pkgs/boot/stand/lua:" + f
            for f in ["cli.lua.8", "color.lua.8", "config.lua.8", "core.lua.8", "drawer.lua.8", "gfx.lua.8", "hook.lua.8", "loader.lua.8", "menu.lua.8", "password.lua.8", "screen.lua.8", "splash.lua.8", "loader.conf.lua.5"]
        ],
    },
    {
        "dir": "stand/defaults",
        "files": {
            "//pkgs/boot/stand/defaults:loader.conf": "boot/defaults:444",
        },
        "man": [
            "//pkgs/boot/stand/defaults:loader.conf.5",
        ],
    },
]
