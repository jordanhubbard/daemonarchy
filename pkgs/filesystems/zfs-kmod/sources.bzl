# Derived from retained contrib/openzfs/module/Makefile.bsd.
# Source manifest SHA256: 24628303b20e704f6421651a03218e9baea5f2124aeab34e0cc216653e2cd608

ZFS_COMMON_SRCS = [
    "g:vnode_if.h",
    "g:device_if.h",
    "g:bus_if.h",
    "s:contrib/openzfs/module/avl/avl.c",
    "s:contrib/openzfs/module/icp/algs/blake3/blake3.c",
    "s:contrib/openzfs/module/icp/algs/blake3/blake3_generic.c",
    "s:contrib/openzfs/module/icp/algs/blake3/blake3_impl.c",
    "s:contrib/openzfs/module/icp/algs/edonr/edonr.c",
    "s:contrib/openzfs/module/icp/algs/sha2/sha256_impl.c",
    "s:contrib/openzfs/module/icp/algs/sha2/sha2_generic.c",
    "s:contrib/openzfs/module/icp/algs/sha2/sha512_impl.c",
    "s:contrib/openzfs/module/lua/lapi.c",
    "s:contrib/openzfs/module/lua/lauxlib.c",
    "s:contrib/openzfs/module/lua/lbaselib.c",
    "s:contrib/openzfs/module/lua/lcode.c",
    "s:contrib/openzfs/module/lua/lcompat.c",
    "s:contrib/openzfs/module/lua/lcorolib.c",
    "s:contrib/openzfs/module/lua/lctype.c",
    "s:contrib/openzfs/module/lua/ldebug.c",
    "s:contrib/openzfs/module/lua/ldo.c",
    "s:contrib/openzfs/module/lua/lfunc.c",
    "s:contrib/openzfs/module/lua/lgc.c",
    "s:contrib/openzfs/module/lua/llex.c",
    "s:contrib/openzfs/module/lua/lmem.c",
    "s:contrib/openzfs/module/lua/lobject.c",
    "s:contrib/openzfs/module/lua/lopcodes.c",
    "s:contrib/openzfs/module/lua/lparser.c",
    "s:contrib/openzfs/module/lua/lstate.c",
    "s:contrib/openzfs/module/lua/lstring.c",
    "s:contrib/openzfs/module/lua/lstrlib.c",
    "s:contrib/openzfs/module/lua/ltable.c",
    "s:contrib/openzfs/module/lua/ltablib.c",
    "s:contrib/openzfs/module/lua/ltm.c",
    "s:contrib/openzfs/module/lua/lvm.c",
    "s:contrib/openzfs/module/lua/lzio.c",
    "s:contrib/openzfs/module/nvpair/fnvpair.c",
    "s:contrib/openzfs/module/nvpair/nvpair.c",
    "s:contrib/openzfs/module/nvpair/nvpair_alloc_fixed.c",
    "s:contrib/openzfs/module/nvpair/nvpair_alloc_spl.c",
    "s:contrib/openzfs/module/os/freebsd/spl/acl_common.c",
    "s:contrib/openzfs/module/os/freebsd/spl/callb.c",
    "s:contrib/openzfs/module/os/freebsd/spl/list.c",
    "s:contrib/openzfs/module/os/freebsd/spl/spl_acl.c",
    "s:contrib/openzfs/module/os/freebsd/spl/spl_cmn_err.c",
    "s:contrib/openzfs/module/os/freebsd/spl/spl_dtrace.c",
    "s:contrib/openzfs/module/os/freebsd/spl/spl_kmem.c",
    "s:contrib/openzfs/module/os/freebsd/spl/spl_kstat.c",
    "s:contrib/openzfs/module/os/freebsd/spl/spl_misc.c",
    "s:contrib/openzfs/module/os/freebsd/spl/spl_policy.c",
    "s:contrib/openzfs/module/os/freebsd/spl/spl_procfs_list.c",
    "s:contrib/openzfs/module/os/freebsd/spl/spl_string.c",
    "s:contrib/openzfs/module/os/freebsd/spl/spl_sunddi.c",
    "s:contrib/openzfs/module/os/freebsd/spl/spl_sysevent.c",
    "s:contrib/openzfs/module/os/freebsd/spl/spl_taskq.c",
    "s:contrib/openzfs/module/os/freebsd/spl/spl_uio.c",
    "s:contrib/openzfs/module/os/freebsd/spl/spl_vfs.c",
    "s:contrib/openzfs/module/os/freebsd/spl/spl_vm.c",
    "s:contrib/openzfs/module/os/freebsd/spl/spl_zlib.c",
    "s:contrib/openzfs/module/os/freebsd/spl/spl_zone.c",
    "s:contrib/openzfs/module/os/freebsd/zfs/abd_os.c",
    "s:contrib/openzfs/module/os/freebsd/zfs/arc_os.c",
    "s:contrib/openzfs/module/os/freebsd/zfs/crypto_os.c",
    "s:contrib/openzfs/module/os/freebsd/zfs/dmu_os.c",
    "s:contrib/openzfs/module/os/freebsd/zfs/event_os.c",
    "s:contrib/openzfs/module/os/freebsd/zfs/hkdf.c",
    "s:contrib/openzfs/module/os/freebsd/zfs/kmod_core.c",
    "s:contrib/openzfs/module/os/freebsd/zfs/spa_os.c",
    "s:contrib/openzfs/module/os/freebsd/zfs/sysctl_os.c",
    "s:contrib/openzfs/module/os/freebsd/zfs/vdev_geom.c",
    "s:contrib/openzfs/module/os/freebsd/zfs/vdev_label_os.c",
    "s:contrib/openzfs/module/os/freebsd/zfs/zfs_acl.c",
    "s:contrib/openzfs/module/os/freebsd/zfs/zfs_ctldir.c",
    "s:contrib/openzfs/module/zfs/zfs_crrd.c",
    "s:contrib/openzfs/module/os/freebsd/zfs/zfs_debug.c",
    "s:contrib/openzfs/module/os/freebsd/zfs/zfs_dir.c",
    "s:contrib/openzfs/module/os/freebsd/zfs/zfs_file_os.c",
    "s:contrib/openzfs/module/os/freebsd/zfs/zfs_ioctl_os.c",
    "s:contrib/openzfs/module/os/freebsd/zfs/zfs_racct.c",
    "s:contrib/openzfs/module/os/freebsd/zfs/zfs_vfsops.c",
    "s:contrib/openzfs/module/os/freebsd/zfs/zfs_vnops_os.c",
    "s:contrib/openzfs/module/os/freebsd/zfs/zfs_znode_os.c",
    "s:contrib/openzfs/module/os/freebsd/zfs/zio_crypt_os.c",
    "s:contrib/openzfs/module/os/freebsd/zfs/zvol_os.c",
    "s:contrib/openzfs/module/zcommon/cityhash.c",
    "s:contrib/openzfs/module/zcommon/zfeature_common.c",
    "s:contrib/openzfs/module/zcommon/zfs_comutil.c",
    "s:contrib/openzfs/module/zcommon/zfs_deleg.c",
    "s:contrib/openzfs/module/zcommon/zfs_fletcher_avx512.c",
    "s:contrib/openzfs/module/zcommon/zfs_fletcher.c",
    "s:contrib/openzfs/module/zcommon/zfs_fletcher_intel.c",
    "s:contrib/openzfs/module/zcommon/zfs_fletcher_sse.c",
    "s:contrib/openzfs/module/zcommon/zfs_fletcher_superscalar4.c",
    "s:contrib/openzfs/module/zcommon/zfs_fletcher_superscalar.c",
    "s:contrib/openzfs/module/zcommon/zfs_namecheck.c",
    "s:contrib/openzfs/module/zcommon/zfs_prop.c",
    "s:contrib/openzfs/module/zcommon/zfs_valstr.c",
    "s:contrib/openzfs/module/zcommon/zpool_prop.c",
    "s:contrib/openzfs/module/zcommon/zprop_common.c",
    "s:contrib/openzfs/module/zfs/abd.c",
    "s:contrib/openzfs/module/zfs/aggsum.c",
    "s:contrib/openzfs/module/zfs/arc.c",
    "s:contrib/openzfs/module/zfs/blake3_zfs.c",
    "s:contrib/openzfs/module/zfs/blkptr.c",
    "s:contrib/openzfs/module/zfs/bplist.c",
    "s:contrib/openzfs/module/zfs/bpobj.c",
    "s:contrib/openzfs/module/zfs/bptree.c",
    "s:contrib/openzfs/module/zfs/bqueue.c",
    "s:contrib/openzfs/module/zfs/brt.c",
    "s:contrib/openzfs/module/zfs/btree.c",
    "s:contrib/openzfs/module/zfs/dataset_kstats.c",
    "s:contrib/openzfs/module/zfs/dbuf.c",
    "s:contrib/openzfs/module/zfs/dbuf_stats.c",
    "s:contrib/openzfs/module/zfs/ddt.c",
    "s:contrib/openzfs/module/zfs/ddt_log.c",
    "s:contrib/openzfs/module/zfs/ddt_stats.c",
    "s:contrib/openzfs/module/zfs/ddt_zap.c",
    "s:contrib/openzfs/module/zfs/dmu.c",
    "s:contrib/openzfs/module/zfs/dmu_direct.c",
    "s:contrib/openzfs/module/zfs/dmu_diff.c",
    "s:contrib/openzfs/module/zfs/dmu_object.c",
    "s:contrib/openzfs/module/zfs/dmu_objset.c",
    "s:contrib/openzfs/module/zfs/dmu_recv.c",
    "s:contrib/openzfs/module/zfs/dmu_redact.c",
    "s:contrib/openzfs/module/zfs/dmu_send.c",
    "s:contrib/openzfs/module/zfs/dmu_traverse.c",
    "s:contrib/openzfs/module/zfs/dmu_tx.c",
    "s:contrib/openzfs/module/zfs/dmu_zfetch.c",
    "s:contrib/openzfs/module/zfs/dnode.c",
    "s:contrib/openzfs/module/zfs/dnode_sync.c",
    "s:contrib/openzfs/module/zfs/dsl_bookmark.c",
    "s:contrib/openzfs/module/zfs/dsl_crypt.c",
    "s:contrib/openzfs/module/zfs/dsl_dataset.c",
    "s:contrib/openzfs/module/zfs/dsl_deadlist.c",
    "s:contrib/openzfs/module/zfs/dsl_deleg.c",
    "s:contrib/openzfs/module/zfs/dsl_destroy.c",
    "s:contrib/openzfs/module/zfs/dsl_dir.c",
    "s:contrib/openzfs/module/zfs/dsl_pool.c",
    "s:contrib/openzfs/module/zfs/dsl_prop.c",
    "s:contrib/openzfs/module/zfs/dsl_scan.c",
    "s:contrib/openzfs/module/zfs/dsl_synctask.c",
    "s:contrib/openzfs/module/zfs/dsl_userhold.c",
    "s:contrib/openzfs/module/zfs/edonr_zfs.c",
    "s:contrib/openzfs/module/zfs/fm.c",
    "s:contrib/openzfs/module/zfs/gzip.c",
    "s:contrib/openzfs/module/zfs/lz4.c",
    "s:contrib/openzfs/module/zfs/lz4_zfs.c",
    "s:contrib/openzfs/module/zfs/lzjb.c",
    "s:contrib/openzfs/module/zfs/metaslab.c",
    "s:contrib/openzfs/module/zfs/mmp.c",
    "s:contrib/openzfs/module/zfs/multilist.c",
    "s:contrib/openzfs/module/zfs/objlist.c",
    "s:contrib/openzfs/module/zfs/pathname.c",
    "s:contrib/openzfs/module/zfs/range_tree.c",
    "s:contrib/openzfs/module/zfs/refcount.c",
    "s:contrib/openzfs/module/zfs/rrwlock.c",
    "s:contrib/openzfs/module/zfs/sa.c",
    "s:contrib/openzfs/module/zfs/sha2_zfs.c",
    "s:contrib/openzfs/module/zfs/skein_zfs.c",
    "s:contrib/openzfs/module/zfs/spa.c",
    "s:contrib/openzfs/module/zfs/space_map.c",
    "s:contrib/openzfs/module/zfs/space_reftree.c",
    "s:contrib/openzfs/module/zfs/spa_checkpoint.c",
    "s:contrib/openzfs/module/zfs/spa_config.c",
    "s:contrib/openzfs/module/zfs/spa_errlog.c",
    "s:contrib/openzfs/module/zfs/spa_history.c",
    "s:contrib/openzfs/module/zfs/spa_log_spacemap.c",
    "s:contrib/openzfs/module/zfs/spa_misc.c",
    "s:contrib/openzfs/module/zfs/spa_stats.c",
    "s:contrib/openzfs/module/zfs/txg.c",
    "s:contrib/openzfs/module/zfs/u8_textprep.c",
    "s:contrib/openzfs/module/zfs/uberblock.c",
    "s:contrib/openzfs/module/zfs/unique.c",
    "s:contrib/openzfs/module/zfs/vdev.c",
    "s:contrib/openzfs/module/zfs/vdev_draid.c",
    "s:contrib/openzfs/module/zfs/vdev_draid_rand.c",
    "s:contrib/openzfs/module/zfs/vdev_file.c",
    "s:contrib/openzfs/module/zfs/vdev_indirect_births.c",
    "s:contrib/openzfs/module/zfs/vdev_indirect.c",
    "s:contrib/openzfs/module/zfs/vdev_indirect_mapping.c",
    "s:contrib/openzfs/module/zfs/vdev_initialize.c",
    "s:contrib/openzfs/module/zfs/vdev_label.c",
    "s:contrib/openzfs/module/zfs/vdev_mirror.c",
    "s:contrib/openzfs/module/zfs/vdev_missing.c",
    "s:contrib/openzfs/module/zfs/vdev_anyraid.c",
    "s:contrib/openzfs/module/zfs/vdev_queue.c",
    "s:contrib/openzfs/module/zfs/vdev_raidz.c",
    "s:contrib/openzfs/module/zfs/vdev_raidz_math_avx2.c",
    "s:contrib/openzfs/module/zfs/vdev_raidz_math_avx512bw.c",
    "s:contrib/openzfs/module/zfs/vdev_raidz_math_avx512f.c",
    "s:contrib/openzfs/module/zfs/vdev_raidz_math.c",
    "s:contrib/openzfs/module/zfs/vdev_raidz_math_scalar.c",
    "s:contrib/openzfs/module/zfs/vdev_raidz_math_sse2.c",
    "s:contrib/openzfs/module/zfs/vdev_raidz_math_ssse3.c",
    "s:contrib/openzfs/module/zfs/vdev_rebuild.c",
    "s:contrib/openzfs/module/zfs/vdev_removal.c",
    "s:contrib/openzfs/module/zfs/vdev_root.c",
    "s:contrib/openzfs/module/zfs/vdev_trim.c",
    "s:contrib/openzfs/module/zfs/zap.c",
    "s:contrib/openzfs/module/zfs/zap_fat.c",
    "s:contrib/openzfs/module/zfs/zap_impl.c",
    "s:contrib/openzfs/module/zfs/zap_leaf.c",
    "s:contrib/openzfs/module/zfs/zap_micro.c",
    "s:contrib/openzfs/module/zfs/zcp.c",
    "s:contrib/openzfs/module/zfs/zcp_get.c",
    "s:contrib/openzfs/module/zfs/zcp_global.c",
    "s:contrib/openzfs/module/zfs/zcp_iter.c",
    "s:contrib/openzfs/module/zfs/zcp_set.c",
    "s:contrib/openzfs/module/zfs/zcp_synctask.c",
    "s:contrib/openzfs/module/zfs/zfeature.c",
    "s:contrib/openzfs/module/zfs/zfs_byteswap.c",
    "s:contrib/openzfs/module/zfs/zfs_chksum.c",
    "s:contrib/openzfs/module/zfs/zfs_fm.c",
    "s:contrib/openzfs/module/zfs/zfs_fuid.c",
    "s:contrib/openzfs/module/zfs/zfs_impl.c",
    "s:contrib/openzfs/module/zfs/zfs_ioctl.c",
    "s:contrib/openzfs/module/zfs/zfs_log.c",
    "s:contrib/openzfs/module/zfs/zfs_onexit.c",
    "s:contrib/openzfs/module/zfs/zfs_quota.c",
    "s:contrib/openzfs/module/zfs/zfs_ratelimit.c",
    "s:contrib/openzfs/module/zfs/zfs_replay.c",
    "s:contrib/openzfs/module/zfs/zfs_rlock.c",
    "s:contrib/openzfs/module/zfs/zfs_sa.c",
    "s:contrib/openzfs/module/zfs/zfs_vnops.c",
    "s:contrib/openzfs/module/zfs/zfs_znode.c",
    "s:contrib/openzfs/module/zfs/zil.c",
    "s:contrib/openzfs/module/zfs/zio.c",
    "s:contrib/openzfs/module/zfs/zio_checksum.c",
    "s:contrib/openzfs/module/zfs/zio_compress.c",
    "s:contrib/openzfs/module/zfs/zio_crypt.c",
    "s:contrib/openzfs/module/zfs/zio_inject.c",
    "s:contrib/openzfs/module/zfs/zle.c",
    "s:contrib/openzfs/module/zfs/zrlock.c",
    "s:contrib/openzfs/module/zfs/zthr.c",
    "s:contrib/openzfs/module/zfs/zvol.c",
    "s:contrib/openzfs/module/zstd/zfs_zstd.c",
    "s:contrib/openzfs/module/zstd/lib/common/entropy_common.c",
    "s:contrib/openzfs/module/zstd/lib/common/error_private.c",
    "s:contrib/openzfs/module/zstd/lib/common/fse_decompress.c",
    "s:contrib/openzfs/module/zstd/lib/common/pool.c",
    "s:contrib/openzfs/module/zstd/lib/common/zstd_common.c",
    "s:contrib/openzfs/module/zstd/lib/compress/fse_compress.c",
    "s:contrib/openzfs/module/zstd/lib/compress/hist.c",
    "s:contrib/openzfs/module/zstd/lib/compress/huf_compress.c",
    "s:contrib/openzfs/module/zstd/lib/compress/zstd_compress.c",
    "s:contrib/openzfs/module/zstd/lib/compress/zstd_compress_literals.c",
    "s:contrib/openzfs/module/zstd/lib/compress/zstd_compress_sequences.c",
    "s:contrib/openzfs/module/zstd/lib/compress/zstd_compress_superblock.c",
    "s:contrib/openzfs/module/zstd/lib/compress/zstd_double_fast.c",
    "s:contrib/openzfs/module/zstd/lib/compress/zstd_fast.c",
    "s:contrib/openzfs/module/zstd/lib/compress/zstd_lazy.c",
    "s:contrib/openzfs/module/zstd/lib/compress/zstd_ldm.c",
    "s:contrib/openzfs/module/zstd/lib/compress/zstd_opt.c",
    "s:contrib/openzfs/module/zstd/lib/compress/zstd_preSplit.c",
    "s:contrib/openzfs/module/zstd/lib/decompress/huf_decompress.c",
    "s:contrib/openzfs/module/zstd/lib/decompress/zstd_ddict.c",
    "s:contrib/openzfs/module/zstd/lib/decompress/zstd_decompress_block.c",
    "s:contrib/openzfs/module/zstd/lib/decompress/zstd_decompress.c",
]

