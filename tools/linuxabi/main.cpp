// SPDX-License-Identifier: BSD-2-Clause
// linuxabi-audit: Linux ABI gap analyzer and Linux ELF binary auditor (DOCKER-001, MONO-001).
//   check-matrix   --matrix FILE
//   diff-syscalls  --arch amd64|arm64 --linux-table FILE --freebsd-master FILE [--dummy-file FILE]...
//   audit-binary   --matrix FILE BINARY
#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>

#include "tools/linuxabi/audit.hpp"

using namespace linuxabi;

namespace {

const char* kUsage =
    "usage: linuxabi-audit {check-matrix,diff-syscalls,audit-binary} ...\n"
    "  check-matrix   --matrix FILE\n"
    "  diff-syscalls  --arch {amd64,arm64} --linux-table FILE --freebsd-master FILE [--dummy-file FILE]...\n"
    "  audit-binary   --matrix FILE BINARY\n";

int usage_error(const std::string& msg) {
  fputs(kUsage, stderr);
  fprintf(stderr, "linuxabi-audit: error: %s\n", msg.c_str());
  return 2;
}

std::string read_file(const std::string& p) {
  std::ifstream f(p, std::ios::binary);
  if (!f) throw std::runtime_error("[Errno 2] No such file or directory: '" + p + "'");
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

Json load_json(const std::string& p) {
  Json j;
  std::string err;
  if (!Json::parse(read_file(p), &j, &err)) throw std::runtime_error(p + ": " + err);
  return j;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) return usage_error("the following arguments are required: cmd");
  std::string cmd = argv[1];
  if (cmd == "-h" || cmd == "--help") { fputs(kUsage, stdout); return 0; }
  std::map<std::string, std::string> opt;
  std::vector<std::string> dummies, pos;
  for (int i = 2; i < argc; i++) {
    std::string a = argv[i];
    if (a.rfind("--", 0) == 0) {
      std::string k = a, v;
      size_t eq = a.find('=');
      if (eq != std::string::npos) { k = a.substr(0, eq); v = a.substr(eq + 1); }
      else if (i + 1 < argc) v = argv[++i];
      else return usage_error("argument " + k + ": expected one argument");
      if (k == "--dummy-file") dummies.push_back(v);
      else opt[k] = v;
    } else pos.push_back(a);
  }
  try {
    if (cmd == "check-matrix") {
      if (!opt.count("--matrix")) return usage_error("the following arguments are required: --matrix");
      Json m = load_json(opt["--matrix"]);
      auto errs = validate_matrix(m);
      if (!errs.empty()) {
        for (const auto& e : errs) fprintf(stderr, "error: %s\n", e.c_str());
        return 1;
      }
      Json r = Json::object();
      r["ok"] = true;
      for (const char* k : {"syscalls", "cgroup2_files", "virtual_fs_nodes", "netlink_families"})
        r[k] = static_cast<long long>(m.get(k).arr().size());
      printf("%s\n", dump_json(r, -1).c_str());
      return 0;
    }
    if (cmd == "diff-syscalls") {
      for (const char* k : {"--arch", "--linux-table", "--freebsd-master"})
        if (!opt.count(k)) return usage_error(std::string("the following arguments are required: ") + k);
      const std::string& arch = opt["--arch"];
      if (arch != "amd64" && arch != "arm64") return usage_error("argument --arch: invalid choice: '" + arch + "'");
      std::string lt_text = read_file(opt["--linux-table"]);
      auto lt = arch == "amd64" ? parse_linux_x86_tbl(lt_text) : parse_linux_arm64_unistd(lt_text);
      std::vector<std::string> texts;
      for (const auto& p : dummies) texts.push_back(read_file(p));
      auto fb = parse_freebsd_master(read_file(opt["--freebsd-master"]), parse_dummies(texts));
      printf("%s\n", dump_json(diff_syscalls(lt, fb), 2).c_str());
      return 0;
    }
    if (cmd == "audit-binary") {
      if (!opt.count("--matrix")) return usage_error("the following arguments are required: --matrix");
      if (pos.size() != 1) return usage_error("the following arguments are required: binary");
      Json m = load_json(opt["--matrix"]);
      BinaryInfo bi = extract_elf64_symbols_and_strings(pos[0]);
      printf("%s\n", dump_json(audit_binary_against_matrix(bi, m), 2).c_str());
      return 0;
    }
  } catch (const std::exception& e) {
    fprintf(stderr, "linuxabi-audit: %s\n", e.what());
    return 1;
  }
  return usage_error("invalid choice: '" + cmd + "'");
}
