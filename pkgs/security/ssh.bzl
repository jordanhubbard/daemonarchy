"""CFLAGS of secure/ssh.mk (default options), shared by secure/lib/libssh and the OpenSSH programs.

ssh.mk: -I${SSHDIR} -I${SSHDIR}/openbsd-compat/include -include ssh_namespace.h; MK_KERBEROS_SUPPORT (on) -include
krb5_config.h (MK_MITKRB5 is on, so no -DHEIMDAL=1); -DXAUTH_PATH with LOCALBASE /usr/local; MK_LDNS (on) -DHAVE_LDNS=1;
tcp_wrappers is not part of 1.7, so no -DLIBWRAP; MK_USB (on) -include sk_config.h; -DOPENSSL_API_COMPAT=0x10100000L. WARNS?=0 is "-w".
"""

# Kerberos (MIT krb5, GSSAPI authentication and key exchange) is optional, not default (operator 2026-12-21): the default
# ssh, sshd and libssh are built without it. A Kerberos-enabled variant sets this to True (adds -include krb5_config.h,
# which defines KRB5 and GSSAPI, and the krb5 libraries to the link).
KERBEROS_SUPPORT = False

SSH_KRB5_COPTS = ["-include", "krb5_config.h"] if KERBEROS_SUPPORT else []
SSH_KRB5_LIBS = ["-lgssapi_krb5", "-lkrb5"] if KERBEROS_SUPPORT else []

SSH_COPTS = [
    "-w",
    "-Ipkgs/security/openssh",
    "-Ipkgs/security/openssh/openbsd-compat/include",
    "-include",
    "ssh_namespace.h",
    "-DXAUTH_PATH=\\\"/usr/local/bin/xauth\\\"",
    "-DHAVE_LDNS=1",
    "-include",
    "sk_config.h",
    "-DOPENSSL_API_COMPAT=0x10100000L",
] + SSH_KRB5_COPTS

# SKSRCS and SFTP_CLIENT_SRCS of ssh.mk, as labels.
SKSRCS = ["//pkgs/security/openssh:ssh-sk-client.c"]
SFTP_CLIENT_SRCS = [
    "//pkgs/security/openssh:sftp-common.c",
    "//pkgs/security/openssh:sftp-client.c",
    "//pkgs/security/openssh:sftp-glob.c",
    "//pkgs/security/openssh:ssherr-nolibcrypto.c",
]
