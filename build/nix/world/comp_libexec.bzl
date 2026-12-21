"""Install layouts of the libexec/ components, drafted by nix/gen-components.py from their Makefiles and settled by hand."""
COMPONENTS = [
    {
        "dir": "libexec/atf/atf-check",
        "files": {
            "//pkgs/devel/atf/atf-check:atf-check": "usr/libexec:555",
        },
        "man": [
            "//pkgs/devel/atf-src:atf-sh/atf-check.1",
        ],
    },
    {
        "dir": "libexec/atf/atf-pytest-wrapper",
        "files": {
            "//pkgs/devel/atf/atf-pytest-wrapper:atf_pytest_wrapper": "usr/libexec:555",
        },
    },
    {
        "dir": "libexec/atf/atf-sh",
        "files": {
            "//pkgs/devel/atf/atf-sh:atf-sh": "usr/libexec:555",
        },
        "man": [
            "//pkgs/devel/atf-src:atf-sh/atf-sh.1",
            "//pkgs/devel/atf-src:atf-sh/atf-sh.3",
        ],
        "mlinks": [
            "atf-sh.3 atf-sh-api.3",
            "atf-sh.3 atf_add_test_case.3",
            "atf-sh.3 atf_check.3",
            "atf-sh.3 atf_check_equal.3",
            "atf-sh.3 atf_config_get.3",
            "atf-sh.3 atf_config_has.3",
            "atf-sh.3 atf_expect_death.3",
            "atf-sh.3 atf_expect_exit.3",
            "atf-sh.3 atf_expect_fail.3",
            "atf-sh.3 atf_expect_pass.3",
            "atf-sh.3 atf_expect_signal.3",
            "atf-sh.3 atf_expect_timeout.3",
            "atf-sh.3 atf_fail.3",
            "atf-sh.3 atf_get.3",
            "atf-sh.3 atf_get_srcdir.3",
            "atf-sh.3 atf_init_test_cases.3",
            "atf-sh.3 atf_pass.3",
            "atf-sh.3 atf_require_kmod.3",
            "atf-sh.3 atf_require_prog.3",
            "atf-sh.3 atf_set.3",
            "atf-sh.3 atf_skip.3",
            "atf-sh.3 atf_test_case.3",
        ],
    },
    {
        "dir": "libexec/atrun",
        "files": {
            "//pkgs/sysutils/atrun:atrun": "usr/libexec:555",
        },
        "man": [
            "//build/nix/world:atrun.8",
        ],
    },
    # review: script ${BLOCKLIST_DIR}/libexec/blocklistd-helper not found
    {
        "dir": "libexec/blocklistd-helper",
        "files": {
            "//pkgs/sysutils/blocklistd-helper:blacklistd-helper": "usr/libexec:555",
        },
    },
    {
        "dir": "libexec/bootpd",
        "files": {
            "//pkgs/net/bootpd:bootpd": "usr/libexec:555",
        },
        "man": [
            "//pkgs/net/bootpd:bootptab.5",
            "//pkgs/net/bootpd:bootpd.8",
        ],
        "mlinks": [
            "bootpd.8 bootpgw.8",
        ],
    },
    {
        "dir": "libexec/bootpd/bootpgw",
        "files": {
            "//pkgs/net/bootpd/bootpgw:bootpgw": "usr/libexec:555",
        },
    },
    {
        "dir": "libexec/bootpd/tools/bootpef",
        "files": {
            "//pkgs/net/bootpd/tools/bootpef:bootpef": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/bootpd/tools/bootpef:bootpef.8",
        ],
    },
    {
        "dir": "libexec/bootpd/tools/bootptest",
        "files": {
            "//pkgs/net/bootpd/tools/bootptest:bootptest": "usr/sbin:555",
        },
        "man": [
            "//pkgs/net/bootpd/tools/bootptest:bootptest.8",
        ],
    },
    {
        "dir": "libexec/comsat",
        "files": {
            "//pkgs/mail/comsat:comsat": "usr/libexec:555",
        },
        "man": [
            "//pkgs/mail/comsat:comsat.8",
        ],
    },
    {
        "dir": "libexec/dma/dma-mbox-create",
        "files": {
            "//pkgs/mail/dma/dma-mbox-create:dma-mbox-create": "usr/libexec:4554",
        },
    },
    {
        "dir": "libexec/dma/dmagent",
        "files": {
            "//pkgs/mail/dma/dmagent:dma": "usr/libexec:2555",
            "//pkgs/mail/dma/dmagent:mailer.conf": "usr/share/examples/dma:444",
        },
        "man": [
            "//pkgs/net/dma:dma.8",
        ],
        "mlinks": [
            "dma.8 dma.conf.5",
        ],
    },
    {
        "dir": "libexec/fingerd",
        "files": {
            "//pkgs/net/fingerd:fingerd": "usr/libexec:555",
        },
        "man": [
            "//pkgs/net/fingerd:fingerd.8",
        ],
    },
    # review: member fbsd.so is not a PROG of the Makefile (build tool or test): not installed
    # review: member freebsd/kenv.so is not a PROG of the Makefile (build tool or test): not installed
    # review: member freebsd/sys/linker.so is not a PROG of the Makefile (build tool or test): not installed
    # review: member hash.so is not a PROG of the Makefile (build tool or test): not installed
    # review: member jail.so is not a PROG of the Makefile (build tool or test): not installed
    # review: member lfs.so is not a PROG of the Makefile (build tool or test): not installed
    # review: member ucl.so is not a PROG of the Makefile (build tool or test): not installed
    # review: includes ${mod}/Makefile.inc
    {
        "dir": "libexec/flua",
        "files": {
            "//pkgs/devel/flua:fbsd.so": "usr/lib/flua:444",
            "//pkgs/devel/flua:flua": "usr/libexec:555",
            "//pkgs/devel/flua:freebsd/kenv.so": "usr/lib/flua/freebsd:444",
            "//pkgs/devel/flua:freebsd/sys/linker.so": "usr/lib/flua/freebsd/sys:444",
            "//pkgs/devel/flua:hash.so": "usr/lib/flua:444",
            "//pkgs/devel/flua:jail.so": "usr/lib/flua:444",
            "//pkgs/devel/flua:lfs.so": "usr/lib/flua:444",
            "//pkgs/devel/flua:ucl.so": "usr/lib/flua:444",
            "//pkgs/devel/flua:yaml.so": "usr/lib/flua:444",
            "//pkgs/textproc/lyaml:lib/lyaml/explicit.lua": "usr/share/flua/lyaml:444",
            "//pkgs/textproc/lyaml:lib/lyaml/functional.lua": "usr/share/flua/lyaml:444",
            "//pkgs/textproc/lyaml:lib/lyaml/implicit.lua": "usr/share/flua/lyaml:444",
            "//pkgs/textproc/lyaml:lib/lyaml/init.lua": "usr/share/flua/lyaml:444",
        },
        "man": [
            "//pkgs/devel/flua:flua.1",
            "//pkgs/devel/flua:libfreebsd/kenv/freebsd.kenv.3lua",
            "//pkgs/devel/flua:libfreebsd/sys/linker/freebsd.sys.linker.3lua",
            "//pkgs/devel/flua:libhash/hash.3lua",
            "//pkgs/devel/flua:libjail/jail.3lua",
        ],
    },
    {
        "dir": "libexec/getty",
        "files": {
            "//pkgs/sysutils/getty:getty": "usr/libexec:555",
        },
        "man": [
            "//pkgs/sysutils/getty:gettytab.5",
            "//pkgs/sysutils/getty:ttys.5",
            "//pkgs/sysutils/getty:getty.8",
        ],
    },
    {
        "dir": "libexec/makewhatis.local",
        "files": {
            "//pkgs/textproc/makewhatis.local:makewhatis.local.sh": "usr/libexec:555",
        },
        "renames": {"makewhatis.local.sh": "makewhatis.local"},
        "man": [
            "//pkgs/textproc/makewhatis.local:makewhatis.local.8",
        ],
    },
    {
        "dir": "libexec/mknetid",
        "files": {
            "//pkgs/net/mknetid:mknetid": "usr/libexec:555",
        },
        "man": [
            "//pkgs/net/mknetid:netid.5",
            "//pkgs/net/mknetid:mknetid.8",
        ],
    },
    {
        "dir": "libexec/nuageinit",
        "files": {
            "//pkgs/sysutils/nuageinit:nuage.lua": "usr/share/flua:444",
            "//pkgs/sysutils/nuageinit:nuageinit": "usr/libexec:555",
        },
        "man": [
            "//pkgs/sysutils/nuageinit:nuageinit.7",
        ],
    },
    {
        "dir": "libexec/nuageinit/tests",
        "tests": ["//pkgs/sysutils/nuageinit/tests:install", "//pkgs/sysutils/nuageinit/tests:data", "usr/tests/libexec/nuageinit"],
    },
    {
        "dir": "libexec/phttpget",
        "files": {
            "//pkgs/net/phttpget:phttpget": "usr/libexec:555",
        },
        "man": [
            "//pkgs/net/phttpget:phttpget.8",
        ],
    },
    {
        "dir": "libexec/pkg-serve",
        "files": {
            "//pkgs/sysutils/pkg-serve:pkg-serve": "usr/libexec:555",
        },
        "man": [
            "//pkgs/sysutils/pkg-serve:pkg-serve.8",
        ],
    },
    {
        "dir": "libexec/pppoed",
        "files": {
            "//pkgs/net/pppoed:pppoed": "usr/libexec:555",
        },
        "man": [
            "//pkgs/net/pppoed:pppoed.8",
        ],
    },
    {
        "dir": "libexec/rbootd",
        "files": {
            "//pkgs/net/rbootd:rbootd": "usr/libexec:555",
        },
        "man": [
            "//pkgs/net/rbootd:rbootd.8",
        ],
    },
    {
        "dir": "libexec/rc",
        "files": {
            "//pkgs/sysutils/rc:netstart": "etc:755",
            "//pkgs/sysutils/rc:network.subr": "etc:644",
            "//pkgs/sysutils/rc:pccard_ether": "etc:755",
            "//pkgs/sysutils/rc:rc": "etc:644",
            "//pkgs/sysutils/rc:rc.bsdextended": "etc:644",
            "//pkgs/sysutils/rc:rc.conf": "etc/defaults:644",
            "//pkgs/sysutils/rc:rc.firewall": "etc:644",
            "//pkgs/sysutils/rc:rc.initdiskless": "etc:644",
            "//pkgs/sysutils/rc:rc.resume": "etc:755",
            "//pkgs/sysutils/rc:rc.shutdown": "etc:644",
            "//pkgs/sysutils/rc:rc.subr": "etc:644",
            "//pkgs/sysutils/rc:rc.suspend": "etc:755",
        },
    },
    {
        "dir": "libexec/revnetgroup",
        "files": {
            "//pkgs/net/revnetgroup:revnetgroup": "usr/libexec:555",
        },
        "man": [
            "//pkgs/net/revnetgroup:revnetgroup.8",
        ],
    },
    {
        "dir": "libexec/rpc.rquotad",
        "files": {
            "//pkgs/net/rpc.rquotad:rpc.rquotad": "usr/libexec:555",
        },
        "man": [
            "//pkgs/net/rpc.rquotad:rpc.rquotad.8",
        ],
    },
    {
        "dir": "libexec/rpc.rstatd",
        "files": {
            "//pkgs/net/rpc.rstatd:rpc.rstatd": "usr/libexec:555",
        },
        "man": [
            "//pkgs/net/rpc.rstatd:rpc.rstatd.8",
        ],
    },
    {
        "dir": "libexec/rpc.rusersd",
        "files": {
            "//pkgs/net/rpc.rusersd:rpc.rusersd": "usr/libexec:555",
        },
        "man": [
            "//pkgs/net/rpc.rusersd:rpc.rusersd.8",
        ],
    },
    {
        "dir": "libexec/rpc.rwalld",
        "files": {
            "//pkgs/net/rpc.rwalld:rpc.rwalld": "usr/libexec:555",
        },
        "man": [
            "//pkgs/net/rpc.rwalld:rpc.rwalld.8",
        ],
    },
    {
        "dir": "libexec/rpc.sprayd",
        "files": {
            "//pkgs/net/rpc.sprayd:rpc.sprayd": "usr/libexec:555",
        },
        "man": [
            "//pkgs/net/rpc.sprayd:rpc.sprayd.8",
        ],
    },
    # review: includes ${RTLD_ELF_DIR}/${RTLD_ARCH}/Makefile.inc
    # review: PROG ['ld-elf.so.1'] has no member
    {
        "dir": "libexec/rtld-elf",
        "man": [
            "//pkgs/libc/rtld-elf:rtld.1",
        ],
        "mlinks": [
            "rtld.1 ld-elf.so.1.1",
            "rtld.1 ld.so.1",
        ],
        "symlinks": [
            "usr/libexec/ld-elf.so.1:../../libexec/ld-elf.so.1",
        ],
    },
    {
        "dir": "libexec/save-entropy",
        "files": {
            "//pkgs/sysutils/save-entropy:save-entropy.sh": "usr/libexec:555",
        },
        "renames": {"save-entropy.sh": "save-entropy"},
        "man": [
            "//pkgs/sysutils/save-entropy:save-entropy.8",
        ],
    },
    {
        "dir": "libexec/talkd",
        "files": {
            "//pkgs/net/talkd:ntalkd": "usr/libexec:555",
        },
        "man": [
            "//pkgs/net/talkd:talkd.8",
        ],
    },
    {
        "dir": "libexec/tftp-proxy",
        "files": {
            "//pkgs/net/tftp-proxy:tftp-proxy": "usr/libexec:555",
        },
        "man": [
            "//pkgs/net/pf/tftp-proxy:tftp-proxy.8",
        ],
    },
    {
        "dir": "libexec/ulog-helper",
        "files": {
            "//pkgs/sysutils/ulog-helper:ulog-helper": "usr/libexec:4555",
        },
    },
    {
        "dir": "libexec/ypxfr",
        "files": {
            "//pkgs/net/ypxfr:ypxfr": "usr/libexec:555",
        },
        "man": [
            "//pkgs/net/ypxfr:ypxfr.8",
        ],
    },
]
