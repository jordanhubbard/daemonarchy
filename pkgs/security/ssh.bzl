"""CFLAGS of secure/ssh.mk (default options), shared by secure/lib/libssh and the OpenSSH programs.

ssh.mk: -I${SSHDIR} -I${SSHDIR}/openbsd-compat/include -include ssh_namespace.h; MK_KERBEROS_SUPPORT (on) -include
krb5_config.h (MK_MITKRB5 is on, so no -DHEIMDAL=1); -DXAUTH_PATH with LOCALBASE /usr/local; MK_LDNS (on) -DHAVE_LDNS=1;
MK_TCP_WRAPPERS (on) -DLIBWRAP=1; MK_USB (on) -include sk_config.h; -DOPENSSL_API_COMPAT=0x10100000L. WARNS?=0 is "-w".
"""

SSH_COPTS = [
    "-w",
    "-Ithird_party/openssh",
    "-Ithird_party/openssh/openbsd-compat/include",
    "-include",
    "ssh_namespace.h",
    "-include",
    "krb5_config.h",
    "-DXAUTH_PATH=\\\"/usr/local/bin/xauth\\\"",
    "-DHAVE_LDNS=1",
    "-DLIBWRAP=1",
    "-include",
    "sk_config.h",
    "-DOPENSSL_API_COMPAT=0x10100000L",
]

# SKSRCS and SFTP_CLIENT_SRCS of ssh.mk, as labels.
SKSRCS = ["//third_party/openssh:ssh-sk-client.c"]
SFTP_CLIENT_SRCS = [
    "//third_party/openssh:sftp-common.c",
    "//third_party/openssh:sftp-client.c",
    "//third_party/openssh:sftp-glob.c",
    "//third_party/openssh:ssherr-nolibcrypto.c",
]