ZFS_AMD64_SRCS = [
    "s:contrib/openzfs/module/icp/asm-x86_64/blake3/blake3_avx2.S",
    "s:contrib/openzfs/module/icp/asm-x86_64/blake3/blake3_avx512.S",
    "s:contrib/openzfs/module/icp/asm-x86_64/blake3/blake3_sse2.S",
    "s:contrib/openzfs/module/icp/asm-x86_64/blake3/blake3_sse41.S",
    "s:contrib/openzfs/module/icp/asm-x86_64/sha2/sha256-x86_64.S",
    "s:contrib/openzfs/module/icp/asm-x86_64/sha2/sha512-x86_64.S",
]

ZFS_ARM64_SRCS = [
    "s:contrib/openzfs/module/icp/asm-aarch64/blake3/b3_aarch64_sse2.S",
    "s:contrib/openzfs/module/icp/asm-aarch64/blake3/b3_aarch64_sse41.S",
    "s:contrib/openzfs/module/icp/asm-aarch64/sha2/sha256-armv8.S",
    "s:contrib/openzfs/module/icp/asm-aarch64/sha2/sha512-armv8.S",
]

ZFS_FILE_COPTS = {
    "abd.c": [
        "-Wno-cast-qual"
    ],
    "ddt.c": [
        "-Wno-cast-qual"
    ],
    "ddt_log.c": [
        "-Wno-cast-qual",
        "-Wno-pointer-arith"
    ],
    "ddt_zap.c": [
        "-Wno-cast-qual"
    ],
    "dmu.c": [
        "-Wno-cast-qual"
    ],
    "dmu_traverse.c": [
        "-Wno-cast-qual"
    ],
    "dnode.c": [
        "-Wno-unused-but-set-variable"
    ],
    "dsl_deadlist.c": [
        "-Wno-cast-qual"
    ],
    "dsl_dir.c": [
        "-Wno-cast-qual"
    ],
    "dsl_prop.c": [
        "-Wno-cast-qual"
    ],
    "dsl_scan.c": [
        "-mllvm",
        "-x86-cmov-converter=false"
    ],
    "edonr.c": [
        "-Wno-cast-qual"
    ],
    "entropy_common.c": [
        "-U__BMI__",
        "-fno-tree-vectorize",
        "-Wno-bitwise-instead-of-logical"
    ],
    "error_private.c": [
        "-U__BMI__",
        "-fno-tree-vectorize",
        "-Wno-bitwise-instead-of-logical"
    ],
    "fm.c": [
        "-Wno-cast-qual"
    ],
    "fse_compress.c": [
        "-U__BMI__",
        "-fno-tree-vectorize",
        "-Wno-bitwise-instead-of-logical",
        "-Wno-unused-but-set-variable"
    ],
    "fse_decompress.c": [
        "-U__BMI__",
        "-fno-tree-vectorize",
        "-Wno-bitwise-instead-of-logical"
    ],
    "gcc+": [
        "-Wno-pointer-to-int-cast"
    ],
    "hist.c": [
        "-U__BMI__",
        "-fno-tree-vectorize",
        "-Wno-bitwise-instead-of-logical"
    ],
    "huf_compress.c": [
        "-U__BMI__",
        "-fno-tree-vectorize",
        "-Wno-bitwise-instead-of-logical"
    ],
    "huf_decompress.c": [
        "-U__BMI__",
        "-fno-tree-vectorize",
        "-Wno-bitwise-instead-of-logical"
    ],
    "lapi.c": [
        "-Wno-cast-qual"
    ],
    "lcompat.c": [
        "-Wno-cast-qual"
    ],
    "ldo.c": [
        "-Wno-infinite-recursion"
    ],
    "lobject.c": [
        "-Wno-cast-qual"
    ],
    "ltable.c": [
        "-Wno-cast-qual"
    ],
    "lvm.c": [
        "-Wno-cast-qual"
    ],
    "lz4.c": [
        "-Wno-cast-qual"
    ],
    "lz4_zfs.c": [
        "-Wno-cast-qual"
    ],
    "metaslab.c": [
        "-mllvm",
        "-x86-cmov-converter=false"
    ],
    "nvpair.c": [
        "-Wno-cast-qual",
        "-DHAVE_RPC_TYPES"
    ],
    "pool.c": [
        "-U__BMI__",
        "-fno-tree-vectorize"
    ],
    "pool.c+": [
        "-Wno-bitwise-instead-of-logical"
    ],
    "range_tree.c": [
        "-mllvm",
        "-x86-cmov-converter=false"
    ],
    "spa.c": [
        "-Wno-cast-qual"
    ],
    "spa_misc.c": [
        "-Wno-cast-qual"
    ],
    "spl_string.c": [
        "-Wno-cast-qual"
    ],
    "spl_vm.c": [
        "-Wno-cast-qual"
    ],
    "spl_zlib.c": [
        "-Wno-cast-qual"
    ],
    "sysctl_os.c": [
        "-include",
        "$X/pkgs/filesystems/zfs-kmod/zfs_config.h"
    ],
    "u8_textprep.c": [
        "-Wno-cast-qual"
    ],
    "vdev_draid.c": [
        "-Wno-cast-qual"
    ],
    "vdev_raidz.c": [
        "-Wno-cast-qual"
    ],
    "vdev_raidz_math.c": [
        "-Wno-cast-qual"
    ],
    "vdev_raidz_math_avx2.c": [
        "-Wno-cast-qual",
        "-Wno-duplicate-decl-specifier"
    ],
    "vdev_raidz_math_avx512f.c": [
        "-Wno-cast-qual",
        "-Wno-duplicate-decl-specifier"
    ],
    "vdev_raidz_math_scalar.c": [
        "-Wno-cast-qual"
    ],
    "vdev_raidz_math_sse2.c": [
        "-Wno-cast-qual",
        "-Wno-duplicate-decl-specifier"
    ],
    "xxhash.c+": [
        "-Wno-bitwise-instead-of-logical"
    ],
    "zap_impl.c": [
        "-Wno-cast-qual"
    ],
    "zap_leaf.c": [
        "-Wno-cast-qual"
    ],
    "zap_micro.c": [
        "-mllvm",
        "-x86-cmov-converter=false"
    ],
    "zcp.c": [
        "-Wno-cast-qual"
    ],
    "zfs_fletcher.c": [
        "-Wno-cast-qual",
        "-Wno-pointer-arith"
    ],
    "zfs_fletcher_avx512.c": [
        "-Wno-cast-qual",
        "-Wno-pointer-arith"
    ],
    "zfs_fletcher_intel.c": [
        "-Wno-cast-qual",
        "-Wno-pointer-arith"
    ],
    "zfs_fletcher_sse.c": [
        "-Wno-cast-qual",
        "-Wno-pointer-arith"
    ],
    "zfs_fm.c": [
        "-Wno-cast-qual",
        "-Wno-unused-but-set-variable"
    ],
    "zfs_ioctl.c": [
        "-Wno-cast-qual"
    ],
    "zfs_log.c": [
        "-Wno-cast-qual"
    ],
    "zfs_vnops_os.c": [
        "-Wno-pointer-arith"
    ],
    "zfs_zstd.c": [
        "-Wno-cast-qual",
        "-Wno-pointer-arith"
    ],
    "zil.c": [
        "-Wno-cast-qual"
    ],
    "zio.c": [
        "-Wno-cast-qual"
    ],
    "zprop_common.c": [
        "-Wno-cast-qual"
    ],
    "zrlock.c": [
        "-Wno-cast-qual"
    ],
    "zstd.c": [
        "-U__BMI__",
        "-fno-tree-vectorize",
        "-Wno-bitwise-instead-of-logical"
    ],
    "zstd_common.c": [
        "-U__BMI__",
        "-fno-tree-vectorize",
        "-Wno-bitwise-instead-of-logical"
    ],
    "zstd_compress.c": [
        "-U__BMI__",
        "-fno-tree-vectorize",
        "-Wno-bitwise-instead-of-logical"
    ],
    "zstd_compress_literals.c": [
        "-U__BMI__",
        "-fno-tree-vectorize",
        "-Wno-bitwise-instead-of-logical"
    ],
    "zstd_compress_sequences.c": [
        "-U__BMI__",
        "-fno-tree-vectorize",
        "-Wno-bitwise-instead-of-logical"
    ],
    "zstd_compress_superblock.c": [
        "-U__BMI__",
        "-fno-tree-vectorize",
        "-Wno-bitwise-instead-of-logical",
        "-Wno-unused-but-set-variable"
    ],
    "zstd_ddict.c": [
        "-U__BMI__",
        "-fno-tree-vectorize",
        "-Wno-bitwise-instead-of-logical"
    ],
    "zstd_decompress.c": [
        "-U__BMI__",
        "-fno-tree-vectorize",
        "-Wno-bitwise-instead-of-logical"
    ],
    "zstd_decompress_block.c": [
        "-U__BMI__",
        "-fno-tree-vectorize",
        "-Wno-bitwise-instead-of-logical"
    ],
    "zstd_double_fast.c": [
        "-U__BMI__",
        "-fno-tree-vectorize",
        "-Wno-bitwise-instead-of-logical"
    ],
    "zstd_fast.c": [
        "-U__BMI__",
        "-fno-tree-vectorize",
        "-Wno-bitwise-instead-of-logical"
    ],
    "zstd_lazy.c": [
        "-U__BMI__",
        "-fno-tree-vectorize",
        "-Wno-bitwise-instead-of-logical"
    ],
    "zstd_ldm.c": [
        "-U__BMI__",
        "-fno-tree-vectorize",
        "-Wno-bitwise-instead-of-logical"
    ],
    "zstd_opt.c": [
        "-U__BMI__",
        "-fno-tree-vectorize",
        "-Wno-bitwise-instead-of-logical"
    ]
}
