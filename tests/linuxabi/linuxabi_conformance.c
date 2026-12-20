/*
 * Daemonarchy Linux 6.12 LTS ABI Conformance Suite (amd64 & aarch64)
 *
 * Self-contained Linux ELF64 C99 probe targeting the P0/P1 contracts codified in
 * kernel/linuxabi/abi-matrix.json and docs/roadmap/linux-abi-spec.md.
 *
 * Build on Linux (or cross-compile for Linux ELF64):
 *   cc -O2 -Wall -Wextra -static -o linuxabi_conformance tests/linuxabi/linuxabi_conformance.c
 *
 * Run on FreeBSD Linuxulator or Linux amd64/aarch64 worker:
 *   ./linuxabi_conformance [--strict-p0]
 *
 * Outputs a machine-readable JSON report to stdout. Exit code is 0 unless
 * --strict-p0 is passed and any P0 probe fails or returns ENOSYS.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/utsname.h>
#include <unistd.h>

#if defined(__x86_64__)
#define ABI_ARCH "amd64"
#define NR_UMOUNT2 166
#define NR_UNSHARE 272
#define NR_SIGNALFD4 289
#define NR_SETNS 308
#define NR_SECCOMP 317
#define NR_CAPGET 125
#define NR_IO_URING_SETUP 425
#define NR_FSOPEN 430
#define NR_PIDFD_OPEN 434
#define NR_CLONE3 435
#define NR_OPENAT2 437
#define NR_FUTEX_WAITV 449
#elif defined(__aarch64__)
#define ABI_ARCH "aarch64"
#define NR_UMOUNT2 39
#define NR_UNSHARE 97
#define NR_SIGNALFD4 74
#define NR_SETNS 268
#define NR_SECCOMP 277
#define NR_CAPGET 90
#define NR_IO_URING_SETUP 425
#define NR_FSOPEN 430
#define NR_PIDFD_OPEN 434
#define NR_CLONE3 435
#define NR_OPENAT2 437
#define NR_FUTEX_WAITV 449
#else
#error "Daemonarchy Linux ABI conformance targets amd64 and aarch64 only"
#endif

struct cap_user_header {
    uint32_t version;
    int pid;
};

struct cap_user_data {
    uint32_t effective;
    uint32_t permitted;
    uint32_t inheritable;
};

struct open_how_probe {
    uint64_t flags;
    uint64_t mode;
    uint64_t resolve;
};

struct clone_args_probe {
    uint64_t flags;
    uint64_t pidfd;
    uint64_t child_tid;
    uint64_t parent_tid;
    uint64_t exit_signal;
    uint64_t stack;
    uint64_t stack_size;
    uint64_t tls;
    uint64_t set_tid;
    uint64_t set_tid_size;
    uint64_t cgroup;
};

struct probe_result {
    const char *id;
    const char *matrix_ref;
    const char *priority;
    const char *status; /* PASS | FAIL | ENOSYS */
    int err;
    char detail[160];
};

static struct probe_result g_results[32];
static size_t g_count = 0;

static void record(const char *id, const char *matrix_ref, const char *priority,
                   const char *status, int err, const char *detail) {
    if (g_count >= sizeof(g_results) / sizeof(g_results[0])) {
        return;
    }
    struct probe_result *r = &g_results[g_count++];
    r->id = id;
    r->matrix_ref = matrix_ref;
    r->priority = priority;
    r->status = status;
    r->err = err;
    snprintf(r->detail, sizeof(r->detail), "%s", detail ? detail : "");
}

static void probe_file_readable(const char *id, const char *matrix_ref,
                                const char *priority, const char *path) {
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd >= 0) {
        char buf[64];
        ssize_t n = read(fd, buf, sizeof(buf) - 1);
        close(fd);
        if (n >= 0) {
            record(id, matrix_ref, priority, "PASS", 0, path);
            return;
        }
        record(id, matrix_ref, priority, "FAIL", errno, strerror(errno));
        return;
    }
    record(id, matrix_ref, priority, "FAIL", errno, strerror(errno));
}

