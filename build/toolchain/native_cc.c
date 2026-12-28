// The stage-1 toolchain driver (--//build/sysroot:native_cc): runs the clang, lld and llvm binutils built from this tree, which
// native_cc_tools (native.bzl) stages as bazel-out/<configuration>/bin/build/toolchain/native_tools/{bin,lib}.
//
// Bazel runs this program as the compiler, linker, archiver, nm, objdump and strip of the C toolchain, and the kernel and the
// genrules run it as cpp, ld, objcopy and size. The tool is chosen by the name the program is run under (wrapper.bzl makes one
// link per name): native_cc, native_ar, native_ranlib, native_nm, native_objdump, native_strip, native_ld, native_objcopy,
// native_size, native_cpp. The action's inputs hold exactly one native_tools tree and its configuration directory is not known
// to the toolchain, so it is found from the execution root: the current directory, NATIVE_ROOT, or, when an absolute path to a
// link inside the execution root's external/ directory is used, the directory above external/.
//
// CACHE PORTABILITY. The driver is an input of every compile, link and archive action, so its bytes are part of every action key
// and of the remote cache key. It is compiled by the worker's compiler when the repository is fetched (wrapper.bzl), and workers
// have different base systems: a program that links the worker's libc, crt files or headers (even a C program that includes
// <stdio.h>) comes out different on a worker whose base is older, and that worker then has its own cache namespace. So the driver
// is freestanding: no libc, no crt, no headers of the worker, only system calls (FreeBSD's syscall numbers do not change), built with
// -nostdlib -static -ffreestanding -O1 -fno-ident -fno-stack-protector. Its bytes then depend only on the compiler version, which
// is pinned by the tree (clang 21.1.8).

typedef unsigned long u64;
typedef long i64;
typedef unsigned char u8;
typedef unsigned short u16;

#define SYS_exit 1
#define SYS_write 4
#define SYS_open 5
#define SYS_close 6
#define SYS_access 33
#define SYS_execve 59
#define SYS_getdirentries 554

#if defined(__x86_64__)
static inline i64 sc(i64 n, i64 a, i64 b, i64 c, i64 d, int *err) {
  register i64 r10 __asm__("r10") = d;
  register i64 rdx __asm__("rdx") = c;  // the kernel returns a second value in %rdx: it is an output
  i64 ret = n;
  u8 cf;
  __asm__ volatile("syscall; setc %b1" : "+a"(ret), "=&r"(cf), "+d"(rdx), "+r"(r10), "+D"(a), "+S"(b) : : "rcx", "r8", "r9", "r11", "memory", "cc");
  *err = cf;
  return ret;
}
__asm__(".text\n.globl _start\n_start:\n\tand $-16,%rsp\n\tcall cmain\n\tud2\n");
#elif defined(__aarch64__)
static inline i64 sc(i64 n, i64 a, i64 b, i64 c, i64 d, int *err) {
  register i64 x8 __asm__("x8") = n;
  register i64 x0 __asm__("x0") = a;
  register i64 x1 __asm__("x1") = b;
  register i64 x2 __asm__("x2") = c;
  register i64 x3 __asm__("x3") = d;
  u64 cf;
  __asm__ volatile("svc 0; cset %1, cs" : "+r"(x0), "=r"(cf) : "r"(x8), "r"(x1), "r"(x2), "r"(x3) : "memory", "cc");
  *err = (int)cf;
  return x0;
}
__asm__(".text\n.globl _start\n_start:\n\tbl cmain\n\tbrk #0\n");
#else
#error "native_cc.c: unsupported CPU"
#endif

void *memcpy(void *d, const void *s, u64 n) {
  u8 *a = d;
  const u8 *b = s;
  while (n--) *a++ = *b++;
  return d;
}
void *memset(void *d, int c, u64 n) {
  u8 *a = d;
  while (n--) *a++ = (u8)c;
  return d;
}

static u64 len(const char *s) {
  u64 n = 0;
  while (s[n]) n++;
  return n;
}
static int eq(const char *a, const char *b) {
  while (*a && *a == *b) { a++; b++; }
  return *a == *b;
}
static int starts(const char *s, const char *p) {
  while (*p) if (*s++ != *p++) return 0;
  return 1;
}
static void die(const char *a, const char *b, int code) {
  int e;
  sc(SYS_write, 2, (i64)a, (i64)len(a), 0, &e);
  sc(SYS_write, 2, (i64)b, (i64)len(b), 0, &e);
  sc(SYS_write, 2, (i64)"\n", 1, 0, &e);
  sc(SYS_exit, code, 0, 0, 0, &e);
  for (;;) {}
}

#define PATHMAX 4096
// A small bump allocator over a static buffer: this program builds a few paths and one argument vector.
static char pool[8 * PATHMAX];
static u64 pooln;
static char *cat3(const char *a, const char *b, const char *c) {
  u64 la = len(a), lb = len(b), lc = len(c);
  if (pooln + la + lb + lc + 1 > sizeof pool) die("native_cc: path too long", "", 127);
  char *r = pool + pooln;
  memcpy(r, a, la); memcpy(r + la, b, lb); memcpy(r + la + lb, c, lc);
  r[la + lb + lc] = 0;
  pooln += la + lb + lc + 1;
  return r;
}

static int can_exec(const char *p) {
  int e;
  sc(SYS_access, (i64)p, 1, 0, 0, &e);
  return !e;
}

