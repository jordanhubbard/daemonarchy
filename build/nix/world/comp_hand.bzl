"""Install layouts of the components nix/gen-components.py cannot derive (Makefiles that name the program by PROGNAME, by
subdirectory, or by the directory shared by several programs), read by hand. Not generated: nix/gen-components.py leaves it alone."""

_EFI = "boot"

COMPONENTS = [
    # usr.sbin/virtual_oss: SUBDIR=virtual_oss_cmd virtual_oss virtual_bt_speaker, one PROG and MAN=${PROG}.8 in each.
    {
        "dir": "usr.sbin/virtual_oss",
        "files": {
            "//pkgs/containers/virtual_oss:virtual_oss": "usr/sbin:555",
            "//pkgs/containers/virtual_oss:virtual_oss_cmd": "usr/sbin:555",
            "//pkgs/containers/virtual_oss:virtual_bt_speaker": "usr/sbin:555",
        },
        "man": [
            "//pkgs/containers/virtual_oss:virtual_oss/virtual_oss.8",
            "//pkgs/containers/virtual_oss:virtual_oss_cmd/virtual_oss_cmd.8",
            "//pkgs/containers/virtual_oss:virtual_bt_speaker/virtual_bt_speaker.8",
        ],
    },
]