static void probe_dir_exists(const char *id, const char *matrix_ref,
                             const char *priority, const char *path) {
    struct stat st;
    if (stat(path, &st) == 0 && S_ISDIR(st.st_mode)) {
        record(id, matrix_ref, priority, "PASS", 0, path);
    } else {
        record(id, matrix_ref, priority, "FAIL", errno, strerror(errno));
    }
}

static void probe_syscall_not_enosys(const char *id, const char *matrix_ref,
                                     const char *priority, long rc, int saved_errno,
                                     const char *ok_note) {
    if (rc >= 0) {
        record(id, matrix_ref, priority, "PASS", 0, ok_note);
    } else if (saved_errno == ENOSYS) {
        record(id, matrix_ref, priority, "ENOSYS", saved_errno, "returns ENOSYS");
    } else if (saved_errno == EOPNOTSUPP) {
        record(id, matrix_ref, priority, "FAIL", saved_errno, "returns EOPNOTSUPP");
    } else {
        /* Any real semantic error (EINVAL/EPERM/EBADF/ENOENT) proves syscall dispatch exists. */
        record(id, matrix_ref, priority, "PASS", saved_errno, strerror(saved_errno));
    }
}

int main(int argc, char **argv) {
    int strict_p0 = 0;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--strict-p0") == 0) {
            strict_p0 = 1;
        }
    }

    struct utsname uts;
    memset(&uts, 0, sizeof(uts));
    uname(&uts);

    /* 1. umount2 (P0 — arm64 parity regression guard) */
    errno = 0;
    long rc = syscall(NR_UMOUNT2, "/nonexistent-daemonarchy-umount2-probe", 0);
    probe_syscall_not_enosys("syscall_umount2", "umount2", "P0", rc, errno, "umount2 wired");

    /* 2. unshare(0) (P0 — namespace dispatch) */
    errno = 0;
    rc = syscall(NR_UNSHARE, 0);
    probe_syscall_not_enosys("syscall_unshare", "unshare", "P0", rc, errno, "unshare(0) ok");

    /* 3. setns(-1, 0) (P0 — expects EBADF when implemented, not ENOSYS) */
    errno = 0;
    rc = syscall(NR_SETNS, -1, 0);
    probe_syscall_not_enosys("syscall_setns", "setns", "P0", rc, errno, "setns wired");

    /* 4. pidfd_open(getpid(), 0) (P0) */
    errno = 0;
    rc = syscall(NR_PIDFD_OPEN, getpid(), 0);
    if (rc >= 0) {
        close((int)rc);
    }
    probe_syscall_not_enosys("syscall_pidfd_open", "pidfd_open", "P0", rc, errno, "pidfd_open ok");

    /* 5. openat2(AT_FDCWD, "/proc/self/stat", &how, sizeof(how)) (P0) */
    struct open_how_probe how;
    memset(&how, 0, sizeof(how));
    how.flags = O_RDONLY | O_CLOEXEC;
    errno = 0;
    rc = syscall(NR_OPENAT2, AT_FDCWD, "/proc/self/stat", &how, sizeof(how));
    if (rc >= 0) {
        close((int)rc);
    }
    probe_syscall_not_enosys("syscall_openat2", "openat2", "P0", rc, errno, "openat2 ok");

    /* 6. fsopen("tmpfs", 0) (P0 — Linux new mount API used by runc 1.6+ / crun) */
    errno = 0;
    rc = syscall(NR_FSOPEN, "tmpfs", 0);
    if (rc >= 0) {
        close((int)rc);
    }
    probe_syscall_not_enosys("syscall_fsopen", "fsopen", "P0", rc, errno, "fsopen ok");

    /* 7. seccomp(SECCOMP_GET_ACTION_AVAIL=2, 0, &action) (P0) */
    uint32_t act = 0x7fff0000U; /* SECCOMP_RET_ALLOW */
    errno = 0;
    rc = syscall(NR_SECCOMP, 2, 0, &act);
    probe_syscall_not_enosys("syscall_seccomp", "seccomp", "P0", rc, errno, "seccomp filter avail");

    /* 8. capget (P0 — Linux capability header v3 = 0x20080522) */
    struct cap_user_header ch = {0x20080522U, 0};
    struct cap_user_data cd[2];
    memset(cd, 0, sizeof(cd));
    errno = 0;
    rc = syscall(NR_CAPGET, &ch, cd);
    probe_syscall_not_enosys("syscall_capget", "capget", "P0", rc, errno, "capget v3 ok");

    /* 9. signalfd4(-1, &mask, sizeof(sigset_t), 0) (P0 — used by crun 1.32) */
    sigset_t mask;
    sigemptyset(&mask);
    sigaddset(&mask, SIGUSR1);
    errno = 0;
    rc = syscall(NR_SIGNALFD4, -1, &mask, (size_t)8, 0);
    if (rc >= 0) {
        close((int)rc);
    }
    probe_syscall_not_enosys("syscall_signalfd4", "signalfd4", "P0", rc, errno, "signalfd4 ok");

    /* 10. clone3 with CLONE_INTO_CGROUP probe (P0 — must not reject with ENOSYS) */
    struct clone_args_probe cargs;
    memset(&cargs, 0, sizeof(cargs));
    cargs.flags = 0x200000000ULL; /* CLONE_INTO_CGROUP */
    cargs.cgroup = (uint64_t)-1;  /* invalid fd -> EBADF when wired, ENOSYS on stub */
    errno = 0;
    rc = syscall(NR_CLONE3, &cargs, sizeof(cargs));
    probe_syscall_not_enosys("syscall_clone3_cgroup", "clone3", "P0", rc, errno,
                             "clone3 CLONE_INTO_CGROUP wired");

    /* 11. futex_waitv (P1) */
    errno = 0;
    rc = syscall(NR_FUTEX_WAITV, NULL, 0, 0, NULL, 0);
    probe_syscall_not_enosys("syscall_futex_waitv", "futex_waitv", "P1", rc, errno,
                             "futex_waitv wired");

    /* 12. io_uring_setup (P1) */
    errno = 0;
    rc = syscall(NR_IO_URING_SETUP, 0, NULL);
    probe_syscall_not_enosys("syscall_io_uring_setup", "io_uring_setup", "P1", rc, errno,
                             "io_uring_setup wired");

    /* 13. Virtual FS nodes required by runc / crun / dockerd (P0) */
    probe_file_readable("vfs_proc_self_cgroup", "/proc/<pid>/cgroup", "P0", "/proc/self/cgroup");
    probe_file_readable("vfs_proc_self_uid_map", "/proc/<pid>/uid_map", "P0", "/proc/self/uid_map");
    probe_file_readable("vfs_proc_self_gid_map", "/proc/<pid>/gid_map", "P0", "/proc/self/gid_map");
    probe_file_readable("vfs_proc_self_setgroups", "/proc/<pid>/setgroups", "P0",
                        "/proc/self/setgroups");
    probe_file_readable("vfs_proc_cgroups", "/proc/cgroups", "P0", "/proc/cgroups");
    probe_dir_exists("vfs_proc_self_ns", "/proc/<pid>/ns/*", "P0", "/proc/self/ns");
    probe_dir_exists("vfs_sys_fs_cgroup", "/sys/fs/cgroup", "P0", "/sys/fs/cgroup");
    probe_file_readable("vfs_cgroup_controllers", "cgroup.controllers", "P0",
                        "/sys/fs/cgroup/cgroup.controllers");

    int p0_failures = 0;
    printf("{\n");
    printf("  \"suite\": \"daemonarchy/linuxabi-conformance@1\",\n");
    printf("  \"arch\": \"%s\",\n", ABI_ARCH);
    printf("  \"osrelease\": \"%s\",\n", uts.release);
    printf("  \"tests\": [\n");
    for (size_t i = 0; i < g_count; ++i) {
        const struct probe_result *r = &g_results[i];
        if (strcmp(r->priority, "P0") == 0 && strcmp(r->status, "PASS") != 0) {
            p0_failures++;
        }
        printf("    {\"id\": \"%s\", \"matrix_ref\": \"%s\", \"priority\": \"%s\", "
               "\"status\": \"%s\", \"errno\": %d, \"detail\": \"%s\"}%s\n",
               r->id, r->matrix_ref, r->priority, r->status, r->err, r->detail,
               (i + 1 < g_count) ? "," : "");
    }
    printf("  ],\n");
    printf("  \"p0_failures\": %d\n", p0_failures);
    printf("}\n");

    return (strict_p0 && p0_failures > 0) ? 1 : 0;
}
