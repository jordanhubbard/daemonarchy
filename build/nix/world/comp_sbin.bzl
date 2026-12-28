"""Install layouts of the sbin/ components, drafted by nix/gen-components.py from their Makefiles and settled by hand."""
COMPONENTS = [
    {
        "dir": "sbin/adjkerntz",
        "files": {
            "//pkgs/sysutils/adjkerntz:adjkerntz": "sbin:555",
        },
        "man": [
            "//pkgs/sysutils/adjkerntz:adjkerntz.8",
        ],
    },
    {
        "dir": "sbin/bectl",
        "files": {
            "//pkgs/sysutils/bectl:bectl": "sbin:555",
        },
        "man": [
            "//pkgs/sysutils/bectl:bectl.8",
        ],
    },
    # review: conditional LINKS
    # review: conditional MLINKS
    {
        "dir": "sbin/bsdlabel",
        "files": {
            "//pkgs/sysutils/bsdlabel:bsdlabel": "sbin:555",
        },
        "man": [
            "//pkgs/sysutils/bsdlabel:bsdlabel.8",
        ],
    },
    {
        "dir": "sbin/camcontrol",
        "files": {
            "//pkgs/sysutils/camcontrol:camcontrol": "sbin:555",
        },
        "man": [
            "//pkgs/sysutils/camcontrol:camcontrol.8",
        ],
    },
    {
        "dir": "sbin/ccdconfig",
        "files": {
            "//pkgs/sysutils/ccdconfig:ccdconfig": "sbin:555",
        },
        "man": [
            "//pkgs/sysutils/ccdconfig:ccdconfig.8",
        ],
    },
    {
        "dir": "sbin/clri",
        "files": {
            "//pkgs/filesystems/clri:clri": "sbin:555",
        },
        "man": [
            "//pkgs/filesystems/clri:clri.8",
        ],
    },
    {
        "dir": "sbin/comcontrol",
        "files": {
            "//pkgs/sysutils/comcontrol:comcontrol": "sbin:555",
        },
        "man": [
            "//pkgs/sysutils/comcontrol:comcontrol.8",
        ],
    },
    {
        "dir": "sbin/conscontrol",
        "files": {
            "//pkgs/sysutils/conscontrol:conscontrol": "sbin:555",
        },
        "man": [
            "//pkgs/sysutils/conscontrol:conscontrol.8",
        ],
    },
    {
        "dir": "sbin/ddb",
        "files": {
            "//pkgs/sysutils/ddb:ddb": "sbin:555",
        },
        "man": [
            "//pkgs/sysutils/ddb:ddb.8",
        ],
    },
    {
        "dir": "sbin/decryptcore",
        "files": {
            "//pkgs/security/decryptcore:decryptcore": "sbin:555",
        },
        "man": [
            "//pkgs/security/decryptcore:decryptcore.8",
        ],
    },
    # review: conditional CONFGROUPS
    {
        "dir": "sbin/devd",
        "files": {
            "//pkgs/sysutils/devd:asus.conf": "etc/devd:644",
            "//pkgs/sysutils/devd:autofs.conf": "etc/devd:644",
            "//pkgs/sysutils/devd:bluetooth.conf": "etc/devd:644",
            "//pkgs/sysutils/devd:devd": "sbin:555",
            "//pkgs/sysutils/devd:devd.conf": "etc:644",
            "//pkgs/sysutils/devd:devmatch.conf": "etc/devd:644",
            "//pkgs/sysutils/devd:dhclient.conf": "etc/devd:644",
            "//pkgs/sysutils/devd:growfs_postboot.conf": "etc/devd:644",
            "//pkgs/sysutils/devd:hyperv.conf": "etc/devd:644",
            "//pkgs/sysutils/devd:moused.conf": "etc/devd:644",
            "//pkgs/sysutils/devd:nvmf.conf": "etc/devd:644",
            "//pkgs/sysutils/devd:snd.conf": "etc/devd:644",
            "//pkgs/sysutils/devd:syscons.conf": "etc/devd:644",
            "//pkgs/sysutils/devd:uath.conf": "etc/devd:644",
            "//pkgs/sysutils/devd:ulpt.conf": "etc/devd:644",
            "//pkgs/sysutils/devd:zfs.conf": "etc/devd:644",
        },
        "man": [
            "//pkgs/sysutils/devd:devd.8",
            "//pkgs/sysutils/devd:devd.conf.5",
        ],
    },
    {
        "dir": "sbin/devd/tests",
        "tests": ["//pkgs/sysutils/devd/tests:install", "//pkgs/sysutils/devd/tests:data", "usr/tests/sbin/devd"],
    },
    {
        "dir": "sbin/devfs",
        "files": {
            "//pkgs/filesystems/devfs:devfs": "sbin:555",
        },
        "man": [
            "//pkgs/filesystems/devfs:devfs.8",
        ],
    },
    {
        "dir": "sbin/devmatch",
        "files": {
            "//pkgs/sysutils/devmatch:devmatch": "sbin:555",
        },
        "man": [
            "//pkgs/sysutils/devmatch:devmatch.8",
        ],
    },
    {
        "dir": "sbin/dhclient",
        "files": {
            "//pkgs/net/dhclient:dhclient": "sbin:555",
            "//pkgs/net/dhclient:dhclient-script": "sbin:555",
        },
        "man": [
            "//pkgs/net/dhclient:dhclient.8",
            "//pkgs/net/dhclient:dhclient.conf.5",
            "//pkgs/net/dhclient:dhclient.leases.5",
            "//pkgs/net/dhclient:dhcp-options.5",
            "//pkgs/net/dhclient:dhclient-script.8",
        ],
    },
    {
        "dir": "sbin/dmesg",
        "files": {
            "//pkgs/sysutils/dmesg:dmesg": "sbin:555",
        },
        "man": [
            "//pkgs/sysutils/dmesg:dmesg.8",
        ],
    },
    {
        "dir": "sbin/dump",
        "files": {
            "//pkgs/sysutils/dump:dump": "sbin:555",
        },
        "man": [
            "//pkgs/sysutils/dump:dump.8",
        ],
        "mlinks": [
            "dump.8 rdump.8",
        ],
        "links": [
            "sbin/rdump:sbin/dump",
        ],
    },
    {
        "dir": "sbin/dumpfs",
        "files": {
            "//pkgs/sysutils/dumpfs:dumpfs": "sbin:555",
        },
        "man": [
            "//pkgs/sysutils/dumpfs:dumpfs.8",
        ],
    },
    {
        "dir": "sbin/dumpon",
        "files": {
            "//pkgs/net/dumpon:dumpon": "sbin:555",
        },
        "man": [
            "//pkgs/net/dumpon:dumpon.8",
        ],
    },
    {
        "dir": "sbin/etherswitchcfg",
        "files": {
            "//pkgs/sysutils/etherswitchcfg:etherswitchcfg": "sbin:555",
        },
        "man": [
            "//pkgs/sysutils/etherswitchcfg:etherswitchcfg.8",
        ],
    },
    {
        "dir": "sbin/fdisk",
        "files": {
            "//pkgs/sysutils/fdisk:fdisk": "sbin:555",
        },
        "man": [
            "//pkgs/sysutils/fdisk:fdisk.8",
        ],
    },
    {
        "dir": "sbin/ffsinfo",
        "files": {
            "//pkgs/filesystems/ffsinfo:ffsinfo": "sbin:555",
        },
        "man": [
            "//pkgs/filesystems/ffsinfo:ffsinfo.8",
        ],
    },
    {
        "dir": "sbin/fsck",
        "files": {
            "//pkgs/filesystems/fsck:fsck": "sbin:555",
        },
        "man": [
            "//pkgs/filesystems/fsck:fsck.8",
        ],
    },
    {
        "dir": "sbin/fsck_ffs",
        "files": {
            "//pkgs/filesystems/fsck_ffs:fsck_ffs": "sbin:555",
        },
        "man": [
            "//pkgs/filesystems/fsck_ffs:fsck_ffs.8",
        ],
        "mlinks": [
            "fsck_ffs.8 fsck_ufs.8",
            "fsck_ffs.8 fsck_4.2bsd.8",
        ],
        "links": [
            "sbin/fsck_ufs:sbin/fsck_ffs",
            "sbin/fsck_4.2bsd:sbin/fsck_ffs",
        ],
    },
    {
        "dir": "sbin/fsck_msdosfs",
        "files": {
            "//pkgs/filesystems/fsck_msdosfs:fsck_msdosfs": "sbin:555",
        },
        "man": [
            "//pkgs/filesystems/fsck_msdosfs:fsck_msdosfs.8",
        ],
    },
    {
        "dir": "sbin/fsdb",
        "files": {
            "//pkgs/filesystems/fsdb:fsdb": "sbin:555",
        },
        "man": [
            "//pkgs/filesystems/fsdb:fsdb.8",
        ],
    },
    {
        "dir": "sbin/fsirand",
        "files": {
            "//pkgs/filesystems/fsirand:fsirand": "sbin:555",
        },
        "man": [
            "//pkgs/filesystems/fsirand:fsirand.8",
        ],
    },
    # LINKS of sbin/geom/Makefile: one g<class> name per class of lib/geom/Makefile.classes, for the classes whose library is built (part, label)
    {
        "dir": "sbin/geom",
        "files": {
            "//pkgs/sysutils/geom:geom": "sbin:555",
        },
        "man": [
            "//pkgs/sysutils/geom:core/geom.8",
        ],
        "links": [
            "sbin/gpart:sbin/geom",
            "sbin/glabel:sbin/geom",
        ],
    },
    {
        "dir": "sbin/ggate/ggatec",
        "files": {
            "//pkgs/sysutils/ggate/ggatec:ggatec": "sbin:555",
        },
        "man": [
            "//pkgs/sysutils/ggate/ggatec:ggatec.8",
        ],
    },
    {
        "dir": "sbin/ggate/ggated",
        "files": {
            "//pkgs/sysutils/ggate/ggated:ggated": "sbin:555",
        },
        "man": [
            "//pkgs/sysutils/ggate/ggated:ggated.8",
        ],
    },
    {
        "dir": "sbin/ggate/ggatel",
        "files": {
            "//pkgs/sysutils/ggate/ggatel:ggatel": "sbin:555",
        },
        "man": [
            "//pkgs/sysutils/ggate/ggatel:ggatel.8",
        ],
    },
    {
        "dir": "sbin/growfs",
        "files": {
            "//pkgs/filesystems/growfs:growfs": "sbin:555",
        },
        "man": [
            "//pkgs/filesystems/growfs:growfs.8",
        ],
    },
    {
        "dir": "sbin/hastctl",
        "files": {
            "//pkgs/sysutils/hastctl:hastctl": "sbin:555",
        },
        "man": [
            "//pkgs/sysutils/hastctl:hastctl.8",
        ],
    },
    {
        "dir": "sbin/hastd",
        "files": {
            "//pkgs/sysutils/hastd:hastd": "sbin:555",
        },
        "man": [
            "//pkgs/sysutils/hastd:hastd.8",
            "//pkgs/sysutils/hastd:hast.conf.5",
        ],
    },
    {
        "dir": "sbin/ifconfig",
        "files": {
            "//pkgs/net/ifconfig:ifconfig": "sbin:555",
        },
        "man": [
            "//pkgs/net/ifconfig:ifconfig.8",
        ],
    },
    {
        "dir": "sbin/init",
        "files": {
            "//pkgs/sysutils/init:init": "sbin:555",
            "//pkgs/sysutils/init:ttys": "etc:644",
        },
        "renames": {"ttys": "ttys"},
        "man": [
            "//pkgs/sysutils/init:init.8",
        ],
    },
    {
        "dir": "sbin/ipf/ipf",
        "files": {
            "//pkgs/net/ipf-net/ipf:ipf": "sbin:555",
        },
        "man": [
            "//pkgs/net/ipf-net/ipf:ipfilter.4",
            "//pkgs/net/ipf-net/ipf:ipfilter.5",
            "//pkgs/net/ipf-net/ipf:ipf.8",
            "//pkgs/net/ipf-net/ipf:ipf.4",
            "//pkgs/net/ipf-net/ipf:ipf.5",
            "//pkgs/net/ipf-net/ipf:ipl.4",
        ],
        "mlinks": [
            "ipf.5 ipf.conf.5",
            "ipf.5 ipf6.conf.5",
        ],
    },
    {
        "dir": "sbin/ipfw",
        "files": {
            "//pkgs/net/ipfw:ipfw": "sbin:555",
        },
        "man": [
            "//pkgs/net/ipfw:ipfw.8",
        ],
        "mlinks": [
            "ipfw.8 dnctl.8",
        ],
        "links": [
            "sbin/dnctl:sbin/ipfw",
        ],
    },
    {
        "dir": "sbin/kldconfig",
        "files": {
            "//pkgs/sysutils/kldconfig:kldconfig": "sbin:555",
        },
        "man": [
            "//pkgs/sysutils/kldconfig:kldconfig.8",
        ],
    },
    {
        "dir": "sbin/kldload",
        "files": {
            "//pkgs/sysutils/kldload:kldload": "sbin:555",
        },
        "man": [
            "//pkgs/sysutils/kldload:kldload.8",
        ],
    },
    {
        "dir": "sbin/kldstat",
        "files": {
            "//pkgs/sysutils/kldstat:kldstat": "sbin:555",
        },
        "man": [
            "//pkgs/sysutils/kldstat:kldstat.8",
        ],
    },
    {
        "dir": "sbin/kldunload",
        "files": {
            "//pkgs/sysutils/kldunload:kldunload": "sbin:555",
        },
        "man": [
            "//pkgs/sysutils/kldunload:kldunload.8",
        ],
    },
    {
        "dir": "sbin/ldconfig",
        "files": {
            "//pkgs/libc/ldconfig:ldconfig": "sbin:555",
        },
        "man": [
            "//pkgs/libc/ldconfig:ldconfig.8",
        ],
    },
    {
        "dir": "sbin/md5",
        "files": {
            "//pkgs/sysutils/md5:md5": "sbin:555",
        },
        "man": [
            "//pkgs/sysutils/md5:md5.1",
        ],
        "mlinks": [
            "md5.1 md5sum.1",
            "md5.1 rmd160.1",
            "md5.1 rmd160sum.1",
            "md5.1 sha1.1",
            "md5.1 sha1sum.1",
            "md5.1 sha224.1",
            "md5.1 sha224sum.1",
            "md5.1 sha256.1",
            "md5.1 sha256sum.1",
            "md5.1 sha384.1",
            "md5.1 sha384sum.1",
            "md5.1 sha512.1",
            "md5.1 sha512sum.1",
            "md5.1 sha512t224.1",
            "md5.1 sha512t224sum.1",
            "md5.1 sha512t256.1",
            "md5.1 sha512t256sum.1",
            "md5.1 skein256.1",
            "md5.1 skein256sum.1",
            "md5.1 skein512.1",
            "md5.1 skein512sum.1",
            "md5.1 skein1024.1",
            "md5.1 skein1024sum.1",
        ],
        "links": [
            "sbin/md5sum:sbin/md5",
            "sbin/rmd160:sbin/md5",
            "sbin/rmd160sum:sbin/md5",
            "sbin/sha1:sbin/md5",
            "sbin/sha1sum:sbin/md5",
            "sbin/sha224:sbin/md5",
            "sbin/sha224sum:sbin/md5",
            "sbin/sha256:sbin/md5",
            "sbin/sha256sum:sbin/md5",
            "sbin/sha384:sbin/md5",
            "sbin/sha384sum:sbin/md5",
            "sbin/sha512:sbin/md5",
            "sbin/sha512sum:sbin/md5",
            "sbin/sha512t224:sbin/md5",
            "sbin/sha512t224sum:sbin/md5",
            "sbin/sha512t256:sbin/md5",
            "sbin/sha512t256sum:sbin/md5",
            "sbin/skein256:sbin/md5",
            "sbin/skein256sum:sbin/md5",
            "sbin/skein512:sbin/md5",
            "sbin/skein512sum:sbin/md5",
            "sbin/skein1024:sbin/md5",
            "sbin/skein1024sum:sbin/md5",
        ],
    },
    {
        "dir": "sbin/mdconfig",
        "files": {
            "//pkgs/filesystems/mdconfig:mdconfig": "sbin:555",
        },
        "man": [
            "//pkgs/filesystems/mdconfig:mdconfig.8",
        ],
    },
    {
        "dir": "sbin/mdmfs",
        "files": {
            "//pkgs/filesystems/mdmfs:mdmfs": "sbin:555",
        },
        "man": [
            "//pkgs/filesystems/mdmfs:mdmfs.8",
        ],
        "mlinks": [
            "mdmfs.8 mount_mfs.8",
        ],
        "links": [
            "sbin/mount_mfs:sbin/mdmfs",
        ],
    },
    {
        "dir": "sbin/mknod",
        "files": {
            "//pkgs/core/mknod:mknod": "sbin:555",
        },
        "man": [
            "//pkgs/core/mknod:mknod.8",
        ],
    },
    # review: conditional BINMODE
    {
        "dir": "sbin/mksnap_ffs",
        "files": {
            "//pkgs/filesystems/mksnap_ffs:mksnap_ffs": "sbin:555",
        },
        "man": [
            "//pkgs/filesystems/mksnap_ffs:mksnap_ffs.8",
        ],
    },
    {
        "dir": "sbin/mount",
        "files": {
            "//pkgs/filesystems/mount:mount": "sbin:555",
        },
        "man": [
            "//pkgs/filesystems/mount:mount.8",
        ],
    },
    {
        "dir": "sbin/mount_cd9660",
        "files": {
            "//pkgs/filesystems/mount_cd9660:mount_cd9660": "sbin:555",
        },
        "man": [
            "//pkgs/filesystems/mount_cd9660:mount_cd9660.8",
        ],
    },
    {
        "dir": "sbin/mount_fusefs",
        "files": {
            "//pkgs/filesystems/mount_fusefs:mount_fusefs": "sbin:555",
        },
        "man": [
            "//pkgs/filesystems/mount_fusefs:mount_fusefs.8",
        ],
    },
    {
        "dir": "sbin/mount_msdosfs",
        "files": {
            "//pkgs/filesystems/mount_msdosfs:mount_msdosfs": "sbin:555",
        },
        "man": [
            "//pkgs/filesystems/mount_msdosfs:mount_msdosfs.8",
        ],
    },
    {
        "dir": "sbin/mount_nfs",
        "files": {
            "//pkgs/filesystems/mount_nfs:mount_nfs": "sbin:555",
        },
        "man": [
            "//pkgs/filesystems/mount_nfs:mount_nfs.8",
        ],
    },
    {
        "dir": "sbin/mount_nullfs",
        "files": {
            "//pkgs/filesystems/mount_nullfs:mount_nullfs": "sbin:555",
        },
        "man": [
            "//pkgs/filesystems/mount_nullfs:mount_nullfs.8",
        ],
    },
    {
        "dir": "sbin/mount_udf",
        "files": {
            "//pkgs/filesystems/mount_udf:mount_udf": "sbin:555",
        },
        "man": [
            "//pkgs/filesystems/mount_udf:mount_udf.8",
        ],
    },
    {
        "dir": "sbin/mount_unionfs",
        "files": {
            "//pkgs/filesystems/mount_unionfs:mount_unionfs": "sbin:555",
        },
        "man": [
            "//pkgs/filesystems/mount_unionfs:mount_unionfs.8",
        ],
    },
    {
        "dir": "sbin/natd",
        "files": {
            "//pkgs/net/natd:natd": "sbin:555",
        },
        "man": [
            "//pkgs/net/natd:natd.8",
        ],
    },
    {
        "dir": "sbin/newfs",
        "files": {
            "//pkgs/filesystems/newfs:newfs": "sbin:555",
        },
        "man": [
            "//pkgs/filesystems/newfs:newfs.8",
        ],
    },
    {
        "dir": "sbin/newfs_msdos",
        "files": {
            "//pkgs/filesystems/newfs_msdos:newfs_msdos": "sbin:555",
        },
        "man": [
            "//pkgs/filesystems/newfs_msdos:newfs_msdos.8",
        ],
    },
    {
        "dir": "sbin/nfsiod",
        "files": {
            "//pkgs/net/nfsiod:nfsiod": "sbin:555",
        },
        "man": [
            "//pkgs/net/nfsiod:nfsiod.8",
        ],
    },
    {
        "dir": "sbin/nos-tun",
        "files": {
            "//pkgs/net/nos-tun:nos-tun": "sbin:555",
        },
        "man": [
            "//pkgs/net/nos-tun:nos-tun.8",
        ],
    },
    {
        "dir": "sbin/nvmecontrol",
        "files": {
            "//pkgs/sysutils/nvmecontrol:nvmecontrol": "sbin:555",
        },
        "man": [
            "//pkgs/sysutils/nvmecontrol:nvmecontrol.8",
        ],
    },
    {
        "dir": "sbin/nvmecontrol/modules/intel",
        "files": {
            "//pkgs/sysutils/nvmecontrol/modules/intel:intel.so": "sbin:555",
        },
    },
    {
        "dir": "sbin/nvmecontrol/modules/micron",
        "files": {
            "//pkgs/sysutils/nvmecontrol/modules/micron:micron.so": "sbin:555",
        },
    },
    {
        "dir": "sbin/nvmecontrol/modules/samsung",
        "files": {
            "//pkgs/sysutils/nvmecontrol/modules/samsung:samsung.so": "sbin:555",
        },
    },
    {
        "dir": "sbin/nvmecontrol/modules/wdc",
        "files": {
            "//pkgs/sysutils/nvmecontrol/modules/wdc:wdc.so": "sbin:555",
        },
    },
    {
        "dir": "sbin/pfctl",
        "files": {
            "//pkgs/net/pfctl:pfctl": "sbin:555",
        },
        "man": [
            "//pkgs/net/pfctl:pfctl.8",
        ],
    },
    {
        "dir": "sbin/pfilctl",
        "files": {
            "//pkgs/sysutils/pfilctl:pfilctl": "sbin:555",
        },
        "man": [
            "//pkgs/sysutils/pfilctl:pfilctl.8",
        ],
    },
    {
        "dir": "sbin/pflogd",
        "files": {
            "//pkgs/net/pflogd:pflogd": "sbin:555",
        },
        "man": [
            "//pkgs/net/pf/pflogd:pflogd.8",
        ],
    },
    {
        "dir": "sbin/pflowctl",
        "files": {
            "//pkgs/sysutils/pflowctl:pflowctl": "sbin:555",
        },
        "man": [
            "//pkgs/sysutils/pflowctl:pflowctl.8",
        ],
    },
    # review: conditional LINKS
    # review: conditional MLINKS
    {
        "dir": "sbin/ping",
        "files": {
            "//pkgs/net/ping:ping": "sbin:4555",
        },
        "man": [
            "//pkgs/net/ping:ping.8",
        ],
    },
    {
        "dir": "sbin/ping/tests",
        "tests": ["//pkgs/net/ping/tests:install", "//pkgs/net/ping/tests:data", "usr/tests/sbin/ping"],
    },
    {
        "dir": "sbin/quotacheck",
        "files": {
            "//pkgs/filesystems/quotacheck:quotacheck": "sbin:555",
        },
        "man": [
            "//pkgs/filesystems/quotacheck:quotacheck.8",
        ],
    },
    {
        "dir": "sbin/rcorder",
        "files": {
            "//pkgs/sysutils/rcorder:rcorder": "sbin:555",
        },
        "man": [
            "//pkgs/sysutils/rcorder:rcorder.8",
        ],
    },
    # review: conditional MAN
    # review: conditional MLINKS
    {
        "dir": "sbin/reboot",
        "files": {
            "//pkgs/sysutils/reboot:reboot": "sbin:555",
        },
        "man": [
            "//pkgs/sysutils/reboot:reboot.8",
            "//pkgs/sysutils/reboot:nextboot.8",
        ],
        "mlinks": [
            "reboot.8 halt.8",
            "reboot.8 fastboot.8",
            "reboot.8 fasthalt.8",
        ],
        "links": [
            "sbin/halt:sbin/reboot",
            "sbin/fastboot:sbin/reboot",
            "sbin/fasthalt:sbin/reboot",
            "sbin/nextboot:sbin/reboot",
        ],
    },
    {
        "dir": "sbin/recoverdisk",
        "files": {
            "//pkgs/sysutils/recoverdisk:recoverdisk": "sbin:555",
        },
        "man": [
            "//pkgs/sysutils/recoverdisk:recoverdisk.1",
        ],
    },
    {
        "dir": "sbin/reroot_seed",
        "files": {
            "//pkgs/sysutils/reroot_seed:reroot_seed": "sbin:555",
        },
    },
    {
        "dir": "sbin/restore",
        "files": {
            "//pkgs/filesystems/restore:restore": "sbin:555",
        },
        "man": [
            "//pkgs/filesystems/restore:restore.8",
        ],
        "mlinks": [
            "restore.8 rrestore.8",
        ],
        "links": [
            "sbin/rrestore:sbin/restore",
        ],
    },
    {
        "dir": "sbin/route",
        "files": {
            "//pkgs/net/route:route": "sbin:555",
        },
        "man": [
            "//pkgs/net/route:route.8",
        ],
    },
    {
        "dir": "sbin/routed",
        "files": {
            "//pkgs/net/routed:routed": "sbin:555",
        },
        "man": [
            "//pkgs/net/routed:routed.8",
        ],
    },
    {
        "dir": "sbin/routed/rtquery",
        "files": {
            "//pkgs/net/routed/rtquery:rtquery": "sbin:555",
        },
        "man": [
            "//pkgs/net/routed/rtquery:rtquery.8",
        ],
    },
    {
        "dir": "sbin/rtsol",
        "files": {
            "//pkgs/net/rtsol:rtsol": "sbin:555",
        },
    },
    {
        "dir": "sbin/savecore",
        "files": {
            "//pkgs/filesystems/savecore:savecore": "sbin:555",
        },
        "man": [
            "//pkgs/filesystems/savecore:savecore.8",
        ],
    },
    {
        "dir": "sbin/setkey",
        "files": {
            "//pkgs/security/setkey:setkey": "sbin:555",
        },
        "man": [
            "//pkgs/security/setkey:setkey.8",
        ],
    },
    {
        "dir": "sbin/shutdown",
        "files": {
            "//pkgs/sysutils/shutdown:shutdown": "sbin:4554",
        },
        "man": [
            "//pkgs/sysutils/shutdown:shutdown.8",
        ],
        "mlinks": [
            "shutdown.8 poweroff.8",
        ],
        "links": [
            "sbin/poweroff:sbin/shutdown",
        ],
    },
    {
        "dir": "sbin/swapon",
        "files": {
            "//pkgs/filesystems/swapon:swapon": "sbin:555",
        },
        "man": [
            "//pkgs/filesystems/swapon:swapon.8",
        ],
        "mlinks": [
            "swapon.8 swapoff.8",
            "swapon.8 swapctl.8",
        ],
        "links": [
            "sbin/swapoff:sbin/swapon",
            "sbin/swapctl:sbin/swapon",
        ],
    },
    {
        "dir": "sbin/sysctl",
        "files": {
            "//pkgs/sysutils/sysctl:sysctl": "sbin:555",
        },
        "man": [
            "//pkgs/sysutils/sysctl:sysctl.8",
        ],
    },
    {
        "dir": "sbin/tunefs",
        "files": {
            "//pkgs/filesystems/tunefs:tunefs": "sbin:555",
        },
        "man": [
            "//pkgs/filesystems/tunefs:tunefs.8",
        ],
    },
    {
        "dir": "sbin/umbctl",
        "files": {
            "//pkgs/sysutils/umbctl:umbctl": "sbin:555",
        },
        "man": [
            "//pkgs/sysutils/umbctl:umbctl.8",
        ],
    },
    {
        "dir": "sbin/umount",
        "files": {
            "//pkgs/filesystems/umount:umount": "sbin:555",
        },
        "man": [
            "//pkgs/filesystems/umount:umount.8",
        ],
    },
    {
        "dir": "sbin/zfsbootcfg",
        "files": {
            "//pkgs/filesystems/zfsbootcfg:zfsbootcfg": "sbin:555",
        },
        "man": [
            "//pkgs/filesystems/zfsbootcfg:zfsbootcfg.8",
        ],
    },
]
