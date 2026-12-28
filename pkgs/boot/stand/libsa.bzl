"""libsa (stand/libsa/Makefile, LIB=sa), by hand from the Makefile."""

load("@rules_cc//cc:defs.bzl", "cc_library")
load("//pkgs/boot/stand:stand.bzl", "stand_grp")

_ZLIB = ["-DHAVE_MEMCPY", "-Ipkgs/kernel/core/contrib/zlib"]
_BZIP2 = ["-Ipkgs/archivers/bzip2-src", "-DBZ_NO_STDIO", "-DBZ_NO_COMPRESS"]
_XZ = ["-DXZ_USE_CRC64", "-Ipkgs/kernel/core/contrib/xz-embedded/freebsd", "-Ipkgs/kernel/core/contrib/xz-embedded/linux/include/linux"]
_LZ4 = ["-Ipkgs/kernel/core/cddl/contrib/opensolaris/common/lz4"]
_ZFSTOP = "pkgs/kernel/core/contrib/openzfs"
_ZFSOSINC = _ZFSTOP + "/include/os/freebsd"
_ZFS_EARLY = ["-Ipkgs/boot/stand/libsa/zfs/spl", "-I" + _ZFSOSINC, "-I" + _ZFSOSINC + "/spl", "-I" + _ZFSOSINC + "/zfs"]
_ZFS_F = [
    "-include",
    _ZFSTOP + "/include/sys/simd_config.h",
    "-include",
    _ZFSOSINC + "/spl/sys/ccompile.h",
    "-I" + _ZFSTOP + "/include",
    "-DNEED_SOLARIS_BOOLEAN",
]
_ZSTD_F = ["-U__BMI__", "-DDYNAMIC_BMI2=0", "-DZSTD_TRACE=0", "-Wno-bitwise-instead-of-logical"]

# SRCS found in stand/libsa itself (the current directory is first on .PATH).
_SA_OWN = [
    "__main.c", "abort.c", "assert.c", "bcd.c", "environment.c", "features.c", "getopt.c", "gets.c", "globals.c",
    "hexdump.c", "nvstore.c", "pager.c", "panic.c", "printf.c", "strdup.c", "strerror.c", "random.c", "sbrk.c",
    "tslog.c", "twiddle.c", "zalloc.c", "zalloc_malloc.c", "strcasecmp.c",
    "closeall.c", "dev.c", "ioctl.c", "nullfs.c", "stat.c", "mount.c", "fstat.c", "close.c", "lseek.c", "open.c",
    "read.c", "write.c", "readdir.c", "preload.c",
    "arp.c", "ether.c", "ip.c", "inet_ntoa.c", "in_cksum.c", "net.c", "udp.c", "netif.c", "rpc.c",
    "bootp.c", "rarp.c", "bootparam.c", "ufs.c", "nfs.c", "cd9660.c", "tftp.c",
    "dosfs.c", "ext2fs.c", "splitfs.c", "time.c",
    "uuid_from_string.c", "uuid_to_string.c", "crc32_libkern.c",
    # GELI (stand/libsa/geli/Makefile.inc, MK_LOADER_GELI yes): pwgets.c geliboot.c geliboot_crypto.c are in libsa/geli.
    "geli/pwgets.c", "geli/geliboot.c", "geli/geliboot_crypto.c",
]

# lib/libc/string, lib/libc/stdlib, lib/libc/net and lib/libc/uuid, as the .PATH lines of the Makefile name them.
_SA_LIBC = ["//pkgs/libc/libc:string/" + f + ".c" for f in [
    "bcmp", "bcopy", "bzero", "ffs", "fls", "memccpy", "memchr", "memcmp", "memcpy", "memmove", "memset",
    "strcat", "strchr", "strchrnul", "strcmp", "strcpy", "stpcpy", "stpncpy", "strcspn", "strlcat", "strlcpy",
    "strlen", "strncat", "strncmp", "strncpy", "strnlen", "strpbrk", "strrchr", "strsep", "strspn", "strstr",
    "strtok", "swab",
]] + ["//pkgs/libc/libc:stdlib/" + f + ".c" for f in ["abs", "strtol", "strtoll", "strtoul", "strtoull"]] + [
    "//pkgs/libc/libc:net/ntoh.c",
    "//pkgs/libc/libc:uuid/uuid_create_nil.c",
    "//pkgs/libc/libc:uuid/uuid_equal.c",
    "//pkgs/libc/libc:uuid/uuid_is_nil.c",
    # sys/kern, sys/libkern, sys/geom/eli, sys/crypto/*, sys/ufs/ffs: the other .PATH entries.
    "//pkgs/kernel/core/kern:subr_boot.c",
    "//pkgs/kernel/core/libkern:explicit_bzero.c",
    "//pkgs/kernel/core/geom:eli/g_eli_hmac.c",
    "//pkgs/kernel/core/geom:eli/pkcs5v2.c",
    "//pkgs/kernel/core/geom:eli/g_eli_key.c",
    "//pkgs/kernel/core/geom:eli/g_eli_key_cache.c",
    "//pkgs/kernel/core:opencrypto/xform_aes_xts.c",
    "//pkgs/kernel/core/crypto/sha2:sha256c.c",
    "//pkgs/kernel/core/crypto/sha2:sha512c.c",
    "//pkgs/kernel/core/ufs/ffs:ffs_subr.c",
    "//pkgs/kernel/core/ufs/ffs:ffs_tables.c",
    # The geli sources that live in libsa/geli (gelidev.c, geli_metadata.c) are in their own group below.
]

