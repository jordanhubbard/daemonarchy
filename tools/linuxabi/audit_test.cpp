// SPDX-License-Identifier: BSD-2-Clause
// Unit tests for tools/linuxabi/audit.cpp and pkgs/kernel/linuxabi/abi-matrix.json (argv[1] is the matrix).
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include "tools/linuxabi/audit.hpp"

using namespace linuxabi;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static void le(std::string& o, uint64_t v, int n) { for (int i = 0; i < n; i++) o += static_cast<char>((v >> (8 * i)) & 0xff); }

// A minimal valid ELF64 file with PT_INTERP, SHT_DYNSYM, SHT_STRTAB and payload strings.
static std::string synthetic_elf(unsigned machine, const std::string& interp, const std::vector<std::string>& symbols,
                                 const std::vector<std::string>& strings) {
  std::string dynstr(1, '\0');
  std::vector<uint32_t> offs{0};
  for (const auto& s : symbols) { offs.push_back(static_cast<uint32_t>(dynstr.size())); dynstr += s; dynstr += '\0'; }
  std::string dynsym;
  for (uint32_t off : offs) { le(dynsym, off, 4); le(dynsym, 0, 1); le(dynsym, 0, 1); le(dynsym, 0, 2); le(dynsym, 0, 8); le(dynsym, 0, 8); }
  std::string ib = interp + '\0';
  std::string payload;
  for (size_t i = 0; i < strings.size(); i++) { if (i) payload += '\0'; payload += strings[i]; }
  payload += '\0';
  const uint64_t ehdr = 64, phdr = 56, ioff = ehdr + phdr, doff = ioff + ib.size(), yoff = doff + dynstr.size(),
                 poff = yoff + dynsym.size(), shoff = poff + payload.size();
  std::string e = std::string("\x7f" "ELF", 4) + std::string{2, 1, 1, 3} + std::string(8, '\0');
  le(e, 3, 2); le(e, machine, 2); le(e, 1, 4); le(e, 0, 8); le(e, ehdr, 8); le(e, shoff, 8); le(e, 0, 4);
  le(e, ehdr, 2); le(e, phdr, 2); le(e, 1, 2); le(e, 64, 2); le(e, 3, 2); le(e, 0, 2);
  le(e, kPtInterp, 4); le(e, 4, 4); le(e, ioff, 8); le(e, 0, 8); le(e, 0, 8); le(e, ib.size(), 8); le(e, ib.size(), 8); le(e, 1, 8);
  e += ib + dynstr + dynsym + payload;
  auto sh = [&](uint32_t type, uint64_t off, uint64_t size, uint32_t link, uint64_t align, uint64_t ent) {
    le(e, 0, 4); le(e, type, 4); le(e, 0, 8); le(e, 0, 8); le(e, off, 8); le(e, size, 8); le(e, link, 4); le(e, 0, 4); le(e, align, 8); le(e, ent, 8);
  };
  sh(0, 0, 0, 0, 0, 0);
  sh(kShtStrtab, doff, dynstr.size(), 0, 1, 0);
  sh(kShtDynsym, yoff, dynsym.size(), 1, 8, 24);
  return e;
}

static std::set<std::string> gap_names(const Json& rep) {
  std::set<std::string> s;
  for (const Json& g : rep.get("syscall_gaps").arr()) s.insert(g.get("syscall").str());
  return s;
}

int main(int argc, char** argv) {
  if (argc < 2) { fprintf(stderr, "usage: audit_test MATRIX\n"); return 2; }
  std::ifstream f(argv[1], std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  Json matrix;
  std::string err;
  CHECK(Json::parse(ss.str(), &matrix, &err));

  // test_matrix_validates_cleanly
  CHECK(validate_matrix(matrix).empty());
  std::set<std::string> p0;
  for (const Json& s : matrix.get("syscalls").arr()) if (s.get("priority").str() == "P0") p0.insert(s.get("name").str());
  for (const char* r : {"unshare", "setns", "pivot_root", "openat2", "clone3", "mount", "seccomp", "pidfd_open", "umount2"}) CHECK(p0.count(r));

  // test_diff_syscalls_parses_amd64_and_arm64
  auto lx86 = parse_linux_x86_tbl("0 common read sys_read\n272 common unshare sys_unshare\n462 common mseal sys_mseal\n");
  auto fb86 = parse_freebsd_master("0 AUE_NULL NOPROTO { int read(int fd); }\n272 AUE_NULL STD { int linux_unshare(void); }\n",
                                   parse_dummies({"DUMMY(unshare);"}));
  Json res = diff_syscalls(lx86, fb86);
  CHECK(dump_json(res.get("counts"), -1) == "{\"dummy\": 1, \"implemented\": 1, \"missing\": 1, \"unimpl\": 0}");
  auto larm = parse_linux_arm64_unistd(
      "#define __NR_umount2 39\n#if defined(__SYSCALL_COMPAT) || __BITS_PER_LONG == 32\n#define __NR_clock_gettime64 403\n#endif\n"
      "#define __NR_syscalls 463\n");
  CHECK(larm.size() == 1 && larm.at(39) == "umount2");

  // test_audit_binary_detects_container_p0_gaps_and_arm64_parity
  BinaryInfo bi = extract_elf64_from_bytes(
      "runc-amd64", synthetic_elf(62, "/lib64/ld-linux-x86-64.so.2", {"unshare", "setns", "openat2", "pidfd_open", "umount2"},
                                  {"GLIBC_2.38", "/proc/self/cgroup", "/sys/fs/cgroup", "/proc/self/uid_map"}));
  Json rep = audit_binary_against_matrix(bi, matrix);
  CHECK(rep.get("arch").str() == "amd64");
  CHECK(rep.get("verdict").str() == "BLOCKED_P0");
  CHECK(dump_json(rep.get("glibc_versions"), -1) == "[\"GLIBC_2.38\"]");
  CHECK((gap_names(rep) == std::set<std::string>{"unshare", "setns", "openat2", "pidfd_open"}));
  std::set<std::string> nodes;
  for (const Json& g : rep.get("vfs_gaps").arr()) nodes.insert(g.get("matrix_node").str());
  CHECK(nodes.count("/proc/<pid>/cgroup"));
  CHECK(nodes.count("/sys/fs/cgroup"));
  CHECK(nodes.count("/proc/<pid>/uid_map"));

  BinaryInfo arm = extract_elf64_from_bytes("runc-arm64", synthetic_elf(183, "/lib/ld-linux-aarch64.so.1", {"umount2"}, {}));
  Json arep = audit_binary_against_matrix(arm, matrix);
  CHECK(arep.get("arch").str() == "aarch64");
  CHECK(arep.get("verdict").str() == "BLOCKED_P0");
  CHECK((gap_names(arep) == std::set<std::string>{"umount2"}));

  // test_inline_static_syscall_scanners_for_amd64_and_aarch64
  std::string x86 = "\xb8";
  le(x86, 430, 4);
  x86 += std::string("\x0f\x05", 2);
  CHECK((scan_x86_64_inline_syscalls(x86) == std::set<long long>{430}));
  std::string a64;
  le(a64, 0x52800008 | (39 << 5), 4);
  le(a64, 0xD4000001, 4);
  CHECK((scan_arm64_inline_syscalls(a64) == std::set<long long>{39}));

  if (failures) return 1;
  puts("ok");
  return 0;
}
