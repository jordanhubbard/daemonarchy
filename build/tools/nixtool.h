// nixtool: the build-time helpers of the Nix packaging rules (build/nix/defs.bzl, build/nix/ports/nix_port.bzl, build/abi, build/rules/kbi.bzl).
//   nixtool stage ...        a PkgOutputInfo into a deterministic Nix package bundle        (was build/nix/stage.py)
//   nixtool index ...        the unified closure index of nix_system_index                  (was build/nix/index.py)
//   nixtool port ...         the package contents of one port for Nix                      (was build/nix/ports/nixport.py)
//   nixtool port-index ...   the Nix index of the ports                                    (was build/nix/ports/nixindex.py)
//   nixtool abi ...          the ABI fingerprint of build/abi:fingerprint                  (was a python3 heredoc in build/abi/abi.bzl)
//   nixtool kbi ...          the KBI digest of kernel_kbi                                  (was a python3 heredoc in build/rules/kbi.bzl)
//   nixtool check [ROOT]     every member package has a Nix component                      (was build/nix/check_nix.py)
//   nixtool gen-components   writes build/nix/world/comp_generated.bzl                     (was build/nix/gen_nix_components.py)
//   nixtool apply-exports TREE exports.json [OUTDIR]                                       (was build/nix/world/apply-exports.py)
//   nixtool plist --stage DIR --out DIR --list FILE ...                                     (was build/ports/driver/plist.py)
//   nixtool gomodtxt SRCDIR                                                                 (was build/ports/driver/gomodtxt.py)
#pragma once
#include <map>
#include <set>
#include <string>
#include <vector>

#include "build/tools/util.h"

namespace bt {

int stage_main(const Args &args);
int port_main(const Args &args);
int index_main(const Args &args);
int port_index_main(const Args &args);
int abi_main(const Args &args);
int kbi_main(const Args &args);
int check_main(const Args &args);
int gen_components_main(const Args &args);
int apply_exports_main(const Args &args);
int plist_main(const Args &args);
int gomodtxt_main(const Args &args);

// The pieces the tests call directly.
struct Component { std::string dir; };
std::string render_components(const std::vector<std::string> &labels, const std::map<std::string, std::string> &kind_of,
                              const std::set<std::string> &have, std::vector<std::string> *skipped);

}  // namespace bt
