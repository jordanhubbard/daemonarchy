// Strict JSON for the distribution manifests: integers only, no duplicate keys, canonical output
// (sorted keys, no whitespace, UTF-8) byte-identical to build/dist/dist.py's ``canonical``.
#pragma once
#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace dnix {

struct Error : std::runtime_error {
  using std::runtime_error::runtime_error;
};

class Json {
 public:
  enum Type { Null, Bool, Int, String, Array, Object };
  Type type = Null;
  bool b = false;
  int64_t i = 0;
  std::string s;
  std::vector<Json> a;
  std::vector<std::pair<std::string, Json>> o;   // sorted by key

  static Json parse(const std::string &text);    // throws Error
  std::string canonical() const;
  std::string pretty() const;                      // indent 2, ": " after keys: Python's json.dumps(indent=2, sort_keys=True) for ASCII text
  const Json *find(const std::string &key) const;  // nullptr if absent or not an object
  const Json &at(const std::string &key) const;    // throws Error if absent
  bool is(Type t) const { return type == t; }
  void set(const std::string &key, Json v);      // object: insert or replace
};

}  // namespace dnix