__attribute__((used)) void cmain(u64 *sp) { // the kernel passes the address of argc in %rdi (x0)
  int argc = (int)sp[0];
  char **argv = (char **)(sp + 1);
  char **envp = argv + argc + 1;
  const char *self = argv[0];

  // The execution root.
  const char *root = ".";
  const char *nr = 0;
  for (char **e = envp; *e; e++)
    if (starts(*e, "NATIVE_ROOT=")) nr = *e + 12;
  if (nr) {
    root = nr;
  } else if (self[0] == '/') {
    for (u64 i = 0; self[i]; i++) {
      if (starts(self + i, "/external/")) {
        char *r = cat3("", "", "");
        (void)r;
        char tmp[PATHMAX];
        if (i >= PATHMAX) die("native_cc: path too long", "", 127);
        memcpy(tmp, self, i);
        tmp[i] = 0;
        root = cat3(tmp, "", "");
        break;
      }
    }
  }

  // The tool directory: the lexicographically first bazel-out/<configuration>/bin/build/toolchain/native_tools with a clang.
  char *outdir = cat3(root, "/bazel-out", "");
  int e;
  i64 fd = sc(SYS_open, (i64)outdir, 0x20000 /* O_DIRECTORY */, 0, 0, &e);
  const char *dir = 0;
  if (!e) {
    static char dbuf[65536];
    i64 base = 0;
    for (;;) {
      i64 n = sc(SYS_getdirentries, fd, (i64)dbuf, sizeof dbuf, (i64)&base, &e);
      if (e || n <= 0) break;
      for (i64 off = 0; off < n;) {
        u8 *d = (u8 *)dbuf + off;
        u16 reclen = *(u16 *)(d + 16);
        u16 namlen = *(u16 *)(d + 20);
        const char *name = (const char *)(d + 24);
        off += reclen;
        if (reclen == 0) break;
        if (name[0] == '.' && (namlen == 1 || (namlen == 2 && name[1] == '.'))) continue;
        char *cand = cat3(outdir, "/", name);
        char *base_dir = cat3(cand, "/bin/build/toolchain/native_tools", "");
        char *clang = cat3(base_dir, "/bin/clang", "");
        if (can_exec(clang)) {
          if (!dir || ({ const char *x = base_dir, *y = dir; while (*x && *x == *y) { x++; y++; } (u8)*x < (u8)*y; })) dir = base_dir;
        }
      }
    }
    sc(SYS_close, fd, 0, 0, 0, &e);
  }
  if (!dir) die("native_cc: no native_tools tree under ", outdir, 127);

  // The tool: the name this program is run under.
  const char *name = argv[0];
  for (const char *p = argv[0]; *p; p++) if (*p == '/') name = p + 1;
  if (starts(name, "native_")) name += 7;
  const char *tool = "clang";
  int mode = 0; // 0 compile/link driver, 1 cpp, 2 binutil
  if (eq(name, "ar")) { tool = "llvm-ar"; mode = 2; }
  else if (eq(name, "ranlib")) { tool = "llvm-ranlib"; mode = 2; }
  else if (eq(name, "nm")) { tool = "llvm-nm"; mode = 2; }
  else if (eq(name, "objdump")) { tool = "llvm-objdump"; mode = 2; }
  else if (eq(name, "strip")) { tool = "llvm-strip"; mode = 2; }
  else if (eq(name, "ld")) { tool = "ld.lld"; mode = 2; }
  else if (eq(name, "objcopy")) { tool = "llvm-objcopy"; mode = 2; }
  else if (eq(name, "size")) { tool = "llvm-size"; mode = 2; }
  else if (eq(name, "cpp")) { mode = 1; }

  char *exe = cat3(dir, "/bin/", tool);
  char *resdir = cat3("-resource-dir=", dir, "/lib/clang/21");
  char *ldpath = cat3("--ld-path=", dir, "/bin/ld.lld");
  char *builtin = cat3(dir, "/lib/clang/21/include", "");

  // The environment: LD_LIBRARY_PATH with the tool directory's lib first.
  int nenv = 0;
  while (envp[nenv]) nenv++;
  char *nenvp[nenv + 2];
  const char *oldld = 0;
  int k = 0;
  for (int i = 0; i < nenv; i++) {
    if (starts(envp[i], "LD_LIBRARY_PATH=")) { oldld = envp[i] + 16; continue; }
    nenvp[k++] = envp[i];
  }
  char *ldlib = oldld ? cat3(cat3("LD_LIBRARY_PATH=", dir, "/lib:"), oldld, "") : cat3("LD_LIBRARY_PATH=", dir, "/lib");
  nenvp[k++] = ldlib;
  nenvp[k] = 0;

  // The arguments. argv[0] is the tool's own path: llvm-strip and llvm-ranlib pick their mode from its name.
  char *args[argc + 8];
  int n = 0;
  args[n++] = exe;
  if (mode == 1) {
    args[n++] = "--driver-mode=cpp"; args[n++] = "-Qunused-arguments"; args[n++] = resdir;
  } else if (mode == 0) {
    args[n++] = ldpath; args[n++] = "-Qunused-arguments"; args[n++] = resdir;
  }
  int nostdinc = 0;
  for (int i = 1; i < argc; i++) {
    if (eq(argv[i], "-nostdinc")) nostdinc = 1;
    args[n++] = argv[i];
  }
  // clang of this tree drops its builtin header directory under -nostdinc; the kernel (immintrin.h, wmmintrin.h) and the hermetic
  // compiles rely on the compiler's own headers being there, as with the compiler this one replaces. They come last, after every
  // directory the caller named.
  if (nostdinc && mode != 2) {
    args[n++] = "-isystem";
    args[n++] = builtin;
  }
  args[n] = 0;
  sc(SYS_execve, (i64)exe, (i64)args, (i64)nenvp, 0, &e);
  die("native_cc: cannot run ", exe, 127);
}
