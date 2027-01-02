"""Install layouts of the secure/ components, drafted by nix/gen-components.py from their Makefiles and settled by hand."""
COMPONENTS = [
    # review: MANDIR set
    # review: includes ${.CURDIR:H:H:H}/lib/Makefile.inc
    # review: includes man/man${m}/Makefile
    {
        "dir": "secure/lib/libcrypto",
        "files": {
            "//pkgs/security/openssl-src:include/openssl/aes.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/asn1.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/asn1err.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/asn1t.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/async.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/asyncerr.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/bio.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/bioerr.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/blowfish.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/bn.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/bnerr.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/buffer.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/buffererr.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/byteorder.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/camellia.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/cast.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/cmac.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/cmp.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/cmp_util.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/cmperr.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/cms.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/cmserr.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/comp.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/comperr.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/conf.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/conferr.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/configuration.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/conftypes.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/core.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/core_dispatch.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/core_names.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/core_object.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/crmf.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/crmferr.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/crypto.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/cryptoerr.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/cryptoerr_legacy.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/ct.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/cterr.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/decoder.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/decodererr.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/des.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/dh.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/dherr.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/dsa.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/dsaerr.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/dtls1.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/e_os2.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/e_ostime.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/ebcdic.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/ec.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/ecdh.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/ecdsa.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/ecerr.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/encoder.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/encodererr.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/engine.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/engineerr.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/err.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/ess.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/esserr.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/evp.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/evperr.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/fips_names.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/fipskey.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/hmac.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/hpke.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/http.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/httperr.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/idea.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/indicator.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/kdf.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/kdferr.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/lhash.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/macros.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/md2.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/md4.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/md5.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/mdc2.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/ml_kem.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/modes.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/obj_mac.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/objects.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/objectserr.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/ocsp.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/ocsperr.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/opensslconf.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/opensslv.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/ossl_typ.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/param_build.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/params.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/pem.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/pem2.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/pemerr.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/pkcs12.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/pkcs12err.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/pkcs7.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/pkcs7err.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/prov_ssl.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/proverr.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/provider.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/quic.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/rand.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/randerr.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/rc2.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/rc4.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/rc5.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/ripemd.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/rsa.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/rsaerr.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/safestack.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/seed.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/self_test.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/sha.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/srp.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/srtp.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/ssl.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/ssl2.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/ssl3.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/sslerr.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/sslerr_legacy.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/stack.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/store.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/storeerr.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/symhacks.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/thread.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/tls1.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/trace.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/ts.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/tserr.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/txt_db.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/types.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/ui.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/uierr.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/whrlpool.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/x509.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/x509_vfy.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/x509err.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/x509v3.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:include/openssl/x509v3err.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:providers/common/include/prov/der_digests.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:providers/common/include/prov/der_dsa.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:providers/common/include/prov/der_ec.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:providers/common/include/prov/der_ecx.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:providers/common/include/prov/der_ml_dsa.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:providers/common/include/prov/der_rsa.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:providers/common/include/prov/der_slh_dsa.h": "usr/include/openssl:444",
            "//pkgs/security/openssl-src:providers/common/include/prov/der_wrap.h": "usr/include/openssl:444",
            "//pkgs/security/libcrypto:libcrypto.so.35": "lib:444",
        },
        "symlinks": [
            "usr/lib/libcrypto.so:../../lib/libcrypto.so.35",
        ],
    },
    # review: includes ${.CURDIR:H:H:H}/lib/Makefile.inc
    {
        "dir": "secure/lib/libssh",
        "files": {
            "//pkgs/security/libssh:libprivatessh.so.5": "usr/lib:444",
        },
        "symlinks": [
            "usr/lib/libprivatessh.so:libprivatessh.so.5",
        ],
    },
    # review: MANDIR set
    # review: includes ${.CURDIR:H:H:H}/lib/Makefile.inc
    {
        "dir": "secure/lib/libssl",
        "files": {
            "//pkgs/security/libssl:libssl.so.35": "usr/lib:444",
        },
        "symlinks": [
            "usr/lib/libssl.so:libssl.so.35",
        ],
    },
    {
        "dir": "secure/libexec/sftp-server",
        "files": {
            "//pkgs/security/sftp-server:sftp-server": "usr/libexec:555",
        },
        "man": [
            "//pkgs/security/openssh:sftp-server.8",
        ],
    },
    {
        "dir": "secure/libexec/ssh-keysign",
        "files": {
            "//pkgs/security/ssh-keysign:ssh-keysign": "usr/libexec:4555",
        },
        "man": [
            "//pkgs/security/openssh:ssh-keysign.8",
        ],
    },
    {
        "dir": "secure/libexec/ssh-pkcs11-helper",
        "files": {
            "//pkgs/security/ssh-pkcs11-helper:ssh-pkcs11-helper": "usr/libexec:555",
        },
        "man": [
            "//pkgs/security/openssh:ssh-pkcs11-helper.8",
        ],
    },
    {
        "dir": "secure/libexec/ssh-sk-helper",
        "files": {
            "//pkgs/security/ssh-sk-helper:ssh-sk-helper": "usr/libexec:555",
        },
        "man": [
            "//pkgs/security/openssh:ssh-sk-helper.8",
        ],
    },
    # review: includes ../../krb5/Makefile.inc
    {
        "dir": "secure/libexec/sshd-auth",
        "files": {
            "//pkgs/security/sshd-auth:sshd-auth": "usr/libexec:555",
        },
    },
    # review: includes ../../krb5/Makefile.inc
    {
        "dir": "secure/libexec/sshd-session",
        "files": {
            "//pkgs/security/sshd-session:sshd-session": "usr/libexec:555",
        },
    },
    # review: MANDIR set
    # review: includes Makefile.man
    {
        "dir": "secure/usr.bin/openssl",
        "files": {
            "//pkgs/security/openssl:openssl": "usr/bin:555",
        },
    },
    {
        "dir": "secure/usr.bin/scp",
        "files": {
            "//pkgs/security/scp:scp": "usr/bin:555",
        },
        "man": [
            "//pkgs/security/openssh:scp.1",
        ],
    },
    {
        "dir": "secure/usr.bin/sftp",
        "files": {
            "//pkgs/security/sftp:sftp": "usr/bin:555",
        },
        "man": [
            "//pkgs/security/openssh:sftp.1",
        ],
    },
    {
        "dir": "secure/usr.bin/ssh",
        "files": {
            "//pkgs/security/ssh:ssh": "usr/bin:555",
        },
        "man": [
            "//pkgs/security/openssh:ssh.1",
            "//pkgs/security/openssh:ssh_config.5",
        ],
        "mlinks": [
            "ssh.1 slogin.1",
        ],
        "links": [
            "usr/bin/slogin:usr/bin/ssh",
        ],
    },
    {
        "dir": "secure/usr.bin/ssh-add",
        "files": {
            "//pkgs/security/ssh-add:ssh-add": "usr/bin:555",
        },
        "man": [
            "//pkgs/security/openssh:ssh-add.1",
        ],
    },
    {
        "dir": "secure/usr.bin/ssh-agent",
        "files": {
            "//pkgs/security/ssh-agent:ssh-agent": "usr/bin:555",
        },
        "man": [
            "//pkgs/security/openssh:ssh-agent.1",
        ],
    },
    {
        "dir": "secure/usr.bin/ssh-keygen",
        "files": {
            "//pkgs/security/ssh-keygen:ssh-keygen": "usr/bin:555",
        },
        "man": [
            "//pkgs/security/openssh:ssh-keygen.1",
        ],
    },
    {
        "dir": "secure/usr.bin/ssh-keyscan",
        "files": {
            "//pkgs/security/ssh-keyscan:ssh-keyscan": "usr/bin:555",
        },
        "man": [
            "//pkgs/security/openssh:ssh-keyscan.1",
        ],
    },
    {
        "dir": "secure/usr.sbin/sshd",
        "files": {
            "//pkgs/security/sshd:sshd": "usr/sbin:555",
        },
        "man": [
            "//pkgs/security/openssh:sshd.8",
            "//pkgs/security/openssh:sshd_config.5",
        ],
    },
    {
        "dir": "secure/caroot/distrusted",
        "files": {
            "//pkgs/security/caroot/distrusted:certs": "usr/share/certs/untrusted:444",
        },
    },
    {
        "dir": "secure/caroot/trusted",
        "files": {
            "//pkgs/security/caroot/trusted:certs": "usr/share/certs/trusted:444",
        },
    },
    {
        "dir": "secure/caroot/untrusted",
        "files": {
            "//pkgs/security/caroot/untrusted:certs": "usr/share/certs/untrusted:444",
        },
    },
]
