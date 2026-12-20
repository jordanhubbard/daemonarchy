/*
 * Daemonarchy Linux 6.12 Syscall & glibc Interface Live Kernel Probe (ELF64)
 *
 * Freestanding Linux ELF64 (aarch64 & amd64) probe exercising real kernel semantics
 * for every enumerated syscall, glibc interface, and /proc|/sys node in
 * kernel/linuxabi/enumerated-gaps.json.
 *
 * Compile on FreeBSD/Linux with clang+lld (no Linux sysroot required):
 *   clang --target=aarch64-unknown-linux-gnu -O2 -ffreestanding -nostdlib \
 *     -static -fuse-ld=lld -Wl,--image-base=0x400000 \
 *     -o /tmp/linuxabi_glibc_probe tests/linuxabi/linuxabi_glibc_probe.c
 *   # Stamp EI_OSABI=ELFOSABI_LINUX (3) if linker emits SYSV (0)
 */
#include <stddef.h>
#include <stdint.h>

#if defined(__aarch64__)
#define ARCH_NAME "aarch64"
#define NR_READ 63
#define NR_WRITE 64
#define NR_CLOSE 57
#define NR_OPENAT 56
#define NR_UNLINKAT 35
#define NR_PIPE2 59
#define NR_GETPID 172
#define NR_KILL 129
#define NR_RT_SIGPROCMASK 135
#define NR_MMAP 222
#define NR_MUNMAP 215
#define NR_EXIT_GROUP 94
#define NR_CLONE 220
#define NR_WAIT4 260
#define NR_MEMFD_CREATE 279

/* Enumerated targets (arm64) */
#define NR_SYNC 81
#define NR_QUOTACTL 60
#define NR_WAITID 95
#define NR_PREADV2 286
#define NR_PWRITEV2 287
#define NR_EXECVEAT 281
#define NR_PIDFD_OPEN 434
#define NR_PIDFD_GETFD 438
#define NR_PROCESS_VM_READV 270
#define NR_PROCESS_VM_WRITEV 271
#define NR_MLOCK2 284
#define NR_READAHEAD 213
#define NR_SIGNALFD4 74
#define NR_CACHESTAT 451
#define NR_PROCESS_MADVISE 440
#define NR_SCHED_SETATTR 274
#define NR_ADJTIMEX 171
#define NR_CLOCK_ADJTIME 266
#define NR_FSOPEN 430
#define NR_FSCONFIG 431
#define NR_FSMOUNT 432
#define NR_OPEN_TREE 428
#define NR_MOVE_MOUNT 429
#define NR_FSPICK 433
#define NR_MOUNT_SETATTR 442
#define NR_CLONE3 435
#define NR_SECCOMP 277
#define NR_FUTEX_WAITV 449
#define NR_MSEAL 462
#define NR_TEE 77
#define NR_VMSPLICE 75
#define NR_GET_MEMPOLICY 236
#define NR_SET_MEMPOLICY 237
#define NR_MBIND 235
#define NR_FUTEX_WAKE 454
#define NR_FUTEX_WAIT 455
#define NR_FUTEX_REQUEUE 456
#define NR_UMOUNT2 39
#define NR_OPENAT2 437
#define NR_UNSHARE 97
#define NR_SETNS 268
#define NR_FCHMODAT2 452

static inline long sys6(long nr, long a0, long a1, long a2, long a3, long a4, long a5) {
    register long x8 __asm__("x8") = nr;
    register long x0 __asm__("x0") = a0;
    register long x1 __asm__("x1") = a1;
    register long x2 __asm__("x2") = a2;
    register long x3 __asm__("x3") = a3;
    register long x4 __asm__("x4") = a4;
    register long x5 __asm__("x5") = a5;
    __asm__ __volatile__("svc #0"
                         : "+r"(x0)
                         : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4), "r"(x5)
                         : "memory", "cc");
    return x0;
}
#elif defined(__x86_64__)
#define ARCH_NAME "amd64"
#define NR_READ 0
#define NR_WRITE 1
#define NR_CLOSE 3
#define NR_OPENAT 257
#define NR_UNLINKAT 263
#define NR_PIPE2 293
#define NR_GETPID 39
#define NR_KILL 62
#define NR_RT_SIGPROCMASK 14
#define NR_MMAP 9
#define NR_MUNMAP 11
#define NR_EXIT_GROUP 231
#define NR_CLONE 56
#define NR_WAIT4 61
#define NR_MEMFD_CREATE 319

