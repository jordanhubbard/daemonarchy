// daemonarchy-net: shared helpers (strings, validation, key=value files, the log).
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace dnet {

std::string trim(const std::string &s);
std::vector<std::string> split_ws(const std::string &s);
std::vector<std::string> split(const std::string &s, char sep);  // keeps empty fields
std::string join(const std::vector<std::string> &v, const std::string &sep);
std::string lower(std::string s);
bool starts_with(const std::string &s, const std::string &p);
bool ends_with(const std::string &s, const std::string &p);
bool has_word(const std::string &line, const std::string &word);  // whitespace-delimited

// An address a lease or a user may give: dotted quad, not 0/8, loopback, multicast or above.
bool valid_ipv4(const std::string &s);
bool valid_cidr(const std::string &s);
// ifconfig names: letters, then digits/underscores, ending in a unit number.
bool valid_ifname(const std::string &s);
bool valid_bssid(const std::string &s);
bool valid_country(const std::string &s);  // two capital letters
std::string hex_encode(const std::string &s);

bool read_file(const std::string &path, std::string *out);
// Write via a temporary file in the same directory and rename; mode applies to the new file. State under /var/run and /tmp need not be durable.
bool write_atomic(const std::string &path, const std::string &content, unsigned mode = 0644, bool durable = false);  // durable: fsync file and directory
bool file_exists(const std::string &path);
bool is_dir(const std::string &path);
bool mkdirs(const std::string &path, unsigned mode = 0755);
long file_mtime(const std::string &path);  // -1 when absent

// key=value records, one per line; values never contain a newline.
class Kv {
 public:
  explicit Kv(std::string path = "") : path_(std::move(path)) {}
  std::string get(const std::string &key) const;
  bool set(const std::string &key, const std::string &value);
  std::map<std::string, std::string> all() const;
  const std::string &path() const { return path_; }
 private:
  std::string path_;
};
std::map<std::string, std::string> parse_kv(const std::string &text);

// Timestamped lines appended to a log file (best effort; a missing file or directory is ignored).
class Log {
 public:
  explicit Log(std::string path = "") : path_(std::move(path)) {}
  void line(const std::string &msg) const;
  const std::string &path() const { return path_; }
 private:
  std::string path_;
};
std::string utc_stamp(long t);

}  // namespace dnet

namespace dnet {
// The file a path finally names when it is a symbolic link (the live image links /etc/resolv.conf into /tmp); the path itself otherwise.
std::string resolve_link(const std::string &path);
}  // namespace dnet
