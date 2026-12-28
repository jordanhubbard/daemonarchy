// A reader and writer for the EDK II authenticated variable store in an OVMF_VARS file (the firmware's NVRAM of a QEMU machine), enough to seed UEFI
// boot variables and to read them back: no signing, no time-based authentication (the variables are written with an all-zero time stamp and no key
// index, as firmware writes ordinary boot variables). Replaces the virt-fw-vars (Python) the acceptance test used.
#pragma once
#include <map>
#include <string>

namespace varstore {

constexpr unsigned ATTR_NV_BS_RT = 7;   // non-volatile, boot service, run time: what Boot#### and BootOrder have

struct Variable {
  std::string guid;       // 16 bytes, as stored (mixed endian)
  unsigned attributes = ATTR_NV_BS_RT;
  std::string data;
};

// The GUID of the EFI global variables (Boot####, BootOrder, BootNext), as stored.
std::string global_guid();

// All valid variables of the store in FILE (a deleted variable is skipped; of several records of one name the last wins), keyed by name.
// Throws std::runtime_error when the file is not a variable store.
std::map<std::string, Variable> read(const std::string &file);

// Write TEMPLATE (an empty OVMF_VARS file) to OUT with the variables VARS in it, replacing any it had of the same names.
void write(const std::string &tmpl, const std::string &out, const std::map<std::string, Variable> &vars);

// Pure functions on the bytes, for tests.
std::map<std::string, Variable> parse(const std::string &image);
std::string build(const std::string &image, const std::map<std::string, Variable> &vars);

}  // namespace varstore