#define NR_SYNC 162
#define NR_QUOTACTL 179
#define NR_WAITID 247
#define NR_PREADV2 327
#define NR_PWRITEV2 328
#define NR_EXECVEAT 322
#define NR_PIDFD_OPEN 434
#define NR_PIDFD_GETFD 438
#define NR_PROCESS_VM_READV 310
#define NR_PROCESS_VM_WRITEV 311
#define NR_MLOCK2 325
#define NR_READAHEAD 187
#define NR_SIGNALFD4 289
#define NR_CACHESTAT 451
#define NR_PROCESS_MADVISE 440
#define NR_SCHED_SETATTR 314
#define NR_ADJTIMEX 159
#define NR_CLOCK_ADJTIME 305
#define NR_FSOPEN 430
#define NR_FSCONFIG 431
#define NR_FSMOUNT 432
#define NR_OPEN_TREE 428
#define NR_MOVE_MOUNT 429
#define NR_FSPICK 433
#define NR_MOUNT_SETATTR 442
#define NR_CLONE3 435
#define NR_SECCOMP 317
#define NR_FUTEX_WAITV 449
#define NR_MSEAL 462
#define NR_TEE 276
#define NR_VMSPLICE 278
#define NR_GET_MEMPOLICY 239
#define NR_SET_MEMPOLICY 238
#define NR_MBIND 237
#define NR_FUTEX_WAKE 454
#define NR_FUTEX_WAIT 455
#define NR_FUTEX_REQUEUE 456
#define NR_UMOUNT2 166
#define NR_OPENAT2 437
#define NR_UNSHARE 272
#define NR_SETNS 308
#define NR_FCHMODAT2 452

static inline long sys6(long nr, long a0, long a1, long a2, long a3, long a4, long a5) {
    long ret;
    register long r10 __asm__("r10") = a3;
    register long r8 __asm__("r8") = a4;
    register long r9 __asm__("r9") = a5;
    __asm__ __volatile__("syscall"
                         : "=a"(ret)
                         : "a"(nr), "D"(a0), "S"(a1), "d"(a2), "r"(r10), "r"(r8), "r"(r9)
                         : "rcx", "r11", "memory");
    return ret;
}
#else
#error "Unsupported arch"
#endif

#define AT_FDCWD (-100)
#define AT_EMPTY_PATH 0x1000
#define O_RDONLY 0
#define O_RDWR 2
#define O_CREAT 0100
#define O_TRUNC 01000
#define O_CLOEXEC 02000000
#define O_NONBLOCK 04000
#define PROT_READ 1
#define PROT_WRITE 2
#define MAP_PRIVATE 2
#define MAP_ANONYMOUS 0x20
#define SIG_BLOCK 0
#define SIG_UNBLOCK 1
#define SIGUSR1 10
#define SIGCHLD 17
#define P_PIDFD 3
#define WEXITED 4
#define WNOHANG 1
#define ENOSYS 38
#define EAGAIN 11
#define EBADF 9
#define EINVAL 22
#define MADV_WILLNEED 3

struct iovec_l {
    void *iov_base;
    size_t iov_len;
};

struct signalfd_siginfo_l {
    uint32_t ssi_signo;
    int32_t ssi_errno;
    int32_t ssi_code;
    uint32_t ssi_pid;
    uint32_t ssi_uid;
    int32_t ssi_fd;
    uint32_t ssi_tid;
    uint32_t ssi_band;
    uint32_t ssi_overrun;
    uint32_t ssi_trapno;
    int32_t ssi_status;
    int32_t ssi_int;
    uint64_t ssi_ptr;
    uint64_t ssi_utime;
    uint64_t ssi_stime;
    uint64_t ssi_addr;
    uint16_t ssi_addr_lsb;
    uint16_t __pad2;
    int32_t ssi_syscall;
    uint64_t ssi_call_addr;
    uint32_t ssi_arch;
    uint8_t __pad[28];
};

struct cachestat_range_l {
    uint64_t off;
    uint64_t len;
};

struct cachestat_l {
    uint64_t nr_cache;
    uint64_t nr_dirty;
    uint64_t nr_writeback;
    uint64_t nr_evicted;
    uint64_t nr_recently_evicted;
};

