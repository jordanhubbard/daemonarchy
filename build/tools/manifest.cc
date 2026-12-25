#include "build/tools/manifest.h"

#include <cstdio>
#include <functional>
#include <algorithm>
#include <map>
#include <regex>
#include <set>

#include "build/tools/util.h"
#include "pkgs/sysutils/daemonarchy-pkg/dnix/dist.h"

namespace bt {

using dnix::Json;

namespace {

const std::regex kName("[a-z0-9][a-z0-9._-]*"), kVersion("[0-9]+(\\.[0-9]+)*([-+._a-z0-9]*)"),
    kRef("(?:bazel:(?://[A-Za-z0-9_./+-]*(?::[A-Za-z0-9_./+=,@-]+)?)|port:[A-Za-z0-9_+.-]+/[A-Za-z0-9_+.@-]+|world:members)"),
    kSignature("[A-Za-z0-9._-]+:[A-Za-z0-9+/=]+"), kWhen("(?:user|always|hardware:[a-z0-9][a-z0-9._-]*)");
const std::set<std::string> kTopKeys = {"format", "name", "version", "title", "description", "default", "arches", "includes", "installer",
                                        "roots", "optional", "components", "exclude", "build_dependencies", "signatures"};
const std::set<std::string> kRootKeys = {"ref", "arch", "note", "default"};
const std::set<std::string> kComponentKeys = {"id", "title", "description", "default", "when", "arch", "roots", "size_mib"};
const std::set<std::string> kInstallerKeys = {"min_disk_gib", "min_ram_mib", "size_mib", "desktop"};

bool is_arch(const std::string &a) { return a == "amd64" || a == "aarch64"; }
bool is_str(const Json &j) { return j.is(Json::String); }
bool is_list(const Json &j) { return j.is(Json::Array); }
bool is_dict(const Json &j) { return j.is(Json::Object); }
bool is_int(const Json &j) { return j.is(Json::Int); }
bool is_bool(const Json &j) { return j.is(Json::Bool); }
bool match(const std::regex &re, const std::string &s) { return std::regex_match(s, re); }

std::string quote_py(const std::string &s) {
  bool sq = s.find('\'') != std::string::npos, dq = s.find('"') != std::string::npos;
  char q = (sq && !dq) ? '"' : '\'';
  std::string out(1, q);
  for (unsigned char c : s) {
    if (c == (unsigned char)q || c == '\\') { out += '\\'; out += (char)c; }
    else if (c == '\n') out += "\\n";
    else if (c == '\t') out += "\\t";
    else if (c == '\r') out += "\\r";
    else if (c < 0x20 || c == 0x7f) { char b[8]; snprintf(b, sizeof b, "\\x%02x", c); out += b; }
    else out += (char)c;
  }
  return out + q;
}

std::string arch_list_text() { return "amd64, aarch64"; }

void check_arch(const Json *v, const std::string &where, std::vector<std::string> *problems) {
  if (!v) return;
  bool ok = is_list(*v) && !v->a.empty();
  std::set<std::string> seen;
  if (ok) for (const auto &a : v->a) { if (!is_str(a) || !is_arch(a.s)) ok = false; else seen.insert(a.s); }
  if (ok && seen.size() != v->a.size()) ok = false;
  if (!ok) problems->push_back(where + ": arch must be a non-empty list of " + arch_list_text());
}

void check_roots(const Json *items, const std::string &where, std::vector<std::string> *problems, int want_default /* -1: any, 0, 1 */) {
  if (!items) return;
  if (!is_list(*items)) { problems->push_back(where + ": must be a list"); return; }
  std::set<std::string> seen;
  for (size_t i = 0; i < items->a.size(); i++) {
    const Json &r = items->a[i];
    std::string w = where + "[" + std::to_string(i) + "]";
    if (!is_dict(r)) { problems->push_back(w + ": must be an object"); continue; }
    for (const auto &kv : r.o) if (!kRootKeys.count(kv.first)) problems->push_back(w + ": unknown key " + quote_py(kv.first));
    const Json *ref = r.find("ref");
    if (!ref || !is_str(*ref) || !match(kRef, ref->s)) {
      problems->push_back(w + ": bad ref " + (ref ? py_repr(*ref) : "None") + " (expected bazel:LABEL, port:CATEGORY/NAME or world:members)");
    } else {
      const Json *arch = r.find("arch");
      std::string key = ref->s + "|";
      if (arch && is_list(*arch)) for (const auto &a : arch->a) key += (is_str(a) ? a.s : "?") + ",";
      else key += "amd64,aarch64,";
      if (seen.count(key)) problems->push_back(w + ": duplicate ref " + ref->s);
      seen.insert(key);
    }
    check_arch(r.find("arch"), w, problems);
    const Json *note = r.find("note");
    if (note && !is_str(*note)) problems->push_back(w + ": note must be a string");
    const Json *def = r.find("default");
    if (def) {
      if (!is_bool(*def)) problems->push_back(w + ": default must be true or false");
      else if (want_default >= 0 && def->b != (want_default == 1))
        problems->push_back(w + ": default is " + (def->b ? "true" : "false") + ", but " + where + " holds " + (want_default == 1 ? "default" : "optional") + " entries");
    }
  }
}

std::vector<std::string> keys_of_refs(const Json *list) {
  std::vector<std::string> out;
  if (list && is_list(*list))
    for (const auto &r : list->a) if (is_dict(r)) { const Json *x = r.find("ref"); if (x && is_str(*x)) out.push_back(x->s); }
  return out;
}

bool wants(const Json *entry_arch, const std::string &arch) {
  if (!entry_arch) return true;
  for (const auto &a : entry_arch->a) if (a.s == arch) return true;
  return false;
}

Json jstr(const std::string &s) { Json j; j.type = Json::String; j.s = s; return j; }
Json jbool(bool b) { Json j; j.type = Json::Bool; j.b = b; return j; }
Json jarr() { Json j; j.type = Json::Array; return j; }
Json jobj() { Json j; j.type = Json::Object; return j; }

}  // namespace

ManifestError::ManifestError(const std::vector<std::string> &p) : std::runtime_error([&] {
  std::string s;
  for (size_t i = 0; i < p.size(); i++) s += (i ? "; " : "") + p[i];
  return s;
}()), problems(p) {}

std::string py_repr(const Json &j) {
  switch (j.type) {
    case Json::Null: return "None";
    case Json::Bool: return j.b ? "True" : "False";
    case Json::Int: return std::to_string(j.i);
    case Json::String: return quote_py(j.s);
    case Json::Array: {
      std::string s = "[";
      for (size_t i = 0; i < j.a.size(); i++) s += (i ? ", " : "") + py_repr(j.a[i]);
      return s + "]";
    }
    case Json::Object: {
      std::string s = "{";
      for (size_t i = 0; i < j.o.size(); i++) s += (i ? ", " : "") + quote_py(j.o[i].first) + ": " + py_repr(j.o[i].second);
      return s + "}";
    }
  }
  return "";
}

std::vector<std::string> manifest_problems(const Json &m) {
  std::vector<std::string> p;
  if (!is_dict(m)) return {"manifest must be a JSON object"};
  const Json *f = m.find("format");
  if (!f || !is_str(*f) || f->s != kManifestFormat) p.push_back(std::string("format must be ") + quote_py(kManifestFormat));
  for (const auto &kv : m.o) if (!kTopKeys.count(kv.first)) p.push_back("unknown key " + quote_py(kv.first));
  const Json *name = m.find("name"), *version = m.find("version");
  if (!name || !is_str(*name) || !match(kName, name->s)) p.push_back("name must match ^[a-z0-9][a-z0-9._-]*$");
  if (!version || !is_str(*version) || !match(kVersion, version->s)) p.push_back("version must match ^[0-9]+(\\.[0-9]+)*([-+._a-z0-9]*)$");
  for (const char *k : {"title", "description"}) {
    const Json *x = m.find(k);
    if (x && !is_str(*x)) p.push_back(std::string(k) + " must be a string");
  }
  const Json *title = m.find("title");
  bool title_ok = title && ((is_str(*title) && !title->s.empty()) || (!is_str(*title) && !(title->is(Json::Null) || (is_int(*title) && title->i == 0) || (is_list(*title) && title->a.empty()) || (is_dict(*title) && title->o.empty()) || (is_bool(*title) && !title->b))));
  if (!title_ok) p.push_back("title is required (the installer prompts with it)");
  const Json *def = m.find("default");
  if (def && !is_bool(*def)) p.push_back("default must be true or false");
  const Json *arches = m.find("arches");
  {
    bool ok = arches && is_list(*arches) && !arches->a.empty();
    std::set<std::string> seen;
    if (ok) for (const auto &a : arches->a) { if (!is_str(a) || !is_arch(a.s)) ok = false; else seen.insert(a.s); }
    if (ok && seen.size() != arches->a.size()) ok = false;
    if (!ok) p.push_back("arches must be a non-empty list of " + arch_list_text());
  }
  const Json *inc = m.find("includes");
  if (inc) {
    bool ok = is_list(*inc);
    std::set<std::string> seen;
    if (ok) for (const auto &i : inc->a) { if (!is_str(i) || !match(kName, i.s)) ok = false; else seen.insert(i.s); }
    if (!ok || seen.size() != inc->a.size()) p.push_back("includes must be a list of distinct manifest names");
    else if (name && is_str(*name) && seen.count(name->s)) p.push_back("a manifest cannot include itself");
  }
  const Json *ins = m.find("installer");
  if (ins) {
    if (!is_dict(*ins)) p.push_back("installer must be an object");
    else {
      for (const auto &kv : ins->o) if (!kInstallerKeys.count(kv.first)) p.push_back("installer: unknown key " + quote_py(kv.first));
      for (const char *k : {"min_disk_gib", "min_ram_mib", "size_mib"}) {
        const Json *x = ins->find(k);
        if (x && !(is_int(*x) && x->i > 0)) p.push_back(std::string("installer.") + k + " must be a positive integer");
      }
      const Json *d = ins->find("desktop");
      if (d && !is_bool(*d)) p.push_back("installer.desktop must be true or false");
    }
  }
  const Json *roots = m.find("roots"), *optional = m.find("optional");
  check_roots(roots ? roots : nullptr, "roots", &p, 1);
  check_roots(optional ? optional : nullptr, "optional", &p, 0);
  {
    auto a = keys_of_refs(roots), b = keys_of_refs(optional);
    std::set<std::string> sa(a.begin(), a.end()), both;
    for (const auto &x : b) if (sa.count(x)) both.insert(x);
    for (const auto &x : both) p.push_back(x + " is both a default root and optional");
  }
  check_roots(m.find("build_dependencies"), "build_dependencies", &p, -1);
  const Json *ex = m.find("exclude");
  if (ex) {
    bool ok = is_list(*ex);
    if (ok) for (const auto &e : ex->a) if (!is_str(e) || !match(kRef, e.s)) ok = false;
    if (!ok) p.push_back("exclude must be a list of refs");
  }
  const Json *comps = m.find("components");
  if (comps) {
    if (!is_list(*comps)) p.push_back("components must be a list");
    else {
      std::set<std::string> ids;
      for (size_t i = 0; i < comps->a.size(); i++) {
        const Json &c = comps->a[i];
        std::string w = "components[" + std::to_string(i) + "]";
        if (!is_dict(c)) { p.push_back(w + ": must be an object"); continue; }
        for (const auto &kv : c.o) if (!kComponentKeys.count(kv.first)) p.push_back(w + ": unknown key " + quote_py(kv.first));
        const Json *cid = c.find("id");
        if (!cid || !is_str(*cid) || !match(kName, cid->s)) p.push_back(w + ": bad id " + (cid ? py_repr(*cid) : "None"));
        else if (ids.count(cid->s)) p.push_back(w + ": duplicate component id " + cid->s);
        else ids.insert(cid->s);
        const Json *t = c.find("title");
        if (!t || !is_str(*t) || t->s.empty()) p.push_back(w + ": title is required");
        const Json *d = c.find("description");
        if (d && !is_str(*d)) p.push_back(w + ": description must be a string");
        const Json *df = c.find("default");
        if (df && !is_bool(*df)) p.push_back(w + ": default must be true or false");
        const Json *wh = c.find("when");
        if (wh && (!is_str(*wh) || !match(kWhen, wh->s))) p.push_back(w + ": when must be user, always or hardware:ID");
        const Json *sz = c.find("size_mib");
        if (sz && !(is_int(*sz) && sz->i > 0)) p.push_back(w + ": size_mib must be a positive integer");
        check_arch(c.find("arch"), w, &p);
        check_roots(c.find("roots"), w + ".roots", &p, -1);
      }
    }
  }
  const Json *sigs = m.find("signatures");
  if (sigs) {
    bool ok = is_list(*sigs);
    if (ok) for (const auto &s : sigs->a) if (!is_str(s) || !match(kSignature, s.s)) ok = false;
    if (!ok) p.push_back("signatures must be a list of 'keyname:base64' strings");
  }
  return p;
}

void validate_manifest(const Json &m, const std::string &where) {
  auto problems = manifest_problems(m);
  if (problems.empty()) return;
  if (!where.empty()) for (auto &x : problems) x = where + ": " + x;
  throw ManifestError(problems);
}

Json load_manifest(const std::string &path) {
  Json data;
  try {
    data = Json::parse(read_file(path));
  } catch (const std::exception &e) {
    throw ManifestError(path + ": cannot read: " + e.what());
  }
  validate_manifest(data, path);
  return data;
}

std::string Finder::path(const std::string &name) const {
  for (const auto &d : dirs) {
    std::string p = join(d, name + ".manifest.json");
    if (is_file(p)) return p;
  }
  std::string ds;
  for (size_t i = 0; i < dirs.size(); i++) ds += (i ? ", " : "") + dirs[i];
  throw ManifestError("manifest " + quote_py(name) + " not found in: " + (ds.empty() ? "(no directories)" : ds));
}

Json Finder::get(const std::string &name) const { return load_manifest(path(name)); }

namespace {

Json merged_installer(const std::vector<Json> &order) {
  Json out = jobj();
  for (const auto &m : order) {
    const Json *ins = m.find("installer");
    if (!ins) continue;
    for (const auto &kv : ins->o) {
      if (kv.first == "desktop") {
        const Json *cur = out.find("desktop");
        out.set("desktop", jbool((cur && cur->b) || kv.second.b));
      } else {
        const Json *cur = out.find(kv.first);
        Json v;
        v.type = Json::Int;
        v.i = std::max<int64_t>(cur ? cur->i : 0, kv.second.i);
        out.set(kv.first, v);
      }
    }
  }
  return out;
}

}  // namespace

Json resolve_manifest(const Finder &finder, const std::string &name, const std::string &arch, const std::vector<std::string> *components,
                      const Json *manifest) {
  if (!is_arch(arch)) throw ManifestError("arch must be one of " + arch_list_text());
  std::vector<Json> order;
  std::set<std::string> seen;
  std::function<void(const Json &, std::vector<std::string>)> visit = [&](const Json &m, std::vector<std::string> stack) {
    std::string n = m.at("name").s;
    if (std::find(stack.begin(), stack.end(), n) != stack.end()) {
      stack.push_back(n);
      throw ManifestError("include cycle: " + join_lines(stack, " -> "));
    }
    if (seen.count(n)) return;
    bool supported = false;
    std::string have;
    for (const auto &a : m.at("arches").a) { if (a.s == arch) supported = true; have += (have.empty() ? "" : ", ") + a.s; }
    if (!supported) throw ManifestError("manifest " + n + " does not support " + arch + " (arches: " + have + ")");
    stack.push_back(n);
    if (const Json *inc = m.find("includes")) for (const auto &i : inc->a) visit(finder.get(i.s), stack);
    seen.insert(n);
    order.push_back(m);
  };
  Json top = manifest ? *manifest : finder.get(name);
  validate_manifest(top, is_dict(top) && top.find("name") && is_str(top.at("name")) ? top.at("name").s : "manifest");
  visit(top, {});

  std::vector<std::string> roots;
  std::map<std::string, std::string> origin;
  struct Ref { std::string ref, from, note; };
  std::vector<Ref> build, optional;
  struct CompDef { std::string owner; Json c; };
  std::vector<std::pair<std::string, CompDef>> comp_defs;
  auto find_comp = [&](const std::string &id) -> CompDef * { for (auto &kv : comp_defs) if (kv.first == id) return &kv.second; return nullptr; };
  for (const auto &m : order) {
    if (const Json *opt = m.find("optional"))
      for (const auto &r : opt->a) {
        if (!wants(r.find("arch"), arch)) continue;
        bool dup = false;
        for (const auto &o : optional) if (o.ref == r.at("ref").s) dup = true;
        if (!dup) optional.push_back({r.at("ref").s, m.at("name").s, r.find("note") ? r.at("note").s : ""});
      }
    if (const Json *rs = m.find("roots"))
      for (const auto &r : rs->a)
        if (wants(r.find("arch"), arch) && !origin.count(r.at("ref").s)) { origin[r.at("ref").s] = m.at("name").s; roots.push_back(r.at("ref").s); }
    if (const Json *bd = m.find("build_dependencies"))
      for (const auto &r : bd->a) {
        if (!wants(r.find("arch"), arch)) continue;
        bool dup = false;
        for (const auto &b : build) if (b.ref == r.at("ref").s) dup = true;
        if (!dup) build.push_back({r.at("ref").s, m.at("name").s, ""});
      }
    if (const Json *cs = m.find("components"))
      for (const auto &c : cs->a) {
        const std::string &id = c.at("id").s;
        if (CompDef *old = find_comp(id)) throw ManifestError("component " + id + " is defined by both " + old->owner + " and " + m.at("name").s);
        comp_defs.push_back({id, {m.at("name").s, c}});
      }
    std::set<std::string> removed;
    if (const Json *ex = m.find("exclude")) for (const auto &e : ex->a) removed.insert(e.s);
    roots.erase(std::remove_if(roots.begin(), roots.end(), [&](const std::string &x) { return removed.count(x) > 0; }), roots.end());
  }
  std::vector<std::string> chosen;
  if (!components) {
    for (const auto &kv : comp_defs) {
      const Json *d = kv.second.c.find("default");
      if (d && d->b) chosen.push_back(kv.first);
    }
  } else {
    std::set<std::string> unknown;
    for (const auto &c : *components) if (!find_comp(c)) unknown.insert(c);
    if (!unknown.empty()) {
      std::string names, comp;
      for (const auto &u : unknown) names += (names.empty() ? "" : ", ") + u;
      for (size_t i = 0; i < order.size(); i++) comp += (i ? "+" : "") + order[i].at("name").s;
      throw ManifestError("no component " + names + " in " + comp);
    }
    chosen = *components;
  }
  Json comp_out = jarr();
  for (const auto &kv : comp_defs) {
    const std::string &cid = kv.first;
    const Json &c = kv.second.c;
    bool sel = std::find(chosen.begin(), chosen.end(), cid) != chosen.end() && wants(c.find("arch"), arch);
    Json co = jobj();
    co.set("id", jstr(cid));
    co.set("from", jstr(kv.second.owner));
    co.set("title", jstr(c.at("title").s));
    co.set("description", jstr(c.find("description") ? c.at("description").s : ""));
    co.set("when", jstr(c.find("when") ? c.at("when").s : "user"));
    co.set("default", jbool(c.find("default") && c.at("default").b));
    co.set("selected", jbool(sel));
    Json rr = jarr();
    if (const Json *rs = c.find("roots")) for (const auto &r : rs->a) if (wants(r.find("arch"), arch)) rr.a.push_back(jstr(r.at("ref").s));
    co.set("roots", rr);
    comp_out.a.push_back(co);
    if (sel && c.find("roots"))
      for (const auto &r : c.at("roots").a)
        if (wants(r.find("arch"), arch) && !origin.count(r.at("ref").s)) { origin[r.at("ref").s] = kv.second.owner + ":" + cid; roots.push_back(r.at("ref").s); }
  }
  std::set<std::string> final_exclude;
  if (const Json *ex = top.find("exclude")) for (const auto &e : ex->a) final_exclude.insert(e.s);
  roots.erase(std::remove_if(roots.begin(), roots.end(), [&](const std::string &x) { return final_exclude.count(x) > 0; }), roots.end());
  std::set<std::string> in_roots(roots.begin(), roots.end());
  Json opt_out = jarr(), build_out = jarr(), roots_out = jarr(), incs = jarr();
  for (const auto &o : optional) {
    if (in_roots.count(o.ref)) continue;
    Json x = jobj();
    x.set("ref", jstr(o.ref));
    x.set("from", jstr(o.from));
    x.set("note", jstr(o.note));
    opt_out.a.push_back(x);
  }
  for (const auto &b : build) {
    Json x = jobj();
    x.set("ref", jstr(b.ref));
    x.set("from", jstr(b.from));
    build_out.a.push_back(x);
  }
  for (const auto &r : roots) {
    Json x = jobj();
    x.set("ref", jstr(r));
    x.set("from", jstr(origin[r]));
    roots_out.a.push_back(x);
  }
  for (size_t i = 0; i + 1 < order.size(); i++) {
    Json x = jobj();
    x.set("name", jstr(order[i].at("name").s));
    x.set("version", jstr(order[i].at("version").s));
    x.set("digest", jstr(dnix::manifest_digest(order[i])));
    incs.a.push_back(x);
  }
  Json out = jobj();
  out.set("format", jstr(kResolvedFormat));
  out.set("name", jstr(top.at("name").s));
  out.set("version", jstr(top.at("version").s));
  out.set("arch", jstr(arch));
  out.set("optional", opt_out);
  out.set("manifest", jstr(dnix::manifest_digest(top)));
  out.set("includes", incs);
  out.set("roots", roots_out);
  out.set("components", comp_out);
  out.set("build_dependencies", build_out);
  out.set("installer", merged_installer(order));
  return out;
}

}  // namespace bt
