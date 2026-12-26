// ELF dynamic-section readers: what nix_pkg (stage) and nix_port (port) record as needs.txt / provides.txt.
#pragma once
#include <string>
#include <vector>

namespace bt {

// ELF64 only (build/nix/stage.py): DT_NEEDED, DT_SONAME and the RPATH/RUNPATH entries; a file that is not ELF64 gives empty lists.
struct Dyn64 {
  std::vector<std::string> needed, sonames, runpaths;
};
Dyn64 parse_elf64_dynamic(const std::string &data);

// ELF32 or ELF64 (build/nix/ports/nixport.py): false when the file is not ELF; otherwise needed and the soname ("" when none).
struct DynPort {
  std::vector<std::string> needed;
  std::string soname;
  bool has_soname = false;
};
bool parse_elf_port(const std::string &data, DynPort *out);

}  // namespace bt
