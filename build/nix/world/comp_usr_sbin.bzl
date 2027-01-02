"""Install layouts of the usr.sbin/ components, drafted by nix/gen-components.py from their Makefiles and settled by hand."""
COMPONENTS = [
    {
        "dir": "usr.sbin/ac",
        "files": {
            "//pkgs/sysutils/ac:ac": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/ac:ac.8",
        ],
    },
    {
        "dir": "usr.sbin/accton",
        "files": {
            "//pkgs/sysutils/accton:accton": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/accton:accton.8",
        ],
    },
    # review: includes ${.CURDIR:H:H}/Makefile.inc
    {
        "dir": "usr.sbin/acpi/acpiconf",
        "files": {
            "//pkgs/sysutils/acpi/acpiconf:acpiconf": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/acpi/acpiconf:acpiconf.8",
        ],
    },
    # review: includes ${.CURDIR:H:H}/Makefile.inc
    {
        "dir": "usr.sbin/acpi/acpidb",
        "files": {
            "//pkgs/sysutils/acpi/acpidb:acpidb": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/acpi/acpidb:acpidb.8",
        ],
    },
    # review: includes ${.CURDIR:H:H}/Makefile.inc
    {
        "dir": "usr.sbin/acpi/acpidump",
        "files": {
            "//pkgs/sysutils/acpi/acpidump:acpidump": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/acpi/acpidump:acpidump.8",
        ],
    },
    # review: includes ${.CURDIR:H:H}/Makefile.inc
    {
        "dir": "usr.sbin/acpi/einj",
        "files": {
            "//pkgs/sysutils/acpi/einj:einj": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/acpi/einj:einj.8",
        ],
    },
    # review: includes ${.CURDIR:H:H}/Makefile.inc
    {
        "dir": "usr.sbin/acpi/iasl",
        "files": {
            "//pkgs/sysutils/acpi/iasl:iasl": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/acpi/iasl:iasl.8",
        ],
    },
    {
        "dir": "usr.sbin/adduser",
        "files": {
            "//pkgs/sysutils/adduser:adduser.sh": "usr/sbin:555",
            "//pkgs/sysutils/adduser:rmuser.sh": "usr/sbin:555",
        },
        "renames": {"adduser.sh": "adduser", "rmuser.sh": "rmuser"},
        "man": [
            "//pkgs/sysutils/adduser:adduser.conf.5",
            "//pkgs/sysutils/adduser:adduser.8",
            "//pkgs/sysutils/adduser:rmuser.8",
        ],
    },
    {
        "dir": "usr.sbin/apm",
        "files": {
            "//pkgs/sysutils/apm:apm": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/apm:apm.8",
        ],
    },
    {
        "dir": "usr.sbin/arp",
        "files": {
            "//pkgs/net/arp:arp": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/arp:arp.4",
            "//pkgs/net/arp:arp.8",
        ],
    },
    {
        "dir": "usr.sbin/audit",
        "files": {
            "//pkgs/security/audit:audit": "usr/sbin:555",
        },
        "man": [
            "//pkgs/security/openbsm:bin/audit/audit.8",
        ],
    },
    {
        "dir": "usr.sbin/auditd",
        "files": {
            "//pkgs/security/auditd:auditd": "usr/sbin:555",
        },
        "man": [
            "//pkgs/security/openbsm:bin/auditd/auditd.8",
            "//pkgs/security/openbsm:man/audit.log.5",
            "//pkgs/security/openbsm:man/audit_class.5",
            "//pkgs/security/openbsm:man/audit_control.5",
            "//pkgs/security/openbsm:man/audit_event.5",
            "//pkgs/security/openbsm:man/audit_user.5",
            "//pkgs/security/openbsm:man/audit_warn.5",
        ],
    },
    {
        "dir": "usr.sbin/auditdistd",
        "files": {
            "//pkgs/security/auditdistd:auditdistd": "usr/sbin:555",
        },
        "man": [
            "//pkgs/security/openbsm:bin/auditdistd/auditdistd.8",
            "//pkgs/security/openbsm:bin/auditdistd/auditdistd.conf.5",
        ],
    },
    {
        "dir": "usr.sbin/auditreduce",
        "files": {
            "//pkgs/security/auditreduce:auditreduce": "usr/sbin:555",
        },
        "man": [
            "//pkgs/security/openbsm:bin/auditreduce/auditreduce.1",
        ],
    },
    {
        "dir": "usr.sbin/authpf",
        "files": {
            "//pkgs/net/authpf:authpf": "usr/sbin:6555",
        },
        "man": [
            "//pkgs/net/pf/authpf:authpf.8",
        ],
        "mlinks": [
            "authpf.8 authpf-noip.8",
        ],
        "links": [
            "usr/sbin/authpf-noip:usr/sbin/authpf",
        ],
    },
    {
        "dir": "usr.sbin/autofs",
        "files": {
            "//pkgs/sysutils/autofs:automountd": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/autofs:automount.8",
            "//pkgs/sysutils/autofs:automountd.8",
            "//pkgs/sysutils/autofs:autounmountd.8",
            "//pkgs/sysutils/autofs:auto_master.5",
        ],
        "links": [
            "usr/sbin/automount:usr/sbin/automountd",
            "usr/sbin/autounmountd:usr/sbin/automountd",
        ],
    },
    # review: includes ${MACHINE_CPUARCH}/Makefile.inc
    {
        "dir": "usr.sbin/bhyve",
        "files": {
            "//pkgs/emulators/bhyve:bhyve": "usr/sbin:555",
        },
        "man": [
            "//pkgs/emulators/bhyve:bhyve.8",
            "//pkgs/emulators/bhyve:bhyve_config.5",
        ],
    },
    {
        "dir": "usr.sbin/bhyve/kbdlayout",
        "files": {
            "//pkgs/emulators/bhyve/kbdlayout:am": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:be": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:be_acc": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:bg_bds": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:bg_phonetic": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:br": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:br_noacc": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:centraleuropean": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:ch": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:ch-fr": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:ch-fr_acc": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:ch_acc": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:ch_macbook_acc": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:cz": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:de": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:de_acc": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:de_noacc": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:default": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:dk": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:dk_macbook": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:ee": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:es": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:es_acc": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:es_dvorak": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:fi": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:fr": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:fr_acc": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:fr_dvorak": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:fr_dvorak_acc": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:fr_macbook": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:gr": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:gr_101_acc": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:gr_elot_acc": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:hr": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:hu_101": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:hu_102": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:is": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:is_acc": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:it": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:jp": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:jp_capsctrl": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:kz_io": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:kz_kst": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:latinamerican": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:latinamerican_acc": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:lt": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:nl": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:no": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:no_dvorak": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:nordic_asus-eee": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:pl_dvorak": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:pt": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:pt_acc": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:ru": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:ru_shift": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:ru_win": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:se": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:si": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:tr": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:tr_f": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:ua": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:ua_shift_alt": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:uk": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:uk_capsctrl": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:uk_dvorak": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:uk_macbook": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:us_dvorak": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:us_dvorakl": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:us_dvorakp": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:us_dvorakr": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:us_dvorakx": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:us_emacs": "usr/share/bhyve/kbdlayout:444",
            "//pkgs/emulators/bhyve/kbdlayout:us_unix": "usr/share/bhyve/kbdlayout:444",
        },
    },
    {
        "dir": "usr.sbin/bhyve/slirp",
        "files": {
            "//pkgs/emulators/bhyve/slirp:bhyve-slirp-helper": "usr/libexec:555",
        },
    },
    # review: includes ${MACHINE_CPUARCH}/Makefile.inc
    {
        "dir": "usr.sbin/bhyvectl",
        "files": {
            "//pkgs/emulators/bhyvectl:bhyvectl": "usr/sbin:555",
        },
        "man": [
            "//pkgs/emulators/bhyvectl:bhyvectl.8",
        ],
    },
    {
        "dir": "usr.sbin/bhyveload",
        "files": {
            "//pkgs/emulators/bhyveload:bhyveload": "usr/sbin:555",
        },
        "man": [
            "//pkgs/emulators/bhyveload:bhyveload.8",
        ],
    },
    {
        "dir": "usr.sbin/binmiscctl",
        "files": {
            "//pkgs/sysutils/binmiscctl:binmiscctl": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/binmiscctl:binmiscctl.8",
        ],
    },
    {
        "dir": "usr.sbin/blacklistctl",
        "files": {
            "//pkgs/security/blacklistctl:blacklistctl": "usr/sbin:555",
        },
        "man": [
            "//pkgs/security/blocklist/bin:blacklistctl.8",
        ],
    },
    {
        "dir": "usr.sbin/blacklistd",
        "files": {
            "//pkgs/security/blacklistd:blacklistd": "usr/sbin:555",
        },
        "man": [
            "//pkgs/security/blocklist/bin:blacklistd.8",
            "//pkgs/security/blocklist/bin:blacklistd.conf.5",
        ],
    },
    {
        "dir": "usr.sbin/blocklistctl",
        "files": {
            "//pkgs/security/blocklistctl:blocklistctl": "usr/sbin:555",
        },
        "man": [
            "//pkgs/security/blocklist/bin:blocklistctl.8",
        ],
    },
    {
        "dir": "usr.sbin/blocklistd",
        "files": {
            "//pkgs/security/blocklistd:blocklistd": "usr/sbin:555",
        },
        "man": [
            "//pkgs/security/blocklist/bin:blocklistd.8",
            "//pkgs/security/blocklist/bin:blocklistd.conf.5",
        ],
    },
    {
        "dir": "usr.sbin/bluetooth/ath3kfw",
        "files": {
            "//pkgs/net/bluetooth-net/ath3kfw:ath3kfw": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/bluetooth-net/ath3kfw:ath3kfw.8",
        ],
    },
    {
        "dir": "usr.sbin/bluetooth/bcmfw",
        "files": {
            "//pkgs/net/bluetooth-net/bcmfw:bcmfw": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/bluetooth-net/bcmfw:bcmfw.8",
        ],
    },
    {
        "dir": "usr.sbin/bluetooth/bluetooth-config",
        "files": {
            "//pkgs/net/bluetooth/bluetooth-config:bluetooth-config.sh": "usr/sbin:555",
        },
        "renames": {"bluetooth-config.sh": "bluetooth-config"},
        "man": [
            "//pkgs/net/bluetooth/bluetooth-config:bluetooth-config.8",
        ],
    },
    {
        "dir": "usr.sbin/bluetooth/bthidcontrol",
        "files": {
            "//pkgs/net/bluetooth-net/bthidcontrol:bthidcontrol": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/bluetooth-net/bthidcontrol:bthidcontrol.8",
        ],
    },
    {
        "dir": "usr.sbin/bluetooth/bthidd",
        "files": {
            "//pkgs/net/bluetooth-net/bthidd:bthidd": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/bluetooth-net/bthidd:bthidd.8",
        ],
    },
    {
        "dir": "usr.sbin/bluetooth/btpand",
        "files": {
            "//pkgs/net/bluetooth-net/btpand:btpand": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/bluetooth-net/btpand:btpand.8",
        ],
    },
    {
        "dir": "usr.sbin/bluetooth/hccontrol",
        "files": {
            "//pkgs/net/bluetooth-net/hccontrol:hccontrol": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/bluetooth-net/hccontrol:hccontrol.8",
        ],
    },
    {
        "dir": "usr.sbin/bluetooth/hcsecd",
        "files": {
            "//pkgs/net/bluetooth-net/hcsecd:hcsecd": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/bluetooth-net/hcsecd:hcsecd.8",
            "//pkgs/net/bluetooth-net/hcsecd:hcsecd.conf.5",
        ],
    },
    {
        "dir": "usr.sbin/bluetooth/iwmbtfw",
        "files": {
            "//pkgs/net/bluetooth-net/iwmbtfw:iwmbtfw": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/bluetooth-net/iwmbtfw:iwmbtfw.8",
        ],
    },
    {
        "dir": "usr.sbin/bluetooth/l2control",
        "files": {
            "//pkgs/net/bluetooth-net/l2control:l2control": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/bluetooth-net/l2control:l2control.8",
        ],
    },
    {
        "dir": "usr.sbin/bluetooth/l2ping",
        "files": {
            "//pkgs/net/bluetooth-net/l2ping:l2ping": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/bluetooth-net/l2ping:l2ping.8",
        ],
    },
    {
        "dir": "usr.sbin/bluetooth/rfcomm_pppd",
        "files": {
            "//pkgs/net/bluetooth-net/rfcomm_pppd:rfcomm_pppd": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/bluetooth-net/rfcomm_pppd:rfcomm_pppd.8",
        ],
    },
    {
        "dir": "usr.sbin/bluetooth/rtlbtfw",
        "files": {
            "//pkgs/net/bluetooth-net/rtlbtfw:rtlbtfw": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/bluetooth-net/rtlbtfw:rtlbtfw.8",
        ],
    },
    {
        "dir": "usr.sbin/bluetooth/sdpcontrol",
        "files": {
            "//pkgs/net/bluetooth-net/sdpcontrol:sdpcontrol": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/bluetooth-net/sdpcontrol:sdpcontrol.8",
        ],
    },
    {
        "dir": "usr.sbin/bluetooth/sdpd",
        "files": {
            "//pkgs/net/bluetooth-net/sdpd:sdpd": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/bluetooth-net/sdpd:sdpd.8",
        ],
    },
    {
        "dir": "usr.sbin/boot0cfg",
        "files": {
            "//pkgs/boot/boot0cfg:boot0cfg": "usr/sbin:555",
        },
        "man": [
            "//pkgs/boot/boot0cfg:boot0cfg.8",
        ],
    },
    {
        "dir": "usr.sbin/bootparamd/bootparamd",
        "files": {
            "//pkgs/net/bootparamd/bootparamd:bootparamd": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/bootparamd/bootparamd:bootparams.5",
            "//pkgs/net/bootparamd/bootparamd:bootparamd.8",
        ],
    },
    {
        "dir": "usr.sbin/bootparamd/callbootd",
        "files": {
            "//pkgs/net/bootparamd/callbootd:callbootd": "usr/sbin:555",
        },
    },
    {
        "dir": "usr.sbin/boottrace",
        "files": {
            "//pkgs/boot/boottrace:boottrace": "usr/sbin:555",
        },
        "man": [
            "//pkgs/boot/boottrace:boottrace.8",
        ],
    },
    {
        "dir": "usr.sbin/bsdconfig",
        "files": {
            "//pkgs/misc/bsdconfig:USAGE": "usr/libexec/bsdconfig:444",
            "//pkgs/misc/bsdconfig:bsdconfig": "usr/sbin:555",
            "//pkgs/misc/bsdconfig:console/INDEX": "usr/libexec/bsdconfig/080.console:444",
            "//pkgs/misc/bsdconfig:console/USAGE": "usr/libexec/bsdconfig/080.console:444",
            "//pkgs/misc/bsdconfig:console/console": "usr/libexec/bsdconfig/080.console:555",
            "//pkgs/misc/bsdconfig:console/font": "usr/libexec/bsdconfig/080.console:555",
            "//pkgs/misc/bsdconfig:console/keymap": "usr/libexec/bsdconfig/080.console:555",
            "//pkgs/misc/bsdconfig:console/repeat": "usr/libexec/bsdconfig/080.console:555",
            "//pkgs/misc/bsdconfig:console/saver": "usr/libexec/bsdconfig/080.console:555",
            "//pkgs/misc/bsdconfig:console/screenmap": "usr/libexec/bsdconfig/080.console:555",
            "//pkgs/misc/bsdconfig:console/ttys": "usr/libexec/bsdconfig/080.console:555",
            "//pkgs/misc/bsdconfig:console/include/messages.subr": "usr/libexec/bsdconfig/080.console/include:444",
            "//pkgs/misc/bsdconfig:datetime/INDEX": "usr/libexec/bsdconfig/085.datetime:444",
            "//pkgs/misc/bsdconfig:datetime/USAGE": "usr/libexec/bsdconfig/085.datetime:444",
            "//pkgs/misc/bsdconfig:datetime/date": "usr/libexec/bsdconfig/085.datetime:555",
            "//pkgs/misc/bsdconfig:datetime/datetime": "usr/libexec/bsdconfig/085.datetime:555",
            "//pkgs/misc/bsdconfig:datetime/time": "usr/libexec/bsdconfig/085.datetime:555",
            "//pkgs/misc/bsdconfig:datetime/include/messages.subr": "usr/libexec/bsdconfig/085.datetime/include:444",
            "//pkgs/misc/bsdconfig:datetime/include/datetime.hlp": "usr/libexec/bsdconfig/085.datetime/include:444",
            "//pkgs/misc/bsdconfig:datetime/share/datetime.subr": "usr/share/bsdconfig/datetime:444",
            "//pkgs/misc/bsdconfig:diskmgmt/INDEX": "usr/libexec/bsdconfig/050.diskmgmt:444",
            "//pkgs/misc/bsdconfig:diskmgmt/USAGE": "usr/libexec/bsdconfig/050.diskmgmt:444",
            "//pkgs/misc/bsdconfig:diskmgmt/diskmgmt": "usr/libexec/bsdconfig/050.diskmgmt:555",
            "//pkgs/misc/bsdconfig:diskmgmt/include/messages.subr": "usr/libexec/bsdconfig/050.diskmgmt/include:444",
            "//pkgs/misc/bsdconfig:docsinstall/INDEX": "usr/libexec/bsdconfig/020.docsinstall:444",
            "//pkgs/misc/bsdconfig:docsinstall/USAGE": "usr/libexec/bsdconfig/020.docsinstall:444",
            "//pkgs/misc/bsdconfig:docsinstall/docsinstall": "usr/libexec/bsdconfig/020.docsinstall:555",
            "//pkgs/misc/bsdconfig:docsinstall/include/messages.subr": "usr/libexec/bsdconfig/020.docsinstall/include:444",
            "//pkgs/misc/bsdconfig:dot/INDEX": "usr/libexec/bsdconfig/dot:444",
            "//pkgs/misc/bsdconfig:dot/USAGE": "usr/libexec/bsdconfig/dot:444",
            "//pkgs/misc/bsdconfig:dot/dot": "usr/libexec/bsdconfig/dot:555",
            "//pkgs/misc/bsdconfig:dot/include/messages.subr": "usr/libexec/bsdconfig/dot/include:444",
            "//pkgs/misc/bsdconfig:examples/add_some_packages.sh": "usr/share/examples/bsdconfig:444",
            "//pkgs/misc/bsdconfig:examples/browse_packages_http.sh": "usr/share/examples/bsdconfig:444",
            "//pkgs/misc/bsdconfig:examples/bsdconfigrc": "usr/share/examples/bsdconfig:444",
            "//pkgs/misc/bsdconfig:include/bsdconfig.hlp": "usr/libexec/bsdconfig/include:444",
            "//pkgs/misc/bsdconfig:include/media.hlp": "usr/libexec/bsdconfig/include:444",
            "//pkgs/misc/bsdconfig:include/messages.subr": "usr/libexec/bsdconfig/include:444",
            "//pkgs/misc/bsdconfig:include/network_device.hlp": "usr/libexec/bsdconfig/include:444",
            "//pkgs/misc/bsdconfig:include/options.hlp": "usr/libexec/bsdconfig/include:444",
            "//pkgs/misc/bsdconfig:include/tcp.hlp": "usr/libexec/bsdconfig/include:444",
            "//pkgs/misc/bsdconfig:include/usage.hlp": "usr/libexec/bsdconfig/include:444",
            "//pkgs/misc/bsdconfig:includes/INDEX": "usr/libexec/bsdconfig/includes:444",
            "//pkgs/misc/bsdconfig:includes/USAGE": "usr/libexec/bsdconfig/includes:444",
            "//pkgs/misc/bsdconfig:includes/includes.sh": "usr/libexec/bsdconfig/includes:555",
            "//pkgs/misc/bsdconfig:includes/include/messages.subr": "usr/libexec/bsdconfig/includes/include:444",
            "//pkgs/misc/bsdconfig:mouse/INDEX": "usr/libexec/bsdconfig/110.mouse:444",
            "//pkgs/misc/bsdconfig:mouse/USAGE": "usr/libexec/bsdconfig/110.mouse:444",
            "//pkgs/misc/bsdconfig:mouse/disable": "usr/libexec/bsdconfig/110.mouse:555",
            "//pkgs/misc/bsdconfig:mouse/enable": "usr/libexec/bsdconfig/110.mouse:555",
            "//pkgs/misc/bsdconfig:mouse/flags": "usr/libexec/bsdconfig/110.mouse:555",
            "//pkgs/misc/bsdconfig:mouse/mouse": "usr/libexec/bsdconfig/110.mouse:555",
            "//pkgs/misc/bsdconfig:mouse/port": "usr/libexec/bsdconfig/110.mouse:555",
            "//pkgs/misc/bsdconfig:mouse/type": "usr/libexec/bsdconfig/110.mouse:555",
            "//pkgs/misc/bsdconfig:mouse/include/messages.subr": "usr/libexec/bsdconfig/110.mouse/include:444",
            "//pkgs/misc/bsdconfig:networking/INDEX": "usr/libexec/bsdconfig/120.networking:444",
            "//pkgs/misc/bsdconfig:networking/USAGE": "usr/libexec/bsdconfig/120.networking:444",
            "//pkgs/misc/bsdconfig:networking/defaultrouter": "usr/libexec/bsdconfig/120.networking:555",
            "//pkgs/misc/bsdconfig:networking/devices": "usr/libexec/bsdconfig/120.networking:555",
            "//pkgs/misc/bsdconfig:networking/hostname": "usr/libexec/bsdconfig/120.networking:555",
            "//pkgs/misc/bsdconfig:networking/nameservers": "usr/libexec/bsdconfig/120.networking:555",
            "//pkgs/misc/bsdconfig:networking/networking": "usr/libexec/bsdconfig/120.networking:555",
            "//pkgs/misc/bsdconfig:networking/wlanconfig": "usr/libexec/bsdconfig/120.networking:555",
            "//pkgs/misc/bsdconfig:networking/include/messages.subr": "usr/libexec/bsdconfig/120.networking/include:444",
            "//pkgs/misc/bsdconfig:networking/share/common.subr": "usr/share/bsdconfig/networking:444",
            "//pkgs/misc/bsdconfig:networking/share/device.subr": "usr/share/bsdconfig/networking:444",
            "//pkgs/misc/bsdconfig:networking/share/hostname.subr": "usr/share/bsdconfig/networking:444",
            "//pkgs/misc/bsdconfig:networking/share/ipaddr.subr": "usr/share/bsdconfig/networking:444",
            "//pkgs/misc/bsdconfig:networking/share/media.subr": "usr/share/bsdconfig/networking:444",
            "//pkgs/misc/bsdconfig:networking/share/netmask.subr": "usr/share/bsdconfig/networking:444",
            "//pkgs/misc/bsdconfig:networking/share/resolv.subr": "usr/share/bsdconfig/networking:444",
            "//pkgs/misc/bsdconfig:networking/share/routing.subr": "usr/share/bsdconfig/networking:444",
            "//pkgs/misc/bsdconfig:networking/share/services.subr": "usr/share/bsdconfig/networking:444",
            "//pkgs/misc/bsdconfig:packages/INDEX": "usr/libexec/bsdconfig/030.packages:444",
            "//pkgs/misc/bsdconfig:packages/USAGE": "usr/libexec/bsdconfig/030.packages:444",
            "//pkgs/misc/bsdconfig:packages/packages": "usr/libexec/bsdconfig/030.packages:555",
            "//pkgs/misc/bsdconfig:packages/include/messages.subr": "usr/libexec/bsdconfig/030.packages/include:444",
            "//pkgs/misc/bsdconfig:password/INDEX": "usr/libexec/bsdconfig/040.password:444",
            "//pkgs/misc/bsdconfig:password/USAGE": "usr/libexec/bsdconfig/040.password:444",
            "//pkgs/misc/bsdconfig:password/password": "usr/libexec/bsdconfig/040.password:555",
            "//pkgs/misc/bsdconfig:password/include/messages.subr": "usr/libexec/bsdconfig/040.password/include:444",
            "//pkgs/misc/bsdconfig:password/share/password.subr": "usr/share/bsdconfig/password:444",
            "//pkgs/misc/bsdconfig:security/INDEX": "usr/libexec/bsdconfig/130.security:444",
            "//pkgs/misc/bsdconfig:security/USAGE": "usr/libexec/bsdconfig/130.security:444",
            "//pkgs/misc/bsdconfig:security/kern_securelevel": "usr/libexec/bsdconfig/130.security:555",
            "//pkgs/misc/bsdconfig:security/security": "usr/libexec/bsdconfig/130.security:555",
            "//pkgs/misc/bsdconfig:security/include/messages.subr": "usr/libexec/bsdconfig/130.security/include:444",
            "//pkgs/misc/bsdconfig:security/include/securelevel.hlp": "usr/libexec/bsdconfig/130.security/include:444",
            "//pkgs/misc/bsdconfig:share/common.subr": "usr/share/bsdconfig:444",
            "//pkgs/misc/bsdconfig:share/device.subr": "usr/share/bsdconfig:444",
            "//pkgs/misc/bsdconfig:share/dialog.subr": "usr/share/bsdconfig:444",
            "//pkgs/misc/bsdconfig:share/geom.subr": "usr/share/bsdconfig:444",
            "//pkgs/misc/bsdconfig:share/keymap.subr": "usr/share/bsdconfig:444",
            "//pkgs/misc/bsdconfig:share/mustberoot.subr": "usr/share/bsdconfig:444",
            "//pkgs/misc/bsdconfig:share/script.subr": "usr/share/bsdconfig:444",
            "//pkgs/misc/bsdconfig:share/strings.subr": "usr/share/bsdconfig:444",
            "//pkgs/misc/bsdconfig:share/struct.subr": "usr/share/bsdconfig:444",
            "//pkgs/misc/bsdconfig:share/sysrc.subr": "usr/share/bsdconfig:444",
            "//pkgs/misc/bsdconfig:share/variable.subr": "usr/share/bsdconfig:444",
            "//pkgs/misc/bsdconfig:share/media/any.subr": "usr/share/bsdconfig/media:444",
            "//pkgs/misc/bsdconfig:share/media/cdrom.subr": "usr/share/bsdconfig/media:444",
            "//pkgs/misc/bsdconfig:share/media/common.subr": "usr/share/bsdconfig/media:444",
            "//pkgs/misc/bsdconfig:share/media/directory.subr": "usr/share/bsdconfig/media:444",
            "//pkgs/misc/bsdconfig:share/media/dos.subr": "usr/share/bsdconfig/media:444",
            "//pkgs/misc/bsdconfig:share/media/http.subr": "usr/share/bsdconfig/media:444",
            "//pkgs/misc/bsdconfig:share/media/httpproxy.subr": "usr/share/bsdconfig/media:444",
            "//pkgs/misc/bsdconfig:share/media/network.subr": "usr/share/bsdconfig/media:444",
            "//pkgs/misc/bsdconfig:share/media/nfs.subr": "usr/share/bsdconfig/media:444",
            "//pkgs/misc/bsdconfig:share/media/options.subr": "usr/share/bsdconfig/media:444",
            "//pkgs/misc/bsdconfig:share/media/tcpip.subr": "usr/share/bsdconfig/media:444",
            "//pkgs/misc/bsdconfig:share/media/ufs.subr": "usr/share/bsdconfig/media:444",
            "//pkgs/misc/bsdconfig:share/media/usb.subr": "usr/share/bsdconfig/media:444",
            "//pkgs/misc/bsdconfig:share/media/wlan.subr": "usr/share/bsdconfig/media:444",
            "//pkgs/misc/bsdconfig:share/packages/categories.subr": "usr/share/bsdconfig/packages:444",
            "//pkgs/misc/bsdconfig:share/packages/index.awk": "usr/share/bsdconfig/packages:444",
            "//pkgs/misc/bsdconfig:share/packages/index.subr": "usr/share/bsdconfig/packages:444",
            "//pkgs/misc/bsdconfig:share/packages/musthavepkg.subr": "usr/share/bsdconfig/packages:444",
            "//pkgs/misc/bsdconfig:share/packages/packages.subr": "usr/share/bsdconfig/packages:444",
            "//pkgs/misc/bsdconfig:startup/INDEX": "usr/libexec/bsdconfig/140.startup:444",
            "//pkgs/misc/bsdconfig:startup/USAGE": "usr/libexec/bsdconfig/140.startup:444",
            "//pkgs/misc/bsdconfig:startup/misc": "usr/libexec/bsdconfig/140.startup:555",
            "//pkgs/misc/bsdconfig:startup/rcadd": "usr/libexec/bsdconfig/140.startup:555",
            "//pkgs/misc/bsdconfig:startup/rcconf": "usr/libexec/bsdconfig/140.startup:555",
            "//pkgs/misc/bsdconfig:startup/rcdelete": "usr/libexec/bsdconfig/140.startup:555",
            "//pkgs/misc/bsdconfig:startup/rcedit": "usr/libexec/bsdconfig/140.startup:555",
            "//pkgs/misc/bsdconfig:startup/rcvar": "usr/libexec/bsdconfig/140.startup:555",
            "//pkgs/misc/bsdconfig:startup/startup": "usr/libexec/bsdconfig/140.startup:555",
            "//pkgs/misc/bsdconfig:startup/include/messages.subr": "usr/libexec/bsdconfig/140.startup/include:444",
            "//pkgs/misc/bsdconfig:startup/share/rcconf.subr": "usr/share/bsdconfig/startup:444",
            "//pkgs/misc/bsdconfig:startup/share/rcedit.subr": "usr/share/bsdconfig/startup:444",
            "//pkgs/misc/bsdconfig:startup/share/rcvar.subr": "usr/share/bsdconfig/startup:444",
            "//pkgs/misc/bsdconfig:timezone/INDEX": "usr/libexec/bsdconfig/090.timezone:444",
            "//pkgs/misc/bsdconfig:timezone/USAGE": "usr/libexec/bsdconfig/090.timezone:444",
            "//pkgs/misc/bsdconfig:timezone/timezone": "usr/libexec/bsdconfig/090.timezone:555",
            "//pkgs/misc/bsdconfig:timezone/include/messages.subr": "usr/libexec/bsdconfig/090.timezone/include:444",
            "//pkgs/misc/bsdconfig:timezone/share/continents.subr": "usr/share/bsdconfig/timezone:444",
            "//pkgs/misc/bsdconfig:timezone/share/countries.subr": "usr/share/bsdconfig/timezone:444",
            "//pkgs/misc/bsdconfig:timezone/share/iso3166.subr": "usr/share/bsdconfig/timezone:444",
            "//pkgs/misc/bsdconfig:timezone/share/menus.subr": "usr/share/bsdconfig/timezone:444",
            "//pkgs/misc/bsdconfig:timezone/share/zones.subr": "usr/share/bsdconfig/timezone:444",
            "//pkgs/misc/bsdconfig:ttys/INDEX": "usr/libexec/bsdconfig/150.ttys:444",
            "//pkgs/misc/bsdconfig:ttys/USAGE": "usr/libexec/bsdconfig/150.ttys:444",
            "//pkgs/misc/bsdconfig:ttys/ttys": "usr/libexec/bsdconfig/150.ttys:555",
            "//pkgs/misc/bsdconfig:ttys/include/messages.subr": "usr/libexec/bsdconfig/150.ttys/include:444",
            "//pkgs/misc/bsdconfig:usermgmt/INDEX": "usr/libexec/bsdconfig/070.usermgmt:444",
            "//pkgs/misc/bsdconfig:usermgmt/USAGE": "usr/libexec/bsdconfig/070.usermgmt:444",
            "//pkgs/misc/bsdconfig:usermgmt/groupadd": "usr/libexec/bsdconfig/070.usermgmt:555",
            "//pkgs/misc/bsdconfig:usermgmt/groupdel": "usr/libexec/bsdconfig/070.usermgmt:555",
            "//pkgs/misc/bsdconfig:usermgmt/groupedit": "usr/libexec/bsdconfig/070.usermgmt:555",
            "//pkgs/misc/bsdconfig:usermgmt/useradd": "usr/libexec/bsdconfig/070.usermgmt:555",
            "//pkgs/misc/bsdconfig:usermgmt/userdel": "usr/libexec/bsdconfig/070.usermgmt:555",
            "//pkgs/misc/bsdconfig:usermgmt/useredit": "usr/libexec/bsdconfig/070.usermgmt:555",
            "//pkgs/misc/bsdconfig:usermgmt/usermgmt": "usr/libexec/bsdconfig/070.usermgmt:555",
            "//pkgs/misc/bsdconfig:usermgmt/include/messages.subr": "usr/libexec/bsdconfig/070.usermgmt/include:444",
            "//pkgs/misc/bsdconfig:usermgmt/include/usermgmt.hlp": "usr/libexec/bsdconfig/070.usermgmt/include:444",
            "//pkgs/misc/bsdconfig:usermgmt/share/group.subr": "usr/share/bsdconfig/usermgmt:444",
            "//pkgs/misc/bsdconfig:usermgmt/share/group_input.subr": "usr/share/bsdconfig/usermgmt:444",
            "//pkgs/misc/bsdconfig:usermgmt/share/user.subr": "usr/share/bsdconfig/usermgmt:444",
            "//pkgs/misc/bsdconfig:usermgmt/share/user_input.subr": "usr/share/bsdconfig/usermgmt:444",
        },
        "renames": {"includes.sh": "includes"},
        "man": [
            "//pkgs/misc/bsdconfig:bsdconfig.8",
        ],
    },
    {
        "dir": "usr.sbin/bsnmpd/bsnmpd",
        "files": {
            "//pkgs/net/bsnmpd-net/bsnmpd:bsnmpd": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/bsnmp:snmpd/bsnmpd.1",
            "//pkgs/net/bsnmp:snmpd/snmpmod.3",
        ],
    },
    {
        "dir": "usr.sbin/bsnmpd/gensnmptree",
        "files": {
            "//pkgs/net/bsnmpd-net/gensnmptree:gensnmptree": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/bsnmp:gensnmptree/gensnmptree.1",
        ],
    },
    # review: INCS token ${MOD}_snmp.h
    {
        "dir": "usr.sbin/bsnmpd/modules/snmp_bridge",
        "files": {
            "//pkgs/net/bsnmpd-net/modules/snmp_bridge:snmp_bridge.so.6": "usr/lib:444",
        },
        "man": [
            "//pkgs/net/bsnmpd-net/modules/snmp_bridge:snmp_bridge.3",
        ],
        "symlinks": [
            "usr/lib/snmp_bridge.so:snmp_bridge.so.6",
        ],
    },
    {
        "dir": "usr.sbin/bsnmpd/modules/snmp_hast",
        "files": {
            "//pkgs/net/bsnmpd-net/modules/snmp_hast:snmp_hast.so.6": "usr/lib:444",
        },
        "man": [
            "//pkgs/net/bsnmpd-net/modules/snmp_hast:snmp_hast.3",
        ],
        "symlinks": [
            "usr/lib/snmp_hast.so:snmp_hast.so.6",
        ],
    },
    {
        "dir": "usr.sbin/bsnmpd/modules/snmp_hostres",
        "files": {
            "//pkgs/net/bsnmpd-net/modules/snmp_hostres:snmp_hostres.so.6": "usr/lib:444",
        },
        "man": [
            "//pkgs/net/bsnmpd-net/modules/snmp_hostres:snmp_hostres.3",
        ],
        "symlinks": [
            "usr/lib/snmp_hostres.so:snmp_hostres.so.6",
        ],
    },
    {
        "dir": "usr.sbin/bsnmpd/modules/snmp_lm75",
        "files": {
            "//pkgs/net/bsnmpd-net/modules/snmp_lm75:snmp_lm75.so.6": "usr/lib:444",
        },
        "man": [
            "//pkgs/net/bsnmpd-net/modules/snmp_lm75:snmp_lm75.3",
        ],
        "symlinks": [
            "usr/lib/snmp_lm75.so:snmp_lm75.so.6",
        ],
    },
    # review: INCS token snmp_${MOD}.h
    {
        "dir": "usr.sbin/bsnmpd/modules/snmp_mibII",
        "files": {
            "//pkgs/net/bsnmpd-net/modules/snmp_mibII:snmp_mibII.so.6": "usr/lib:444",
        },
        "man": [
            "//pkgs/net/bsnmp:snmp_mibII/snmp_mibII.3",
        ],
        "symlinks": [
            "usr/lib/snmp_mibII.so:snmp_mibII.so.6",
        ],
    },
    # review: INCS token snmp_${MOD}.h
    {
        "dir": "usr.sbin/bsnmpd/modules/snmp_netgraph",
        "files": {
            "//pkgs/net/bsnmpd-net/modules/snmp_netgraph:snmp_netgraph.so.6": "usr/lib:444",
        },
        "man": [
            "//pkgs/net/bsnmpd-net/modules/snmp_netgraph:snmp_netgraph.3",
        ],
        "symlinks": [
            "usr/lib/snmp_netgraph.so:snmp_netgraph.so.6",
        ],
    },
    {
        "dir": "usr.sbin/bsnmpd/modules/snmp_pf",
        "files": {
            "//pkgs/net/bsnmpd-net/modules/snmp_pf:snmp_pf.so.6": "usr/lib:444",
        },
        "symlinks": [
            "usr/lib/snmp_pf.so:snmp_pf.so.6",
        ],
    },
    {
        "dir": "usr.sbin/bsnmpd/modules/snmp_target",
        "files": {
            "//pkgs/net/bsnmpd-net/modules/snmp_target:snmp_target.so.6": "usr/lib:444",
        },
        "man": [
            "//pkgs/net/bsnmp:snmp_target/snmp_target.3",
        ],
        "symlinks": [
            "usr/lib/snmp_target.so:snmp_target.so.6",
        ],
    },
    {
        "dir": "usr.sbin/bsnmpd/modules/snmp_usm",
        "files": {
            "//pkgs/net/bsnmpd-net/modules/snmp_usm:snmp_usm.so.6": "usr/lib:444",
        },
        "man": [
            "//pkgs/net/bsnmp:snmp_usm/snmp_usm.3",
        ],
        "symlinks": [
            "usr/lib/snmp_usm.so:snmp_usm.so.6",
        ],
    },
    {
        "dir": "usr.sbin/bsnmpd/modules/snmp_vacm",
        "files": {
            "//pkgs/net/bsnmpd-net/modules/snmp_vacm:snmp_vacm.so.6": "usr/lib:444",
        },
        "man": [
            "//pkgs/net/bsnmp:snmp_vacm/snmp_vacm.3",
        ],
        "symlinks": [
            "usr/lib/snmp_vacm.so:snmp_vacm.so.6",
        ],
    },
    # review: MAN token snmp_${MOD}.3
    {
        "dir": "usr.sbin/bsnmpd/modules/snmp_wlan",
        "files": {
            "//pkgs/net/bsnmpd-net/modules/snmp_wlan:snmp_wlan.so.6": "usr/lib:444",
        },
        "symlinks": [
            "usr/lib/snmp_wlan.so:snmp_wlan.so.6",
        ],
    },
    {
        "dir": "usr.sbin/bsnmpd/tools/bsnmptools",
        "files": {
            "//pkgs/net/bsnmpd-net/tools/bsnmptools:bsnmpget": "usr/bin:555",
        },
        "man": [
            "//pkgs/net/bsnmpd-net/tools/bsnmptools:bsnmpget.1",
        ],
        "mlinks": [
            "bsnmpget.1 bsnmpwalk.1",
            "bsnmpget.1 bsnmpset.1",
        ],
        "links": [
            "usr/bin/bsnmpwalk:usr/bin/bsnmpget",
            "usr/bin/bsnmpset:usr/bin/bsnmpget",
        ],
    },
    {
        "dir": "usr.sbin/btxld",
        "files": {
            "//pkgs/boot/btxld:btxld": "usr/sbin:555",
        },
        "man": [
            "//pkgs/boot/btxld:btxld.8",
        ],
    },
    {
        "dir": "usr.sbin/camdd",
        "files": {
            "//pkgs/sysutils/camdd:camdd": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/camdd:camdd.8",
        ],
    },
    {
        "dir": "usr.sbin/cdcontrol",
        "files": {
            "//pkgs/sysutils/cdcontrol:cdcontrol": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/cdcontrol:cdcontrol.1",
        ],
    },
    {
        "dir": "usr.sbin/certctl",
        "files": {
            "//pkgs/security/certctl:certctl": "usr/sbin:555",
        },
        "man": [
            "//pkgs/security/certctl:certctl.8",
        ],
    },
    {
        "dir": "usr.sbin/chkgrp",
        "files": {
            "//pkgs/sysutils/chkgrp:chkgrp": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/chkgrp:chkgrp.8",
        ],
    },
    {
        "dir": "usr.sbin/chown",
        "files": {
            "//pkgs/core/chown:chown": "usr/sbin:555",
        },
        "man": [
            "//pkgs/core/chown:chgrp.1",
            "//pkgs/core/chown:chown.8",
        ],
        "links": [
            "usr/bin/chgrp:usr/sbin/chown",
        ],
    },
    {
        "dir": "usr.sbin/chroot",
        "files": {
            "//pkgs/sysutils/chroot:chroot": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/chroot:chroot.8",
        ],
    },
    {
        "dir": "usr.sbin/ckdist",
        "files": {
            "//pkgs/sysutils/ckdist:ckdist": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/ckdist:ckdist.1",
        ],
    },
    {
        "dir": "usr.sbin/clear_locks",
        "files": {
            "//pkgs/sysutils/clear_locks:clear_locks": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/clear_locks:clear_locks.8",
        ],
    },
    {
        "dir": "usr.sbin/config",
        "files": {
            "//pkgs/sysutils/config:config": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/config:config.5",
            "//pkgs/sysutils/config:config.8",
        ],
    },
    {
        "dir": "usr.sbin/cpucontrol",
        "files": {
            "//pkgs/sysutils/cpucontrol:cpucontrol": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/cpucontrol:cpucontrol.8",
        ],
    },
    {
        "dir": "usr.sbin/crashinfo",
        "files": {
            "//pkgs/sysutils/crashinfo:crashinfo.sh": "usr/sbin:555",
        },
        "renames": {"crashinfo.sh": "crashinfo"},
        "man": [
            "//pkgs/sysutils/crashinfo:crashinfo.8",
        ],
    },
    {
        "dir": "usr.sbin/cron/cron",
        "files": {
            "//pkgs/sysutils/cron/cron:cron": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/cron/cron:cron.8",
        ],
    },
    {
        "dir": "usr.sbin/cron/crontab",
        "files": {
            "//pkgs/sysutils/cron/crontab:crontab": "usr/bin:4555",
        },
        "man": [
            "//pkgs/sysutils/cron/crontab:crontab.1",
            "//pkgs/sysutils/cron/crontab:crontab.5",
        ],
    },
    {
        "dir": "usr.sbin/crunch/crunchgen",
        "files": {
            "//pkgs/sysutils/crunch/crunchgen:crunchgen": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/crunch/crunchgen:crunchgen.1",
        ],
    },
    {
        "dir": "usr.sbin/crunch/crunchide",
        "files": {
            "//pkgs/sysutils/crunch/crunchide:crunchide": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/crunch/crunchide:crunchide.1",
        ],
    },
    {
        "dir": "usr.sbin/ctladm",
        "files": {
            "//pkgs/sysutils/ctladm:ctladm": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/ctladm:ctladm.8",
        ],
    },
    {
        "dir": "usr.sbin/ctld",
        "files": {
            "//pkgs/net/ctld:ctld": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/ctld:ctld.8",
            "//pkgs/net/ctld:ctl.conf.5",
        ],
    },
    {
        "dir": "usr.sbin/cxgbetool",
        "files": {
            "//pkgs/sysutils/cxgbetool:cxgbetool": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/cxgbetool:cxgbetool.8",
        ],
    },
    {
        "dir": "usr.sbin/daemon",
        "files": {
            "//pkgs/sysutils/daemon:daemon": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/daemon:daemon.8",
        ],
    },
    {
        "dir": "usr.sbin/dconschat",
        "files": {
            "//pkgs/sysutils/dconschat:dconschat": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/dconschat:dconschat.8",
        ],
    },
    {
        "dir": "usr.sbin/devctl",
        "files": {
            "//pkgs/sysutils/devctl:devctl": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/devctl:devctl.8",
        ],
    },
    {
        "dir": "usr.sbin/devinfo",
        "files": {
            "//pkgs/sysutils/devinfo:devinfo": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/devinfo:devinfo.8",
        ],
    },
    {
        "dir": "usr.sbin/diskinfo",
        "files": {
            "//pkgs/sysutils/diskinfo:diskinfo": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/diskinfo:diskinfo.8",
        ],
    },
    {
        "dir": "usr.sbin/dumpcis",
        "files": {
            "//pkgs/sysutils/dumpcis:dumpcis": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/dumpcis:dumpcis.8",
        ],
    },
    {
        "dir": "usr.sbin/edquota",
        "files": {
            "//pkgs/filesystems/edquota:edquota": "usr/sbin:555",
        },
        "man": [
            "//pkgs/filesystems/edquota:edquota.8",
        ],
    },
    {
        "dir": "usr.sbin/efibootmgr",
        "files": {
            "//pkgs/boot/efibootmgr:efibootmgr": "usr/sbin:555",
        },
        "man": [
            "//pkgs/boot/efibootmgr:efibootmgr.8",
        ],
    },
    {
        "dir": "usr.sbin/efidp",
        "files": {
            "//pkgs/boot/efidp:efidp": "usr/sbin:555",
        },
        "man": [
            "//pkgs/boot/efidp:efidp.8",
        ],
    },
    # review: links dropped: $(BINDIR)/uefisign:$(BINDIR)/efisign
    {
        "dir": "usr.sbin/efisign",
        "files": {
            "//pkgs/boot/efisign:efisign": "usr/sbin:555",
        },
        "man": [
            "//pkgs/boot/efisign:efisign.8",
        ],
        "mlinks": [
            "efisign.8 uefisign.8",
        ],
    },
    {
        "dir": "usr.sbin/efitable",
        "files": {
            "//pkgs/boot/efitable:efitable": "usr/sbin:555",
        },
        "man": [
            "//pkgs/boot/efitable:efitable.8",
        ],
    },
    {
        "dir": "usr.sbin/efivar",
        "files": {
            "//pkgs/boot/efivar:efivar": "usr/sbin:555",
        },
        "man": [
            "//pkgs/boot/efivar:efivar.8",
        ],
    },
    {
        "dir": "usr.sbin/efiwake",
        "files": {
            "//pkgs/boot/efiwake:efiwake": "usr/sbin:555",
        },
        "man": [
            "//pkgs/boot/efiwake:efiwake.8",
        ],
    },
    {
        "dir": "usr.sbin/etcupdate",
        "files": {
            "//pkgs/sysutils/etcupdate:etcupdate.sh": "usr/sbin:555",
        },
        "renames": {"etcupdate.sh": "etcupdate"},
        "man": [
            "//pkgs/sysutils/etcupdate:etcupdate.8",
        ],
    },
    {
        "dir": "usr.sbin/extattr",
        "files": {
            "//pkgs/filesystems/extattr:rmextattr": "usr/sbin:555",
        },
        "man": [
            "//pkgs/filesystems/extattr:rmextattr.8",
        ],
        "mlinks": [
            "rmextattr.8 setextattr.8",
            "rmextattr.8 getextattr.8",
            "rmextattr.8 lsextattr.8",
        ],
        "links": [
            "usr/sbin/getextattr:usr/sbin/rmextattr",
            "usr/sbin/setextattr:usr/sbin/rmextattr",
            "usr/sbin/lsextattr:usr/sbin/rmextattr",
        ],
    },
    {
        "dir": "usr.sbin/extattrctl",
        "files": {
            "//pkgs/filesystems/extattrctl:extattrctl": "usr/sbin:555",
        },
        "man": [
            "//pkgs/filesystems/extattrctl:extattrctl.8",
        ],
    },
    {
        "dir": "usr.sbin/fdcontrol",
        "files": {
            "//pkgs/sysutils/fdcontrol:fdcontrol": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/fdcontrol:fdcontrol.8",
        ],
    },
    {
        "dir": "usr.sbin/fdformat",
        "files": {
            "//pkgs/sysutils/fdformat:fdformat": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/fdformat:fdformat.8",
        ],
    },
    {
        "dir": "usr.sbin/fdread",
        "files": {
            "//pkgs/sysutils/fdread:fdread": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/fdread:fdread.1",
        ],
    },
    {
        "dir": "usr.sbin/fdwrite",
        "files": {
            "//pkgs/sysutils/fdwrite:fdwrite": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/fdwrite:fdwrite.1",
        ],
    },
    {
        "dir": "usr.sbin/fifolog/fifolog_create",
        "files": {
            "//pkgs/sysutils/fifolog/fifolog_create:fifolog_create": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/fifolog/fifolog_create:fifolog.1",
        ],
        "mlinks": [
            "fifolog.1 fifolog_create.1",
            "fifolog.1 fifolog_reader.1",
            "fifolog.1 fifolog_writer.1",
        ],
    },
    {
        "dir": "usr.sbin/fifolog/fifolog_reader",
        "files": {
            "//pkgs/sysutils/fifolog/fifolog_reader:fifolog_reader": "usr/sbin:555",
        },
    },
    {
        "dir": "usr.sbin/fifolog/fifolog_writer",
        "files": {
            "//pkgs/sysutils/fifolog/fifolog_writer:fifolog_writer": "usr/sbin:555",
        },
    },
    {
        "dir": "usr.sbin/flowctl",
        "files": {
            "//pkgs/sysutils/flowctl:flowctl": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/flowctl:flowctl.8",
        ],
    },
    {
        "dir": "usr.sbin/freebsd-update",
        "files": {
            "//pkgs/sysutils/freebsd-update:freebsd-update.sh": "usr/sbin:555",
        },
        "renames": {"freebsd-update.sh": "freebsd-update"},
        "man": [
            "//pkgs/sysutils/freebsd-update:freebsd-update.8",
        ],
    },
    {
        "dir": "usr.sbin/fstyp",
        "files": {
            "//pkgs/sysutils/fstyp:fstyp": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/fstyp:fstyp.8",
        ],
    },
    {
        "dir": "usr.sbin/ftp-proxy",
        "files": {
            "//pkgs/net/ftp-proxy:ftp-proxy": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/pf/ftp-proxy:ftp-proxy.8",
        ],
    },
    {
        "dir": "usr.sbin/fwcontrol",
        "files": {
            "//pkgs/sysutils/fwcontrol:fwcontrol": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/fwcontrol:fwcontrol.8",
        ],
    },
    # review: script fwget not found
    {
        "dir": "usr.sbin/fwget",
        "man": [
            "//pkgs/sysutils/fwget:fwget.8",
        ],
    },
    {
        "dir": "usr.sbin/fwget/acpi",
        "files": {
            "//pkgs/sysutils/fwget/acpi:acpi": "usr/libexec/fwget:555",
            "//pkgs/sysutils/fwget/acpi:acpi_cirrus": "usr/libexec/fwget:555",
        },
    },
    {
        "dir": "usr.sbin/fwget/pci",
        "files": {
            "//pkgs/sysutils/fwget/pci:pci": "usr/libexec/fwget:555",
            "//pkgs/sysutils/fwget/pci:pci_network_intel": "usr/libexec/fwget:555",
            "//pkgs/sysutils/fwget/pci:pci_network_mediatek": "usr/libexec/fwget:555",
            "//pkgs/sysutils/fwget/pci:pci_network_qca": "usr/libexec/fwget:555",
            "//pkgs/sysutils/fwget/pci:pci_network_realtek": "usr/libexec/fwget:555",
            "//pkgs/sysutils/fwget/pci:pci_video_amd": "usr/libexec/fwget:555",
            "//pkgs/sysutils/fwget/pci:pci_video_intel": "usr/libexec/fwget:555",
        },
    },
    {
        "dir": "usr.sbin/fwget/usb",
        "files": {
            "//pkgs/sysutils/fwget/usb:usb": "usr/libexec/fwget:555",
            "//pkgs/sysutils/fwget/usb:usb_ralink": "usr/libexec/fwget:555",
        },
    },
    {
        "dir": "usr.sbin/getfmac",
        "files": {
            "//pkgs/security/getfmac:getfmac": "usr/sbin:555",
        },
        "man": [
            "//pkgs/security/getfmac:getfmac.8",
        ],
    },
    {
        "dir": "usr.sbin/getpmac",
        "files": {
            "//pkgs/security/getpmac:getpmac": "usr/sbin:555",
        },
        "man": [
            "//pkgs/security/getpmac:getpmac.8",
        ],
    },
    {
        "dir": "usr.sbin/gpioctl",
        "files": {
            "//pkgs/sysutils/gpioctl:gpioctl": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/gpioctl:gpioctl.8",
        ],
    },
    {
        "dir": "usr.sbin/gssd",
        "files": {
            "//pkgs/net/gssd:gssd": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/gssd:gssd.8",
        ],
    },
    {
        "dir": "usr.sbin/gstat",
        "files": {
            "//pkgs/sysutils/gstat:gstat": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/gstat:gstat.8",
        ],
    },
    {
        "dir": "usr.sbin/hyperv/tools/kvp",
        "files": {
            "//pkgs/emulators/hyperv/tools/kvp:hv_kvp_daemon": "usr/sbin:555",
        },
        "man": [
            "//pkgs/misc/hyperv/tools:hv_kvp_daemon.8",
        ],
    },
    {
        "dir": "usr.sbin/hyperv/tools/vss",
        "files": {
            "//pkgs/emulators/hyperv/tools/vss:hv_vss_daemon": "usr/sbin:555",
        },
        "man": [
            "//pkgs/misc/hyperv/tools:hv_vss_daemon.8",
        ],
    },
    {
        "dir": "usr.sbin/i2c",
        "files": {
            "//pkgs/sysutils/i2c:i2c": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/i2c:i2c.8",
        ],
    },
    {
        "dir": "usr.sbin/ifmcstat",
        "files": {
            "//pkgs/net/ifmcstat:ifmcstat": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/ifmcstat:ifmcstat.8",
        ],
    },
    {
        "dir": "usr.sbin/inetd",
        "files": {
            "//pkgs/net/inetd:inetd": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/inetd:inetd.8",
        ],
        "mlinks": [
            "inetd.8 inetd.conf.5",
        ],
    },
    {
        "dir": "usr.sbin/iostat",
        "files": {
            "//pkgs/sysutils/iostat:iostat": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/iostat:iostat.8",
        ],
    },
    {
        "dir": "usr.sbin/iovctl",
        "files": {
            "//pkgs/sysutils/iovctl:iovctl": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/iovctl:iovctl.8",
            "//pkgs/sysutils/iovctl:iovctl.conf.5",
        ],
    },
    {
        "dir": "usr.sbin/ip6addrctl",
        "files": {
            "//pkgs/net/ip6addrctl:ip6addrctl": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/ip6addrctl:ip6addrctl.8",
        ],
    },
    {
        "dir": "usr.sbin/ipfwpcap",
        "files": {
            "//pkgs/net/ipfwpcap:ipfwpcap": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/ipfwpcap:ipfwpcap.8",
        ],
    },
    {
        "dir": "usr.sbin/iscsid",
        "files": {
            "//pkgs/sysutils/iscsid:iscsid": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/iscsid:iscsid.8",
        ],
    },
    {
        "dir": "usr.sbin/jail",
        "files": {
            "//pkgs/sysutils/jail:jail": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/jail:jail.8",
            "//pkgs/sysutils/jail:jail.conf.5",
        ],
    },
    {
        "dir": "usr.sbin/jexec",
        "files": {
            "//pkgs/sysutils/jexec:jexec": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/jexec:jexec.8",
        ],
    },
    {
        "dir": "usr.sbin/jib",
        "files": {
            "//pkgs/core/jib:jib": "usr/sbin:555",
        },
        "man": [
            "//pkgs/core/jib:jib.8",
        ],
    },
    {
        "dir": "usr.sbin/jls",
        "files": {
            "//pkgs/sysutils/jls:jls": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/jls:jls.8",
        ],
    },
    {
        "dir": "usr.sbin/jng",
        "files": {
            "//pkgs/core/jng:jng": "usr/sbin:555",
        },
        "man": [
            "//pkgs/core/jng:jng.8",
        ],
    },
    {
        "dir": "usr.sbin/kbdcontrol",
        "files": {
            "//pkgs/sysutils/kbdcontrol:kbdcontrol": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/kbdcontrol:kbdcontrol.1",
            "//pkgs/sysutils/kbdcontrol:kbdmap.5",
        ],
        "mlinks": [
            "kbdmap.5 keymap.5",
        ],
    },
    {
        "dir": "usr.sbin/kbdmap",
        "files": {
            "//pkgs/sysutils/kbdmap:kbdmap": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/kbdmap:kbdmap.1",
        ],
        "mlinks": [
            "kbdmap.1 vidfont.1",
        ],
        "links": [
            "usr/sbin/vidfont:usr/sbin/kbdmap",
        ],
    },
    {
        "dir": "usr.sbin/kldxref",
        "files": {
            "//pkgs/sysutils/kldxref:kldxref": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/kldxref:kldxref.8",
        ],
    },
    {
        "dir": "usr.sbin/lastlogin",
        "files": {
            "//pkgs/sysutils/lastlogin:lastlogin": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/lastlogin:lastlogin.8",
        ],
    },
    {
        "dir": "usr.sbin/lpr/chkprintcap",
        "files": {
            "//pkgs/print/lpr/chkprintcap:chkprintcap": "usr/sbin:555",
        },
        "man": [
            "//pkgs/print/lpr/chkprintcap:chkprintcap.8",
        ],
    },
    {
        "dir": "usr.sbin/lpr/filters",
        "files": {
            "//pkgs/print/lpr/filters:lpf": "usr/libexec/lpr:555",
        },
    },
    {
        "dir": "usr.sbin/lpr/filters.ru/koi2855",
        "files": {
            "//pkgs/print/lpr/filters.ru/koi2855:koi2855": "usr/libexec/lpr/ru:555",
        },
    },
    {
        "dir": "usr.sbin/lpr/filters.ru/koi2alt",
        "files": {
            "//pkgs/print/lpr/filters.ru/koi2alt:koi2alt": "usr/libexec/lpr/ru:555",
        },
    },
    {
        "dir": "usr.sbin/lpr/lp",
        "files": {
            "//pkgs/print/lpr/lp:lp.sh": "usr/bin:555",
        },
        "renames": {"lp.sh": "lp"},
        "man": [
            "//pkgs/print/lpr/lp:lp.1",
        ],
    },
    {
        "dir": "usr.sbin/lpr/lpc",
        "files": {
            "//pkgs/print/lpr/lpc:lpc": "usr/sbin:2555",
        },
        "man": [
            "//pkgs/print/lpr/lpc:lpc.8",
        ],
    },
    {
        "dir": "usr.sbin/lpr/lpd",
        "files": {
            "//pkgs/print/lpr/lpd:lpd": "usr/sbin:555",
        },
        "man": [
            "//pkgs/print/lpr/lpd:lpd.8",
        ],
    },
    {
        "dir": "usr.sbin/lpr/lpq",
        "files": {
            "//pkgs/print/lpr/lpq:lpq": "usr/bin:6555",
        },
        "man": [
            "//pkgs/print/lpr/lpq:lpq.1",
        ],
    },
    {
        "dir": "usr.sbin/lpr/lpr",
        "files": {
            "//pkgs/print/lpr/lpr:lpr": "usr/bin:6555",
        },
        "man": [
            "//pkgs/print/lpr/lpr:lpr.1",
            "//pkgs/print/lpr/lpr:printcap.5",
        ],
    },
    {
        "dir": "usr.sbin/lpr/lprm",
        "files": {
            "//pkgs/print/lpr/lprm:lprm": "usr/bin:6555",
        },
        "man": [
            "//pkgs/print/lpr/lprm:lprm.1",
        ],
    },
    {
        "dir": "usr.sbin/lpr/lptest",
        "files": {
            "//pkgs/print/lpr/lptest:lptest": "usr/sbin:555",
        },
        "man": [
            "//pkgs/print/lpr/lptest:lptest.1",
        ],
    },
    {
        "dir": "usr.sbin/lpr/pac",
        "files": {
            "//pkgs/print/lpr/pac:pac": "usr/sbin:555",
        },
        "man": [
            "//pkgs/print/lpr/pac:pac.8",
        ],
    },
    {
        "dir": "usr.sbin/lptcontrol",
        "files": {
            "//pkgs/print/lptcontrol:lptcontrol": "usr/sbin:555",
        },
        "man": [
            "//pkgs/print/lptcontrol:lptcontrol.8",
        ],
    },
    # review: FILES token ${SRCTOP}/etc/mail/mailer.conf
    {
        "dir": "usr.sbin/mailwrapper",
        "files": {
            "//pkgs/mail/mailwrapper:mailwrapper": "usr/sbin:555",
        },
        "man": [
            "//pkgs/mail/mailwrapper:mailwrapper.8",
        ],
        "symlinks": [
            "usr/bin/mailq:../sbin/mailwrapper",
            "usr/bin/newaliases:../sbin/mailwrapper",
            "usr/sbin/hoststat:mailwrapper",
            "usr/sbin/purgestat:mailwrapper",
            "usr/sbin/sendmail:mailwrapper",
        ],
    },
    # review: includes ${SRCDIR}/cd9660/Makefile.inc
    # review: includes ${SRCDIR}/ffs/Makefile.inc
    # review: includes ${SRCDIR}/msdos/Makefile.inc
    {
        "dir": "usr.sbin/makefs",
        "files": {
            "//pkgs/filesystems/makefs:makefs": "usr/sbin:555",
        },
        "man": [
            "//pkgs/filesystems/makefs:makefs.8",
        ],
    },
    {
        "dir": "usr.sbin/manctl",
        "files": {
            "//pkgs/sysutils/manctl:manctl.sh": "usr/sbin:555",
        },
        "renames": {"manctl.sh": "manctl"},
        "man": [
            "//pkgs/sysutils/manctl:manctl.8",
        ],
    },
    {
        "dir": "usr.sbin/memcontrol",
        "files": {
            "//pkgs/sysutils/memcontrol:memcontrol": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/memcontrol:memcontrol.8",
        ],
    },
    {
        "dir": "usr.sbin/mfiutil",
        "files": {
            "//pkgs/sysutils/mfiutil:mfiutil": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/mfiutil:mfiutil.8",
        ],
        "mlinks": [
            "mfiutil.8 mrsasutil.8",
        ],
        "links": [
            "usr/sbin/mrsasutil:usr/sbin/mfiutil",
        ],
    },
    # review: MAN token ${PROG}.8
    {
        "dir": "usr.sbin/mixer",
        "files": {
            "//pkgs/sysutils/mixer:mixer": "usr/sbin:555",
        },
    },
    {
        "dir": "usr.sbin/mld6query",
        "files": {
            "//pkgs/net/mld6query:mld6query": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/mld6query:mld6query.8",
        ],
    },
    {
        "dir": "usr.sbin/mlx5tool",
        "files": {
            "//pkgs/sysutils/mlx5tool:mlx5tool": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/mlx5tool:mlx5tool.8",
        ],
    },
    {
        "dir": "usr.sbin/mlxcontrol",
        "files": {
            "//pkgs/sysutils/mlxcontrol:mlxcontrol": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/mlxcontrol:mlxcontrol.8",
        ],
    },
    {
        "dir": "usr.sbin/mount_smbfs",
        "files": {
            "//pkgs/filesystems/mount_smbfs:mount_smbfs": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/smbfs:mount_smbfs/mount_smbfs.8",
        ],
    },
    {
        "dir": "usr.sbin/mountd",
        "files": {
            "//pkgs/net/mountd:mountd": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/mountd:exports.5",
            "//pkgs/net/mountd:netgroup.5",
            "//pkgs/net/mountd:mountd.8",
        ],
    },
    # review: FILES token ${QUIRKS:S|^|quirks/|}
    {
        "dir": "usr.sbin/moused/moused",
        "files": {
            "//pkgs/sysutils/moused/moused:moused": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/moused/moused:moused.8",
            "//pkgs/sysutils/moused/moused:moused.conf.5",
        ],
    },
    # review: MAN token ${PROG}.8
    {
        "dir": "usr.sbin/moused/msconvd",
        "files": {
            "//pkgs/sysutils/moused/msconvd:msconvd": "usr/sbin:555",
        },
    },
    {
        "dir": "usr.sbin/mpsutil",
        "files": {
            "//pkgs/sysutils/mpsutil:mpsutil": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/mpsutil:mpsutil.8",
        ],
        "mlinks": [
            "mpsutil.8 mprutil.8",
        ],
        "links": [
            "usr/sbin/mprutil:usr/sbin/mpsutil",
        ],
    },
    {
        "dir": "usr.sbin/mptable",
        "files": {
            "//pkgs/sysutils/mptable:mptable": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/mptable:mptable.1",
        ],
    },
    {
        "dir": "usr.sbin/mptutil",
        "files": {
            "//pkgs/sysutils/mptutil:mptutil": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/mptutil:mptutil.8",
        ],
    },
    {
        "dir": "usr.sbin/mtest",
        "files": {
            "//pkgs/sysutils/mtest:mtest": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/mtest:mtest.8",
        ],
    },
    {
        "dir": "usr.sbin/ndp",
        "files": {
            "//pkgs/net/ndp:ndp": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/ndp:ndp.8",
        ],
    },
    {
        "dir": "usr.sbin/newsyslog",
        "files": {
            "//pkgs/sysutils/newsyslog:newsyslog": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/newsyslog:newsyslog.8",
            "//pkgs/sysutils/newsyslog:newsyslog.conf.5",
        ],
    },
    {
        "dir": "usr.sbin/nfscbd",
        "files": {
            "//pkgs/net/nfscbd:nfscbd": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/nfscbd:nfscbd.8",
        ],
    },
    {
        "dir": "usr.sbin/nfsd",
        "files": {
            "//pkgs/net/nfsd:nfsd": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/nfsd:nfsd.8",
            "//pkgs/net/nfsd:nfsv4.4",
            "//pkgs/net/nfsd:stablerestart.5",
            "//pkgs/net/nfsd:pnfs.4",
            "//pkgs/net/nfsd:pnfsserver.4",
        ],
    },
    {
        "dir": "usr.sbin/nfsdtop",
        "files": {
            "//pkgs/net/nfsdtop:nfsdtop": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/nfsdtop:nfsdtop.8",
        ],
    },
    {
        "dir": "usr.sbin/nfsdumpstate",
        "files": {
            "//pkgs/net/nfsdumpstate:nfsdumpstate": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/nfsdumpstate:nfsdumpstate.8",
        ],
    },
    {
        "dir": "usr.sbin/nfsrevoke",
        "files": {
            "//pkgs/net/nfsrevoke:nfsrevoke": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/nfsrevoke:nfsrevoke.8",
        ],
    },
    {
        "dir": "usr.sbin/nfsuserd",
        "files": {
            "//pkgs/net/nfsuserd:nfsuserd": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/nfsuserd:nfsuserd.8",
        ],
    },
    {
        "dir": "usr.sbin/ngctl",
        "files": {
            "//pkgs/net/ngctl:ngctl": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/ngctl:ngctl.8",
        ],
    },
    {
        "dir": "usr.sbin/nghook",
        "files": {
            "//pkgs/net/nghook:nghook": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/nghook:nghook.8",
        ],
    },
    {
        "dir": "usr.sbin/nmtree",
        "files": {
            "//pkgs/sysutils/nmtree:mtree": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/nmtree:mtree.5",
            "//pkgs/devel/mtree:mtree.8",
        ],
        "mlinks": [
            "mtree.8 nmtree.8",
        ],
        "links": [
            "usr/sbin/nmtree:usr/sbin/mtree",
        ],
    },
    {
        "dir": "usr.sbin/nologin",
        "files": {
            "//pkgs/sysutils/nologin:nologin": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/nologin:nologin.5",
            "//pkgs/sysutils/nologin:nologin.8",
        ],
        "symlinks": [
            "sbin/nologin:../usr/sbin/nologin",
        ],
    },
    {
        "dir": "usr.sbin/nscd",
        "files": {
            "//pkgs/net/nscd:nscd": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/nscd:nscd.conf.5",
            "//pkgs/net/nscd:nscd.8",
        ],
    },
    {
        "dir": "usr.sbin/ntp/doc",
        "files": {
            "//pkgs/net/ntp-src:html/access.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/accopt.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/assoc.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/audio.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/authentic.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/authopt.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/autokey.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/bugs.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/build.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/clock.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/clockopt.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/cluster.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/comdex.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/config.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/confopt.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/copyright.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/debug.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/decode.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/discipline.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/discover.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/extern.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/filter.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/hints.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/history.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/howto.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/huffpuff.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/index.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/kern.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/kernpps.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/keygen.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/leap.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/miscopt.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/monopt.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/msyslog.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:util/ntp-keygen.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/ntp-wait.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:ntpd/ntp.conf.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:ntpd/ntp.keys.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/ntp_conf.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/ntpd.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/ntpdate.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/ntpdc.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/ntpdsim.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/ntpdsim_new.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/ntpq.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:ntpsnmpd/ntpsnmpd.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/ntptime.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/ntptrace.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/orphan.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/parsedata.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/parsenew.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/poll.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/pps.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/prefer.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/quick.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/rate.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/rdebug.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/refclock.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/release.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/select.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/sitemap.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/sntp.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/stats.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/tickadj.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/warp.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/xleave.html": "usr/share/doc/ntp:444",
            "//pkgs/net/ntp-src:html/drivers/driver1.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/driver10.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/driver11.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/driver12.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/driver16.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/driver18.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/driver19.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/driver20.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/driver22.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/driver26.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/driver27.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/driver28.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/driver29.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/driver3.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/driver30.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/driver31.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/driver32.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/driver33.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/driver34.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/driver35.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/driver36.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/driver37.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/driver38.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/driver39.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/driver4.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/driver40.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/driver42.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/driver43.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/driver44.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/driver45.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/driver46.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/driver5.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/driver6.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/driver7.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/driver8.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/driver9.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/mx4200data.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/oncore-shmem.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/tf582_4.html": "usr/share/doc/ntp/drivers:444",
            "//pkgs/net/ntp-src:html/drivers/icons/home.gif": "usr/share/doc/ntp/drivers/icons:444",
            "//pkgs/net/ntp-src:html/drivers/icons/mail2.gif": "usr/share/doc/ntp/drivers/icons:444",
            "//pkgs/net/ntp-src:html/drivers/scripts/footer.txt": "usr/share/doc/ntp/drivers/scripts:444",
            "//pkgs/net/ntp-src:html/drivers/scripts/style.css": "usr/share/doc/ntp/drivers/scripts:444",
            "//pkgs/net/ntp-src:html/hints/a-ux": "usr/share/doc/ntp/hints:444",
            "//pkgs/net/ntp-src:html/hints/aix": "usr/share/doc/ntp/hints:444",
            "//pkgs/net/ntp-src:html/hints/bsdi": "usr/share/doc/ntp/hints:444",
            "//pkgs/net/ntp-src:html/hints/changes": "usr/share/doc/ntp/hints:444",
            "//pkgs/net/ntp-src:html/hints/decosf1": "usr/share/doc/ntp/hints:444",
            "//pkgs/net/ntp-src:html/hints/decosf2": "usr/share/doc/ntp/hints:444",
            "//pkgs/net/ntp-src:html/hints/freebsd": "usr/share/doc/ntp/hints:444",
            "//pkgs/net/ntp-src:html/hints/hpux": "usr/share/doc/ntp/hints:444",
            "//pkgs/net/ntp-src:html/hints/linux": "usr/share/doc/ntp/hints:444",
            "//pkgs/net/ntp-src:html/hints/mpeix": "usr/share/doc/ntp/hints:444",
            "//pkgs/net/ntp-src:html/hints/notes-xntp-v3": "usr/share/doc/ntp/hints:444",
            "//pkgs/net/ntp-src:html/hints/parse": "usr/share/doc/ntp/hints:444",
            "//pkgs/net/ntp-src:html/hints/refclocks": "usr/share/doc/ntp/hints:444",
            "//pkgs/net/ntp-src:html/hints/rs6000": "usr/share/doc/ntp/hints:444",
            "//pkgs/net/ntp-src:html/hints/sco.html": "usr/share/doc/ntp/hints:444",
            "//pkgs/net/ntp-src:html/hints/sgi": "usr/share/doc/ntp/hints:444",
            "//pkgs/net/ntp-src:html/hints/solaris-dosynctodr.html": "usr/share/doc/ntp/hints:444",
            "//pkgs/net/ntp-src:html/hints/solaris.html": "usr/share/doc/ntp/hints:444",
            "//pkgs/net/ntp-src:html/hints/solaris.xtra.4023118": "usr/share/doc/ntp/hints:444",
            "//pkgs/net/ntp-src:html/hints/solaris.xtra.4095849": "usr/share/doc/ntp/hints:444",
            "//pkgs/net/ntp-src:html/hints/solaris.xtra.S99ntpd": "usr/share/doc/ntp/hints:444",
            "//pkgs/net/ntp-src:html/hints/solaris.xtra.patchfreq": "usr/share/doc/ntp/hints:444",
            "//pkgs/net/ntp-src:html/hints/sun4": "usr/share/doc/ntp/hints:444",
            "//pkgs/net/ntp-src:html/hints/svr4-dell": "usr/share/doc/ntp/hints:444",
            "//pkgs/net/ntp-src:html/hints/svr4_package": "usr/share/doc/ntp/hints:444",
            "//pkgs/net/ntp-src:html/hints/todo": "usr/share/doc/ntp/hints:444",
            "//pkgs/net/ntp-src:html/hints/vxworks.html": "usr/share/doc/ntp/hints:444",
            "//pkgs/net/ntp-src:html/hints/winnt.html": "usr/share/doc/ntp/hints:444",
            "//pkgs/net/ntp-src:html/icons/home.gif": "usr/share/doc/ntp/icons:444",
            "//pkgs/net/ntp-src:html/icons/mail2.gif": "usr/share/doc/ntp/icons:444",
            "//pkgs/net/ntp-src:html/icons/sitemap.png": "usr/share/doc/ntp/icons:444",
            "//pkgs/net/ntp-src:html/pic/9400n.jpg": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/alice11.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/alice13.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/alice15.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/alice23.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/alice31.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/alice32.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/alice35.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/alice38.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/alice44.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/alice47.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/alice51.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/alice61.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/barnstable.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/beaver.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/boom3.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/boom3a.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/boom4.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/broad.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/bustardfly.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/c51.jpg": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/description.jpg": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/discipline.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/dogsnake.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/driver29.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/driver43_1.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/driver43_2.jpg": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/fg6021.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/fg6039.jpg": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/fig_3_1.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/flatheads.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/flt1.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/flt2.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/flt3.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/flt4.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/flt5.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/flt6.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/flt7.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/flt8.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/flt9.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/freq1211.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/gadget.jpg": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/gps167.jpg": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/group.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/hornraba.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/igclock.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/neoclock4x.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/offset1211.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/oncore_evalbig.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/oncore_remoteant.jpg": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/oncore_utplusbig.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/oz2.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/panda.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/pd_om006.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/pd_om011.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/peer.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/pogo.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/pogo1a.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/pogo3a.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/pogo4.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/pogo5.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/pogo6.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/pogo7.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/pogo8.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/pzf509.jpg": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/pzf511.jpg": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/rabbit.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/radio2.jpg": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/sheepb.jpg": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/stack1a.jpg": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/stats.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/sx5.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/thunderbolt.jpg": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/time1.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/tonea.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/tribeb.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/pic/wingdorothy.gif": "usr/share/doc/ntp/pic:444",
            "//pkgs/net/ntp-src:html/scripts/accopt.txt": "usr/share/doc/ntp/scripts:444",
            "//pkgs/net/ntp-src:html/scripts/audio.txt": "usr/share/doc/ntp/scripts:444",
            "//pkgs/net/ntp-src:html/scripts/authopt.txt": "usr/share/doc/ntp/scripts:444",
            "//pkgs/net/ntp-src:html/scripts/clockopt.txt": "usr/share/doc/ntp/scripts:444",
            "//pkgs/net/ntp-src:html/scripts/command.txt": "usr/share/doc/ntp/scripts:444",
            "//pkgs/net/ntp-src:html/scripts/config.txt": "usr/share/doc/ntp/scripts:444",
            "//pkgs/net/ntp-src:html/scripts/confopt.txt": "usr/share/doc/ntp/scripts:444",
            "//pkgs/net/ntp-src:html/scripts/external.txt": "usr/share/doc/ntp/scripts:444",
            "//pkgs/net/ntp-src:html/scripts/footer.txt": "usr/share/doc/ntp/scripts:444",
            "//pkgs/net/ntp-src:html/scripts/hand.txt": "usr/share/doc/ntp/scripts:444",
            "//pkgs/net/ntp-src:html/scripts/install.txt": "usr/share/doc/ntp/scripts:444",
            "//pkgs/net/ntp-src:html/scripts/manual.txt": "usr/share/doc/ntp/scripts:444",
            "//pkgs/net/ntp-src:html/scripts/misc.txt": "usr/share/doc/ntp/scripts:444",
            "//pkgs/net/ntp-src:html/scripts/miscopt.txt": "usr/share/doc/ntp/scripts:444",
            "//pkgs/net/ntp-src:html/scripts/monopt.txt": "usr/share/doc/ntp/scripts:444",
            "//pkgs/net/ntp-src:html/scripts/refclock.txt": "usr/share/doc/ntp/scripts:444",
            "//pkgs/net/ntp-src:html/scripts/special.txt": "usr/share/doc/ntp/scripts:444",
            "//pkgs/net/ntp-src:html/scripts/style.css": "usr/share/doc/ntp/scripts:444",
        },
        "man": [
            "//pkgs/net/ntp/doc:ntp.conf.5",
            "//pkgs/net/ntp/doc:ntp.keys.5",
            "//pkgs/net/ntp/doc:ntp-keygen.8",
            "//pkgs/net/ntp/doc:ntpd.8",
            "//pkgs/net/ntp/doc:ntpdate.8",
            "//pkgs/net/ntp/doc:ntpdc.8",
            "//pkgs/net/ntp/doc:ntpq.8",
            "//pkgs/net/ntp/doc:ntptime.8",
            "//pkgs/net/ntp/doc:sntp.8",
        ],
    },
    {
        "dir": "usr.sbin/ntp/ntp-keygen",
        "files": {
            "//pkgs/net/ntp-net/ntp-keygen:ntp-keygen": "usr/sbin:555",
        },
    },
    {
        "dir": "usr.sbin/ntp/ntpd",
        "files": {
            "//pkgs/net/ntp-net/ntpd:leap-seconds": "ETC_NTP:644",
            "//pkgs/net/ntp-net/ntpd:ntpd": "usr/sbin:555",
        },
    },
    {
        "dir": "usr.sbin/ntp/ntpdate",
        "files": {
            "//pkgs/net/ntp-net/ntpdate:ntpdate": "usr/sbin:555",
        },
    },
    {
        "dir": "usr.sbin/ntp/ntpdc",
        "files": {
            "//pkgs/net/ntp-net/ntpdc:ntpdc": "usr/sbin:555",
        },
    },
    {
        "dir": "usr.sbin/ntp/ntpq",
        "files": {
            "//pkgs/net/ntp-net/ntpq:ntpq": "usr/bin:555",
        },
    },
    {
        "dir": "usr.sbin/ntp/ntptime",
        "files": {
            "//pkgs/net/ntp-net/ntptime:ntptime": "usr/sbin:555",
        },
    },
    {
        "dir": "usr.sbin/ntp/sntp",
        "files": {
            "//pkgs/net/ntp-net/sntp:sntp": "usr/sbin:555",
        },
    },
    {
        "dir": "usr.sbin/ofwdump",
        "files": {
            "//pkgs/sysutils/ofwdump:ofwdump": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/ofwdump:ofwdump.8",
        ],
    },
    {
        "dir": "usr.sbin/pciconf",
        "files": {
            "//pkgs/sysutils/pciconf:pciconf": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/pciconf:pciconf.8",
        ],
    },
    {
        "dir": "usr.sbin/periodic",
        "files": {
            "//pkgs/sysutils/periodic:periodic.sh": "usr/sbin:555",
        },
        "renames": {"periodic.sh": "periodic"},
        "man": [
            "//pkgs/sysutils/periodic:periodic.8",
        ],
    },
    {
        "dir": "usr.sbin/pmc",
        "files": {
            "//pkgs/devel/pmc:pmc": "usr/sbin:555",
        },
    },
    {
        "dir": "usr.sbin/pmcannotate",
        "files": {
            "//pkgs/devel/pmcannotate:pmcannotate": "usr/sbin:555",
        },
        "man": [
            "//pkgs/devel/pmcannotate:pmcannotate.8",
        ],
    },
    {
        "dir": "usr.sbin/pmccontrol",
        "files": {
            "//pkgs/devel/pmccontrol:pmccontrol": "usr/sbin:555",
        },
        "man": [
            "//pkgs/devel/pmccontrol:pmccontrol.8",
        ],
    },
    {
        "dir": "usr.sbin/pmcstat",
        "files": {
            "//pkgs/devel/pmcstat:pmcstat": "usr/sbin:555",
        },
        "man": [
            "//pkgs/devel/pmcstat:pmcstat.8",
        ],
    },
    {
        "dir": "usr.sbin/pmcstudy",
        "files": {
            "//pkgs/devel/pmcstudy:pmcstudy": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/pmcstudy:pmcstudy.8",
        ],
    },
    {
        "dir": "usr.sbin/pnfsdscopymr",
        "files": {
            "//pkgs/net/pnfsdscopymr:pnfsdscopymr": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/pnfsdscopymr:pnfsdscopymr.8",
        ],
    },
    {
        "dir": "usr.sbin/pnfsdsfile",
        "files": {
            "//pkgs/net/pnfsdsfile:pnfsdsfile": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/pnfsdsfile:pnfsdsfile.8",
        ],
    },
    {
        "dir": "usr.sbin/pnfsdskill",
        "files": {
            "//pkgs/net/pnfsdskill:pnfsdskill": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/pnfsdskill:pnfsdskill.8",
        ],
    },
    {
        "dir": "usr.sbin/powerd",
        "files": {
            "//pkgs/sysutils/powerd:powerd": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/powerd:powerd.8",
        ],
    },
    {
        "dir": "usr.sbin/praudit",
        "files": {
            "//pkgs/security/praudit:praudit": "usr/sbin:555",
        },
        "man": [
            "//pkgs/security/openbsm:bin/praudit/praudit.1",
        ],
    },
    {
        "dir": "usr.sbin/prometheus_sysctl_exporter",
        "files": {
            "//pkgs/sysutils/prometheus_sysctl_exporter:prometheus_sysctl_exporter": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/prometheus_sysctl_exporter:prometheus_sysctl_exporter.8",
        ],
    },
    {
        "dir": "usr.sbin/pstat",
        "files": {
            "//pkgs/sysutils/pstat:pstat": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/pstat:pstat.8",
        ],
        "mlinks": [
            "pstat.8 swapinfo.8",
        ],
        "links": [
            "usr/sbin/swapinfo:usr/sbin/pstat",
        ],
    },
    {
        "dir": "usr.sbin/pw",
        "files": {
            "//pkgs/sysutils/pw:pw": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/pw:pw.conf.5",
            "//pkgs/sysutils/pw:pw.8",
        ],
    },
    {
        "dir": "usr.sbin/pw/tests",
        "tests": ["//pkgs/sysutils/pw/tests:install", "//pkgs/sysutils/pw/tests:data", "usr/tests/usr.sbin/pw"],
    },
    {
        "dir": "usr.sbin/pwd_mkdb",
        "files": {
            "//pkgs/sysutils/pwd_mkdb:pwd_mkdb": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/pwd_mkdb:pwd_mkdb.8",
        ],
    },
    {
        "dir": "usr.sbin/pwm",
        "files": {
            "//pkgs/sysutils/pwm:pwm": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/pwm:pwm.8",
        ],
    },
    {
        "dir": "usr.sbin/quot",
        "files": {
            "//pkgs/filesystems/quot:quot": "usr/sbin:555",
        },
        "man": [
            "//pkgs/filesystems/quot:quot.8",
        ],
    },
    {
        "dir": "usr.sbin/quotaon",
        "files": {
            "//pkgs/filesystems/quotaon:quotaon": "usr/sbin:555",
        },
        "man": [
            "//pkgs/filesystems/quotaon:quotaon.8",
        ],
        "mlinks": [
            "quotaon.8 quotaoff.8",
        ],
        "links": [
            "usr/sbin/quotaoff:usr/sbin/quotaon",
        ],
    },
    {
        "dir": "usr.sbin/rarpd",
        "files": {
            "//pkgs/net/rarpd:rarpd": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/rarpd:rarpd.8",
        ],
    },
    {
        "dir": "usr.sbin/repquota",
        "files": {
            "//pkgs/filesystems/repquota:repquota": "usr/sbin:555",
        },
        "man": [
            "//pkgs/filesystems/repquota:repquota.8",
        ],
    },
    {
        "dir": "usr.sbin/rip6query",
        "files": {
            "//pkgs/net/rip6query:rip6query": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/rip6query:rip6query.8",
        ],
    },
    {
        "dir": "usr.sbin/rmt",
        "files": {
            "//pkgs/sysutils/rmt:rmt": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/rmt:rmt.8",
        ],
    },
    {
        "dir": "usr.sbin/route6d",
        "files": {
            "//pkgs/net/route6d:route6d": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/route6d:route6d.8",
        ],
    },
    {
        "dir": "usr.sbin/rpc.lockd",
        "files": {
            "//pkgs/net/rpc.lockd:rpc.lockd": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/rpc.lockd:rpc.lockd.8",
        ],
        "mlinks": [
            "rpc.lockd.8 lockd.8",
        ],
    },
    {
        "dir": "usr.sbin/rpc.statd",
        "files": {
            "//pkgs/net/rpc.statd:rpc.statd": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/rpc.statd:rpc.statd.8",
        ],
    },
    {
        "dir": "usr.sbin/rpc.tlsclntd",
        "files": {
            "//pkgs/net/rpc.tlsclntd:rpc.tlsclntd": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/rpc.tlsclntd:rpc.tlsclntd.8",
        ],
    },
    {
        "dir": "usr.sbin/rpc.tlsservd",
        "files": {
            "//pkgs/net/rpc.tlsservd:rpc.tlsservd": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/rpc.tlsservd:rpc.tlsservd.8",
        ],
    },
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
        "dir": "usr.sbin/rpc.ypupdated",
        "files": {
            "//pkgs/net/rpc.ypupdated:rpc.ypupdated": "usr/sbin:555",
        },
    },
    {
        "dir": "usr.sbin/rpc.ypxfrd",
        "files": {
            "//pkgs/net/rpc.ypxfrd:rpc.ypxfrd": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/rpc.ypxfrd:rpc.ypxfrd.8",
        ],
    },
    {
        "dir": "usr.sbin/rpcbind",
        "files": {
            "//pkgs/net/rpcbind:rpcbind": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/rpcbind:rpcbind.8",
        ],
    },
    {
        "dir": "usr.sbin/rrenumd",
        "files": {
            "//pkgs/net/rrenumd:rrenumd": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/rrenumd:rrenumd.conf.5",
            "//pkgs/net/rrenumd:rrenumd.8",
        ],
    },
    {
        "dir": "usr.sbin/rtadvctl",
        "files": {
            "//pkgs/net/rtadvctl:rtadvctl": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/rtadvctl:rtadvctl.8",
        ],
    },
    {
        "dir": "usr.sbin/rtadvd",
        "files": {
            "//pkgs/net/rtadvd:rtadvd": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/rtadvd:rtadvd.conf.5",
            "//pkgs/net/rtadvd:rtadvd.8",
        ],
    },
    {
        "dir": "usr.sbin/rtprio",
        "files": {
            "//pkgs/sysutils/rtprio:rtprio": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/rtprio:rtprio.1",
        ],
        "mlinks": [
            "rtprio.1 idprio.1",
        ],
        "links": [
            "usr/sbin/idprio:usr/sbin/rtprio",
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
    {
        "dir": "usr.sbin/rwhod",
        "files": {
            "//pkgs/net/rwhod:rwhod": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/rwhod:rwhod.8",
        ],
    },
    {
        "dir": "usr.sbin/sa",
        "files": {
            "//pkgs/sysutils/sa:sa": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/sa:sa.8",
        ],
    },
    {
        "dir": "usr.sbin/service",
        "files": {
            "//pkgs/sysutils/service:service.sh": "usr/sbin:555",
        },
        "renames": {"service.sh": "service"},
        "man": [
            "//pkgs/sysutils/service:service.8",
        ],
    },
    {
        "dir": "usr.sbin/services_mkdb",
        "files": {
            "//pkgs/sysutils/services_mkdb:services_mkdb": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/services_mkdb:services_mkdb.8",
        ],
    },
    {
        "dir": "usr.sbin/sesutil",
        "files": {
            "//pkgs/sysutils/sesutil:sesutil": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/sesutil:sesutil.8",
        ],
    },
    {
        "dir": "usr.sbin/setaudit",
        "files": {
            "//pkgs/security/setaudit:setaudit": "usr/sbin:555",
        },
        "man": [
            "//pkgs/security/setaudit:setaudit.8",
        ],
    },
    {
        "dir": "usr.sbin/setfib",
        "files": {
            "//pkgs/sysutils/setfib:setfib": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/setfib:setfib.1",
        ],
    },
    {
        "dir": "usr.sbin/setfmac",
        "files": {
            "//pkgs/security/setfmac:setfmac": "usr/sbin:555",
        },
        "man": [
            "//pkgs/security/setfmac:setfmac.8",
            "//pkgs/security/setfmac:setfsmac.8",
        ],
        "links": [
            "usr/sbin/setfsmac:usr/sbin/setfmac",
        ],
    },
    {
        "dir": "usr.sbin/setpmac",
        "files": {
            "//pkgs/security/setpmac:setpmac": "usr/sbin:555",
        },
        "man": [
            "//pkgs/security/setpmac:setpmac.8",
        ],
    },
    {
        "dir": "usr.sbin/smbmsg",
        "files": {
            "//pkgs/sysutils/smbmsg:smbmsg": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/smbmsg:smbmsg.8",
        ],
    },
    {
        "dir": "usr.sbin/snapinfo",
        "files": {
            "//pkgs/sysutils/snapinfo:snapinfo": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/snapinfo:snapinfo.8",
        ],
    },
    # review: MAN token ${PROG}.8
    {
        "dir": "usr.sbin/sndctl",
        "files": {
            "//pkgs/sysutils/sndctl:sndctl": "usr/sbin:555",
        },
    },
    {
        "dir": "usr.sbin/spi",
        "files": {
            "//pkgs/sysutils/spi:spi": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/spi:spi.8",
        ],
    },
    {
        "dir": "usr.sbin/spkrtest",
        "files": {
            "//pkgs/sysutils/spkrtest:spkrtest.sh": "usr/sbin:555",
        },
        "renames": {"spkrtest.sh": "spkrtest"},
        "man": [
            "//pkgs/sysutils/spkrtest:spkrtest.8",
        ],
    },
    {
        "dir": "usr.sbin/spray",
        "files": {
            "//pkgs/net/spray:spray": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/spray:spray.8",
        ],
    },
    {
        "dir": "usr.sbin/sysconf",
        "files": {
            "//pkgs/sysutils/sysconf:sysconf": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/sysconf:sysconf.8",
            "//pkgs/sysutils/sysconf:sysconf-generic.8",
            "//pkgs/sysutils/sysconf:sysconf-loader.8",
            "//pkgs/sysutils/sysconf:sysconf-make.8",
            "//pkgs/sysutils/sysconf:sysconf-pkg.8",
            "//pkgs/sysutils/sysconf:sysconf-poudriere.8",
            "//pkgs/sysutils/sysconf:sysconf-rc.8",
            "//pkgs/sysutils/sysconf:sysconf-src.8",
            "//pkgs/sysutils/sysconf:sysconf-sysctl.8",
            "//pkgs/sysutils/sysconf:sysconf-targets.8",
            "//pkgs/sysutils/sysconf:sysconf-ucl.8",
        ],
    },
    {
        "dir": "usr.sbin/syslogd",
        "files": {
            "//pkgs/net/syslogd:lpr.conf": "etc/syslog.d:644",
            "//pkgs/net/syslogd:ppp.conf": "etc/syslog.d:644",
            "//pkgs/net/syslogd:syslog.conf": "etc:644",
            "//pkgs/net/syslogd:syslogd": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/syslogd:syslog.conf.5",
            "//pkgs/net/syslogd:syslogd.8",
        ],
    },
    {
        "dir": "usr.sbin/sysrc",
        "files": {
            "//pkgs/sysutils/sysrc:sysrc": "usr/sbin:555",
            "//pkgs/sysutils/sysrc:sysrc.subr": "usr/share/sysrc:444",
        },
        "man": [
            "//pkgs/sysutils/sysrc:sysrc.8",
        ],
    },
    {
        "dir": "usr.sbin/tcpdrop",
        "files": {
            "//pkgs/net/tcpdrop:tcpdrop": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/tcpdrop:tcpdrop.8",
        ],
    },
    {
        "dir": "usr.sbin/tcpdump/tcpdump",
        "files": {
            "//pkgs/net/tcpdump/tcpdump:tcpdump": "usr/sbin:555",
        },
        "man": [
            "//build/nix/world:tcpdump.1",
        ],
    },
    {
        "dir": "usr.sbin/tcpsso",
        "files": {
            "//pkgs/net/tcpsso:tcpsso": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/tcpsso:tcpsso.8",
        ],
    },
    {
        "dir": "usr.sbin/traceroute",
        "files": {
            "//pkgs/net/traceroute:traceroute": "usr/sbin:4555",
        },
        "man": [
            "//pkgs/net/traceroute:traceroute.8",
        ],
    },
    {
        "dir": "usr.sbin/traceroute6",
        "files": {
            "//pkgs/net/traceroute6:traceroute6": "usr/sbin:4555",
        },
        "man": [
            "//pkgs/net/traceroute6:traceroute6.8",
        ],
    },
    {
        "dir": "usr.sbin/trim",
        "files": {
            "//pkgs/sysutils/trim:trim": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/trim:trim.8",
        ],
    },
    {
        "dir": "usr.sbin/tzsetup",
        "files": {
            "//pkgs/sysutils/tzsetup:tzsetup": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/tzsetup:tzsetup.8",
        ],
    },
    # review: FILES ar5523.bin not found (generated?)
    {
        "dir": "usr.sbin/uathload",
        "files": {
            "//pkgs/sysutils/uathload:uathload": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/uathload:uathload.8",
        ],
    },
    {
        "dir": "usr.sbin/ugidfw",
        "files": {
            "//pkgs/security/ugidfw:ugidfw": "usr/sbin:555",
        },
        "man": [
            "//pkgs/security/ugidfw:ugidfw.8",
        ],
    },
    {
        "dir": "usr.sbin/uhsoctl",
        "files": {
            "//pkgs/sysutils/uhsoctl:uhsoctl": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/uhsoctl:uhsoctl.1",
        ],
    },
    {
        "dir": "usr.sbin/usbconfig",
        "files": {
            "//pkgs/sysutils/usbconfig:usbconfig": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/usbconfig:usbconfig.8",
        ],
    },
    {
        "dir": "usr.sbin/usbdump",
        "files": {
            "//pkgs/sysutils/usbdump:usbdump": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/usbdump:usbdump.8",
        ],
    },
    {
        "dir": "usr.sbin/utx",
        "files": {
            "//pkgs/sysutils/utx:utx": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/utx:utx.8",
        ],
    },
    {
        "dir": "usr.sbin/valectl",
        "files": {
            "//pkgs/sysutils/valectl:valectl": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/valectl:valectl.8",
        ],
    },
    {
        "dir": "usr.sbin/vidcontrol",
        "files": {
            "//pkgs/sysutils/vidcontrol:vidcontrol": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/vidcontrol:vidcontrol.1",
        ],
    },
    # review: script vigr not found
    {
        "dir": "usr.sbin/vigr",
        "man": [
            "//pkgs/sysutils/vigr:vigr.8",
        ],
    },
    {
        "dir": "usr.sbin/vipw",
        "files": {
            "//pkgs/sysutils/vipw:vipw": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/vipw:vipw.8",
        ],
    },
    {
        "dir": "usr.sbin/wake",
        "files": {
            "//pkgs/net/wake:wake": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/wake:wake.8",
        ],
    },
    {
        "dir": "usr.sbin/watch",
        "files": {
            "//pkgs/sysutils/watch:watch": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/watch:watch.8",
        ],
    },
    {
        "dir": "usr.sbin/watchdogd",
        "files": {
            "//pkgs/sysutils/watchdogd:watchdogd": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/watchdogd:watchdogd.8",
            "//pkgs/sysutils/watchdogd:watchdog.8",
        ],
        "links": [
            "usr/sbin/watchdog:usr/sbin/watchdogd",
        ],
    },
    {
        "dir": "usr.sbin/wlandebug",
        "files": {
            "//pkgs/sysutils/wlandebug:wlandebug": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/wlandebug:wlandebug.8",
        ],
    },
    {
        "dir": "usr.sbin/wlanstat",
        "files": {
            "//pkgs/sysutils/wlanstat:wlanstat": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/wlanstat:wlanstat.8",
        ],
    },
    {
        "dir": "usr.sbin/wpa/hostapd",
        "files": {
            "//pkgs/net/wpa-src:hostapd/hostapd.conf": "usr/share/examples/hostapd:444",
            "//pkgs/net/wpa-src:hostapd/hostapd.eap_user": "usr/share/examples/hostapd:444",
            "//pkgs/net/wpa-src:hostapd/hostapd.wpa_psk": "usr/share/examples/hostapd:444",
            "//pkgs/net/wpa/hostapd:hostapd": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/wpa/hostapd:hostapd.8",
            "//pkgs/net/wpa/hostapd:hostapd.conf.5",
        ],
    },
    {
        "dir": "usr.sbin/wpa/hostapd_cli",
        "files": {
            "//pkgs/net/wpa/hostapd_cli:hostapd_cli": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/wpa/hostapd_cli:hostapd_cli.8",
        ],
    },
    {
        "dir": "usr.sbin/wpa/wpa_cli",
        "files": {
            "//pkgs/net/wpa/wpa_cli:wpa_cli": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/wpa/wpa_cli:wpa_cli.8",
        ],
    },
    {
        "dir": "usr.sbin/wpa/wpa_passphrase",
        "files": {
            "//pkgs/net/wpa/wpa_passphrase:wpa_passphrase": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/wpa/wpa_passphrase:wpa_passphrase.8",
        ],
    },
    {
        "dir": "usr.sbin/wpa/wpa_supplicant",
        "files": {
            "//pkgs/net/wpa-src:wpa_supplicant/wpa_supplicant.conf": "usr/share/examples/etc:444",
            "//pkgs/net/wpa/wpa_supplicant:wpa_supplicant": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/wpa/wpa_supplicant:wpa_supplicant.8",
            "//pkgs/net/wpa/wpa_supplicant:wpa_supplicant.conf.5",
        ],
    },
    {
        "dir": "usr.sbin/yp_mkdb",
        "files": {
            "//pkgs/net/yp_mkdb:yp_mkdb": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/yp_mkdb:yp_mkdb.8",
        ],
    },
    {
        "dir": "usr.sbin/ypbind",
        "files": {
            "//pkgs/net/ypbind:ypbind": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/ypbind:ypbind.8",
        ],
    },
    {
        "dir": "usr.sbin/yppoll",
        "files": {
            "//pkgs/net/yppoll:yppoll": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/yppoll:yppoll.8",
        ],
    },
    {
        "dir": "usr.sbin/yppush",
        "files": {
            "//pkgs/net/yppush:yppush": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/yppush:yppush.8",
        ],
    },
    # review: conditional SYMLINKS
    {
        "dir": "usr.sbin/ypserv",
        "files": {
            "//pkgs/net/ypserv:Makefile.yp": "var/yp:444",
            "//pkgs/net/ypserv:ypinit.sh": "usr/sbin:555",
            "//pkgs/net/ypserv:ypserv": "usr/sbin:555",
        },
        "renames": {"Makefile.yp": "Makefile.dist", "ypinit.sh": "ypinit"},
        "man": [
            "//pkgs/net/ypserv:ypserv.8",
            "//pkgs/net/ypserv:ypinit.8",
        ],
    },
    {
        "dir": "usr.sbin/ypset",
        "files": {
            "//pkgs/net/ypset:ypset": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/ypset:ypset.8",
        ],
    },
    {
        "dir": "usr.sbin/zdump",
        "files": {
            "//pkgs/sysutils/zdump:zdump": "usr/sbin:555",
        },
        "man": [
            "//pkgs/toolchain/tzcode:zdump.8",
        ],
    },
    {
        "dir": "usr.sbin/zic",
        "files": {
            "//pkgs/sysutils/zic:zic": "usr/sbin:555",
        },
        "man": [
            "//pkgs/toolchain/tzcode:zic.8",
        ],
    },
    {
        "dir": "usr.sbin/zonectl",
        "files": {
            "//pkgs/sysutils/zonectl:zonectl": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/zonectl:zonectl.8",
        ],
    },
    {
        "dir": "usr.sbin/zzz",
        "files": {
            "//pkgs/sysutils/zzz:zzz": "usr/sbin:555",
        },
        "man": [
            "//pkgs/sysutils/zzz:zzz.8",
        ],
    },
]
