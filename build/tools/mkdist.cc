#include "build/tools/mkdist.h"

#include <cstdlib>
#include <algorithm>
#include <deque>
#include <iostream>
#include <map>
#include <set>

#include "build/tools/distindex.h"
#include "build/tools/distlib.h"
#include "build/tools/util.h"
#include "pkgs/sysutils/daemonarchy-pkg/dnix/dist.h"

namespace bt {

using dnix::Json;

namespace {

Json jstr(const std::string &s) { Json j; j.type = Json::String; j.s = s; return j; }
Json jint(int64_t v) { Json j; j.type = Json::Int; j.i = v; return j; }
Json jbool(bool b) { Json j; j.type = Json::Bool; j.b = b; return j; }
Json jarr() { Json j; j.type = Json::Array; return j; }
Json jobj() { Json j; j.type = Json::Object; return j; }
template <class C>
Json jstrs(const C &c) { Json a = jarr(); for (const auto &s : c) a.a.push_back(jstr(s)); return a; }

// LICENSE_PERMS words of the ports (build/nix/index.py uses the same two sets for its no_redistribute / no_sell lists)
const std::set<std::string> kNoRedistribute = {"no-pkg-mirror", "no-dist-mirror"};   // must not be put on release media or in a public cache
const std::set<std::string> kNoSell = {"no-pkg-sell", "no-dist-sell"};               // may be mirrored free, but not sold: marked in the release metadata

std::string native_ref(const std::string &ref) {
  if (ref.rfind("port:", 0) != 0) return "";
  std::string origin = ref.substr(5);
  size_t s = origin.rfind('/');
  return s == std::string::npos ? "" : "bazel://pkgs/" + origin + ":" + origin.substr(s + 1);
}

std::set<std::string> perms_of(const Json &index, const std::string &ref) {
  std::set<std::string> perms;
  if (const Json *e = index.at("packages").find(ref))
    if (const Json *lp = e->find("license_perms")) for (const auto &w : lp->a) perms.insert(w.s);
  auto in_list = [&](const char *key) {
    const Json *l = index.find(key);
    if (l && l->is(Json::Array)) for (const auto &x : l->a) if (x.s == ref) return true;
    return false;
  };
  if (in_list("no_redistribute")) perms.insert("no-pkg-mirror");
  if (in_list("no_sell")) perms.insert("no-pkg-sell");
  return perms;
}

struct LicItem { std::string ref, name; std::vector<std::string> perms; };

void license_split(const std::vector<ClosurePkg> &pkgs, const Json &index, std::vector<LicItem> *restricted, std::vector<LicItem> *no_sell) {
  for (const auto &p : pkgs) {
    auto perms = perms_of(index, p.ref);
    LicItem item{p.ref, base_name(p.store), {}};
    for (const auto &w : perms) if (kNoRedistribute.count(w) || kNoSell.count(w)) item.perms.push_back(w);
    bool r = false, s = false;
    for (const auto &w : perms) { if (kNoRedistribute.count(w)) r = true; if (kNoSell.count(w)) s = true; }
    if (r) restricted->push_back(item);
    if (s) no_sell->push_back(item);
  }
}

// the `license` field of a set manifest (signed with it): what the set leaves out (`withheld`), what is in it but not for sale
// (`no_sell`), and `private` when restricted packages were kept on request
Json license_meta(const std::vector<LicItem> &restricted, const std::vector<LicItem> &no_sell, bool include_restricted) {
  Json meta = jobj();
  if (!restricted.empty() && !include_restricted) {
    Json w = jarr();
    for (const auto &r : restricted) { Json x = jobj(); x.set("ref", jstr(r.ref)); x.set("name", jstr(r.name)); w.a.push_back(x); }
    meta.set("withheld", w);
  }
  if (!restricted.empty() && include_restricted) { Json p = jarr(); for (const auto &r : restricted) p.a.push_back(jstr(r.ref)); meta.set("private", p); }
  if (!no_sell.empty()) { Json p = jarr(); for (const auto &r : no_sell) p.a.push_back(jstr(r.ref)); meta.set("no_sell", p); }
  Json out = jobj();
  if (!meta.o.empty()) out.set("license", meta);
  return out;
}

std::string py_list(const std::vector<std::string> &v) {
  std::string s = "[";
  for (size_t i = 0; i < v.size(); i++) s += (i ? ", " : "") + py_repr(jstr(v[i]));
  return s + "]";
}

}  // namespace

Json load_index(const std::string &path) {
  Json idx;
  try {
    idx = Json::parse(read_file(path));
  } catch (const std::exception &e) {
    throw ManifestError("index " + path + ": " + e.what());
  }
  const Json *f = idx.find("format"), *p = idx.find("packages");
  if (!idx.is(Json::Object) || !f || !f->is(Json::String) || f->s != kIndexFormat || !p || !p->is(Json::Object))
    throw ManifestError("index " + path + ": expected format " + kIndexFormat + " with a packages object");
  return idx;
}

void closure_of(const Json &resolved, const Json &index, bool partial, std::vector<ClosurePkg> *out, std::vector<std::string> *missing_out) {
  const Json &pk = index.at("packages");
  std::vector<std::string> roots;
  auto add_root = [&](const std::string &r) { if (std::find(roots.begin(), roots.end(), r) == roots.end()) roots.push_back(r); };
  for (const auto &r : resolved.at("roots").a) {
    if (r.at("ref").s == "world:members") {
      if (const Json *w = index.find("world")) for (const auto &x : w->a) add_root(x.s);
    } else {
      add_root(r.at("ref").s);
    }
  }
  std::set<std::string> seen, missing, root_set(roots.begin(), roots.end());
  std::deque<std::string> todo(roots.begin(), roots.end());
  out->clear();
  while (!todo.empty()) {
    std::string ref = todo.front();
    todo.pop_front();
    if (seen.count(ref)) continue;
    seen.insert(ref);
    const Json *entry = pk.find(ref);
    if (!entry) {
      // a root still named by its port origin is met by the package converted from it: //pkgs/<category>/<port>:<port>
      std::string native = native_ref(ref);
      if (!native.empty() && pk.find(native)) { if (root_set.count(ref)) root_set.insert(native); todo.push_back(native); continue; }
      missing.insert(ref);
      continue;
    }
    const Json *store = entry->find("store");
    if (!store || !store->is(Json::String) || store->s.empty()) throw ManifestError("index: " + ref + " has no store path");
    ClosurePkg p;
    p.ref = ref;
    p.store = store->s;
    if (const Json *rq = entry->find("requires")) for (const auto &x : rq->a) p.reqs.push_back(x.s);
    std::sort(p.reqs.begin(), p.reqs.end());
    p.root = root_set.count(ref) > 0;
    for (const auto &x : p.reqs) todo.push_back(x);
    out->push_back(p);
  }
  if (!missing.empty() && !partial) {
    std::string m;
    for (const auto &x : missing) m += (m.empty() ? "" : ", ") + x;
    throw ManifestError("not in the index (not built, or not imported): " + m);
  }
  std::sort(out->begin(), out->end(), [](const ClosurePkg &a, const ClosurePkg &b) { return a.ref < b.ref; });
  missing_out->assign(missing.begin(), missing.end());
}

SetResult make_set(const Finder &finder, const std::string &name, const std::string &arch, const Json &index, const std::string &out_dir,
                   const std::string &abi, const std::vector<std::string> *components, bool partial, int level, const std::string &store_dir,
                   bool include_restricted) {
  Json top = finder.get(name);
  Json res = resolve_manifest(finder, name, arch, components, &top);
  std::vector<ClosurePkg> pkgs;
  std::vector<std::string> missing;
  closure_of(res, index, partial, &pkgs, &missing);
  if (pkgs.empty()) throw ManifestError("the closure of " + name + " for " + arch + " is empty");
  ChunkStore store(out_dir, level);
  std::vector<LicItem> restricted, no_sell;
  license_split(pkgs, index, &restricted, &no_sell);
  std::set<std::string> held;
  if (!include_restricted) for (const auto &r : restricted) held.insert(r.ref);
  std::set<std::string> pset;
  for (const auto &p : pkgs) if (!held.count(p.ref)) pset.insert(p.store);
  if (pset.empty()) throw ManifestError("every package of " + name + " for " + arch + " is restricted by its licence: nothing to pack");
  for (const auto &p : pset) if (!is_dir(p)) throw ManifestError("store path " + p + " does not exist");
  std::string mdigest = store.put_manifest("manifests", top);
  Json meta = jobj();
  Json mf = jobj();
  mf.set("name", jstr(top.at("name").s));
  mf.set("version", jstr(top.at("version").s));
  mf.set("digest", jstr(mdigest));
  meta.set("manifest", mf);
  Json lm = license_meta(restricted, no_sell, include_restricted);
  for (const auto &kv : lm.o) meta.set(kv.first, kv.second);
  std::string suffix = std::string(missing.empty() ? "" : "-partial") + (!restricted.empty() && include_restricted ? "-private" : "");
  std::vector<std::string> paths(pset.begin(), pset.end());
  SetResult r;
  r.set = pack(store, paths, name + suffix, top.at("version").s, store_dir, abi, "app", ChunkParams(), nullptr, &meta);
  r.manifest = mdigest;
  r.packages = (long)pkgs.size() - (long)held.size();
  r.paths = (long)pset.size();
  r.missing = missing;
  r.arch = arch;
  r.name = name;
  r.version = top.at("version").s;
  r.withheld.assign(held.begin(), held.end());
  for (const auto &x : no_sell) r.no_sell.push_back(x.ref);
  return r;
}

namespace {

std::string app_name(const std::string &ref) {   // the last component of its ref (`port:lang/lua54` -> `lua54`)
  std::string r = ref;
  auto rep = [&](const std::string &a) { size_t p; while ((p = r.find(a)) != std::string::npos) r.erase(p, a.size()); };
  rep("port:");
  rep("bazel://");
  while (!r.empty() && r.back() == '/') r.pop_back();
  size_t s = r.rfind('/');
  if (s != std::string::npos) r = r.substr(s + 1);
  size_t c = r.rfind(':');
  return c == std::string::npos ? r : r.substr(c + 1);
}

std::string app_category(const std::string &ref) {
  std::string r = ref;
  auto rep = [&](const std::string &a) { size_t p; while ((p = r.find(a)) != std::string::npos) r.erase(p, a.size()); };
  rep("port:");
  rep("bazel://");
  auto parts = split(r, '/');
  return parts.size() > 1 ? parts[0] : "";
}

struct Skipped { std::string name; std::vector<std::string> missing; };

// Pack every optional entry (and every component that is not selected by default) of the manifests as a set of its own and return the
// application catalog (daemonarchy-apps/1, unsigned).
Json make_apps(const Finder &finder, const std::vector<std::string> &names, const std::string &arch, const Json &index, const std::string &out_dir,
               const std::string &abi, bool partial, int level, const std::string &store_dir, bool include_restricted, std::vector<Skipped> *skipped) {
  ChunkStore store(out_dir, level);
  std::vector<Json> entries;
  std::map<std::string, std::string> seen;
  struct Withheld { std::string name; std::vector<std::string> packages; };
  std::vector<Withheld> withheld_apps;
  auto add = [&](const std::string &name, const std::vector<std::string> &ref_roots, const std::string &kind, const std::string &version,
                 const std::string &comment, const std::string &note, const std::string &category) {
    std::string joined = join_lines(ref_roots, ",");
    if (seen.count(name)) throw ManifestError("two optional entries are named " + name + ": " + seen[name] + " and " + joined);
    seen[name] = joined;
    Json res = jobj();
    Json roots = jarr();
    for (const auto &r : ref_roots) { Json x = jobj(); x.set("ref", jstr(r)); roots.a.push_back(x); }
    res.set("roots", roots);
    std::vector<ClosurePkg> pkgs;
    std::vector<std::string> missing;
    closure_of(res, index, true, &pkgs, &missing);
    if (!missing.empty()) {
      skipped->push_back({name, missing});
      if (!partial) return;
    }
    if (pkgs.empty()) return;
    std::vector<LicItem> restricted, no_sell;
    license_split(pkgs, index, &restricted, &no_sell);
    std::set<std::string> held;
    if (!include_restricted) for (const auto &r : restricted) held.insert(r.ref);
    std::set<std::string> pset;
    for (const auto &p : pkgs) if (!held.count(p.ref)) pset.insert(p.store);
    if (pset.empty()) {   // nothing of it may be shipped: no set, but the catalog names it so that the user knows to fetch it themselves
      Withheld w{name, {}};
      for (const auto &r : restricted) w.packages.push_back(r.name);
      withheld_apps.push_back(w);
      return;
    }
    for (const auto &p : pset) if (!is_dir(p)) throw ManifestError("store path " + p + " does not exist");
    Json meta = jobj();
    Json app = jobj();
    app.set("name", jstr(name));
    app.set("kind", jstr(kind));
    meta.set("app", app);
    Json lm = license_meta(restricted, no_sell, include_restricted);
    for (const auto &kv : lm.o) meta.set(kv.first, kv.second);
    std::vector<std::string> paths(pset.begin(), pset.end());
    std::string digest = pack(store, paths, name + (missing.empty() ? "" : "-partial") + (!restricted.empty() && include_restricted ? "-private" : ""), version,
                              store_dir, abi, "app", ChunkParams(), nullptr, &meta);
    Json e = jobj();
    e.set("name", jstr(name));
    e.set("title", jstr(name));
    e.set("comment", jstr(comment));
    e.set("category", jstr(category));
    e.set("kind", jstr(kind));
    e.set("version", jstr(version));
    e.set("set", jstr(digest));
    e.set("note", jstr(note));
    e.set("requires", jarr());
    if (!no_sell.empty()) e.set("no_sell", jbool(true));
    if (!held.empty()) { Json w = jarr(); for (const auto &r : restricted) w.a.push_back(jstr(r.name)); e.set("withheld", w); }
    entries.push_back(e);
  };

  for (const auto &n : names) {
    Json top = finder.get(n);
    Json res = resolve_manifest(finder, n, arch, nullptr, &top);
    for (const auto &o : res.at("optional").a) {
      std::string note = o.at("note").s;
      std::string comment = split(note, ';')[0].substr(0, 120);
      add(app_name(o.at("ref").s), {o.at("ref").s}, "optional", top.at("version").s, comment, note, app_category(o.at("ref").s));
    }
    for (const auto &c : res.at("components").a) {
      if (!c.at("selected").b && !c.at("roots").a.empty() && c.at("when").s == "user") {
        std::vector<std::string> rr;
        for (const auto &r : c.at("roots").a) rr.push_back(r.s);
        add(c.at("id").s, rr, "component", top.at("version").s, c.at("title").s, c.at("description").s, "");
      }
    }
  }
  std::sort(entries.begin(), entries.end(), [](const Json &a, const Json &b) { return a.at("name").s < b.at("name").s; });
  Json cat = jobj();
  cat.set("format", jstr(kAppsFormat));
  cat.set("arch", jstr(arch));
  Json apps = jarr();
  for (const auto &e : entries) apps.a.push_back(e);
  cat.set("apps", apps);
  if (!withheld_apps.empty()) {
    std::sort(withheld_apps.begin(), withheld_apps.end(), [](const Withheld &a, const Withheld &b) { return a.name < b.name; });
    Json w = jarr();
    for (const auto &x : withheld_apps) { Json e = jobj(); e.set("name", jstr(x.name)); e.set("packages", jstrs(x.packages)); w.a.push_back(e); }
    cat.set("withheld", w);
  }
  return cat;
}

// the installer's choice list built from NAME:ARCH:SETDIGEST:MANIFESTDIGEST entries and the manifests
Json make_catalog(const std::vector<std::string> &entries, const Finder &finder) {
  std::vector<Json> profiles;
  for (const auto &e : entries) {
    auto parts = split(e, ':');
    if (parts.size() != 4) throw ManifestError("catalog entry " + py_repr(jstr(e)) + ": expected NAME:ARCH:SETDIGEST:MANIFESTDIGEST");
    Json m = finder.get(parts[0]);
    if (dnix::manifest_digest(m) != parts[3])
      throw ManifestError("catalog entry " + parts[0] + ": manifest digest " + parts[3] + " is not the manifest found (" + dnix::manifest_digest(m) + ")");
    Json res = resolve_manifest(finder, parts[0], parts[1], nullptr, &m);
    const Json &merged = res.at("installer");
    Json p = jobj();
    p.set("id", jstr(parts[0] + "-" + parts[1]));
    p.set("title", jstr(m.at("title").s));
    p.set("description", jstr(m.find("description") ? m.at("description").s : ""));
    p.set("arch", jstr(parts[1]));
    p.set("set", jstr(parts[2]));
    p.set("manifest", jstr(parts[3]));
    p.set("default", jbool(m.find("default") && m.at("default").b));
    p.set("min_disk_gib", merged.find("min_disk_gib") ? *merged.find("min_disk_gib") : jint(16));
    p.set("min_ram_mib", merged.find("min_ram_mib") ? *merged.find("min_ram_mib") : jint(2048));
    p.set("desktop", jbool(merged.find("desktop") && merged.at("desktop").b));
    profiles.push_back(p);
  }
  std::map<std::string, std::string> defaults;
  for (const auto &p : profiles) {
    if (p.at("default").b) {
      const std::string &arch = p.at("arch").s;
      if (defaults.count(arch)) throw ManifestError("two default manifests for " + arch + ": " + defaults[arch] + " and " + p.at("id").s);
      defaults[arch] = p.at("id").s;
    }
  }
  Json out = jobj();
  out.set("format", jstr(kCatalogFormat));
  Json arr = jarr();
  for (const auto &p : profiles) arr.a.push_back(p);
  out.set("profiles", arr);
  return out;
}

Finder finder_of(const Opts &o) {
  Finder f;
  f.dirs = o.all("--dir");
  if (const char *d = getenv("DAEMONARCHY_PROFILES")) f.dirs.push_back(d);
  return f;
}

const std::vector<std::string> *components_of(const Opts &o, std::vector<std::string> *store) {
  if (!o.has("--component")) return nullptr;
  *store = o.all("--component");
  return store;
}

int report(const std::vector<std::string> &problems) {
  for (const auto &x : problems) std::cerr << "mkdist: " << x << "\n";
  return 1;
}

}  // namespace

Json catalog_json(const std::vector<std::string> &entries, const Finder &finder) { return make_catalog(entries, finder); }

int disttool_mkdist_verb(const std::string &verb, const std::vector<std::string> &args) {
  static const std::set<std::string> kVerbs = {"resolve", "closure", "set", "apps", "restricted", "catalog", "dist-set"};
  if (!kVerbs.count(verb)) return -1;
  try {
    Opts o = parse_opts(args, {"--dir", "--arch", "--component", "--index", "--out", "--abi", "--catalog", "--level", "--store-dir", "--list", "--store", "--name", "--report", "--log", "--allow-missing"},
                        {"--partial", "--include-restricted", "--no-sell", "--allow-conflicts", "--strict"});
    auto need = [&](std::initializer_list<const char *> req) {
      for (const char *r : req) if (!o.has(r)) throw Fail(std::string("the following arguments are required: ") + r);
    };
    int level = o.has("--level") ? std::stoi(o.get("--level")) : 3;
    std::string store_dir = o.get("--store-dir", "/nix/store");
    bool partial = o.flags.count("--partial") > 0, include_restricted = o.flags.count("--include-restricted") > 0;
    std::vector<std::string> comp_store;
    if (verb == "restricted") {
      need({"--index"});
      Json idx = load_index(o.get("--index"));
      const auto &want = o.flags.count("--no-sell") ? kNoSell : kNoRedistribute;
      for (const auto &kv : idx.at("packages").o) {
        auto perms = perms_of(idx, kv.first);
        bool hit = false;
        for (const auto &w : perms) if (want.count(w)) hit = true;
        if (hit) std::cout << base_name(kv.second.at("store").s) << "\n";
      }
      return 0;
    }
    if (verb == "catalog") {
      need({"--out"});
      Json cat = make_catalog(o.positional, finder_of(o));
      write_file(o.get("--out"), cat.pretty(2, true) + "\n");
      return 0;
    }
    if (verb == "apps") {
      need({"--arch", "--index", "--out", "--abi", "--catalog"});
      std::vector<Skipped> skipped;
      Json cat = make_apps(finder_of(o), o.positional, o.get("--arch"), load_index(o.get("--index")), o.get("--out"), o.get("--abi"), partial, level, store_dir,
                           include_restricted, &skipped);
      write_file(o.get("--catalog"), cat.canonical());
      std::cerr << cat.at("apps").a.size() << " applications\n";
      for (const auto &sk : skipped) std::cerr << "mkdist: " << sk.name << " left out: not in the index: " << join_lines(sk.missing, ", ") << "\n";
      return 0;
    }
    if (verb == "resolve") {
      need({"--arch"});
      if (o.positional.size() != 1) throw Fail("usage: disttool resolve NAME --arch ARCH [--dir DIR]...");
      Json res = resolve_manifest(finder_of(o), o.positional[0], o.get("--arch"), components_of(o, &comp_store), nullptr);
      std::cout << res.pretty(2, true) << "\n";
      return 0;
    }
    if (verb == "closure") {
      need({"--arch", "--index"});
      if (o.positional.size() != 1) throw Fail("usage: disttool closure NAME --arch ARCH --index FILE");
      Json res = resolve_manifest(finder_of(o), o.positional[0], o.get("--arch"), components_of(o, &comp_store), nullptr);
      std::vector<ClosurePkg> pkgs;
      std::vector<std::string> missing;
      closure_of(res, load_index(o.get("--index")), partial, &pkgs, &missing);
      Json out = jobj(), arr = jarr();
      for (const auto &p : pkgs) {
        Json x = jobj();
        x.set("ref", jstr(p.ref));
        x.set("store", jstr(p.store));
        x.set("requires", jstrs(p.reqs));
        x.set("root", jbool(p.root));
        arr.a.push_back(x);
      }
      out.set("packages", arr);
      out.set("missing", jstrs(missing));
      std::cout << out.pretty(2, true) << "\n";
      return 0;
    }
    auto print_result = [&](const SetResult &r, std::string *log) {
      *log += "manifest " + r.manifest + " packages " + std::to_string(r.packages) + " paths " + std::to_string(r.paths) + " missing " + py_list(r.missing) + "\n";
      if (!r.withheld.empty())
        *log += "mkdist: left out, not redistributable (the installer tells the user to fetch them): " + join_lines(r.withheld, ", ") + "\n";
      if (!r.no_sell.empty()) *log += "mkdist: not for sale (marked in the set): " + join_lines(r.no_sell, ", ") + "\n";
    };
    if (verb == "set") {
      need({"--arch", "--index", "--out", "--abi"});
      if (o.positional.size() != 1) throw Fail("usage: disttool set NAME --arch ARCH --index FILE --out DIR --abi ABI");
      SetResult r = make_set(finder_of(o), o.positional[0], o.get("--arch"), load_index(o.get("--index")), o.get("--out"), o.get("--abi"),
                             components_of(o, &comp_store), partial, level, store_dir, include_restricted);
      std::cout << r.set << "\n";
      std::string log;
      print_result(r, &log);
      std::cerr << log;
      return 0;
    }
    // dist-set: mkindex then set, as the dist_set rule ran them (the index goes to --index, the set digest to --report, what both said to --log)
    need({"--list", "--store", "--index", "--name", "--arch", "--abi", "--out", "--report", "--log"});
    std::string log;
    try {
      auto rows = read_rows(o.get("--list"));
      Json idx = build_index(rows, o.get("--store"), nullptr, true, &log);
      write_file(o.get("--index"), idx.pretty(1, true) + "\n");
      log += "mkindex: " + std::to_string(rows.size()) + " packages\n";
      write_file(o.get("--log"), log);
      SetResult r = make_set(finder_of(o), o.get("--name"), o.get("--arch"), idx, o.get("--out"), o.get("--abi"), nullptr, true, level, store_dir, false);
      write_file(o.get("--report"), r.set + "\n");
      print_result(r, &log);
      write_file(o.get("--log"), log);
      if (o.flags.count("--strict")) {
        auto allowed = o.all("--allow-missing");
        std::vector<std::string> unexpected;
        for (const auto &m : r.missing)
          if (std::find(allowed.begin(), allowed.end(), m) == allowed.end()) unexpected.push_back(m);
        if (!unexpected.empty())
          throw Fail("the " + o.get("--name") + " set lacks required roots of its manifest (build them, or list them as known gaps): " + join_lines(unexpected, ", "));
      }
    } catch (...) {
      std::cerr << log;
      throw;
    }
    return 0;
  } catch (const ManifestError &e) {
    return report(e.problems);
  } catch (const std::exception &e) {
    return report({e.what()});
  }
}

}  // namespace bt
