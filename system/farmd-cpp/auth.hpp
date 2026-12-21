// SPDX-License-Identifier: BSD-2-Clause
// Bearer-token authentication. With no token file configured the farm is open (trusted LAN) and every caller is an admin.
// Per-client tokens are stored only as SHA-256 in a file that must be mode 0600; one shared admin token may be used instead.
#pragma once
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "farm.hpp"

namespace farmd {

class Auth {
 public:
  Auth(std::string tokens_file, std::string shared_file);
  bool open() const { return tokens_file_.empty() && shared_file_.empty(); }
  // Returns nullopt for a failed authentication.
  std::optional<Client> authenticate(const std::string& authorization_header);
  // Throws std::runtime_error if a configured secret file is not a regular 0600 file owned by this user.
  void check_files();

  static std::string create_token(const std::string& tokens_file, const std::string& name, const std::vector<std::string>& scopes,
                                  const std::vector<std::string>& kinds);
  static std::string create_shared_token(const std::string& path);
  static bool secret_file_ok(const std::string& path);

 private:
  struct Rec { std::string name, sha256; std::vector<std::string> scopes, kinds; };
  bool load();
  std::string tokens_file_, shared_file_;
  std::vector<Rec> recs_;
  long long mtime_ = -1, size_ = -1;
  std::mutex mu_;
  long long failures_ = 0;
};

}  // namespace farmd
