"""CFLAGS of secure/ssh.mk (default options), shared by secure/lib/libssh and the OpenSSH programs.

ssh.mk: -I${SSHDIR} -I${SSHDIR}/openbsd-compat/include -include ssh_namespace.h; MK_KERBEROS_SUPPORT (on) -include
krb5_config.h (MK_MITKRB5 is on, so no -DHEIMDAL=1); -DXAUTH_PATH with LOCALBASE /usr/local; MK_LDNS (on) -DHAVE_LDNS=1;
tcp_wrappers is not part of 1.7, so no -DLIBWRAP; MK_USB (on) -include sk_config.h; -DOPENSSL_API_COMPAT=0x10100000L. WARNS?=0 is "-w".
"""

SSH_COPTS = [
    "-w",
    "-Ipkgs/security/openssh",
    "-Ipkgs/security/openssh/openbsd-compat/include",
    "-include",
    "ssh_namespace.h",
    "-include",
    "krb5_config.h",
    "-DXAUTH_PATH=\\\"/usr/local/bin/xauth\\\"",
    "-DHAVE_LDNS=1",
    "-include",
    "sk_config.h",
    "-DOPENSSL_API_COMPAT=0x10100000L",
]

# SKSRCS and SFTP_CLIENT_SRCS of ssh.mk, as labels.
SKSRCS = ["//pkgs/security/openssh:ssh-sk-client.c"]
SFTP_CLIENT_SRCS = [
    "//pkgs/security/openssh:sftp-common.c",
    "//pkgs/security/openssh:sftp-client.c",
    "//pkgs/security/openssh:sftp-glob.c",
    "//pkgs/security/openssh:ssherr-nolibcrypto.c",
]
