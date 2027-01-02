"""Install layouts of the usr.bin/ components, drafted by nix/gen-components.py from their Makefiles and settled by hand."""
COMPONENTS = [
    {
        "dir": "usr.bin/addr2line",
        "files": {
            "//pkgs/toolchain/addr2line:addr2line": "usr/bin:555",
        },
        "man": [
            "//pkgs/toolchain/elftoolchain/addr2line:addr2line.1",
        ],
    },
    {
        "dir": "usr.bin/apply",
        "files": {
            "//pkgs/sysutils/apply:apply": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/apply:apply.1",
        ],
    },
    {
        "dir": "usr.bin/ar",
        "files": {
            "//pkgs/toolchain/ar:ar": "usr/bin:555",
        },
        "man": [
            "//pkgs/toolchain/ar:ar.1",
        ],
        "mlinks": [
            "ar.1 ranlib.1",
        ],
        "links": [
            "usr/bin/ranlib:usr/bin/ar",
        ],
    },
    {
        "dir": "usr.bin/asa",
        "files": {
            "//pkgs/sysutils/asa:asa": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/asa:asa.1",
        ],
    },
    {
        "dir": "usr.bin/at",
        "files": {
            "//pkgs/sysutils/at:at": "usr/bin:4555",
        },
        "man": [
            "//pkgs/sysutils/at:man",
        ],
        "mlinks": [
            "at.1 batch.1",
            "at.1 atq.1",
            "at.1 atrm.1",
        ],
        "links": [
            "usr/bin/atq:usr/bin/at",
            "usr/bin/atrm:usr/bin/at",
            "usr/bin/batch:usr/bin/at",
        ],
    },
    {
        "dir": "usr.bin/awk",
        "files": {
            "//pkgs/textproc/awk:awk": "usr/bin:555",
        },
        "man": [
            "//pkgs/textproc/awk:awk.1",
        ],
        "mlinks": [
            "awk.1 nawk.1",
        ],
        "links": [
            "usr/bin/nawk:usr/bin/awk",
        ],
    },
    {
        "dir": "usr.bin/awk/tests/bugs-fixed",
        "tests": ["//pkgs/textproc/awk/tests/bugs-fixed:install", "//pkgs/textproc/awk/tests/bugs-fixed:data", "usr/tests/usr.bin/awk/bugs-fixed"],
    },
    {
        "dir": "usr.bin/backlight",
        "files": {
            "//pkgs/sysutils/backlight:backlight": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/backlight:backlight.8",
        ],
    },
    {
        "dir": "usr.bin/banner",
        "files": {
            "//pkgs/games/banner:banner": "usr/bin:555",
        },
        "man": [
            "//pkgs/games/banner:banner.6",
        ],
    },
    {
        "dir": "usr.bin/basename",
        "files": {
            "//pkgs/core/basename:basename": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/basename:basename.1",
        ],
        "mlinks": [
            "basename.1 dirname.1",
        ],
    },
    {
        "dir": "usr.bin/beep",
        "files": {
            "//pkgs/sysutils/beep:beep": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/beep:beep.1",
        ],
    },
    {
        "dir": "usr.bin/biff",
        "files": {
            "//pkgs/mail/biff:biff": "usr/bin:555",
        },
        "man": [
            "//pkgs/mail/biff:biff.1",
        ],
    },
    {
        "dir": "usr.bin/bintrans",
        "files": {
            "//pkgs/sysutils/bintrans:bintrans": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/bintrans:bintrans.1",
            "//pkgs/sysutils/bintrans:uuencode.format.5",
        ],
        "mlinks": [
            "bintrans.1 uudecode.1",
            "bintrans.1 uuencode.1",
            "uuencode.format.5 uuencode.5",
            "bintrans.1 b64encode.1",
            "b64encode.1 b64decode.1",
            "b64encode.1 base64.1",
        ],
        "links": [
            "usr/bin/uuencode:usr/bin/bintrans",
            "usr/bin/b64encode:usr/bin/bintrans",
            "usr/bin/uudecode:usr/bin/bintrans",
            "usr/bin/b64decode:usr/bin/bintrans",
            "usr/bin/base64:usr/bin/bintrans",
        ],
    },
    {
        "dir": "usr.bin/bluetooth/bthost",
        "files": {
            "//pkgs/net/bluetooth/bthost:bthost": "usr/bin:555",
        },
        "man": [
            "//pkgs/net/bluetooth/bthost:bthost.1",
        ],
    },
    {
        "dir": "usr.bin/bluetooth/btsockstat",
        "files": {
            "//pkgs/net/bluetooth/btsockstat:btsockstat": "usr/bin:2555",
        },
        "man": [
            "//pkgs/net/bluetooth/btsockstat:btsockstat.1",
        ],
    },
    {
        "dir": "usr.bin/bluetooth/rfcomm_sppd",
        "files": {
            "//pkgs/net/bluetooth/rfcomm_sppd:rfcomm_sppd": "usr/bin:555",
        },
        "man": [
            "//pkgs/net/bluetooth/rfcomm_sppd:rfcomm_sppd.1",
        ],
    },
    {
        "dir": "usr.bin/bomtool",
        "files": {
            "//pkgs/devel/bomtool:bomtool": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/pkgconf-src:man/bomtool.1",
        ],
    },
    {
        "dir": "usr.bin/brandelf",
        "files": {
            "//pkgs/toolchain/brandelf:brandelf": "usr/bin:555",
        },
        "man": [
            "//pkgs/toolchain/brandelf:brandelf.1",
        ],
    },
    {
        "dir": "usr.bin/bsdcat",
        "files": {
            "//pkgs/archivers/bsdcat:bsdcat": "usr/bin:555",
        },
        "man": [
            "//pkgs/archivers/libarchive:cat/bsdcat.1",
        ],
    },
    {
        "dir": "usr.bin/bsddialog",
        "files": {
            "//pkgs/misc/bsddialog:bsddialog": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/bsddialog:utility/bsddialog.1",
        ],
    },
    {
        "dir": "usr.bin/bsdiff/bsdiff",
        "files": {
            "//pkgs/sysutils/bsdiff/bsdiff:bsdiff": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/bsdiff/bsdiff:bsdiff.1",
        ],
    },
    {
        "dir": "usr.bin/bsdiff/bspatch",
        "files": {
            "//pkgs/sysutils/bsdiff/bspatch:bspatch": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/bsdiff/bspatch:bspatch.1",
        ],
    },
    {
        "dir": "usr.bin/bzip2",
        "files": {
            "//pkgs/archivers/bzip2:bzip2": "usr/bin:555",
        },
        "man": [
            "//pkgs/archivers/bzip2-src:bzip2.1",
        ],
        "mlinks": [
            "bzip2.1 bunzip2.1",
            "bzip2.1 bzcat.1",
            "bzip2.1 bzip2recover.1",
        ],
        "links": [
            "usr/bin/bunzip2:usr/bin/bzip2",
            "usr/bin/bzcat:usr/bin/bzip2",
        ],
    },
    {
        "dir": "usr.bin/bzip2recover",
        "files": {
            "//pkgs/archivers/bzip2recover:bzip2recover": "usr/bin:555",
        },
    },
    {
        "dir": "usr.bin/c89",
        "files": {
            "//pkgs/toolchain/c89:c89": "usr/bin:555",
        },
        "man": [
            "//pkgs/toolchain/c89:c89.1",
        ],
    },
    {
        "dir": "usr.bin/c99",
        "files": {
            "//pkgs/toolchain/c99:c99": "usr/bin:555",
        },
        "man": [
            "//pkgs/toolchain/c99:c99.1",
        ],
    },
    {
        "dir": "usr.bin/caesar",
        "files": {
            "//pkgs/games/caesar:caesar": "usr/bin:555",
            "//pkgs/games/caesar:rot13.sh": "usr/bin:555",
        },
        "renames": {"rot13.sh": "rot13"},
        "man": [
            "//pkgs/games/caesar:caesar.6",
        ],
        "mlinks": [
            "caesar.6 rot13.6",
        ],
    },
    {
        "dir": "usr.bin/calendar",
        "files": {
            "//pkgs/core/calendar:calendar": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/calendar:calendar.1",
        ],
    },
    {
        "dir": "usr.bin/cap_mkdb",
        "files": {
            "//pkgs/sysutils/cap_mkdb:cap_mkdb": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/cap_mkdb:cap_mkdb.1",
        ],
    },
    {
        "dir": "usr.bin/chat",
        "files": {
            "//pkgs/sysutils/chat:chat": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/chat:chat.8",
        ],
    },
    # review: conditional MLINKS
    # review: conditional SYMLINKS
    {
        "dir": "usr.bin/chpass",
        "files": {
            "//pkgs/security/chpass:chpass": "usr/bin:4555",
        },
        "man": [
            "//pkgs/security/chpass:chpass.1",
        ],
        "mlinks": [
            "chpass.1 chfn.1",
            "chpass.1 chsh.1",
        ],
        "symlinks": [
            "usr/bin/chfn:chpass",
            "usr/bin/chsh:chpass",
        ],
    },
    {
        "dir": "usr.bin/cksum",
        "files": {
            "//pkgs/core/cksum:cksum": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/cksum:cksum.1",
        ],
        "mlinks": [
            "cksum.1 sum.1",
        ],
        "links": [
            "usr/bin/sum:usr/bin/cksum",
        ],
    },
    {
        "dir": "usr.bin/clang/clang-tblgen",
        "files": {
            "//pkgs/toolchain/clang-dev/clang-tblgen:clang-tblgen": "usr/bin:555",
        },
    },
    {
        "dir": "usr.bin/clang/lldb-tblgen",
        "files": {
            "//pkgs/toolchain/clang-dev/lldb-tblgen:lldb-tblgen": "usr/bin:555",
        },
    },
    {
        "dir": "usr.bin/clang/llvm-min-tblgen",
        "files": {
            "//pkgs/toolchain/clang-dev/llvm-min-tblgen:llvm-min-tblgen": "usr/bin:555",
        },
    },
    {
        "dir": "usr.bin/clang/llvm-tblgen",
        "files": {
            "//pkgs/toolchain/clang-dev/llvm-tblgen:llvm-tblgen": "usr/bin:555",
        },
    },
    {
        "dir": "usr.bin/cmb",
        "files": {
            "//pkgs/core/cmb:cmb": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/cmb:cmb.1",
        ],
    },
    {
        "dir": "usr.bin/cmp",
        "files": {
            "//pkgs/core/cmp:cmp": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/cmp:cmp.1",
        ],
    },
    {
        "dir": "usr.bin/col",
        "files": {
            "//pkgs/core/col:col": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/col:col.1",
        ],
    },
    {
        "dir": "usr.bin/colrm",
        "files": {
            "//pkgs/core/colrm:colrm": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/colrm:colrm.1",
        ],
    },
    {
        "dir": "usr.bin/column",
        "files": {
            "//pkgs/core/column:column": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/column:column.1",
        ],
    },
    {
        "dir": "usr.bin/comm",
        "files": {
            "//pkgs/core/comm:comm": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/comm:comm.1",
        ],
    },
    {
        "dir": "usr.bin/command",
        "files": {
            "//pkgs/core/command:command.sh": "usr/bin:555",
        },
        "renames": {"command.sh": "command"},
    },
    {
        "dir": "usr.bin/compress",
        "files": {
            "//pkgs/archivers/compress:compress": "usr/bin:555",
        },
        "man": [
            "//pkgs/archivers/compress:compress.1",
        ],
        "mlinks": [
            "compress.1 uncompress.1",
        ],
        "links": [
            "usr/bin/uncompress:usr/bin/compress",
        ],
    },
    {
        "dir": "usr.bin/cpio",
        "files": {
            "//pkgs/archivers/cpio:bsdcpio": "usr/bin:555",
        },
        "man": [
            "//pkgs/archivers/libarchive:cpio/bsdcpio.1",
        ],
        "mlinks": [
            "bsdcpio.1 cpio.1",
        ],
        "symlinks": [
            "usr/bin/cpio:bsdcpio",
        ],
    },
    {
        "dir": "usr.bin/csplit",
        "files": {
            "//pkgs/sysutils/csplit:csplit": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/csplit:csplit.1",
        ],
    },
    {
        "dir": "usr.bin/ctags",
        "files": {
            "//pkgs/devel/ctags:ctags": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/ctags:ctags.1",
        ],
    },
    {
        "dir": "usr.bin/ctlstat",
        "files": {
            "//pkgs/sysutils/ctlstat:ctlstat": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/ctlstat:ctlstat.8",
        ],
    },
    {
        "dir": "usr.bin/cut",
        "files": {
            "//pkgs/core/cut:cut": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/cut:cut.1",
        ],
    },
    {
        "dir": "usr.bin/cxxfilt",
        "files": {
            "//pkgs/toolchain/cxxfilt:c++filt": "usr/bin:555",
        },
        "man": [
            "//pkgs/toolchain/elftoolchain/cxxfilt:c++filt.1",
        ],
    },
    {
        "dir": "usr.bin/diff",
        "files": {
            "//pkgs/core/diff:diff": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/diff:diff.1",
        ],
    },
    {
        "dir": "usr.bin/diff3",
        "files": {
            "//pkgs/core/diff3:diff3": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/diff3:diff3.1",
        ],
    },
    {
        "dir": "usr.bin/dirname",
        "files": {
            "//pkgs/core/dirname:dirname": "usr/bin:555",
        },
    },
    {
        "dir": "usr.bin/drill",
        "files": {
            "//pkgs/net/drill:drill": "usr/bin:555",
        },
        "man": [
            "//pkgs/net/ldns:drill/drill.1",
        ],
    },
    {
        "dir": "usr.bin/dtc",
        "files": {
            "//pkgs/toolchain/dtc:dtc": "usr/bin:555",
        },
        "man": [
            "//pkgs/toolchain/dtc:dtc.1",
        ],
    },
    {
        "dir": "usr.bin/du",
        "files": {
            "//pkgs/core/du:du": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/du:du.1",
        ],
    },
    {
        "dir": "usr.bin/ee",
        "files": {
            "//pkgs/editors/ee:ee": "usr/bin:555",
        },
        "man": [
            "//pkgs/editors/ee-src:ee.1",
        ],
        "mlinks": [
            "ee.1 ree.1",
            "ee.1 edit.1",
        ],
        "links": [
            "usr/bin/ree:usr/bin/ee",
            "usr/bin/edit:usr/bin/ee",
        ],
    },
    {
        "dir": "usr.bin/elfcopy",
        "files": {
            "//pkgs/toolchain/elfcopy:elfcopy": "usr/bin:555",
        },
        "man": [
            "//pkgs/toolchain/elftoolchain/elfcopy:elfcopy.1",
        ],
    },
    {
        "dir": "usr.bin/elfctl",
        "files": {
            "//pkgs/toolchain/elfctl:elfctl": "usr/bin:555",
        },
        "man": [
            "//pkgs/toolchain/elfctl:elfctl.1",
        ],
    },
    {
        "dir": "usr.bin/elfdump",
        "files": {
            "//pkgs/toolchain/elfdump:elfdump": "usr/bin:555",
        },
        "man": [
            "//pkgs/toolchain/elfdump:elfdump.1",
        ],
    },
    {
        "dir": "usr.bin/enigma",
        "files": {
            "//pkgs/games/enigma:enigma": "usr/bin:555",
        },
        "man": [
            "//pkgs/games/enigma:enigma.1",
        ],
        "mlinks": [
            "enigma.1 crypt.1",
        ],
        "links": [
            "usr/bin/crypt:usr/bin/enigma",
        ],
    },
    {
        "dir": "usr.bin/env",
        "files": {
            "//pkgs/core/env:env": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/env:env.1",
        ],
    },
    {
        "dir": "usr.bin/etdump",
        "files": {
            "//pkgs/sysutils/etdump:etdump": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/etdump:etdump.1",
        ],
    },
    {
        "dir": "usr.bin/expand",
        "files": {
            "//pkgs/core/expand:expand": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/expand:expand.1",
        ],
        "mlinks": [
            "expand.1 unexpand.1",
        ],
    },
    {
        "dir": "usr.bin/factor",
        "files": {
            "//pkgs/games/factor:factor": "usr/bin:555",
        },
        "man": [
            "//pkgs/games/factor:factor.6",
        ],
        "mlinks": [
            "factor.6 primes.6",
        ],
    },
    {
        "dir": "usr.bin/false",
        "files": {
            "//pkgs/core/false:false": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/false:false.1",
        ],
    },
    {
        "dir": "usr.bin/fetch",
        "files": {
            "//pkgs/net/fetch:fetch": "usr/bin:555",
        },
        "man": [
            "//pkgs/net/fetch:fetch.1",
        ],
    },
    {
        "dir": "usr.bin/file",
        "files": {
            "//pkgs/sysutils/file:file": "usr/bin:555",
        },
        "man": [
            "//build/nix/world:file.1",
        ],
    },
    {
        "dir": "usr.bin/file/tests",
        "tests": ["//pkgs/sysutils/file/tests:install", "//pkgs/sysutils/file/tests:data", "usr/tests/usr.bin/file"],
    },
    {
        "dir": "usr.bin/file2c",
        "files": {
            "//pkgs/toolchain/file2c:file2c": "usr/bin:555",
        },
        "man": [
            "//pkgs/toolchain/file2c:file2c.1",
        ],
    },
    {
        "dir": "usr.bin/find",
        "files": {
            "//pkgs/core/find:find": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/find:find.1",
        ],
    },
    {
        "dir": "usr.bin/finger",
        "files": {
            "//pkgs/net/finger:finger": "usr/bin:555",
        },
        "man": [
            "//pkgs/net/finger:finger.1",
            "//pkgs/net/finger:finger.conf.5",
        ],
    },
    {
        "dir": "usr.bin/fmt",
        "files": {
            "//pkgs/core/fmt:fmt": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/fmt:fmt.1",
        ],
    },
    {
        "dir": "usr.bin/fold",
        "files": {
            "//pkgs/core/fold:fold": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/fold:fold.1",
        ],
    },
    {
        "dir": "usr.bin/fortune/fortune",
        "files": {
            "//pkgs/games/fortune/fortune:fortune": "usr/bin:555",
        },
        "man": [
            "//pkgs/games/fortune/fortune:fortune.6",
        ],
    },
    {
        "dir": "usr.bin/fortune/strfile",
        "files": {
            "//pkgs/games/fortune/strfile:strfile": "usr/bin:555",
        },
        "man": [
            "//pkgs/games/fortune/strfile:strfile.8",
        ],
        "mlinks": [
            "strfile.8 unstr.8",
        ],
    },
    {
        "dir": "usr.bin/fortune/unstr",
        "files": {
            "//pkgs/games/fortune/unstr:unstr": "usr/bin:555",
        },
    },
    {
        "dir": "usr.bin/from",
        "files": {
            "//pkgs/mail/from:from": "usr/bin:555",
        },
        "man": [
            "//pkgs/mail/from:from.1",
        ],
    },
    {
        "dir": "usr.bin/fstat",
        "files": {
            "//pkgs/sysutils/fstat:fstat": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/fstat:fuser.1",
            "//pkgs/sysutils/fstat:fstat.1",
        ],
        "links": [
            "usr/bin/fuser:usr/bin/fstat",
        ],
    },
    {
        "dir": "usr.bin/fsync",
        "files": {
            "//pkgs/sysutils/fsync:fsync": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/fsync:fsync.1",
        ],
    },
    {
        "dir": "usr.bin/gcore",
        "files": {
            "//pkgs/sysutils/gcore:gcore": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/gcore:gcore.1",
        ],
    },
    {
        "dir": "usr.bin/gencat",
        "files": {
            "//pkgs/textproc/gencat:gencat": "usr/bin:555",
        },
        "man": [
            "//pkgs/textproc/gencat:gencat.1",
        ],
    },
    {
        "dir": "usr.bin/genl",
        "files": {
            "//pkgs/sysutils/genl:genl": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/genl:genl.1",
        ],
    },
    {
        "dir": "usr.bin/getaddrinfo",
        "files": {
            "//pkgs/net/getaddrinfo:getaddrinfo": "usr/bin:555",
        },
        "man": [
            "//pkgs/net/getaddrinfo:getaddrinfo.1",
        ],
    },
    {
        "dir": "usr.bin/getconf",
        "files": {
            "//pkgs/core/getconf:getconf": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/getconf:getconf.1",
        ],
    },
    {
        "dir": "usr.bin/getconf/tests",
        "tests": ["//pkgs/core/getconf/tests:install", "//pkgs/core/getconf/tests:data", "usr/tests/usr.bin/getconf"],
    },
    {
        "dir": "usr.bin/getent",
        "files": {
            "//pkgs/sysutils/getent:getent": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/getent:getent.1",
        ],
    },
    {
        "dir": "usr.bin/getopt",
        "files": {
            "//pkgs/core/getopt:getopt": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/getopt:getopt.1",
        ],
    },
    {
        "dir": "usr.bin/gh-bc/tests",
        "tests": ["//pkgs/devel/gh-bc/tests:install", "//pkgs/devel/gh-bc/tests:data", "usr/tests/usr.bin/gh-bc"],
        "files": {
            "//pkgs/devel/gh-bc/tests:scripts": "usr/tests/usr.bin/gh-bc/scripts:755",
            "//pkgs/devel/gh-bc/tests:tests": "usr/tests/usr.bin/gh-bc/tests:755",
            "//pkgs/devel/gh-bc/tests:bc": "usr/tests/usr.bin/gh-bc/tests/bc:444",
            "//pkgs/devel/gh-bc/tests:bc_errors": "usr/tests/usr.bin/gh-bc/tests/bc/errors:444",
            "//pkgs/devel/gh-bc/tests:bc_scripts": "usr/tests/usr.bin/gh-bc/tests/bc/scripts:755",
            "//pkgs/devel/gh-bc/tests:dc": "usr/tests/usr.bin/gh-bc/tests/dc:444",
            "//pkgs/devel/gh-bc/tests:dc_errors": "usr/tests/usr.bin/gh-bc/tests/dc/errors:444",
            "//pkgs/devel/gh-bc/tests:dc_scripts": "usr/tests/usr.bin/gh-bc/tests/dc/scripts:755",
        },
    },
    {
        "dir": "usr.bin/gprof",
        "files": {
            "//pkgs/toolchain/gprof:gprof": "usr/bin:555",
            "//pkgs/toolchain/gprof:gprof.callg": "usr/share/misc:444",
            "//pkgs/toolchain/gprof:gprof.flat": "usr/share/misc:444",
        },
        "man": [
            "//pkgs/toolchain/gprof:gprof.1",
        ],
    },
    {
        "dir": "usr.bin/grdc",
        "files": {
            "//pkgs/games/grdc:grdc": "usr/bin:555",
        },
        "man": [
            "//pkgs/games/grdc:grdc.6",
        ],
    },
    {
        "dir": "usr.bin/grep",
        "files": {
            "//pkgs/textproc/grep:grep": "usr/bin:555",
            "//pkgs/textproc/grep:zgrep.sh": "usr/bin:555",
        },
        "renames": {"zgrep.sh": "zgrep"},
        "man": [
            "//pkgs/textproc/grep:grep.1",
            "//pkgs/textproc/grep:zgrep.1",
        ],
        "mlinks": [
            "zgrep.1 zfgrep.1",
            "zgrep.1 zegrep.1",
            "zgrep.1 bzgrep.1",
            "zgrep.1 bzegrep.1",
            "zgrep.1 bzfgrep.1",
            "zgrep.1 lzgrep.1",
            "zgrep.1 lzegrep.1",
            "zgrep.1 lzfgrep.1",
            "zgrep.1 xzgrep.1",
            "zgrep.1 xzegrep.1",
            "zgrep.1 xzfgrep.1",
            "zgrep.1 zstdgrep.1",
            "zgrep.1 zstdegrep.1",
            "zgrep.1 zstdfgrep.1",
            "grep.1 egrep.1",
            "grep.1 fgrep.1",
            "grep.1 rgrep.1",
        ],
        "links": [
            "usr/bin/zfgrep:usr/bin/zgrep",
            "usr/bin/zegrep:usr/bin/zgrep",
            "usr/bin/bzgrep:usr/bin/zgrep",
            "usr/bin/bzegrep:usr/bin/zgrep",
            "usr/bin/bzfgrep:usr/bin/zgrep",
            "usr/bin/lzgrep:usr/bin/zgrep",
            "usr/bin/lzegrep:usr/bin/zgrep",
            "usr/bin/lzfgrep:usr/bin/zgrep",
            "usr/bin/xzgrep:usr/bin/zgrep",
            "usr/bin/xzegrep:usr/bin/zgrep",
            "usr/bin/xzfgrep:usr/bin/zgrep",
            "usr/bin/zstdgrep:usr/bin/zgrep",
            "usr/bin/zstdegrep:usr/bin/zgrep",
            "usr/bin/zstdfgrep:usr/bin/zgrep",
            "usr/bin/egrep:usr/bin/grep",
            "usr/bin/fgrep:usr/bin/grep",
            "usr/bin/rgrep:usr/bin/grep",
        ],
    },
    {
        "dir": "usr.bin/gzip",
        "files": {
            "//pkgs/archivers/gzip:gzexe": "usr/bin:555",
            "//pkgs/archivers/gzip:gzip": "usr/bin:555",
            "//pkgs/archivers/gzip:zdiff": "usr/bin:555",
            "//pkgs/archivers/gzip:zforce": "usr/bin:555",
            "//pkgs/archivers/gzip:zmore": "usr/bin:555",
            "//pkgs/archivers/gzip:znew": "usr/bin:555",
        },
        "man": [
            "//pkgs/archivers/gzip:gzip.1",
            "//pkgs/archivers/gzip:gzexe.1",
            "//pkgs/archivers/gzip:zdiff.1",
            "//pkgs/archivers/gzip:zforce.1",
            "//pkgs/archivers/gzip:zmore.1",
            "//pkgs/archivers/gzip:znew.1",
        ],
        "mlinks": [
            "gzip.1 gunzip.1",
            "gzip.1 gzcat.1",
            "gzip.1 zcat.1",
            "zdiff.1 zcmp.1",
            "zdiff.1 xzdiff.1",
            "zmore.1 zless.1",
        ],
        "links": [
            "usr/bin/gunzip:usr/bin/gzip",
            "usr/bin/gzcat:usr/bin/gzip",
            "usr/bin/zcat:usr/bin/gzip",
            "usr/bin/xzdiff:usr/bin/zdiff",
            "usr/bin/zcmp:usr/bin/zdiff",
        ],
    },
    {
        "dir": "usr.bin/head",
        "files": {
            "//pkgs/core/head:head": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/head:head.1",
        ],
    },
    {
        "dir": "usr.bin/hexdump",
        "files": {
            "//pkgs/core/hexdump:hexdump": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/hexdump:hexdump.1",
            "//pkgs/core/hexdump:od.1",
        ],
        "mlinks": [
            "hexdump.1 hd.1",
        ],
        "links": [
            "usr/bin/od:usr/bin/hexdump",
            "usr/bin/hd:usr/bin/hexdump",
        ],
    },
    {
        "dir": "usr.bin/host",
        "files": {
            "//pkgs/net/host:host": "usr/bin:555",
        },
        "man": [
            "//build/nix/world:host.1",
        ],
    },
    {
        "dir": "usr.bin/iconv",
        "files": {
            "//pkgs/textproc/iconv:iconv": "usr/bin:555",
        },
        "man": [
            "//pkgs/textproc/iconv:iconv.1",
        ],
    },
    {
        "dir": "usr.bin/id",
        "files": {
            "//pkgs/core/id:id": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/id:id.1",
            "//pkgs/core/id:groups.1",
            "//pkgs/core/id:whoami.1",
        ],
        "links": [
            "usr/bin/groups:usr/bin/id",
            "usr/bin/whoami:usr/bin/id",
        ],
    },
    {
        "dir": "usr.bin/ident",
        "files": {
            "//pkgs/devel/ident:ident": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/ident:ident.1",
        ],
    },
    {
        "dir": "usr.bin/indent",
        "files": {
            "//pkgs/devel/indent:indent": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/indent:indent.1",
        ],
    },
    {
        "dir": "usr.bin/ipcrm",
        "files": {
            "//pkgs/sysutils/ipcrm:ipcrm": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/ipcrm:ipcrm.1",
        ],
    },
    {
        "dir": "usr.bin/ipcs",
        "files": {
            "//pkgs/sysutils/ipcs:ipcs": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/ipcs:ipcs.1",
        ],
    },
    {
        "dir": "usr.bin/iscsictl",
        "files": {
            "//pkgs/sysutils/iscsictl:iscsictl": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/iscsictl:iscsi.conf.5",
            "//pkgs/sysutils/iscsictl:iscsictl.8",
        ],
    },
    {
        "dir": "usr.bin/join",
        "files": {
            "//pkgs/core/join:join": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/join:join.1",
        ],
    },
    {
        "dir": "usr.bin/jot",
        "files": {
            "//pkgs/core/jot:jot": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/jot:jot.1",
        ],
    },
    {
        "dir": "usr.bin/kdump",
        "files": {
            "//pkgs/devel/kdump:kdump": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/kdump:kdump.1",
        ],
    },
    {
        "dir": "usr.bin/killall",
        "files": {
            "//pkgs/sysutils/killall:killall": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/killall:killall.1",
        ],
    },
    {
        "dir": "usr.bin/ktrace",
        "files": {
            "//pkgs/devel/ktrace:ktrace": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/ktrace:ktrace.1",
        ],
        "mlinks": [
            "ktrace.1 trace.1",
        ],
    },
    {
        "dir": "usr.bin/ktrdump",
        "files": {
            "//pkgs/devel/ktrdump:ktrdump": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/ktrdump:ktrdump.8",
        ],
    },
    {
        "dir": "usr.bin/kyua",
        "files": {
            "//pkgs/devel/kyua:kyua": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/kyua-src:doc/kyua-about.1",
            "//pkgs/devel/kyua-src:doc/kyua-config.1",
            "//pkgs/devel/kyua-src:doc/kyua-db-exec.1",
            "//pkgs/devel/kyua-src:doc/kyua-db-migrate.1",
            "//pkgs/devel/kyua-src:doc/kyua-debug.1",
            "//pkgs/devel/kyua-src:doc/kyua-help.1",
            "//pkgs/devel/kyua-src:doc/kyua-list.1",
            "//pkgs/devel/kyua-src:doc/kyua-report-html.1",
            "//pkgs/devel/kyua-src:doc/kyua-report-junit.1",
            "//pkgs/devel/kyua-src:doc/kyua-report.1",
            "//pkgs/devel/kyua-src:doc/kyua-test.1",
            "//pkgs/devel/kyua-src:doc/kyua.1",
            "//pkgs/devel/kyua-src:doc/kyua.conf.5",
            "//pkgs/devel/kyua-src:doc/kyuafile.5",
        ],
    },
    {
        "dir": "usr.bin/lam",
        "files": {
            "//pkgs/core/lam:lam": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/lam:lam.1",
        ],
    },
    {
        "dir": "usr.bin/last",
        "files": {
            "//pkgs/sysutils/last:last": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/last:last.1",
        ],
    },
    {
        "dir": "usr.bin/lastcomm",
        "files": {
            "//pkgs/sysutils/lastcomm:lastcomm": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/lastcomm:lastcomm.1",
        ],
    },
    {
        "dir": "usr.bin/ldd",
        "files": {
            "//pkgs/toolchain/ldd:ldd": "usr/bin:555",
        },
        "man": [
            "//pkgs/toolchain/ldd:ldd.1",
        ],
    },
    {
        "dir": "usr.bin/leave",
        "files": {
            "//pkgs/sysutils/leave:leave": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/leave:leave.1",
        ],
    },
    # review: script less-osc8-open.sh not found
    {
        "dir": "usr.bin/less",
        "files": {
            "//pkgs/sysutils/less:less": "usr/bin:555",
            "//pkgs/sysutils/less:lesspipe.sh": "usr/bin:555",
            "//pkgs/sysutils/less:zless.sh": "usr/bin:555",
        },
        "renames": {"lesspipe.sh": "lesspipe", "zless.sh": "zless"},
        "man": [
            "//build/nix/world:less.1",
            "//build/nix/world:lesskey.5",
        ],
        "mlinks": [
            "less.1 more.1",
        ],
        "links": [
            "usr/bin/more:usr/bin/less",
            "usr/bin/bzless:usr/bin/zless",
            "usr/bin/xzless:usr/bin/zless",
            "usr/bin/lzless:usr/bin/zless",
            "usr/bin/zstdless:usr/bin/zless",
        ],
    },
    {
        "dir": "usr.bin/lessecho",
        "files": {
            "//pkgs/sysutils/lessecho:lessecho": "usr/bin:555",
        },
        "man": [
            "//build/nix/world:lessecho.1",
        ],
    },
    {
        "dir": "usr.bin/lex",
        "files": {
            "//pkgs/lang/flex:src/FlexLexer.h": "usr/include:444",
            "//pkgs/devel/lex:lex": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/lex:lex.1",
        ],
        "mlinks": [
            "lex.1 flex.1",
            "lex.1 flex++.1",
            "lex.1 lex++.1",
        ],
        "links": [
            "usr/bin/lex++:usr/bin/lex",
            "usr/bin/flex:usr/bin/lex",
            "usr/bin/flex++:usr/bin/lex",
        ],
    },
    {
        "dir": "usr.bin/limits",
        "files": {
            "//pkgs/core/limits:limits": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/limits:limits.1",
        ],
    },
    {
        "dir": "usr.bin/locale",
        "files": {
            "//pkgs/libc/locale:locale": "usr/bin:555",
        },
        "man": [
            "//pkgs/libc/locale:locale.1",
        ],
    },
    {
        "dir": "usr.bin/localedef",
        "files": {
            "//pkgs/libc/localedef:localedef": "usr/bin:555",
        },
        "man": [
            "//pkgs/libc/localedef:localedef.1",
        ],
    },
    {
        "dir": "usr.bin/localedef/tests",
        "tests": ["//pkgs/libc/localedef/tests:install", "//pkgs/libc/localedef/tests:data", "usr/tests/usr.bin/localedef"],
    },
    {
        "dir": "usr.bin/locate/bigram",
        "files": {
            "//pkgs/sysutils/locate/bigram:locate.bigram": "usr/libexec:555",
        },
    },
    {
        "dir": "usr.bin/locate/code",
        "files": {
            "//pkgs/sysutils/locate/code:locate.code": "usr/libexec:555",
        },
    },
    {
        "dir": "usr.bin/locate/locate",
        "files": {
            "//pkgs/sysutils/locate/locate:concatdb.sh": "usr/libexec:555",
            "//pkgs/sysutils/locate/locate:locate": "usr/bin:555",
            "//pkgs/sysutils/locate/locate:mklocatedb.sh": "usr/libexec:555",
            "//pkgs/sysutils/locate/locate:updatedb.sh": "usr/libexec:555",
        },
        "renames": {"concatdb.sh": "concatdb", "mklocatedb.sh": "mklocatedb", "updatedb.sh": "updatedb"},
        "man": [
            "//pkgs/sysutils/locate/locate:locate.1",
            "//pkgs/sysutils/locate/locate:locate.updatedb.8",
        ],
        "mlinks": [
            "locate.updatedb.8 updatedb.8",
        ],
    },
    {
        "dir": "usr.bin/lock",
        "files": {
            "//pkgs/sysutils/lock:lock": "usr/bin:4555",
        },
        "man": [
            "//pkgs/sysutils/lock:lock.1",
        ],
    },
    {
        "dir": "usr.bin/lockf",
        "files": {
            "//pkgs/sysutils/lockf:lockf": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/lockf:lockf.1",
        ],
    },
    {
        "dir": "usr.bin/logger",
        "files": {
            "//pkgs/sysutils/logger:logger": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/logger:logger.1",
        ],
    },
    {
        "dir": "usr.bin/login",
        "files": {
            "//pkgs/security/login:login": "usr/bin:4555",
        },
        "man": [
            "//pkgs/security/login:login.1",
        ],
    },
    {
        "dir": "usr.bin/logins",
        "files": {
            "//pkgs/sysutils/logins:logins": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/logins:logins.1",
        ],
    },
    {
        "dir": "usr.bin/logname",
        "files": {
            "//pkgs/core/logname:logname": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/logname:logname.1",
        ],
    },
    {
        "dir": "usr.bin/look",
        "files": {
            "//pkgs/core/look:look": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/look:look.1",
        ],
    },
    {
        "dir": "usr.bin/lorder",
        "files": {
            "//pkgs/toolchain/lorder:lorder.sh": "usr/bin:555",
        },
        "renames": {"lorder.sh": "lorder"},
        "man": [
            "//pkgs/toolchain/lorder:lorder.1",
        ],
    },
    {
        "dir": "usr.bin/lsvfs",
        "files": {
            "//pkgs/filesystems/lsvfs:lsvfs": "usr/bin:555",
        },
        "man": [
            "//pkgs/filesystems/lsvfs:lsvfs.1",
        ],
    },
    {
        "dir": "usr.bin/lzmainfo",
        "files": {
            "//pkgs/archivers/lzmainfo:lzmainfo": "usr/bin:555",
        },
        "man": [
            "//pkgs/archivers/xz-src:src/lzmainfo/lzmainfo.1",
        ],
    },
    {
        "dir": "usr.bin/m4",
        "files": {
            "//pkgs/devel/m4:m4": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/m4:m4.1",
        ],
    },
    {
        "dir": "usr.bin/mail",
        "files": {
            "//pkgs/mail/mail:mail": "usr/bin:555",
            "//pkgs/mail/mail:misc/mail.help": "usr/share/misc:444",
            "//pkgs/mail/mail:misc/mail.tildehelp": "usr/share/misc:444",
        },
        "man": [
            "//pkgs/mail/mail:mail.1",
        ],
        "mlinks": [
            "mail.1 Mail.1",
            "mail.1 mailx.1",
        ],
        "links": [
            "usr/bin/Mail:usr/bin/mail",
            "usr/bin/mailx:usr/bin/mail",
        ],
    },
    {
        "dir": "usr.bin/mail/tests",
        "tests": ["//pkgs/mail/mail/tests:install", "//pkgs/mail/mail/tests:data", "usr/tests/usr.bin/mail"],
    },
    {
        "dir": "usr.bin/man",
        "files": {
            "//pkgs/textproc/man:man.sh": "usr/bin:555",
        },
        "renames": {"man.sh": "man"},
        "man": [
            "//pkgs/textproc/man:man.1",
            "//pkgs/textproc/man:manpath.1",
            "//pkgs/textproc/man:man.conf.5",
        ],
        "links": [
            "usr/bin/manpath:usr/bin/man",
        ],
    },
    # review: conditional LINKS
    # review: conditional MAN
    # review: conditional MLINKS
    {
        "dir": "usr.bin/mandoc",
        "files": {
            "//pkgs/textproc/mandoc:mandoc": "usr/bin:555",
        },
        "man": [
            "//pkgs/textproc/mandoc-src:mandoc.1",
            "//pkgs/textproc/mandoc-src:mandoc.db.5",
            "//pkgs/textproc/mandoc-src:eqn.7",
            "//pkgs/textproc/mandoc-src:mandoc_char.7",
            "//pkgs/textproc/mandoc-src:tbl.7",
            "//pkgs/textproc/mandoc-src:man.7",
            "//pkgs/textproc/mandoc-src:mdoc.7",
            "//pkgs/textproc/mandoc-src:roff.7",
        ],
        "mlinks": [
            "mandoc.1 mdocml.1",
        ],
    },
    {
        "dir": "usr.bin/mdo",
        "files": {
            "//pkgs/sysutils/mdo:mdo": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/mdo:mdo.1",
        ],
    },
    {
        "dir": "usr.bin/mesg",
        "files": {
            "//pkgs/core/mesg:mesg": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/mesg:mesg.1",
        ],
    },
    # review: MAN token ${PROG}.1
    {
        "dir": "usr.bin/mididump",
        "files": {
            "//pkgs/sysutils/mididump:mididump": "usr/bin:555",
        },
    },
    {
        "dir": "usr.bin/ministat",
        "files": {
            "//pkgs/benchmarks/ministat:ministat": "usr/bin:555",
        },
        "man": [
            "//pkgs/benchmarks/ministat:ministat.1",
        ],
    },
    {
        "dir": "usr.bin/mkcsmapper",
        "files": {
            "//pkgs/libc/mkcsmapper:mkcsmapper": "usr/bin:555",
        },
        "man": [
            "//pkgs/libc/mkcsmapper:mkcsmapper.1",
        ],
    },
    {
        "dir": "usr.bin/mkcsmapper_static",
        "files": {
            "//pkgs/libc/mkcsmapper_static:mkcsmapper_static": "usr/bin:555",
        },
    },
    {
        "dir": "usr.bin/mkdep",
        "files": {
            "//pkgs/toolchain/mkdep:mkdep.gcc.sh": "usr/bin:555",
        },
        "renames": {"mkdep.gcc.sh": "mkdep"},
        "man": [
            "//pkgs/toolchain/mkdep:mkdep.1",
        ],
    },
    {
        "dir": "usr.bin/mkesdb",
        "files": {
            "//pkgs/libc/mkesdb:mkesdb": "usr/bin:555",
        },
        "man": [
            "//pkgs/libc/mkesdb:mkesdb.1",
        ],
    },
    {
        "dir": "usr.bin/mkesdb_static",
        "files": {
            "//pkgs/libc/mkesdb_static:mkesdb_static": "usr/bin:555",
        },
    },
    {
        "dir": "usr.bin/mkfifo",
        "files": {
            "//pkgs/core/mkfifo:mkfifo": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/mkfifo:mkfifo.1",
        ],
    },
    {
        "dir": "usr.bin/mkimg",
        "files": {
            "//pkgs/filesystems/mkimg:mkimg": "usr/bin:555",
        },
        "man": [
            "//pkgs/filesystems/mkimg:mkimg.1",
        ],
    },
    {
        "dir": "usr.bin/mkimg/tests",
        "tests": ["//pkgs/filesystems/mkimg/tests:install", "//pkgs/filesystems/mkimg/tests:data", "usr/tests/usr.bin/mkimg"],
    },
    {
        "dir": "usr.bin/mkstr",
        "files": {
            "//pkgs/toolchain/mkstr:mkstr": "usr/bin:555",
        },
        "man": [
            "//pkgs/toolchain/mkstr:mkstr.1",
        ],
    },
    {
        "dir": "usr.bin/mktemp",
        "files": {
            "//pkgs/sysutils/mktemp:mktemp": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/mktemp:mktemp.1",
        ],
    },
    {
        "dir": "usr.bin/mkuzip",
        "files": {
            "//pkgs/filesystems/mkuzip:mkuzip": "usr/bin:555",
        },
        "man": [
            "//pkgs/filesystems/mkuzip:mkuzip.8",
        ],
    },
    {
        "dir": "usr.bin/morse",
        "files": {
            "//pkgs/games/morse:morse": "usr/bin:555",
        },
        "man": [
            "//pkgs/games/morse:morse.6",
        ],
    },
    {
        "dir": "usr.bin/msgs",
        "files": {
            "//pkgs/sysutils/msgs:msgs": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/msgs:msgs.1",
        ],
    },
    {
        "dir": "usr.bin/mt",
        "files": {
            "//pkgs/sysutils/mt:mt": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/mt:mt.1",
        ],
    },
    {
        "dir": "usr.bin/nc",
        "files": {
            "//pkgs/net/nc:nc": "usr/bin:555",
        },
        "man": [
            "//pkgs/net/netcat:nc.1",
        ],
    },
    {
        "dir": "usr.bin/ncal",
        "files": {
            "//pkgs/core/ncal:ncal": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/ncal:ncal.1",
        ],
        "mlinks": [
            "ncal.1 cal.1",
        ],
        "links": [
            "usr/bin/cal:usr/bin/ncal",
        ],
    },
    {
        "dir": "usr.bin/netstat",
        "files": {
            "//pkgs/net/netstat:netstat": "usr/bin:555",
        },
        "man": [
            "//pkgs/net/netstat:netstat.1",
        ],
    },
    # review: conditional BINMODE
    {
        "dir": "usr.bin/newgrp",
        "files": {
            "//pkgs/security/newgrp:newgrp": "usr/bin:555",
        },
        "man": [
            "//pkgs/security/newgrp:newgrp.1",
        ],
    },
    {
        "dir": "usr.bin/nfsstat",
        "files": {
            "//pkgs/net/nfsstat:nfsstat": "usr/bin:555",
        },
        "man": [
            "//pkgs/net/nfsstat:nfsstat.1",
        ],
    },
    {
        "dir": "usr.bin/nice",
        "files": {
            "//pkgs/core/nice:nice": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/nice:nice.1",
        ],
    },
    {
        "dir": "usr.bin/nl",
        "files": {
            "//pkgs/core/nl:nl": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/nl:nl.1",
        ],
    },
    {
        "dir": "usr.bin/nm",
        "files": {
            "//pkgs/toolchain/nm:nm": "usr/bin:555",
        },
        "man": [
            "//pkgs/toolchain/elftoolchain/nm:nm.1",
        ],
    },
    {
        "dir": "usr.bin/nohup",
        "files": {
            "//pkgs/core/nohup:nohup": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/nohup:nohup.1",
        ],
    },
    {
        "dir": "usr.bin/number",
        "files": {
            "//pkgs/games/number:number": "usr/bin:555",
        },
        "man": [
            "//pkgs/games/number:number.6",
        ],
    },
    {
        "dir": "usr.bin/ofed/infiniband-diags/dump_fts",
        "files": {
            "//pkgs/devel/ofed/infiniband-diags/dump_fts:dump_fts": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/ofed-src/infiniband-diags:man/dump_fts.8",
        ],
    },
    {
        "dir": "usr.bin/ofed/infiniband-diags/ibaddr",
        "files": {
            "//pkgs/devel/ofed/infiniband-diags/ibaddr:ibaddr": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/ofed-src/infiniband-diags:man/ibaddr.8",
        ],
    },
    {
        "dir": "usr.bin/ofed/infiniband-diags/ibcacheedit",
        "files": {
            "//pkgs/devel/ofed/infiniband-diags/ibcacheedit:ibcacheedit": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/ofed-src/infiniband-diags:man/ibcacheedit.8",
        ],
    },
    {
        "dir": "usr.bin/ofed/infiniband-diags/ibccconfig",
        "files": {
            "//pkgs/devel/ofed/infiniband-diags/ibccconfig:ibccconfig": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/ofed-src/infiniband-diags:man/ibccconfig.8",
        ],
    },
    {
        "dir": "usr.bin/ofed/infiniband-diags/ibccquery",
        "files": {
            "//pkgs/devel/ofed/infiniband-diags/ibccquery:ibccquery": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/ofed-src/infiniband-diags:man/ibccquery.8",
        ],
    },
    {
        "dir": "usr.bin/ofed/infiniband-diags/iblinkinfo",
        "files": {
            "//pkgs/devel/ofed/infiniband-diags/iblinkinfo:iblinkinfo": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/ofed-src/infiniband-diags:man/iblinkinfo.8",
        ],
    },
    {
        "dir": "usr.bin/ofed/infiniband-diags/ibmirror",
        "files": {
            "//pkgs/devel/ofed/infiniband-diags/ibmirror:ibmirror": "usr/bin:555",
        },
    },
    {
        "dir": "usr.bin/ofed/infiniband-diags/ibnetdiscover",
        "files": {
            "//pkgs/devel/ofed/infiniband-diags/ibnetdiscover:ibnetdiscover": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/ofed-src/infiniband-diags:man/ibnetdiscover.8",
        ],
    },
    {
        "dir": "usr.bin/ofed/infiniband-diags/ibping",
        "files": {
            "//pkgs/devel/ofed/infiniband-diags/ibping:ibping": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/ofed-src/infiniband-diags:man/ibping.8",
        ],
    },
    {
        "dir": "usr.bin/ofed/infiniband-diags/ibportstate",
        "files": {
            "//pkgs/devel/ofed/infiniband-diags/ibportstate:ibportstate": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/ofed-src/infiniband-diags:man/ibportstate.8",
        ],
    },
    {
        "dir": "usr.bin/ofed/infiniband-diags/ibqueryerrors",
        "files": {
            "//pkgs/devel/ofed/infiniband-diags/ibqueryerrors:ibqueryerrors": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/ofed-src/infiniband-diags:man/ibqueryerrors.8",
        ],
    },
    {
        "dir": "usr.bin/ofed/infiniband-diags/ibroute",
        "files": {
            "//pkgs/devel/ofed/infiniband-diags/ibroute:ibroute": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/ofed-src/infiniband-diags:man/ibroute.8",
        ],
    },
    {
        "dir": "usr.bin/ofed/infiniband-diags/ibstat",
        "files": {
            "//pkgs/devel/ofed/infiniband-diags/ibstat:ibstat": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/ofed-src/infiniband-diags:man/ibstat.8",
        ],
    },
    {
        "dir": "usr.bin/ofed/infiniband-diags/ibsysstat",
        "files": {
            "//pkgs/devel/ofed/infiniband-diags/ibsysstat:ibsysstat": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/ofed-src/infiniband-diags:man/ibsysstat.8",
        ],
    },
    {
        "dir": "usr.bin/ofed/infiniband-diags/ibtracert",
        "files": {
            "//pkgs/devel/ofed/infiniband-diags/ibtracert:ibtracert": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/ofed-src/infiniband-diags:man/ibtracert.8",
        ],
    },
    {
        "dir": "usr.bin/ofed/infiniband-diags/perfquery",
        "files": {
            "//pkgs/devel/ofed/infiniband-diags/perfquery:perfquery": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/ofed-src/infiniband-diags:man/perfquery.8",
        ],
    },
    {
        "dir": "usr.bin/ofed/infiniband-diags/saquery",
        "files": {
            "//pkgs/devel/ofed/infiniband-diags/saquery:saquery": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/ofed-src/infiniband-diags:man/saquery.8",
        ],
    },
    {
        "dir": "usr.bin/ofed/infiniband-diags/sminfo",
        "files": {
            "//pkgs/devel/ofed/infiniband-diags/sminfo:sminfo": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/ofed-src/infiniband-diags:man/sminfo.8",
        ],
    },
    {
        "dir": "usr.bin/ofed/infiniband-diags/smpdump",
        "files": {
            "//pkgs/devel/ofed/infiniband-diags/smpdump:smpdump": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/ofed-src/infiniband-diags:man/smpdump.8",
        ],
    },
    {
        "dir": "usr.bin/ofed/infiniband-diags/smpquery",
        "files": {
            "//pkgs/devel/ofed/infiniband-diags/smpquery:smpquery": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/ofed-src/infiniband-diags:man/smpquery.8",
        ],
    },
    {
        "dir": "usr.bin/ofed/infiniband-diags/vendstat",
        "files": {
            "//pkgs/devel/ofed/infiniband-diags/vendstat:vendstat": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/ofed-src/infiniband-diags:man/vendstat.8",
        ],
    },
    {
        "dir": "usr.bin/ofed/libibverbs/asyncwatch",
        "files": {
            "//pkgs/devel/ofed/libibverbs/asyncwatch:ibv_asyncwatch": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/ofed-src/libibverbs:man/ibv_asyncwatch.1",
        ],
    },
    {
        "dir": "usr.bin/ofed/libibverbs/devices",
        "files": {
            "//pkgs/devel/ofed/libibverbs/devices:ibv_devices": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/ofed-src/libibverbs:man/ibv_devices.1",
        ],
    },
    {
        "dir": "usr.bin/ofed/libibverbs/devinfo",
        "files": {
            "//pkgs/devel/ofed/libibverbs/devinfo:ibv_devinfo": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/ofed-src/libibverbs:man/ibv_devinfo.1",
        ],
    },
    {
        "dir": "usr.bin/ofed/libibverbs/rc_pingpong",
        "files": {
            "//pkgs/devel/ofed/libibverbs/rc_pingpong:ibv_rc_pingpong": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/ofed-src/libibverbs:man/ibv_rc_pingpong.1",
        ],
    },
    {
        "dir": "usr.bin/ofed/libibverbs/srq_pingpong",
        "files": {
            "//pkgs/devel/ofed/libibverbs/srq_pingpong:ibv_srq_pingpong": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/ofed-src/libibverbs:man/ibv_srq_pingpong.1",
        ],
    },
    {
        "dir": "usr.bin/ofed/libibverbs/uc_pingpong",
        "files": {
            "//pkgs/devel/ofed/libibverbs/uc_pingpong:ibv_uc_pingpong": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/ofed-src/libibverbs:man/ibv_uc_pingpong.1",
        ],
    },
    {
        "dir": "usr.bin/ofed/libibverbs/ud_pingpong",
        "files": {
            "//pkgs/devel/ofed/libibverbs/ud_pingpong:ibv_ud_pingpong": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/ofed-src/libibverbs:man/ibv_ud_pingpong.1",
        ],
    },
    {
        "dir": "usr.bin/ofed/librdmacm/mckey",
        "files": {
            "//pkgs/devel/ofed/librdmacm/mckey:mckey": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/ofed-src/librdmacm:man/mckey.1",
        ],
    },
    {
        "dir": "usr.bin/ofed/librdmacm/rping",
        "files": {
            "//pkgs/devel/ofed/librdmacm/rping:rping": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/ofed-src/librdmacm:man/rping.1",
        ],
    },
    {
        "dir": "usr.bin/ofed/librdmacm/ucmatose",
        "files": {
            "//pkgs/devel/ofed/librdmacm/ucmatose:ucmatose": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/ofed-src/librdmacm:man/ucmatose.1",
        ],
    },
    {
        "dir": "usr.bin/ofed/librdmacm/udaddy",
        "files": {
            "//pkgs/devel/ofed/librdmacm/udaddy:udaddy": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/ofed-src/librdmacm:man/udaddy.1",
        ],
    },
    {
        "dir": "usr.bin/ofed/opensm",
        "files": {
            "//pkgs/devel/ofed/opensm:opensm": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/ofed-src/opensm:man/opensm.8",
        ],
    },
    {
        "dir": "usr.bin/pagesize",
        "files": {
            "//pkgs/sysutils/pagesize:pagesize.sh": "usr/bin:555",
        },
        "renames": {"pagesize.sh": "pagesize"},
        "man": [
            "//pkgs/sysutils/pagesize:pagesize.1",
        ],
    },
    {
        "dir": "usr.bin/pamtest",
        "files": {
            "//pkgs/sysutils/pamtest:pamtest": "usr/bin:555",
        },
        "man": [
            "//pkgs/security/openpam:bin/pamtest/pamtest.1",
        ],
    },
    # review: conditional MLINKS
    # review: conditional SYMLINKS
    {
        "dir": "usr.bin/passwd",
        "files": {
            "//pkgs/security/passwd:passwd": "usr/bin:4555",
        },
        "man": [
            "//pkgs/security/passwd:passwd.1",
        ],
    },
    {
        "dir": "usr.bin/paste",
        "files": {
            "//pkgs/core/paste:paste": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/paste:paste.1",
        ],
    },
    {
        "dir": "usr.bin/patch",
        "files": {
            "//pkgs/devel/patch:patch": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/patch:patch.1",
        ],
    },
    {
        "dir": "usr.bin/pathchk",
        "files": {
            "//pkgs/core/pathchk:pathchk": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/pathchk:pathchk.1",
        ],
    },
    {
        "dir": "usr.bin/perror",
        "files": {
            "//pkgs/sysutils/perror:perror": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/perror:perror.1",
        ],
    },
    {
        "dir": "usr.bin/pkgconf",
        "files": {
            "//pkgs/devel/pkgconf:pkgconf": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/pkgconf-src:man/pkgconf.1",
        ],
        "symlinks": [
            "usr/bin/pkg-config:pkgconf",
        ],
    },
    {
        "dir": "usr.bin/pom",
        "files": {
            "//pkgs/games/pom:pom": "usr/bin:555",
        },
        "man": [
            "//pkgs/games/pom:pom.6",
        ],
    },
    {
        "dir": "usr.bin/posixmqcontrol",
        "files": {
            "//pkgs/sysutils/posixmqcontrol:posixmqcontrol": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/posixmqcontrol:posixmqcontrol.1",
        ],
    },
    {
        "dir": "usr.bin/posixshmcontrol",
        "files": {
            "//pkgs/sysutils/posixshmcontrol:posixshmcontrol": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/posixshmcontrol:posixshmcontrol.1",
        ],
    },
    {
        "dir": "usr.bin/pr",
        "files": {
            "//pkgs/core/pr:pr": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/pr:pr.1",
        ],
    },
    {
        "dir": "usr.bin/primes",
        "files": {
            "//pkgs/games/primes:primes": "usr/bin:555",
        },
    },
    {
        "dir": "usr.bin/printenv",
        "files": {
            "//pkgs/core/printenv:printenv": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/printenv:printenv.1",
        ],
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
        "dir": "usr.bin/proccontrol",
        "files": {
            "//pkgs/devel/proccontrol:proccontrol": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/proccontrol:proccontrol.1",
        ],
    },
    {
        "dir": "usr.bin/procfdcat",
        "files": {
            "//pkgs/core/procfdcat:procfdcat": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/procfdcat:procfdcat.1",
        ],
    },
    {
        "dir": "usr.bin/procstat",
        "files": {
            "//pkgs/devel/procstat:procstat": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/procstat:procstat.1",
        ],
        "mlinks": [
            "procstat.1 pargs.1",
            "procstat.1 penv.1",
            "procstat.1 pwdx.1",
        ],
        "links": [
            "usr/bin/pargs:usr/bin/procstat",
            "usr/bin/penv:usr/bin/procstat",
            "usr/bin/pwdx:usr/bin/procstat",
        ],
    },
    {
        "dir": "usr.bin/procstat/tests",
        "tests": ["//pkgs/devel/procstat/tests:install", "//pkgs/devel/procstat/tests:data", "usr/tests/usr.bin/procstat"],
    },
    {
        "dir": "usr.bin/protect",
        "files": {
            "//pkgs/sysutils/protect:protect": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/protect:protect.1",
        ],
    },
    {
        "dir": "usr.bin/quota",
        "files": {
            "//pkgs/filesystems/quota:quota": "usr/bin:4555",
        },
        "man": [
            "//pkgs/filesystems/quota:quota.1",
        ],
    },
    {
        "dir": "usr.bin/random",
        "files": {
            "//pkgs/sysutils/random:random": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/random:random.6",
        ],
    },
    {
        "dir": "usr.bin/rctl",
        "files": {
            "//pkgs/sysutils/rctl:rctl": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/rctl:rctl.8",
        ],
    },
    {
        "dir": "usr.bin/readelf",
        "files": {
            "//pkgs/toolchain/readelf:readelf": "usr/bin:555",
        },
        "man": [
            "//pkgs/toolchain/elftoolchain/readelf:readelf.1",
        ],
    },
    {
        "dir": "usr.bin/renice",
        "files": {
            "//pkgs/core/renice:renice": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/renice:renice.8",
        ],
    },
    {
        "dir": "usr.bin/resizewin",
        "files": {
            "//pkgs/sysutils/resizewin:resizewin": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/resizewin:resizewin.1",
        ],
    },
    {
        "dir": "usr.bin/rev",
        "files": {
            "//pkgs/core/rev:rev": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/rev:rev.1",
        ],
    },
    {
        "dir": "usr.bin/revoke",
        "files": {
            "//pkgs/sysutils/revoke:revoke": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/revoke:revoke.1",
        ],
    },
    {
        "dir": "usr.bin/rpcgen",
        "files": {
            "//pkgs/toolchain/rpcgen:rpcgen": "usr/bin:555",
        },
        "man": [
            "//pkgs/toolchain/rpcgen:rpcgen.1",
        ],
    },
    {
        "dir": "usr.bin/rpcinfo",
        "files": {
            "//pkgs/net/rpcinfo:rpcinfo": "usr/bin:555",
        },
        "man": [
            "//pkgs/net/rpcinfo:rpcinfo.8",
        ],
    },
    {
        "dir": "usr.bin/rs",
        "files": {
            "//pkgs/core/rs:rs": "usr/bin:555",
        },
    },
    {
        "dir": "usr.bin/runat",
        "files": {
            "//pkgs/sysutils/runat:runat": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/runat:runat.1",
        ],
    },
    {
        "dir": "usr.bin/rup",
        "files": {
            "//pkgs/net/rup:rup": "usr/bin:555",
        },
        "man": [
            "//pkgs/net/rup:rup.1",
        ],
    },
    {
        "dir": "usr.bin/ruptime",
        "files": {
            "//pkgs/net/ruptime:ruptime": "usr/bin:555",
        },
        "man": [
            "//pkgs/net/ruptime:ruptime.1",
        ],
    },
    {
        "dir": "usr.bin/rusers",
        "files": {
            "//pkgs/net/rusers:rusers": "usr/bin:555",
        },
        "man": [
            "//pkgs/net/rusers:rusers.1",
        ],
    },
    {
        "dir": "usr.bin/rwall",
        "files": {
            "//pkgs/net/rwall:rwall": "usr/bin:555",
        },
        "man": [
            "//pkgs/net/rwall:rwall.1",
        ],
    },
    {
        "dir": "usr.bin/rwho",
        "files": {
            "//pkgs/net/rwho:rwho": "usr/bin:555",
        },
        "man": [
            "//pkgs/net/rwho:rwho.1",
        ],
    },
    {
        "dir": "usr.bin/script",
        "files": {
            "//pkgs/core/script:script": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/script:script.1",
        ],
    },
    {
        "dir": "usr.bin/sdiff",
        "files": {
            "//pkgs/core/sdiff:sdiff": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/sdiff:sdiff.1",
        ],
    },
    {
        "dir": "usr.bin/sdiotool",
        "files": {
            "//pkgs/sysutils/sdiotool:sdiotool": "usr/bin:555",
        },
    },
    {
        "dir": "usr.bin/sed",
        "files": {
            "//pkgs/core/sed:sed": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/sed:sed.1",
        ],
    },
    {
        "dir": "usr.bin/seq",
        "files": {
            "//pkgs/core/seq:seq": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/seq:seq.1",
        ],
    },
    {
        "dir": "usr.bin/showmount",
        "files": {
            "//pkgs/net/showmount:showmount": "usr/bin:555",
        },
        "man": [
            "//pkgs/net/showmount:showmount.8",
        ],
    },
    {
        "dir": "usr.bin/size",
        "files": {
            "//pkgs/toolchain/size:size": "usr/bin:555",
        },
        "man": [
            "//pkgs/toolchain/elftoolchain/size:size.1",
        ],
    },
    {
        "dir": "usr.bin/smbutil",
        "files": {
            "//pkgs/sysutils/smbutil:smbutil": "usr/bin:555",
        },
        "man": [
            "//pkgs/net/smbfs:smbutil/smbutil.1",
        ],
    },
    {
        "dir": "usr.bin/sockstat",
        "files": {
            "//pkgs/sysutils/sockstat:sockstat": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/sockstat:sockstat.1",
        ],
    },
    {
        "dir": "usr.bin/sockstat/tests",
        "tests": ["//pkgs/sysutils/sockstat/tests:install", "//pkgs/sysutils/sockstat/tests:data", "usr/tests/usr.bin/sockstat"],
    },
    {
        "dir": "usr.bin/soelim",
        "files": {
            "//pkgs/textproc/soelim:soelim": "usr/bin:555",
        },
        "man": [
            "//pkgs/textproc/soelim:soelim.1",
        ],
    },
    {
        "dir": "usr.bin/sort",
        "files": {
            "//pkgs/core/sort:sort": "usr/bin:555",
        },
    },
    {
        "dir": "usr.bin/spdxtool",
        "files": {
            "//pkgs/devel/spdxtool:spdxtool": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/pkgconf-src:man/spdxtool.1",
        ],
    },
    {
        "dir": "usr.bin/split",
        "files": {
            "//pkgs/core/split:split": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/split:split.1",
        ],
    },
    {
        "dir": "usr.bin/ssh-copy-id",
        "files": {
            "//pkgs/net/ssh-copy-id:ssh-copy-id.sh": "usr/bin:555",
        },
        "renames": {"ssh-copy-id.sh": "ssh-copy-id"},
        "man": [
            "//pkgs/net/ssh-copy-id:ssh-copy-id.1",
        ],
    },
    {
        "dir": "usr.bin/stat",
        "files": {
            "//pkgs/core/stat:stat": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/stat:stat.1",
        ],
        "mlinks": [
            "stat.1 readlink.1",
            "stat.1 mountpoint.1",
        ],
        "links": [
            "usr/bin/readlink:usr/bin/stat",
            "usr/bin/mountpoint:usr/bin/stat",
        ],
    },
    {
        "dir": "usr.bin/stdbuf",
        "files": {
            "//pkgs/core/stdbuf:stdbuf": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/stdbuf:stdbuf.1",
        ],
    },
    {
        "dir": "usr.bin/strings",
        "files": {
            "//pkgs/toolchain/strings:strings": "usr/bin:555",
        },
        "man": [
            "//pkgs/toolchain/elftoolchain/strings:strings.1",
        ],
    },
    {
        "dir": "usr.bin/su",
        "files": {
            "//pkgs/security/su:su": "usr/bin:4555",
        },
        "man": [
            "//pkgs/security/su:su.1",
        ],
    },
    {
        "dir": "usr.bin/systat",
        "files": {
            "//pkgs/sysutils/systat:systat": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/systat:systat.1",
        ],
    },
    {
        "dir": "usr.bin/tabs",
        "files": {
            "//pkgs/core/tabs:tabs": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/tabs:tabs.1",
        ],
    },
    {
        "dir": "usr.bin/tail",
        "files": {
            "//pkgs/core/tail:tail": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/tail:tail.1",
        ],
    },
    {
        "dir": "usr.bin/talk",
        "files": {
            "//pkgs/net/talk:talk": "usr/bin:555",
        },
        "man": [
            "//pkgs/net/talk:talk.1",
        ],
    },
    {
        "dir": "usr.bin/tar",
        "files": {
            "//pkgs/archivers/tar:bsdtar": "usr/bin:555",
        },
        "man": [
            "//pkgs/archivers/libarchive:tar/bsdtar.1",
        ],
        "mlinks": [
            "bsdtar.1 tar.1",
        ],
        "symlinks": [
            "usr/bin/tar:bsdtar",
        ],
    },
    {
        "dir": "usr.bin/tcopy",
        "files": {
            "//pkgs/sysutils/tcopy:tcopy": "usr/bin:555",
        },
    },
    {
        "dir": "usr.bin/tee",
        "files": {
            "//pkgs/core/tee:tee": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/tee:tee.1",
        ],
    },
    {
        "dir": "usr.bin/time",
        "files": {
            "//pkgs/core/time:time": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/time:time.1",
        ],
    },
    {
        "dir": "usr.bin/tip/tip",
        "files": {
            "//pkgs/sysutils/tip/tip:tip": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/tip/tip:tip.1",
            "//pkgs/sysutils/tip/tip:cu.1",
        ],
        "links": [
            "usr/bin/cu:usr/bin/tip",
        ],
    },
    {
        "dir": "usr.bin/top",
        "files": {
            "//pkgs/sysutils/top:top": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/top:top.1",
        ],
    },
    {
        "dir": "usr.bin/touch",
        "files": {
            "//pkgs/core/touch:touch": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/touch:touch.1",
        ],
    },
    {
        "dir": "usr.bin/tr",
        "files": {
            "//pkgs/core/tr:tr": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/tr:tr.1",
        ],
    },
    {
        "dir": "usr.bin/true",
        "files": {
            "//pkgs/core/true:true": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/true:true.1",
        ],
    },
    {
        "dir": "usr.bin/truncate",
        "files": {
            "//pkgs/core/truncate:truncate": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/truncate:truncate.1",
        ],
    },
    {
        "dir": "usr.bin/truss",
        "files": {
            "//pkgs/devel/truss:truss": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/truss:truss.1",
        ],
    },
    {
        "dir": "usr.bin/ts",
        "files": {
            "//pkgs/sysutils/ts:ts": "usr/bin:555",
        },
        "man": [
            "//pkgs/toolchain/ts:ts.1",
        ],
    },
    {
        "dir": "usr.bin/tsort",
        "files": {
            "//pkgs/core/tsort:tsort": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/tsort:tsort.1",
        ],
    },
    {
        "dir": "usr.bin/tty",
        "files": {
            "//pkgs/core/tty:tty": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/tty:tty.1",
        ],
    },
    {
        "dir": "usr.bin/ul",
        "files": {
            "//pkgs/textproc/ul:ul": "usr/bin:555",
        },
        "man": [
            "//pkgs/textproc/ul:ul.1",
        ],
    },
    {
        "dir": "usr.bin/uname",
        "files": {
            "//pkgs/core/uname:uname": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/uname:uname.1",
        ],
    },
    {
        "dir": "usr.bin/unexpand",
        "files": {
            "//pkgs/core/unexpand:unexpand": "usr/bin:555",
        },
    },
    # review: script unifdefall.sh not found
    {
        "dir": "usr.bin/unifdef",
        "files": {
            "//pkgs/devel/unifdef:unifdef": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/unifdef-src:unifdef.1",
        ],
        "mlinks": [
            "unifdef.1 unifdefall.1",
        ],
    },
    {
        "dir": "usr.bin/uniq",
        "files": {
            "//pkgs/core/uniq:uniq": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/uniq:uniq.1",
        ],
    },
    {
        "dir": "usr.bin/units",
        "files": {
            "//pkgs/core/units:definitions.units": "usr/share/misc:444",
            "//pkgs/core/units:units": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/units:units.1",
        ],
    },
    {
        "dir": "usr.bin/unvis",
        "files": {
            "//pkgs/sysutils/unvis:unvis": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/unvis:unvis.1",
        ],
    },
    {
        "dir": "usr.bin/unzip",
        "files": {
            "//pkgs/archivers/unzip:bsdunzip": "usr/bin:555",
        },
        "man": [
            "//pkgs/archivers/libarchive:unzip/bsdunzip.1",
        ],
        "mlinks": [
            "bsdunzip.1 unzip.1",
        ],
        "symlinks": [
            "usr/bin/unzip:bsdunzip",
        ],
    },
    {
        "dir": "usr.bin/usbhidaction",
        "files": {
            "//pkgs/sysutils/usbhidaction:usbhidaction": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/usbhidaction:usbhidaction.1",
        ],
    },
    {
        "dir": "usr.bin/usbhidctl",
        "files": {
            "//pkgs/sysutils/usbhidctl:usbhidctl": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/usbhidctl:usbhidctl.1",
        ],
    },
    {
        "dir": "usr.bin/users",
        "files": {
            "//pkgs/core/users:users": "usr/bin:555",
        },
    },
    # review: MAN token ${SRCDIR}/man/vi.1
    {
        "dir": "usr.bin/vi",
        "files": {
            "//pkgs/editors/vi:nvi": "usr/bin:555",
        },
        "mlinks": [
            "vi.1 ex.1",
            "vi.1 view.1",
            "vi.1 nex.1",
            "vi.1 nview.1",
            "vi.1 nvi.1",
        ],
        "links": [
            "usr/bin/nex:usr/bin/nvi",
            "usr/bin/nview:usr/bin/nvi",
            "usr/bin/vi:usr/bin/nvi",
            "usr/bin/ex:usr/bin/nex",
            "usr/bin/view:usr/bin/nvi",
        ],
    },
    {
        "dir": "usr.bin/vis",
        "files": {
            "//pkgs/sysutils/vis:vis": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/vis:vis.1",
        ],
    },
    {
        "dir": "usr.bin/vmstat",
        "files": {
            "//pkgs/sysutils/vmstat:vmstat": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/vmstat:vmstat.8",
        ],
    },
    {
        "dir": "usr.bin/vtfontcvt",
        "files": {
            "//pkgs/sysutils/vtfontcvt:vtfontcvt": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/vtfontcvt:vtfontcvt.8",
        ],
    },
    {
        "dir": "usr.bin/w",
        "files": {
            "//pkgs/sysutils/w:w": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/w:w.1",
            "//pkgs/sysutils/w:uptime.1",
        ],
        "links": [
            "usr/bin/uptime:usr/bin/w",
        ],
    },
    {
        "dir": "usr.bin/wc",
        "files": {
            "//pkgs/core/wc:wc": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/wc:wc.1",
        ],
    },
    {
        "dir": "usr.bin/what",
        "files": {
            "//pkgs/core/what:what": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/what:what.1",
        ],
    },
    {
        "dir": "usr.bin/whereis",
        "files": {
            "//pkgs/core/whereis:whereis": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/whereis:whereis.1",
        ],
    },
    {
        "dir": "usr.bin/which",
        "files": {
            "//pkgs/core/which:which": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/which:which.1",
        ],
    },
    {
        "dir": "usr.bin/who",
        "files": {
            "//pkgs/core/who:who": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/who:who.1",
        ],
    },
    {
        "dir": "usr.bin/whois",
        "files": {
            "//pkgs/net/whois:whois": "usr/bin:555",
        },
        "man": [
            "//pkgs/net/whois:whois.1",
        ],
    },
    {
        "dir": "usr.bin/write",
        "files": {
            "//pkgs/core/write:write": "usr/bin:2555",
        },
        "man": [
            "//pkgs/core/write:write.1",
        ],
    },
    {
        "dir": "usr.bin/xargs",
        "files": {
            "//pkgs/devel/xargs:xargs": "usr/bin:555",
        },
        "man": [
            "//pkgs/devel/xargs:xargs.1",
        ],
    },
    {
        "dir": "usr.bin/xinstall",
        "files": {
            "//pkgs/sysutils/xinstall:install": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/xinstall:install.1",
        ],
    },
    {
        "dir": "usr.bin/xo",
        "files": {
            "//pkgs/libc/xo:xo": "usr/bin:555",
        },
        "man": [
            "//pkgs/textproc/libxo/xo:xo.1",
        ],
    },
    # review: FILES token ${INTERNAL_FILES}
    # review: FILES token ${EXTERNAL_FILES}
    {
        "dir": "usr.bin/xohtml",
        "files": {
            "//pkgs/libc/xohtml:xohtml.sh": "usr/bin:555",
        },
        "renames": {"xohtml.sh": "xohtml"},
        "man": [
            "//pkgs/textproc/libxo/xohtml:xohtml.1",
        ],
    },
    # review: script xolint.pl not found
    {
        "dir": "usr.bin/xolint",
        "man": [
            "//pkgs/textproc/libxo/xolint:xolint.1",
        ],
    },
    {
        "dir": "usr.bin/xopo",
        "files": {
            "//pkgs/libc/xopo:xopo": "usr/bin:555",
        },
        "man": [
            "//pkgs/textproc/libxo/xopo:xopo.1",
        ],
    },
    {
        "dir": "usr.bin/xstr",
        "files": {
            "//pkgs/toolchain/xstr:xstr": "usr/bin:555",
        },
        "man": [
            "//pkgs/toolchain/xstr:xstr.1",
        ],
    },
    {
        "dir": "usr.bin/xz",
        "files": {
            "//pkgs/archivers/xz:xz": "usr/bin:555",
        },
        "man": [
            "//pkgs/archivers/xz-src:src/xz/xz.1",
        ],
        "mlinks": [
            "xz.1 unxz.1",
            "xz.1 lzma.1",
            "xz.1 unlzma.1",
            "xz.1 xzcat.1",
            "xz.1 lzcat.1",
        ],
        "links": [
            "usr/bin/unxz:usr/bin/xz",
            "usr/bin/lzma:usr/bin/xz",
            "usr/bin/unlzma:usr/bin/xz",
            "usr/bin/xzcat:usr/bin/xz",
            "usr/bin/lzcat:usr/bin/xz",
        ],
    },
    {
        "dir": "usr.bin/xzdec",
        "files": {
            "//pkgs/archivers/xzdec:xzdec": "usr/bin:555",
        },
        "man": [
            "//pkgs/archivers/xz-src:src/xzdec/xzdec.1",
        ],
        "mlinks": [
            "xzdec.1 lzmadec.1",
        ],
        "links": [
            "usr/bin/lzdec:usr/bin/xzdec",
        ],
    },
    {
        "dir": "usr.bin/yacc",
        "files": {
            "//pkgs/devel/yacc:yacc": "usr/bin:555",
        },
        "man": [
            "//pkgs/lang/byacc:yacc.1",
        ],
        "mlinks": [
            "yacc.1 byacc.1",
        ],
        "links": [
            "usr/bin/byacc:usr/bin/yacc",
        ],
    },
    {
        "dir": "usr.bin/yacc/tests",
        "tests": ["//pkgs/devel/yacc/tests:install", "//pkgs/devel/yacc/tests:data", "usr/tests/usr.bin/yacc"],
        "files": {
            "//pkgs/devel/yacc/tests:yacc_data": "usr/tests/usr.bin/yacc/yacc:444",
        },
    },
    {
        "dir": "usr.bin/yes",
        "files": {
            "//pkgs/core/yes:yes": "usr/bin:555",
        },
        "man": [
            "//pkgs/core/yes:yes.1",
        ],
    },
    {
        "dir": "usr.bin/ypcat",
        "files": {
            "//pkgs/net/ypcat:ypcat": "usr/bin:555",
        },
        "man": [
            "//pkgs/net/ypcat:ypcat.1",
        ],
    },
    {
        "dir": "usr.bin/ypmatch",
        "files": {
            "//pkgs/net/ypmatch:ypmatch": "usr/bin:555",
        },
        "man": [
            "//pkgs/net/ypmatch:ypmatch.1",
        ],
    },
    {
        "dir": "usr.bin/ypwhich",
        "files": {
            "//pkgs/net/ypwhich:ypwhich": "usr/bin:555",
        },
        "man": [
            "//pkgs/net/ypwhich:ypwhich.1",
        ],
    },
    {
        "dir": "usr.bin/zstd",
        "files": {
            "//pkgs/archivers/zstd:zstd": "usr/bin:555",
        },
        "man": [
            "//pkgs/kernel/core/contrib/zstd:programs/zstd.1",
        ],
        "mlinks": [
            "zstd.1 unzstd.1",
            "zstd.1 zstdcat.1",
            "zstd.1 zstdmt.1",
        ],
        "links": [
            "usr/bin/unzstd:usr/bin/zstd",
            "usr/bin/zstdcat:usr/bin/zstd",
            "usr/bin/zstdmt:usr/bin/zstd",
        ],
    },
]
