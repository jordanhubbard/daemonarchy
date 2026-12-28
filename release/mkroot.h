// mkroot: the file system of an installer medium as an mtree(5) specification that makefs(8) reads with -F.
//
// The inputs are laid out the way the installer lays out a set (docs/roadmap/nix-installer.md): every package of a set's store directory has
// `nix-support/install-manifest` rows (`f STOREMODE REALMODE DEST`, `o OWNER GROUP DEST`, `h DEST TARGET`, `s DEST TARGET`, `d MODE DEST`). The
// store keeps neither setuid bits nor owners, so a plain copy would lose them; the specification carries the real mode and owner and names the
// store file by its place in a staging tree (hard links, so nothing is copied where the file system allows it), and nothing needs root. The output is sorted and the same for the same inputs.
#pragma once

#include <map>
#include <string>
#include <vector>

namespace mkroot {

struct Node {
  enum Kind { File, Dir, Link } kind = File;
  unsigned mode = 0644;
  unsigned uid = 0, gid = 0;
  std::string source;  // File: the path of the contents
  std::string target;  // Link: the link text
};

class Root {
 public:
  // Add every package below STORE (one directory per package). Throws std::runtime_error on a malformed manifest or a missing file.
  void add_store(const std::string &store);
  // Add DIR's files and directories below DEST (recursively, following symbolic links; a regular file gets 0755 if it is executable, else 0644).
  void add_tree(const std::string &dest, const std::string &dir);
  void add_file(const std::string &dest, const std::string &source, unsigned mode);
  void add_link(const std::string &dest, const std::string &target);
  void add_dir(const std::string &dest, unsigned mode);
  // Resolve hard links and owners, add the parent directories, and return the specification.
  std::string spec();
  // Lay the tree out below DIR (hard links to the inputs where the file system allows, else copies): makefs(8) reads the files from it and the
  // modes and owners from spec(). (FreeBSD's makefs has no keyword that names a file elsewhere.)
  void stage(const std::string &dir);
  const std::map<std::string, Node> &nodes() const { return nodes_; }

 private:
  std::map<std::string, Node> nodes_;
  std::map<std::string, std::string> hard_;                              // dest -> target dest, resolved by spec()
  std::map<std::string, std::pair<std::string, std::string>> owners_;  // dest -> owner, group
};

// The numeric id of a user or group name of the base system (root, wheel, operator, ...). Throws for a name it does not know.
unsigned id_of(const std::string &name);

}  // namespace mkroot
