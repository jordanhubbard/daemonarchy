"""Flags shared by libcrypto and libssl (secure/lib/libcrypto/Makefile.inc and Makefile.common, default options)."""

load("@rules_cc//cc:defs.bzl", "cc_library")

COPTS = [
    "-w",
    "-DL_ENDIAN",
    "-DNDEBUG",
    "-DOPENSSLDIR=\\\"/etc/ssl\\\"",
    "-DENGINESDIR=\\\"/usr/lib/engines-3\\\"",
    "-DMODULESDIR=\\\"/usr/lib/ossl-modules\\\"",
    "-DOPENSSL_CPUID_OBJ",
    "-Wa,--noexecstack",
    "-Ipkgs/security/openssl-src",
    "-Ipkgs/security/openssl-src/include",
    "-Ipkgs/security/openssl-src/providers/common/include",
    "-Ipkgs/security/openssl-src/providers/fips/include",
    "-Ipkgs/security/openssl-src/providers/implementations/include",
    "-Ipkgs/security/openssl-src/crypto",
    "-Ipkgs/security/openssl-src/crypto/ec/curve448",
    "-Ipkgs/security/openssl-src/crypto/ec/curve448/arch_32",
    "-Ipkgs/security/openssl-src/crypto/modes",
    "-I$(BINDIR)/pkgs/security/libcrypto",
] + select({
    "//pkgs/security/libcrypto:amd64": [
        "-DOPENSSL_IA32_SSE2", "-DOPENSSL_BN_ASM_MONT", "-DOPENSSL_BN_ASM_MONT5", "-DOPENSSL_BN_ASM_GF2m",
        "-DSHA1_ASM", "-DSHA256_ASM", "-DSHA512_ASM", "-DKECCAK1600_ASM", "-DRC4_ASM", "-DMD5_ASM", "-DAES_ASM",
        "-DBSAES_ASM", "-DVPAES_ASM", "-DWHIRLPOOL_ASM", "-DGHASH_ASM", "-DCMLL_ASM", "-DECP_NISTZ256_ASM",
        "-DX25519_ASM", "-DPADLOCK_ASM", "-DPOLY1305_ASM",
    ],
    "//pkgs/security/libcrypto:aarch64": [
        "-DOPENSSL_BN_ASM_MONT", "-DSHA1_ASM", "-DSHA256_ASM", "-DSHA512_ASM", "-DKECCAK1600_ASM", "-DMD5_ASM",
        "-DBSAES_ASM", "-DVPAES_ASM", "-DECP_NISTZ256_ASM", "-DPOLY1305_ASM",
    ],
})

def ossl_groups(name, srcs, hdrs, copts = [], target_compatible_with = []):
    """name (PIE objects, for the .a) and name_so (-fPIC -DOPENSSL_PIC, for the .so)."""
    for suffix, extra in [("", []), ("_so", ["-fPIC", "-DOPENSSL_PIC"])]:
        cc_library(
            name = name + suffix,
            srcs = srcs,
            textual_hdrs = hdrs,
            copts = COPTS + copts + extra,
            target_compatible_with = target_compatible_with,
            alwayslink = True,
            visibility = ["//visibility:public"],
        )
