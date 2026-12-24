// SPDX-License-Identifier: BSD-2-Clause
// Option parsing shared by the farm drivers: --name VALUE, --name=VALUE, flags, positionals, and "--" ending the options.
#pragma once
#include <map>
#include <set>
#include <string>
#include <vector>

namespace farmd {

struct ParsedArgs {
  std::map<std::string, std::vector<std::string>> opt;   // option name without the dashes -> every value given
  std::vector<std::string> pos, tail;                    // positionals; what follows "--" (only when allow_tail)
  bool has(const std::string& k) const { return opt.count(k) != 0; }
  std::string get(const std::string& k, const std::string& dflt = "") const { auto it = opt.find(k); return it == opt.end() || it->second.empty() ? dflt : it->second.back(); }
  const std::vector<std::string>& all(const std::string& k) const { static const std::vector<std::string> none; auto it = opt.find(k); return it == opt.end() ? none : it->second; }
};

inline bool parse_args(const std::vector<std::string>& a, const std::set<std::string>& with_value, const std::set<std::string>& flags, bool allow_tail, ParsedArgs* out, std::string* err) {
  for (size_t i = 0; i < a.size(); i++) {
    const std::string& s = a[i];
    if (s == "--") {
      if (allow_tail) out->tail.assign(a.begin() + static_cast<long>(i) + 1, a.end());
      else out->pos.insert(out->pos.end(), a.begin() + static_cast<long>(i) + 1, a.end());
      return true;
    }
    if (s.size() > 2 && s[0] == '-' && s[1] == '-') {
      std::string name = s.substr(2), val;
      size_t eq = name.find('=');
      bool inline_val = eq != std::string::npos;
      if (inline_val) { val = name.substr(eq + 1); name = name.substr(0, eq); }
      if (flags.count(name)) { if (inline_val) { *err = "--" + name + " takes no value"; return false; } out->opt[name].push_back("1"); continue; }
      if (!with_value.count(name)) { *err = "unknown option --" + name; return false; }
      if (!inline_val) { if (i + 1 >= a.size()) { *err = "--" + name + " needs a value"; return false; } val = a[++i]; }
      out->opt[name].push_back(val);
      continue;
    }
    out->pos.push_back(s);
  }
  return true;
}

}  // namespace farmd