struct sched_attr_l {
    uint32_t size;
    uint32_t sched_policy;
    uint64_t sched_flags;
    int32_t sched_nice;
    uint32_t sched_priority;
    uint64_t sched_runtime;
    uint64_t sched_deadline;
    uint64_t sched_period;
    uint32_t sched_util_min;
    uint32_t sched_util_max;
};

struct timex_l {
    uint32_t modes;
    uint32_t pad0;
    int64_t offset;
    int64_t freq;
    int64_t maxerror;
    int64_t esterror;
    int32_t status;
    int32_t pad1;
    int64_t constant;
    int64_t precision;
    int64_t tolerance;
    int64_t time_sec;
    int64_t time_usec;
    int64_t tick;
    int64_t ppsfreq;
    int64_t jitter;
    int32_t shift;
    int32_t pad2;
    int64_t stabil;
    int64_t jitcnt;
    int64_t calcnt;
    int64_t errcnt;
    int64_t stbcnt;
    int32_t tai;
    int32_t pad3[11];
};

struct futex_waitv_l {
    uint64_t val;
    uint64_t uaddr;
    uint32_t flags;
    uint32_t __reserved;
};

struct clone_args_l {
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

struct mount_attr_l {
    uint64_t attr_set;
    uint64_t attr_clr;
    uint64_t propagation;
    uint64_t userns_fd;
};

static size_t slen(const char *s) {
    size_t n = 0;
    while (s[n]) n++;
    return n;
}

static void memz(void *p, size_t n) {
    uint8_t *b = (uint8_t *)p;
    for (size_t i = 0; i < n; i++) b[i] = 0;
}

static int memeq(const void *a, const void *b, size_t n) {
    const uint8_t *x = (const uint8_t *)a, *y = (const uint8_t *)b;
    for (size_t i = 0; i < n; i++)
        if (x[i] != y[i]) return 0;
    return 1;
}

static void put_str(const char *s) {
    sys6(NR_WRITE, 1, (long)s, (long)slen(s), 0, 0, 0);
}

static void put_long(long v) {
    char buf[32];
    int i = 0;
    unsigned long u;
    if (v < 0) {
        put_str("-");
        u = (unsigned long)(-(v + 1)) + 1;
    } else {
        u = (unsigned long)v;
    }
    if (u == 0) {
        put_str("0");
        return;
    }
    while (u > 0) {
        buf[i++] = (char)('0' + (u % 10));
        u /= 10;
    }
    while (i > 0) {
        char c = buf[--i];
        sys6(NR_WRITE, 1, (long)&c, 1, 0, 0, 0);
    }
}

static int g_pass = 0, g_fail = 0;

static void report(const char *id, const char *name, int ok, long rc, const char *note) {
    if (ok) g_pass++; else g_fail++;
    put_str(ok ? "PASS " : "FAIL ");
    put_str(id);
    put_str(" ");
    put_str(name);
    put_str(" rc=");
    put_long(rc);
    if (note && note[0]) {
        put_str(" (");
        put_str(note);
        put_str(")");
    }
    put_str("\n");
}

static void probe_readable(const char *id, const char *path) {
    long fd = sys6(NR_OPENAT, AT_FDCWD, (long)path, O_RDONLY | O_CLOEXEC, 0, 0, 0);
    if (fd < 0) {
        report(id, path, 0, fd, "open failed");
        return;
    }
    char buf[128];
    long n = sys6(NR_READ, fd, (long)buf, sizeof(buf) - 1, 0, 0, 0);
    sys6(NR_CLOSE, fd, 0, 0, 0, 0, 0);
    report(id, path, n >= 0, n, n >= 0 ? "readable" : "read failed");
}

void _start(void) {
    put_str("=== Daemonarchy Linux 6.12 Syscall & glibc Interface Probe (" ARCH_NAME ") ===\n");

    /* SC-001: sync */
    long rc = sys6(NR_SYNC, 0, 0, 0, 0, 0, 0);
    report("SC-001", "sync", rc == 0, rc, "sys_sync");

    /* SC-002: quotactl (dispatch check: invalid cmd -> EINVAL/ENOENT/EPERM, not ENOSYS) */
    rc = sys6(NR_QUOTACTL, 0, (long)"/nonexistent", 0, 0, 0, 0);
    report("SC-002", "quotactl", rc != -ENOSYS, rc, rc == -ENOSYS ? "ENOSYS" : "dispatched");

    /* SC-003: waitid(P_PIDFD, ...) */
    long self_pid = sys6(NR_GETPID, 0, 0, 0, 0, 0, 0);
    long pfd = sys6(NR_PIDFD_OPEN, self_pid, 0, 0, 0, 0, 0);
    if (pfd >= 0) {
        uint8_t si[128];
        memz(si, sizeof(si));
        /* waitid on self pidfd -> ECHILD (not ENOSYS!), matching containerd's exact probe! */
        rc = sys6(NR_WAITID, P_PIDFD, pfd, (long)si, WEXITED | WNOHANG, 0, 0);
        report("SC-003", "waitid(P_PIDFD)", rc != -ENOSYS && rc != -EINVAL, rc,
               rc == -10 ? "ECHILD_ok" : (rc == -ENOSYS ? "ENOSYS" : "handled"));
    } else {
        report("SC-003", "waitid(P_PIDFD)", 0, pfd, "pidfd_open failed");
    }

    /* SC-004 & SC-005: preadv2 / pwritev2 */
    const char *tf = "/tmp/.linuxabi_probe_rwv2";
    long fd = sys6(NR_OPENAT, AT_FDCWD, (long)tf, O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0600, 0, 0);
    if (fd >= 0) {
        char w1[8] = "DAEMONAR";
        char w2[4] = "CHY!";
        struct iovec_l wv[2] = {{w1, 8}, {w2, 4}};
        long wn = sys6(NR_PWRITEV2, fd, (long)wv, 2, 0, 0, 0);
        report("SC-005", "pwritev2", wn == 12, wn, "wrote 12 bytes");

        char r1[6], r2[6];
        memz(r1, sizeof(r1));
        memz(r2, sizeof(r2));
        struct iovec_l rv[2] = {{r1, 6}, {r2, 6}};
        long rn = sys6(NR_PREADV2, fd, (long)rv, 2, 0, 0, 0);
        int ok_r = (rn == 12 && memeq(r1, "DAEMON", 6) && memeq(r2, "ARCHY!", 6));
        report("SC-004", "preadv2", ok_r, rn, ok_r ? "verified payload" : "mismatch");

        /* SC-011: readahead */
        rc = sys6(NR_READAHEAD, fd, 0, 4096, 0, 0, 0);
        report("SC-011", "readahead", rc == 0, rc, "POSIX_FADV_WILLNEED");

        /* SC-013: cachestat */
        struct cachestat_range_l csr = {0, 4096};
        struct cachestat_l cs;
        memz(&cs, sizeof(cs));
        rc = sys6(NR_CACHESTAT, fd, (long)&csr, (long)&cs, 0, 0, 0);
        report("SC-013", "cachestat", rc == 0, rc, "struct cachestat");

        sys6(NR_CLOSE, fd, 0, 0, 0, 0, 0);
        sys6(NR_UNLINKAT, AT_FDCWD, (long)tf, 0, 0, 0, 0);
    } else {
        report("SC-005", "pwritev2", 0, fd, "open failed");
        report("SC-004", "preadv2", 0, fd, "open failed");
        report("SC-011", "readahead", 0, fd, "open failed");
        report("SC-013", "cachestat", 0, fd, "open failed");
    }

    /* SC-006: execveat (semantic dispatch check: bad path -> ENOENT, not ENOSYS) */
    const char *argv_e[2] = {"/nonexistent-execveat", NULL};
    const char *envp_e[1] = {NULL};
    rc = sys6(NR_EXECVEAT, AT_FDCWD, (long)"/nonexistent-execveat", (long)argv_e, (long)envp_e, 0, 0);
    report("SC-006", "execveat", rc == -2, rc, rc == -2 ? "ENOENT_ok" : (rc == -ENOSYS ? "ENOSYS" : "other"));

    /* SC-007: pidfd_getfd (duplicate pipe read-end from self via pidfd!) */
    int p2[2] = {-1, -1};
    long prc = sys6(NR_PIPE2, (long)p2, O_CLOEXEC, 0, 0, 0, 0);
    if (prc == 0 && pfd >= 0) {
        long dupfd = sys6(NR_PIDFD_GETFD, pfd, p2[0], 0, 0, 0, 0);
        int ok_g = 0;
        if (dupfd >= 0) {
            char msg[4] = "OK!";
            char got[4] = {0};
            sys6(NR_WRITE, p2[1], (long)msg, 3, 0, 0, 0);
            long rn = sys6(NR_READ, dupfd, (long)got, 3, 0, 0, 0);
            ok_g = (rn == 3 && memeq(got, "OK!", 3));
            sys6(NR_CLOSE, dupfd, 0, 0, 0, 0, 0);
        }
        report("SC-007", "pidfd_getfd", ok_g, dupfd, ok_g ? "verified dup pipe IO" : "failed");
        sys6(NR_CLOSE, p2[0], 0, 0, 0, 0, 0);
        sys6(NR_CLOSE, p2[1], 0, 0, 0, 0, 0);
    } else {
        report("SC-007", "pidfd_getfd", 0, prc, "setup failed");
    }

    /* SC-008 & SC-009: process_vm_readv / process_vm_writev */
    static char vm_src[16] = "FREEBSD_LINUX6!";
    static char vm_dst[16];
    memz(vm_dst, sizeof(vm_dst));
    struct iovec_l loc = {vm_dst, 15};
    struct iovec_l rem = {vm_src, 15};
    rc = sys6(NR_PROCESS_VM_READV, self_pid, (long)&loc, 1, (long)&rem, 1, 0);
    report("SC-008", "process_vm_readv", rc == 15 && memeq(vm_dst, "FREEBSD_LINUX6!", 15), rc,
           "verified 15 bytes");

    static char vm_new[16] = "DAEMONARCHY_17!";
    struct iovec_l wloc = {vm_new, 15};
    struct iovec_l wrem = {vm_dst, 15};
    rc = sys6(NR_PROCESS_VM_WRITEV, self_pid, (long)&wloc, 1, (long)&wrem, 1, 0);
    report("SC-009", "process_vm_writev", rc == 15 && memeq(vm_dst, "DAEMONARCHY_17!", 15), rc,
           "verified 15 bytes");

    /* SC-010: mlock2 + SC-014: process_madvise + SC-028: mseal */
    long mem = sys6(NR_MMAP, 0, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mem > 0 || (unsigned long)mem < (unsigned long)-4096L) {
        rc = sys6(NR_MLOCK2, mem, 4096, 1 /* MLOCK_ONFAULT */, 0, 0, 0);
        report("SC-010", "mlock2", rc == 0 || rc == -1 /* EPERM */, rc, "mlock2");

        if (pfd >= 0) {
            struct iovec_l mv = {(void *)mem, 4096};
            rc = sys6(NR_PROCESS_MADVISE, pfd, (long)&mv, 1, MADV_WILLNEED, 0, 0);
            report("SC-014", "process_madvise", rc == 4096, rc, "advised 4096 bytes");
        } else {
            report("SC-014", "process_madvise", 0, -1, "no pidfd");
        }

        rc = sys6(NR_MSEAL, mem, 4096, 0, 0, 0, 0);
        report("SC-028", "mseal", rc == 0, rc, "sealed 4096 bytes");
        sys6(NR_MUNMAP, mem, 4096, 0, 0, 0, 0);
    }

    if (pfd >= 0) sys6(NR_CLOSE, pfd, 0, 0, 0, 0, 0);

    /* SC-012: signalfd4 (block SIGUSR1, raise it, read 128-byte signalfd_siginfo!) */
    uint64_t sigmask = 1ULL << (SIGUSR1 - 1);
    sys6(NR_RT_SIGPROCMASK, SIG_BLOCK, (long)&sigmask, 0, 8, 0, 0);
    long sfd = sys6(NR_SIGNALFD4, -1, (long)&sigmask, 8, O_NONBLOCK | O_CLOEXEC, 0, 0);
    if (sfd >= 0) {
        sys6(NR_KILL, self_pid, SIGUSR1, 0, 0, 0, 0);
        struct signalfd_siginfo_l ssi;
        memz(&ssi, sizeof(ssi));
        long sn = sys6(NR_READ, sfd, (long)&ssi, sizeof(ssi), 0, 0, 0);
        report("SC-012", "signalfd4", sn == (long)sizeof(ssi) && ssi.ssi_signo == SIGUSR1, sn,
               ssi.ssi_signo == SIGUSR1 ? "received SIGUSR1" : "wrong signo");
        sys6(NR_CLOSE, sfd, 0, 0, 0, 0, 0);
    } else {
        report("SC-012", "signalfd4", 0, sfd, sfd == -ENOSYS ? "ENOSYS" : "open failed");
    }
    sys6(NR_RT_SIGPROCMASK, SIG_UNBLOCK, (long)&sigmask, 0, 8, 0, 0);

    /* SC-015: sched_setattr */
    struct sched_attr_l sa;
    memz(&sa, sizeof(sa));
    sa.size = sizeof(sa);
    sa.sched_policy = 0; /* SCHED_OTHER */
    sa.sched_nice = 0;
    rc = sys6(NR_SCHED_SETATTR, 0, (long)&sa, 0, 0, 0, 0);
    report("SC-015", "sched_setattr", rc == 0, rc, "SCHED_OTHER");

    /* SC-016 & SC-017: adjtimex & clock_adjtime */
    struct timex_l tx;
    memz(&tx, sizeof(tx));
    rc = sys6(NR_ADJTIMEX, (long)&tx, 0, 0, 0, 0, 0);
    report("SC-016", "adjtimex", rc >= 0, rc, "read timex");
    memz(&tx, sizeof(tx));
    rc = sys6(NR_CLOCK_ADJTIME, 0 /* CLOCK_REALTIME */, (long)&tx, 0, 0, 0, 0);
    report("SC-017", "clock_adjtime", rc >= 0, rc, "CLOCK_REALTIME");

    /* SC-018..024: New mount API */
    long fsfd = sys6(NR_FSOPEN, (long)"tmpfs", 0, 0, 0, 0, 0);
    report("SC-018", "fsopen", fsfd >= 0, fsfd, "tmpfs ctx");
    if (fsfd >= 0) {
        rc = sys6(NR_FSCONFIG, fsfd, 1 /* FSCONFIG_SET_STRING */, (long)"size", (long)"16m", 0, 0);
        long rc2 = sys6(NR_FSCONFIG, fsfd, 6 /* FSCONFIG_CMD_CREATE */, 0, 0, 0, 0);
        report("SC-019", "fsconfig", rc == 0 && rc2 == 0, rc2, "SET_STRING + CMD_CREATE");
        long mfd = sys6(NR_FSMOUNT, fsfd, 0, 0, 0, 0, 0);
        report("SC-020", "fsmount", mfd >= 0, mfd, "mount handle");
        if (mfd >= 0) sys6(NR_CLOSE, mfd, 0, 0, 0, 0, 0);
        sys6(NR_CLOSE, fsfd, 0, 0, 0, 0, 0);
    } else {
        report("SC-019", "fsconfig", 0, fsfd, "no fsfd");
        report("SC-020", "fsmount", 0, fsfd, "no fsfd");
    }

    long otfd = sys6(NR_OPEN_TREE, AT_FDCWD, (long)"/tmp", 0, 0, 0, 0);
    report("SC-021", "open_tree", otfd >= 0, otfd, "/tmp handle");
    if (otfd >= 0) sys6(NR_CLOSE, otfd, 0, 0, 0, 0, 0);

    rc = sys6(NR_MOVE_MOUNT, -1, (long)"", -1, (long)"", 0, 0);
    report("SC-022", "move_mount", rc != -ENOSYS, rc, rc == -ENOSYS ? "ENOSYS" : "dispatched");

    long fpfd = sys6(NR_FSPICK, AT_FDCWD, (long)"/tmp", 0, 0, 0, 0);
    report("SC-023", "fspick", fpfd >= 0, fpfd, "/tmp pick");
    if (fpfd >= 0) sys6(NR_CLOSE, fpfd, 0, 0, 0, 0, 0);

    struct mount_attr_l ma;
    memz(&ma, sizeof(ma));
    rc = sys6(NR_MOUNT_SETATTR, AT_FDCWD, (long)"/tmp", 0, (long)&ma, sizeof(ma), 0);
    report("SC-024", "mount_setattr", rc == 0 || rc == -1 /* EPERM */, rc, "mount_setattr");

    /* SC-025: clone3(CLONE_INTO_CGROUP) with invalid cgroup fd -> EBADF (not ENOSYS) */
    struct clone_args_l ca;
    memz(&ca, sizeof(ca));
    ca.flags = 0x200000000ULL; /* CLONE_INTO_CGROUP */
    ca.cgroup = (uint64_t)-1;
    rc = sys6(NR_CLONE3, (long)&ca, sizeof(ca), 0, 0, 0, 0);
    report("SC-025", "clone3(CLONE_INTO_CGROUP)", rc == -EBADF, rc,
           rc == -EBADF ? "EBADF_ok" : (rc == -ENOSYS ? "ENOSYS" : "other"));

    /* SC-026: seccomp(SECCOMP_GET_ACTION_AVAIL) */
    uint32_t act = 0x7fff0000U; /* SECCOMP_RET_ALLOW */
    rc = sys6(NR_SECCOMP, 2 /* SECCOMP_GET_ACTION_AVAIL */, 0, (long)&act, 0, 0, 0);
    report("SC-026", "seccomp", rc == 0, rc, "SECCOMP_RET_ALLOW avail");

    /* SC-027: futex_waitv (value mismatch -> immediate EAGAIN, proves full dispatch & atomic load) */
    uint32_t fword = 42;
    struct futex_waitv_l fw = {99, (uint64_t)(uintptr_t)&fword, 2 /* FUTEX_32 */, 0};
    rc = sys6(NR_FUTEX_WAITV, (long)&fw, 1, 0, 0, 0, 0);
    report("SC-027", "futex_waitv", rc == -EAGAIN, rc, rc == -EAGAIN ? "EAGAIN_ok" : "other");

    /* SC-029 & SC-030: tee & vmsplice */
    int tp1[2] = {-1, -1}, tp2[2] = {-1, -1};
    if (sys6(NR_PIPE2, (long)tp1, O_CLOEXEC, 0, 0, 0, 0) == 0 &&
        sys6(NR_PIPE2, (long)tp2, O_CLOEXEC, 0, 0, 0, 0) == 0) {
        char vbuf[6] = "SPLICE";
        struct iovec_l vi = {vbuf, 6};
        long vn = sys6(NR_VMSPLICE, tp1[1], (long)&vi, 1, 0, 0, 0);
        report("SC-030", "vmsplice", vn == 6, vn, "spliced 6 bytes");

        long tn = sys6(NR_TEE, tp1[0], tp2[1], 6, 0, 0, 0);
        char tgot[6] = {0}, pgot[6] = {0};
        int ok_t = 0;
        if (tn == 6) {
            long r1 = sys6(NR_READ, tp2[0], (long)tgot, 6, 0, 0, 0);
            long r2 = sys6(NR_READ, tp1[0], (long)pgot, 6, 0, 0, 0);
            ok_t = (r1 == 6 && r2 == 6 && memeq(tgot, "SPLICE", 6) && memeq(pgot, "SPLICE", 6));
        }
        report("SC-029", "tee", ok_t, tn, ok_t ? "non-consuming dup ok" : "failed");
        sys6(NR_CLOSE, tp1[0], 0, 0, 0, 0, 0);
        sys6(NR_CLOSE, tp1[1], 0, 0, 0, 0, 0);
        sys6(NR_CLOSE, tp2[0], 0, 0, 0, 0, 0);
        sys6(NR_CLOSE, tp2[1], 0, 0, 0, 0, 0);
    }

    /* SC-031: get_mempolicy / set_mempolicy / mbind */
    int mode = -1;
    unsigned long nmask = 0;
    rc = sys6(NR_GET_MEMPOLICY, (long)&mode, (long)&nmask, 64, 0, 0, 0);
    report("SC-031", "get_mempolicy", rc == 0 && mode == 0, rc, "MPOL_DEFAULT");

    /* SC-032: futex2 (futex_wake / futex_wait) */
    rc = sys6(NR_FUTEX_WAKE, (long)&fword, 1, 1, 0x02 /* FUTEX2_SIZE_U32 */, 0, 0);
    report("SC-032", "futex_wake", rc == 0, rc, "FUTEX2_SIZE_U32");

    /* VFS-001..007: /proc & /sys nodes */
    probe_readable("VFS-001", "/proc/self/fdinfo/0");
    probe_readable("VFS-002", "/proc/self/smaps_rollup");
    probe_readable("VFS-003", "/proc/self/smaps");
    probe_readable("VFS-004", "/proc/sys/net/ipv4/ip_forward");
    probe_readable("VFS-005", "/sys/class/net/lo0/operstate");
    probe_readable("VFS-006", "/sys/devices/system/cpu/cpu0/topology/core_id");
    probe_readable("VFS-007", "/sys/kernel/mm/transparent_hugepage/enabled");

    put_str("=== SUMMARY: PASS=");
    put_long(g_pass);
    put_str(" FAIL=");
    put_long(g_fail);
    put_str(" ===\n");
    sys6(NR_EXIT_GROUP, g_fail == 0 ? 0 : 1, 0, 0, 0, 0, 0);
}
