"""Install layouts of the components nix/gen-components.py cannot derive (Makefiles that name the program by PROGNAME, by
subdirectory, or by the directory shared by several programs), read by hand. Not generated: nix/gen-components.py leaves it alone."""

_EFI = "boot"

# The games of extensions/games and the entry file each one names in its manifest.
_GAMES = {
    "chompers": "game.lua",
    "fishtank": "fishtank.lua",
    "hordeshot": "game.lua",
    "rockdrift": "game.lua",
    "shatter": "game.lua",
    "stackfall": "game.lua",
    "volley": "game.lua",
    "wyrm": "game.lua",
}

_GAME_FILES = {
    "//system/extensions:daemonarchy-games": "usr/bin:555",
    "//extensions/games:index.json": "usr/local/share/daemonarchy-games:444",
}

[
    _GAME_FILES.update({
        "//extensions/games:%s/%s" % (game, entry): "usr/local/share/daemonarchy-games/%s:444" % game,
        "//extensions/games:%s/manifest.json" % game: "usr/local/share/daemonarchy-games/%s:444" % game,
    })
    for game, entry in _GAMES.items()
]

COMPONENTS = [
    # system/installer-ui: the installer's screens and sound player, and the cue script the player loads (without it every cue is silent).
    {
        "dir": "system/installer-ui",
        "files": {
            "//system/installer-ui:charm_cli": "usr/bin:555",
            "//system/installer-ui:debug_events": "usr/bin:555",
            "//system/installer-ui:progress_dashboard": "usr/bin:555",
            "//system/installer-ui:progress_model_cli": "usr/bin:555",
            "//system/installer-ui:sound_player": "usr/bin:555",
            "//system/installer-ui:sound-cues.lua": "usr/local/share/daemonarchy-installer:444",
        },
    },
    {
        "dir": "usr.sbin/daemonarchy-trace",
        "files": {
            "//pkgs/sysutils/daemonarchy-trace:daemonarchy-trace": "usr/sbin:555",
        },
    },
    {
        "dir": "usr.sbin/daemonarchy-net",
        "files": {
            "//pkgs/net/daemonarchy-net:daemonarchy-net": "usr/sbin:555",
        },
    },
    {
        "dir": "usr.sbin/daemonarchy-rescue",
        "files": {
            "//pkgs/sysutils/daemonarchy-rescue:daemonarchy-rescue": "usr/sbin:555",
        },
    },
    {
        "dir": "usr.sbin/daemonarchy-debug",
        "files": {
            "//pkgs/sysutils/daemonarchy-debug:daemonarchy-debug": "usr/sbin:555",
        },
    },
    # share/man/Makefile target makedb: usr/share/man/mandoc.db, the index makewhatis writes over the installed man tree. The
    # man_db rule's output is a DESTDIR tree, so it is staged the way the data_install trees are.
    {
        "dir": "pkgs/core/data/share_man_db",
        "tests_tree": "//pkgs/core/data:share_man_db",
        "tests_dir": ".",
    },
    # usr.bin/gh-bc/Makefile: PROG=gh-bc, PROGNAME=bc, LINKS=${BINDIR}/bc ${BINDIR}/dc (the man pages are copies of
    # contrib/bc/manuals chosen by NLS and are not packaged).
    {
        "dir": "usr.bin/gh-bc",
        "files": {"//pkgs/devel/gh-bc:bc": "usr/bin:555"},
        "links": ["usr/bin/dc:usr/bin/bc"],
    },
    # usr.bin/bmake/Makefile.inc: installed as /usr/bin/bmake (and bmake.1) so third-party builds that invoke bmake directly have it,
    # while /usr/bin/make is unambiguously owned by //pkgs/core/shims (the C++ make shim over Bazel and farmd).
    {
        "dir": "usr.bin/bmake",
        "files": {"//pkgs/devel/bmake:make": "usr/bin:555"},
        "man": ["//pkgs/toolchain/bmake:make.1"],
        "renames": {
            "make": "bmake",
            "make.1": "bmake.1",
        },
    },
    # usr.sbin/virtual_oss: SUBDIR=virtual_oss_cmd virtual_oss virtual_bt_speaker, one PROG and MAN=${PROG}.8 in each.
    {
        "dir": "usr.sbin/virtual_oss",
        "files": {
            "//pkgs/emulators/virtual_oss:virtual_oss": "usr/sbin:555",
            "//pkgs/emulators/virtual_oss:virtual_oss_cmd": "usr/sbin:555",
            "//pkgs/emulators/virtual_oss:virtual_bt_speaker": "usr/sbin:555",
        },
        "man": [
            "//pkgs/emulators/virtual_oss:virtual_oss/virtual_oss.8",
            "//pkgs/emulators/virtual_oss:virtual_oss_cmd/virtual_oss_cmd.8",
            "//pkgs/emulators/virtual_oss:virtual_bt_speaker/virtual_bt_speaker.8",
        ],
    },
    # pkgs/sysutils/daemonarchy-pkg/dnix: the package manager over the Nix/DIST-001 client. daemonarchy-pkg is also run as pkg (the pkg(8)
    # compatible subset); the helper runs an approved plan as root and is called by the window and by doas; dnix is the low-level client.
    {
        "dir": "pkgs/sysutils/daemonarchy-pkg/dnix",
        "files": {
            "//pkgs/sysutils/daemonarchy-pkg/dnix:daemonarchy-pkg": "usr/bin:555",
            "//pkgs/sysutils/daemonarchy-pkg/dnix:daemonarchy-pkg-helper": "usr/libexec:555",
            "//pkgs/sysutils/daemonarchy-pkg/dnix:dnix_cli": "usr/bin:555",
        },
        "symlinks": [
            "usr/bin/pkg:daemonarchy-pkg",
            "usr/bin/dnix:dnix_cli",
        ],
    },
    # pkgs/sysutils/daemonarchy-first-boot: the clock floor and the installer's one-time answers, run by its rc.d glue before ntpd and LOGIN.
    {
        "dir": "pkgs/sysutils/daemonarchy-first-boot",
        "files": {
            "//pkgs/sysutils/daemonarchy-first-boot:daemonarchy-first-boot": "usr/sbin:555",
            "//pkgs/sysutils/daemonarchy-first-boot:rc.d/daemonarchy_first_boot": "etc/rc.d:555",
        },
    },
    # pkgs/sysutils/daemonarchy-install: the installer engine in C++ (INSTALL-001 stage F): plan, install, interactive, migrate-source and
    # compat-links over dnix. It is run as root from the installer medium (docs/roadmap/nix-installer.md).
    {
        "dir": "pkgs/sysutils/daemonarchy-install",
        "files": {"//pkgs/sysutils/daemonarchy-install:daemonarchy-install": "usr/sbin:555"},
    },
    # extensions/games: the arcade games (sealed Lua plugins, extension API 2.0) under /usr/local/share/daemonarchy-games, and daemonarchy-games,
    # their launcher (system/extensions: `daemonarchy-games [ID]`, no feed or network). The rule tests of each game are not installed.
    {
        "dir": "extensions/games",
        "files": _GAME_FILES,
    },
]
