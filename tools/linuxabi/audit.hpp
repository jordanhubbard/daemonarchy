// SPDX-License-Identifier: BSD-2-Clause
// Linux ABI gap analyzer and Linux ELF binary auditor for Daemonarchy 1.7 (DOCKER-001, MONO-001).
// C++17 port of the former tools/linuxabi/audit.py; same subcommands, same JSON output.
#pragma once
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "system/farmd-cpp/json.hpp"

namespace linuxabi {

using farmd::Json;

constexpr int kPtInterp = 3;
constexpr int kShtDynsym = 11;
constexpr int kShtStrtab = 3;

std::map<long long, std::string> parse_linux_x86_tbl(const std::string& text);
std::map<long long, std::string> parse_linux_arm64_unistd(const std::string& text);
std::set<std::string> parse_dummies(const std::vector<std::string>& texts);
// number -> (state, name)
using FreebsdTable = std::map<long long, std::pair<std::string, std::string>>;
FreebsdTable parse_freebsd_master(const std::string& text, const std::set<std::string>& dummies);
Json diff_syscalls(const std::map<long long, std::string>& linux_tbl, const FreebsdTable& fbsd_tbl);

std::set<long long> scan_x86_64_inline_syscalls(const std::string& data);
std::set<long long> scan_arm64_inline_syscalls(const std::string& data);

struct BinaryInfo {
  std::string path, arch, interp;
  int elf_type = 0;
  std::set<std::string> dynsyms;
  std::set<long long> inline_syscalls;
  std::set<std::string> glibc_versions, proc_refs, sys_refs;
};
// Throws std::runtime_error when the file is not an ELF64 file.
BinaryInfo extract_elf64_symbols_and_strings(const std::string& path);
BinaryInfo extract_elf64_from_bytes(const std::string& path, const std::string& data);

bool match_virtual_path(const std::string& ref, const std::string& pattern);
Json audit_binary_against_matrix(const BinaryInfo& info, const Json& matrix);
std::vector<std::string> validate_matrix(const Json& matrix);

// Python json.dumps compatible: indent < 0 is compact (", " and ": "), keys are in map order (sorted), non-ASCII escaped.
std::string dump_json(const Json& v, int indent);

}  // namespace linuxabi
