#include "apps.h"

#include <algorithm>
#include <functional>
#include <set>

namespace dnix {

namespace {
const Json *opt_string(const Json &o, const char *k) {
  const Json *v = o.find(k);
  return v && v->is(Json::String) ? v : nullptr;
}
bool is_app_name(const std::string &n) {
  if (n.empty() || n.size() > 128) return false;
  for (unsigned char c : n)
    if (!(isalnum(c) || c == '-' || c == '_' || c == '.' || c == '+')) return false;
  return true;
}
std::string lower(std::string s) {
  for (auto &c : s) c = (char)tolower((unsigned char)c);
  return s;
}
}  // namespace

std::string native_arch() {
#if defined(__x86_64__) || defined(_M_X64)
  return "amd64";
#elif defined(__aarch64__)
  return "aarch64";
#else
  return "";
#endif
}

const App *Catalog::find(const std::string &name) const {
  for (auto &a : apps) if (a.name == name) return &a;
  return nullptr;
}

Catalog parse_catalog(const std::string &text, const Keys &keys, bool allow_unsigned_dev, const std::string &expect_arch) {
  Json j = Json::parse(text);
  const Json *f = j.find("format");
  if (!j.is(Json::Object) || !f || !f->is(Json::String) || f->s != kAppsFormat) throw Error(std::string(kAppsFile) + ": not a " + kAppsFormat + " catalog");
  Catalog c;
  c.digest = manifest_digest(j);
  const Json *sigs = j.find("signatures");
  if (sigs && keys.any_valid(*sigs, kAppsMessage + c.digest)) c.status = "verified";
  else if (allow_unsigned_dev) c.status = "unsigned-dev";
  else throw Error(std::string(kAppsFile) + " carries no valid signature from a trusted key");
  if (const Json *a = opt_string(j, "arch")) c.arch = a->s;
  if (!expect_arch.empty() && !c.arch.empty() && c.arch != expect_arch)
    throw Error(std::string(kAppsFile) + " is for " + c.arch + ", this system is " + expect_arch);
  const Json &apps = j.at("apps");
  if (!apps.is(Json::Array)) throw Error("apps is not a list");
  std::set<std::string> seen;
  for (const auto &e : apps.a) {
    if (!e.is(Json::Object)) throw Error("an app entry is not an object");
    App a;
    const Json *n = opt_string(e, "name"), *s = opt_string(e, "set");
    if (!n || !is_app_name(n->s)) throw Error("an app has no usable name");
    if (!s || !is_digest(s->s)) throw Error(n->s + ": no set digest");
    if (!seen.insert(n->s).second) throw Error(n->s + ": listed twice");
    a.name = n->s;
    a.set = s->s;
    auto str = [&](const char *k, std::string *out) { if (const Json *v = opt_string(e, k)) *out = v->s; };
    str("title", &a.title); str("comment", &a.comment); str("category", &a.category); str("kind", &a.kind);
    str("version", &a.version); str("note", &a.note);
    if (a.title.empty()) a.title = a.name;
    if (const Json *v = e.find("size")) if (v->is(Json::Int) && v->i >= 0) a.size = v->i;
    if (const Json *v = e.find("installed_size")) if (v->is(Json::Int) && v->i >= 0) a.installed_size = v->i;
    if (const Json *r = e.find("requires")) {
      if (!r->is(Json::Array)) throw Error(a.name + ": requires is not a list");
      for (auto &x : r->a) {
        if (!x.is(Json::String)) throw Error(a.name + ": requires holds a non-string");
        a.requires_.push_back(x.s);
      }
    }
    c.apps.push_back(a);
  }
  std::sort(c.apps.begin(), c.apps.end(), [](const App &x, const App &y) { return x.name < y.name; });
  for (auto &a : c.apps)
    for (auto &r : a.requires_)
      if (!c.find(r)) throw Error(a.name + " requires " + r + ", which the catalog does not list");
  return c;
}

Catalog read_catalog(Sources &sources, const Keys &keys, bool allow_unsigned_dev, const std::string &expect_arch) {
  Catalog out;
  sources.object(kAppsFile, 16u << 20, [&](const Bytes &d) {
    out = parse_catalog(std::string(d.begin(), d.end()), keys, allow_unsigned_dev, expect_arch);
  });
  return out;
}

std::vector<Installed> installed_apps(const std::string &root) {
  std::vector<Installed> out;
  int cur = current_generation(root);
  if (!cur) return out;
  Generation g = read_generation(root, cur);
  for (size_t i = 1; i < g.sets.size(); i++)
    if (!g.sets[i].name.empty()) out.push_back({g.sets[i].name, g.sets[i].version, g.sets[i].digest});
  return out;
}

std::vector<const App *> search_apps(const Catalog &c, const std::string &query) {
  std::vector<std::string> words;
  {
    std::string w;
    for (char ch : lower(query) + " ") {
      if (ch == ' ') { if (!w.empty()) words.push_back(w); w.clear(); } else w += ch;
    }
  }
  std::vector<std::pair<int, const App *>> scored;
  for (auto &a : c.apps) {
    std::string name = lower(a.name), text = lower(a.title + " " + a.comment + " " + a.category);
    int score = 0;
    bool all = true;
    for (auto &w : words) {
      if (name == w) score += 100;
      else if (name.compare(0, w.size(), w) == 0) score += 50;
      else if (name.find(w) != std::string::npos) score += 25;
      else if (text.find(w) != std::string::npos) score += 5;
      else { all = false; break; }
    }
    if (all) scored.push_back({-score, &a});
  }
  std::sort(scored.begin(), scored.end(), [](auto &x, auto &y) { return x.first != y.first ? x.first < y.first : x.second->name < y.second->name; });
  std::vector<const App *> out;
  for (auto &p : scored) out.push_back(p.second);
  return out;
}

namespace {
// the names asked for, plus what they require, requirements first
std::vector<const App *> with_requirements(const Catalog &c, const std::vector<std::string> &names) {
  std::vector<const App *> order;
  std::set<std::string> done, active;
  std::function<void(const std::string &)> visit = [&](const std::string &n) {
    const App *a = c.find(n);
    if (!a) throw Error(n + ": no such app in the catalog");
    if (done.count(n)) return;
    if (!active.insert(n).second) throw Error(n + ": requirements form a cycle");
    for (auto &r : a->requires_) visit(r);
    active.erase(n);
    done.insert(n);
    order.push_back(a);
  };
  for (auto &n : names) visit(n);
  return order;
}
const Installed *find_installed(const std::vector<Installed> &v, const std::string &name) {
  for (auto &i : v) if (i.name == name) return &i;
  return nullptr;
}
void say(PackageOptions &o, const std::string &m) { if (o.log) o.log(m); }
}  // namespace

int install_apps(PackageOptions &o, const Catalog &c, const std::vector<std::string> &names, Sources &sources) {
  std::vector<const App *> order = with_requirements(c, names);
  std::vector<Installed> have = installed_apps(o.root);
  for (auto *a : order) {   // check everything before changing anything
    if (const Installed *i = find_installed(have, a->name))
      if (i->set != a->set) throw Error(a->name + " " + i->version + " is installed; the catalog has " + a->version + ": upgrade it");
  }
  int last = 0;
  for (auto *a : order) {
    if (const Installed *i = find_installed(have, a->name)) { say(o, a->name + " " + i->version + " is already installed"); continue; }
    say(o, "installing " + a->name + (a->version.empty() ? "" : " " + a->version));
    last = install_set(o, a->set, sources);
  }
  return last;
}

int remove_apps(PackageOptions &o, const Catalog &c, const std::vector<std::string> &names) {
  std::vector<Installed> have = installed_apps(o.root);
  std::set<std::string> going(names.begin(), names.end());
  for (auto &n : names)
    if (!find_installed(have, n)) throw Error(n + " is not installed");
  for (auto &i : have) {
    if (going.count(i.name)) continue;
    const App *a = c.find(i.name);
    if (!a) continue;
    for (auto &r : a->requires_)
      if (going.count(r)) throw Error(i.name + " requires " + r + ", which is to be removed");
  }
  int last = 0;
  for (auto &n : names) {
    say(o, "removing " + n);
    std::vector<Installed> now = installed_apps(o.root);
    last = remove_set(o, find_installed(now, n)->set);
  }
  return last;
}

int upgrade_apps(PackageOptions &o, const Catalog &c, const std::vector<std::string> &names, Sources &sources) {
  std::vector<Installed> have = installed_apps(o.root);
  std::vector<std::string> todo = names;
  if (todo.empty()) for (auto &i : have) { const App *a = c.find(i.name); if (a && a->set != i.set) todo.push_back(i.name); }
  for (auto &n : todo) {
    if (!find_installed(have, n)) throw Error(n + " is not installed");
    if (!c.find(n)) throw Error(n + ": no such app in the catalog");
  }
  int last = 0;
  for (auto &n : todo) {
    std::vector<Installed> now = installed_apps(o.root);   // earlier upgrades changed it
    const Installed *i = find_installed(now, n);
    const App *a = c.find(n);
    if (i->set == a->set) { say(o, n + " is up to date"); continue; }
    say(o, "upgrading " + n + " " + i->version + " -> " + a->version);
    last = upgrade_set(o, i->set, a->set, sources);
  }
  return last;
}

}  // namespace dnix