# compiler-rt builtins, for the integer division and shifts the freestanding code needs.
_SA_BUILTINS = ["//pkgs/toolchain/llvm-project/compiler-rt/lib/builtins:" + f + ".c" for f in [
    "clzsi2", "ctzsi2", "divmoddi4", "divmodsi4", "divdi3", "divsi3", "moddi3", "modsi3", "udivmoddi4",
    "udivmodsi4", "udivdi3", "udivsi3", "umoddi3", "umodsi3", "ashldi3", "ashrdi3", "lshrdi3",
]]


def libsa():
    """libsa (stand/libsa/Makefile, LIB=sa)."""
    # libsa/Makefile: hypervisor.c for amd64 (MACHINE_CPUARCH), _setjmp.S from libsa/<LIBSA_CPUARCH> (amd64) or libc/aarch64/gen (aarch64).
    arch = select({
        "@platforms//cpu:aarch64": ["//pkgs/libc/libc:aarch64/gen/_setjmp.S"],
        "//conditions:default": [":libsa/x86/hypervisor.c", ":libsa/amd64/_setjmp.S"],
    })
    libc = _SA_LIBC

    stand_grp(
        name = "sa_main",
        srcs = [":libsa/" + f for f in _SA_OWN] + libc + _SA_BUILTINS + arch,
    )

    stand_grp(
        name = "sa_smbios",
        srcs = [":libsa/smbios.c"],
        copts = ["-DSMBIOS_SERIAL_NUMBERS"],
    )

    stand_grp(name = "sa_md5", srcs = ["//pkgs/kernel/core/crypto:md5c.c"], copts = ["-DSTANDALONE_SMALL"])

    stand_grp(
        name = "sa_zlib_fs",
        srcs = [":libsa/gzipfs.c", ":libsa/pkgfs.c"],
        copts = _ZLIB,
    )

    stand_grp(
        name = "sa_zlib",
        srcs = ["//pkgs/kernel/core/contrib/zlib:" + f for f in ["adler32.c", "crc32.c", "infback.c", "inffast.c", "inflate.c", "inftrees.c", "zutil.c"]],
        copts = _ZLIB,
    )

    stand_grp(
        name = "sa_bzip2",
        srcs = ["//pkgs/archivers/bzip2-src:" + f for f in ["bzlib.c", "crctable.c", "decompress.c", "huffman.c", "randtable.c"]],
        copts = ["-DBZ_NO_STDIO", "-DBZ_NO_COMPRESS"],
    )

    stand_grp(name = "sa_bzipfs", srcs = [":libsa/bzipfs.c"], copts = _BZIP2)

    stand_grp(
        name = "sa_xz",
        srcs = ["//pkgs/kernel/core/contrib/xz-embedded:linux/lib/xz/" + f for f in ["xz_crc32.c", "xz_crc64.c", "xz_dec_bcj.c", "xz_dec_lzma2.c", "xz_dec_stream.c"]] + [":libsa/xz.c", ":libsa/xzfs.c"],
        copts = _XZ,
    )

    stand_grp(name = "sa_lz4", srcs = ["//pkgs/kernel/core/cddl/contrib/opensolaris/common/lz4:lz4.c"], copts = _LZ4)

    # GELI: rijndael with -DNDEBUG; gelidev.c and geli_metadata.c with -I stand/common.
    stand_grp(
        name = "sa_geli_rijndael",
        srcs = ["//pkgs/kernel/core/crypto:rijndael/" + f for f in ["rijndael-alg-fst.c", "rijndael-api-fst.c", "rijndael-api.c"]],
        copts = ["-DNDEBUG"],
    )

    stand_grp(
        name = "sa_geli_dev",
        srcs = [":libsa/geli/gelidev.c", ":libsa/geli/geli_metadata.c"],
        copts = ["-Ipkgs/boot/stand/common"],
    )

    # ZFS (stand/libsa/zfs/Makefile.inc, MK_LOADER_ZFS yes).
    stand_grp(
        name = "sa_zfs",
        srcs = [":libsa/zfs/zfs.c"],
        early = _ZFS_EARLY,
        copts = _ZFS_F + ["-DHAS_ZSTD_ZFS", "-Ipkgs/kernel/core/cddl/boot/zfs", "-Ipkgs/boot/stand/common", "-Ipkgs/kernel/core/crypto/skein", "-Ipkgs/kernel/core/cddl/contrib/opensolaris/common/lz4"],
    )

    stand_grp(name = "sa_zfs_nvlist", srcs = [":libsa/zfs/nvlist.c"], early = _ZFS_EARLY, copts = _ZFS_F)

    stand_grp(name = "sa_zfs_list", srcs = ["//pkgs/kernel/core/contrib/openzfs:module/os/freebsd/spl/list.c"], early = _ZFS_EARLY, copts = _ZFS_F)

    stand_grp(name = "sa_zfs_skein", srcs = ["//pkgs/kernel/core/crypto/skein:skein.c"], copts = _ZFS_F)

    stand_grp(name = "sa_zfs_skein_block", srcs = ["//pkgs/kernel/core/crypto/skein:skein_block.c"], copts = _ZFS_F + ["-DSKEIN_LOOP=111"])

    stand_grp(
        name = "sa_zfs_zstd",
        srcs = ["//pkgs/kernel/core/contrib/openzfs:module/zstd/zfs_zstd.c"],
        early = _ZFS_EARLY,
        copts = _ZFS_F + ["-DIN_BASE", "-DIN_LIBSA"],
    )

    stand_grp(
        name = "sa_zfs_blake3",
        srcs = ["//pkgs/kernel/core/contrib/openzfs:module/icp/algs/blake3/" + f for f in ["blake3.c", "blake3_generic.c"]],
        early = _ZFS_EARLY + ["-DOMIT_SIMD"],
        copts = _ZFS_F,
    )

    stand_grp(
        name = "sa_zfs_blake3_impl",
        srcs = ["//pkgs/kernel/core/contrib/openzfs:module/icp/algs/blake3/blake3_impl.c"],
        early = _ZFS_EARLY + ["-DOMIT_SIMD"],
        copts = _ZFS_F + ["-I" + _ZFSTOP + "/module/icp/algs/blake3", "-I" + _ZFSTOP + "/module/icp/include", "-DIN_LIBSA"],
    )

    stand_grp(
        name = "sa_zstd",
        srcs = [":libsa/zfs/xxhash.c"] + ["//pkgs/kernel/core/contrib/openzfs:module/zstd/lib/common/" + f for f in [
            "entropy_common.c", "error_private.c", "fse_decompress.c", "pool.c", "zstd_common.c",
        ]] + ["//pkgs/kernel/core/contrib/openzfs:module/zstd/lib/compress/" + f for f in [
            "hist.c", "zstd_double_fast.c", "zstd_fast.c", "zstd_lazy.c", "zstd_ldm.c", "zstd_preSplit.c",
        ]] + ["//pkgs/kernel/core/contrib/openzfs:module/zstd/lib/decompress/" + f for f in [
            "huf_decompress.c", "zstd_ddict.c", "zstd_decompress.c", "zstd_decompress_block.c",
        ]],
        copts = _ZSTD_F + ["-I" + _ZFSTOP + "/module/zstd/lib/common"],
    )

    stand_grp(name = "sa_zstdfs", srcs = [":libsa/zstdfs.c"], copts = ["-I" + _ZFSTOP + "/module/zstd/lib"])

    cc_library(
        name = "libsa",
        deps = [
            ":sa_main", ":sa_smbios", ":sa_md5", ":sa_zlib_fs", ":sa_zlib", ":sa_bzip2", ":sa_bzipfs", ":sa_xz", ":sa_lz4",
            ":sa_geli_rijndael", ":sa_geli_dev",
            ":sa_zfs", ":sa_zfs_nvlist", ":sa_zfs_list", ":sa_zfs_skein", ":sa_zfs_skein_block", ":sa_zfs_zstd",
            ":sa_zfs_blake3", ":sa_zfs_blake3_impl", ":sa_zstd", ":sa_zstdfs",
        ],
    )
