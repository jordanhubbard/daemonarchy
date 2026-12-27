// The stage-1 toolchain driver (--//build/sysroot:native_cc): runs the clang, lld and llvm binutils built from this tree, which
// native_cc_tools (native.bzl) stages as bazel-out/<configuration>/bin/build/toolchain/native_tools/{bin,lib}.
//
// Bazel runs this program as the compiler, linker, archiver, nm, objdump and strip of the C toolchain, and the kernel and the
// genrules run it as cpp, ld, objcopy and size. The tool is chosen by the name the program is run under (wrapper.bzl makes one
// link per name): native_cc, native_ar, native_ranlib, native_nm, native_objdump, native_strip, native_ld, native_objcopy,
// native_size, native_cpp. The action's inputs hold exactly one native_tools tree and its configuration directory is not known
// to the toolchain, so it is found from the execution root: the current directory, or, when an absolute path to a link inside
// the execution root's external/ directory is used from another directory, the directory above external/.
// This is C++ and not a shell script so that no worker /bin/sh is involved; it is compiled by the worker's compiler when the
// repository is fetched (wrapper.bzl), which is part of the stage-0 bootstrap.

#include <glob.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <string>
#include <vector>

static std::string base(const char *p) {
  const char *s = strrchr(p, '/');
  return s ? s + 1 : p;
}

int main(int argc, char **argv) {
  std::string self = argv[0];
  std::string root = ".";
  size_t e = self.find("/external/");
  if (self[0] == '/' && e != std::string::npos) root = self.substr(0, e);
  // Scripts that change directory and reach this driver through a link of their own (kmod.bzl: cc, ld, objcopy ...) say where the
  // execution root is.
  if (const char *nr = getenv("NATIVE_ROOT")) root = nr;

  std::string pat = root + "/bazel-out/*/bin/build/toolchain/native_tools/bin/clang";
  glob_t g;
  std::string dir;
  if (glob(pat.c_str(), 0, nullptr, &g) == 0) {
    for (size_t i = 0; i < g.gl_pathc && dir.empty(); i++) {
      if (access(g.gl_pathv[i], X_OK) == 0) {
        std::string p = g.gl_pathv[i];
        dir = p.substr(0, p.size() - strlen("/bin/clang"));
      }
    }
  }
  globfree(&g);
  if (dir.empty()) {
    fprintf(stderr, "native_cc: no native_tools tree under %s/bazel-out\n", root.c_str());
    return 127;
  }
  char real[PATH_MAX];
  if (realpath(dir.c_str(), real)) dir = real;

  std::string lib = dir + "/lib";
  if (const char *old = getenv("LD_LIBRARY_PATH")) lib += std::string(":") + old;
  setenv("LD_LIBRARY_PATH", lib.c_str(), 1);

  std::string name = base(argv[0]);
  if (name.compare(0, 7, "native_") != 0 && name != "native_cc") name = "native_" + (name == "cc" || name == "gcc" || name == "clang" ? std::string("cc") : name);
  std::string tool;
  std::vector<std::string> pre;
  if (name == "native_ar") tool = "llvm-ar";
  else if (name == "native_ranlib") tool = "llvm-ranlib";
  else if (name == "native_nm") tool = "llvm-nm";
  else if (name == "native_objdump") tool = "llvm-objdump";
  else if (name == "native_strip") tool = "llvm-strip";
  else if (name == "native_ld") tool = "ld.lld";
  else if (name == "native_objcopy") tool = "llvm-objcopy";
  else if (name == "native_size") tool = "llvm-size";
  else if (name == "native_cpp") { tool = "clang"; pre = {"--driver-mode=cpp", "-Qunused-arguments", "-resource-dir=" + dir + "/lib/clang/21"}; }
  else { tool = "clang"; pre = {"--ld-path=" + dir + "/bin/ld.lld", "-Qunused-arguments", "-resource-dir=" + dir + "/lib/clang/21"}; }

  std::string exe = dir + "/bin/" + tool;
  std::vector<char *> args;
  // argv[0] stays the tool's own name: llvm-strip and llvm-ranlib pick their mode from it.
  std::string a0 = exe;
  args.push_back(const_cast<char *>(a0.c_str()));
  for (auto &p : pre) args.push_back(const_cast<char *>(p.c_str()));
  bool nostdinc = false;
  for (int i = 1; i < argc; i++) {
    if (strcmp(argv[i], "-nostdinc") == 0) nostdinc = true;
    args.push_back(argv[i]);
  }
  // clang of this tree drops its builtin header directory under -nostdinc; the kernel (immintrin.h, wmmintrin.h) and the hermetic
  // compiles rely on the compiler's own headers being there, as with the compiler this one replaces. They come last, after every
  // directory the caller named.
  std::string builtin = dir + "/lib/clang/21/include";
  if (nostdinc && (tool == "clang")) {
    args.push_back(const_cast<char *>("-isystem"));
    args.push_back(const_cast<char *>(builtin.c_str()));
  }
  args.push_back(nullptr);
  execv(exe.c_str(), args.data());
  perror(exe.c_str());
  return 127;
}
