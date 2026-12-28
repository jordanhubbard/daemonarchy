#include "lease.h"

#include <sstream>

#include "util.h"

namespace dnet {

static std::string clean_list(std::string v) {
  std::string o;
  for (char c : v) if (c != ';' && c != '"') o += c;
  std::vector<std::string> items;
  for (auto &p : split(o, ',')) { std::string t = trim(p); if (!t.empty()) items.push_back(t); }
  return join(items, ",");
}

Lease parse_lease(const std::string &text) {
  Lease cur, last;
  bool in = false;
  std::istringstream is(text);
  std::string line;
  while (std::getline(is, line)) {
    std::string t = trim(line);
    if (starts_with(t, "lease") && t.find('{') != std::string::npos) { cur = Lease(); in = true; continue; }
    if (!in) continue;
    if (t == "}") { last = cur; in = false; continue; }
    auto w = split_ws(t);
    if (w.empty()) continue;
    std::string rest = trim(t.substr(w[0].size()));
    if (w[0] == "fixed-address" && w.size() >= 2) cur.address = clean_list(w[1]);
    else if (w[0] == "option" && w.size() >= 3) {
      std::string name = w[1], val = clean_list(trim(rest.substr(name.size())));
      if (name == "routers") cur.routers = val;
      else if (name == "domain-name-servers") cur.dns = val;
      else if (name == "ntp-servers") cur.ntp = val;
      else if (name == "domain-name") { cur.domain = val.substr(0, val.find(' ')); for (char c : cur.domain) if (!(isalnum((unsigned char)c) || c == '.' || c == '-')) { cur.domain.clear(); break; } }
      else if (name == "domain-search") cur.search = val;
    }
  }
  if (in) last = cur;  // a truncated final record still names what we know
  return last;
}
bool read_lease(const std::string &path, Lease *out) {
  std::string t;
  if (!read_file(path, &t)) return false;
  *out = parse_lease(t);
  return out->valid();
}

}  // namespace dnet
