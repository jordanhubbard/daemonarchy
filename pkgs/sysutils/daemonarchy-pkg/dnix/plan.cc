#include "plan.h"

#include <algorithm>
#include <functional>
#include <set>
#include <sstream>

#include "hash.h"

namespace dnix {

namespace {
const Installed *find_installed(const std::vector<Installed> &v, const std::string &name) {
  for (auto &i : v) if (i.name == name) return &i;
  return nullptr;
}
Json str(const std::string &s) { Json j; j.type = Json::String; j.s = s; return j; }
Json num(int64_t n) { Json j; j.type = Json::Int; j.i = n; return j; }
std::string size_text(int64_t n) {
  const char *u[] = {"B", "KiB", "MiB", "GiB"};
  double v = (double)(n < 0 ? -n : n);
  int k = 0;
  while (v >= 1024 && k < 3) { v /= 1024; k++; }
  char b[48];
  snprintf(b, sizeof b, k ? "%s%.1f %s" : "%s%.0f %s", n < 0 ? "-" : "", v, u[k]);
  return b;
}
}  // namespace

Plan make_plan(const std::string &action, const std::vector<std::string> &names, const Catalog *catalog, const std::string &root) {
  Plan p;
  p.action = action;
  p.requested = names;
  p.generation = current_generation(root);
  if (catalog) p.catalog = catalog->digest;
  if (action != "install" && action != "remove" && action != "upgrade") {
    p.problems.push_back("unknown action " + action);
    return p;
  }
  if (p.generation == 0) {
    p.problems.push_back("nothing is installed in " + (root.empty() ? std::string("/") : root));
    return p;
  }
  std::vector<Installed> have = installed_apps(root);
  auto need_catalog = [&]() {
    if (catalog) return true;
    p.problems.push_back("no catalog: the sources could not be read");
    return false;
  };

  if (action == "install") {
    if (names.empty()) { p.problems.push_back("name what to install"); return p; }
    if (!need_catalog()) return p;
    std::vector<const App *> order;
    std::set<std::string> done, active;
    std::function<bool(const std::string &)> visit = [&](const std::string &n) {
      const App *a = catalog->find(n);
      if (!a) { p.problems.push_back(n + ": no such app in the catalog"); return false; }
      if (done.count(n)) return true;
      if (!active.insert(n).second) { p.problems.push_back(n + ": requirements form a cycle"); return false; }
      for (auto &r : a->requires_) if (!visit(r)) return false;
      active.erase(n);
      done.insert(n);
      order.push_back(a);
      return true;
    };
    for (auto &n : names) if (!visit(n)) return p;
    for (auto *a : order) {
      if (const Installed *i = find_installed(have, a->name)) {
        if (i->set != a->set) { p.problems.push_back(a->name + " " + i->version + " is installed; the catalog has " + a->version + ": upgrade it"); return p; }
        continue;   // already there
      }
      p.items.push_back({"install", a->name, a->version, "", a->set, "", a->size, a->installed_size});
    }
  } else if (action == "remove") {
    if (names.empty()) { p.problems.push_back("name what to remove"); return p; }
    std::set<std::string> going(names.begin(), names.end());
    for (auto &n : names)
      if (!find_installed(have, n)) { p.problems.push_back(n + " is not installed"); return p; }
    if (catalog) {
      for (auto &i : have) {
        if (going.count(i.name)) continue;
        const App *a = catalog->find(i.name);
        if (!a) continue;
        for (auto &r : a->requires_)
          if (going.count(r)) { p.problems.push_back(i.name + " requires " + r + ", which is to be removed"); return p; }
      }
    }
    for (auto &n : names) {
      const Installed *i = find_installed(have, n);
      const App *a = catalog ? catalog->find(n) : nullptr;
      p.items.push_back({"remove", n, i->version, i->version, "", i->set, 0, a ? -a->installed_size : 0});
    }
  } else {   // upgrade
    if (!need_catalog()) return p;
    std::vector<std::string> todo = names;
    if (todo.empty())
      for (auto &i : have) { const App *a = catalog->find(i.name); if (a && a->set != i.set) todo.push_back(i.name); }
    for (auto &n : todo) {
      const Installed *i = find_installed(have, n);
      const App *a = catalog->find(n);
      if (!i) { p.problems.push_back(n + " is not installed"); return p; }
      if (!a) { p.problems.push_back(n + ": no such app in the catalog"); return p; }
      if (i->set == a->set) continue;
      p.items.push_back({"upgrade", n, a->version, i->version, a->set, i->set, a->size, a->installed_size});
    }
  }
  for (auto &it : p.items) {
    if (it.kind != "remove") p.download_bytes += it.size;
    p.installed_bytes += it.installed_size;     // negative for a removal
  }
  // the identity: everything that decides what would run
  Json copy;
  copy.type = Json::Object;
  copy.set("action", str(action));
  copy.set("catalog", str(p.catalog));
  copy.set("generation", num(p.generation));
  Json items;
  items.type = Json::Array;
  for (auto &it : p.items) {
    Json x;
    x.type = Json::Object;
    x.set("kind", str(it.kind)); x.set("name", str(it.name)); x.set("set", str(it.set)); x.set("previous_set", str(it.previous_set));
    items.a.push_back(x);
  }
  copy.set("items", items);
  std::string c = copy.canonical();
  p.identity = hex(sha256(c.data(), c.size()));
  return p;
}

Json Plan::describe() const {
  Json j;
  j.type = Json::Object;
  j.set("action", str(action));
  Json req; req.type = Json::Array;
  for (auto &r : requested) req.a.push_back(str(r));
  j.set("requested", req);
  j.set("identity", str(identity));
  j.set("generation", num(generation));
  j.set("catalog", str(catalog));
  Json items; items.type = Json::Array;
  for (auto &it : this->items) {
    Json x; x.type = Json::Object;
    x.set("kind", str(it.kind)); x.set("name", str(it.name)); x.set("version", str(it.version)); x.set("previous", str(it.previous));
    x.set("set", str(it.set)); x.set("size", num(it.size)); x.set("installed_size", num(it.installed_size));
    items.a.push_back(x);
  }
  j.set("items", items);
  Json pr; pr.type = Json::Array;
  for (auto &s : problems) pr.a.push_back(str(s));
  j.set("problems", pr);
  j.set("download_bytes", num(download_bytes));
  j.set("installed_bytes", num(installed_bytes));
  return j;
}

std::string Plan::text() const {
  std::ostringstream o;
  o << action;
  for (auto &r : requested) o << " " << r;
  o << "\nidentity " << identity << "\n";
  for (auto &it : items) {
    o << "  " << it.kind;
    for (size_t k = it.kind.size(); k < 8; k++) o << ' ';
    o << " " << it.name << " " << (it.previous.empty() || it.kind == "remove" ? "" : it.previous + " -> ") << it.version << "\n";
  }
  if (!items.empty())
    o << (download_bytes ? "download " + size_text(download_bytes) + ", " : "") << "installed size change " << size_text(installed_bytes) << "\n";
  for (auto &pr : problems) o << "  problem: " << pr << "\n";
  return o.str();
}

int run_plan(PackageOptions &o, const Plan &plan, const Catalog *catalog, Sources &sources) {
  (void)catalog;
  int last = 0;
  for (auto &it : plan.items) {
    try {
      if (o.log) o.log(it.kind + " " + it.name + (it.version.empty() ? "" : " " + it.version));
      if (it.kind == "install") last = install_set(o, it.set, sources);
      else if (it.kind == "upgrade") last = upgrade_set(o, it.previous_set, it.set, sources);
      else last = remove_set(o, it.previous_set);
    } catch (const std::exception &e) {
      throw Error(it.kind + " " + it.name + ": " + e.what());
    }
  }
  return last;
}

}  // namespace dnix
