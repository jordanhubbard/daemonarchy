// SPDX-License-Identifier: BSD-2-Clause
#include "build/closure/manifest.hpp"

#include <algorithm>
#include <functional>
#include <regex>
#include <set>

#include "build/closure/fsutil.hpp"

namespace repo {

const char* const kArches[2] = {"amd64", "aarch64"};

namespace {

const char* const kFormat = "daemonarchy-manifest/1";
const char* const kSuffix = ".manifest.json";

const std::regex& name_re() { static const std::regex r("^[a-z0-9][a-z0-9._-]*$"); return r; }
const std::regex& version_re() { static const std::regex r("^[0-9]+(\\.[0-9]+)*([-+._a-z0-9]*)$"); return r; }
const std::regex& ref_re() {
  static const std::regex r("^(?:bazel:(?://[A-Za-z0-9_./+-]*(?::[A-Za-z0-9_./+=,@-]+)?)|port:[A-Za-z0-9_+.-]+/[A-Za-z0-9_+.@-]+|world:members)$");
  return r;
}
const std::regex& sig_re() { static const std::regex r("^[A-Za-z0-9._-]+:[A-Za-z0-9+/=]+$"); return r; }
const std::regex& when_re() { static const std::regex r("^(?:user|always|hardware:[a-z0-9][a-z0-9._-]*)$"); return r; }

bool is_arch(const std::string& a) { return a == kArches[0] || a == kArches[1]; }
bool match(const std::regex& r, const std::string& s) { return std::regex_match(s, r); }

std::string arches_text() { return std::string(kArches[0]) + ", " + kArches[1]; }

bool is_pos_int(const Json& v) { return v.is_int() && v.as_int() > 0; }

bool arch_list_ok(const Json& v) {
  if (!v.is_array() || v.arr().empty()) return false;
  std::set<std::string> seen;
  for (const Json& a : v.arr()) {
    if (!a.is_string() || !is_arch(a.as_string()) || !seen.insert(a.as_string()).second) return false;
  }
  return true;
}

void check_arch(const Json& v, const std::string& where, std::vector<std::string>* p) {
  if (v.is_null()) return;
  if (!arch_list_ok(v)) p->push_back(where + ": arch must be a non-empty list of " + arches_text());
}

void unknown_keys(const Json& o, const std::set<std::string>& allowed, const std::string& where, std::vector<std::string>* p) {
  for (const auto& kv : o.obj())
    if (!allowed.count(kv.first)) p->push_back((where.empty() ? "" : where + ": ") + "unknown key '" + kv.first + "'");
}

void check_roots(const Json& items, const std::string& where, std::vector<std::string>* p, int want_default /* -1 any */) {
  if (!items.is_array()) {
    p->push_back(where + ": must be a list");
    return;
  }
  std::set<std::pair<std::string, std::string>> seen;
  int i = 0;
  for (const Json& r : items.arr()) {
    std::string w = where + "[" + std::to_string(i++) + "]";
    if (!r.is_object()) {
      p->push_back(w + ": must be an object");
      continue;
    }
    unknown_keys(r, {"ref", "arch", "note", "default"}, w, p);
    const Json& ref = r.get("ref");
    if (!ref.is_string() || !match(ref_re(), ref.as_string())) {
      p->push_back(w + ": bad ref '" + ref.str() + "' (expected bazel:LABEL, port:CATEGORY/NAME or world:members)");
    } else {
      std::string arch = r.get("arch").is_array() ? r.get("arch").dump() : "";
      if (!seen.insert({ref.as_string(), arch}).second) p->push_back(w + ": duplicate ref " + ref.as_string());
    }
    check_arch(r.get("arch"), w, p);
    if (r.has("note") && !r.get("note").is_string()) p->push_back(w + ": note must be a string");
    if (r.has("default")) {
      if (!r.get("default").is_bool()) {
        p->push_back(w + ": default must be true or false");
      } else if (want_default >= 0 && r.get("default").as_bool() != (want_default == 1)) {
        p->push_back(w + ": default is " + (r.get("default").as_bool() ? "true" : "false") + ", but " + where + " holds " +
                     (want_default == 1 ? "default" : "optional") + " entries");
      }
    }
  }
}

bool has_float(const Json& j) {
  if (j.type() == Json::Double) return true;
  if (j.is_array()) {
    for (const Json& e : j.arr())
      if (has_float(e)) return true;
  }
  if (j.is_object()) {
    for (const auto& kv : j.obj())
      if (has_float(kv.second)) return true;
  }
  return false;
}

std::set<std::string> refs_of(const Json& list) {
  std::set<std::string> out;
  if (list.is_array())
    for (const Json& r : list.arr())
      if (r.is_object() && r.get("ref").is_string()) out.insert(r.get("ref").as_string());
  return out;
}

bool wants(const Json& arch, const std::string& a) {
  if (!arch.is_array()) return true;
  for (const Json& x : arch.arr())
    if (x.str() == a) return true;
  return false;
}

}  // namespace

std::vector<std::string> manifest_problems(const Json& m) {
  std::vector<std::string> p;
  if (!m.is_object()) return {"manifest must be a JSON object"};
  if (m.get("format").str("\x01") != kFormat) p.push_back(std::string("format must be '") + kFormat + "'");
  unknown_keys(m, {"format", "name", "version", "title", "description", "default", "arches", "includes", "installer", "roots",
                   "optional", "components", "exclude", "build_dependencies", "signatures"}, "", &p);
  if (!m.get("name").is_string() || !match(name_re(), m.get("name").as_string())) p.push_back("name must match ^[a-z0-9][a-z0-9._-]*$");
  if (!m.get("version").is_string() || !match(version_re(), m.get("version").as_string()))
    p.push_back("version must match ^[0-9]+(\\.[0-9]+)*([-+._a-z0-9]*)$");
  for (const char* k : {"title", "description"})
    if (m.has(k) && !m.get(k).is_string()) p.push_back(std::string(k) + " must be a string");
  if (!m.get("title").is_string() || m.get("title").as_string().empty()) p.push_back("title is required (the installer prompts with it)");
  if (m.has("default") && !m.get("default").is_bool()) p.push_back("default must be true or false");
  if (!arch_list_ok(m.get("arches"))) p.push_back("arches must be a non-empty list of " + arches_text());
  const Json& inc = m.has("includes") ? m.get("includes") : Json(Json::Arr{});
  bool inc_ok = inc.is_array();
  std::set<std::string> inc_seen;
  if (inc_ok)
    for (const Json& i : inc.arr())
      if (!i.is_string() || !match(name_re(), i.as_string()) || !inc_seen.insert(i.as_string()).second) inc_ok = false;
  if (!inc_ok) {
    p.push_back("includes must be a list of distinct manifest names");
  } else if (inc_seen.count(m.get("name").str("\x01"))) {
    p.push_back("a manifest cannot include itself");
  }
  if (m.has("installer")) {
    const Json& ins = m.get("installer");
    if (!ins.is_object()) {
      p.push_back("installer must be an object");
    } else {
      for (const auto& kv : ins.obj())
        if (!std::set<std::string>{"min_disk_gib", "min_ram_mib", "size_mib", "desktop"}.count(kv.first))
          p.push_back("installer: unknown key '" + kv.first + "'");
      for (const char* k : {"min_disk_gib", "min_ram_mib", "size_mib"})
        if (ins.has(k) && !is_pos_int(ins.get(k))) p.push_back(std::string("installer.") + k + " must be a positive integer");
      if (ins.has("desktop") && !ins.get("desktop").is_bool()) p.push_back("installer.desktop must be true or false");
    }
  }
  Json empty_list{Json::Arr{}};
  check_roots(m.has("roots") ? m.get("roots") : empty_list, "roots", &p, 1);
  check_roots(m.has("optional") ? m.get("optional") : empty_list, "optional", &p, 0);
  for (const std::string& ref : refs_of(m.get("roots")))
    if (refs_of(m.get("optional")).count(ref)) p.push_back(ref + " is both a default root and optional");
  check_roots(m.has("build_dependencies") ? m.get("build_dependencies") : empty_list, "build_dependencies", &p, -1);
  if (m.has("exclude")) {
    bool ok = m.get("exclude").is_array();
    if (ok)
      for (const Json& e : m.get("exclude").arr())
        if (!e.is_string() || !match(ref_re(), e.as_string())) ok = false;
    if (!ok) p.push_back("exclude must be a list of refs");
  }
  if (m.has("components")) {
    if (!m.get("components").is_array()) {
      p.push_back("components must be a list");
    } else {
      std::set<std::string> ids;
      int i = 0;
      for (const Json& c : m.get("components").arr()) {
        std::string w = "components[" + std::to_string(i++) + "]";
        if (!c.is_object()) {
          p.push_back(w + ": must be an object");
          continue;
        }
        unknown_keys(c, {"id", "title", "description", "default", "when", "arch", "roots", "size_mib"}, w, &p);
        const Json& cid = c.get("id");
        if (!cid.is_string() || !match(name_re(), cid.as_string())) {
          p.push_back(w + ": bad id '" + cid.str() + "'");
        } else if (!ids.insert(cid.as_string()).second) {
          p.push_back(w + ": duplicate component id " + cid.as_string());
        }
        if (!c.get("title").is_string() || c.get("title").as_string().empty()) p.push_back(w + ": title is required");
        if (c.has("description") && !c.get("description").is_string()) p.push_back(w + ": description must be a string");
        if (c.has("default") && !c.get("default").is_bool()) p.push_back(w + ": default must be true or false");
        if (c.has("when") && (!c.get("when").is_string() || !match(when_re(), c.get("when").as_string())))
          p.push_back(w + ": when must be user, always or hardware:ID");
        if (c.has("size_mib") && !is_pos_int(c.get("size_mib"))) p.push_back(w + ": size_mib must be a positive integer");
        check_arch(c.get("arch"), w, &p);
        check_roots(c.has("roots") ? c.get("roots") : empty_list, w + ".roots", &p, -1);
      }
    }
  }
  if (m.has("signatures")) {
    bool ok = m.get("signatures").is_array();
    if (ok)
      for (const Json& s : m.get("signatures").arr())
        if (!s.is_string() || !match(sig_re(), s.as_string())) ok = false;
    if (!ok) p.push_back("signatures must be a list of 'keyname:base64' strings");
  }
  if (has_float(m)) p.push_back("not canonical JSON (floats and non-JSON values are refused)");
  return p;
}

Json load_manifest(const std::string& path) {
  std::string text;
  if (!read_file(path, &text)) throw ManifestError{{path + ": cannot read: no such file"}};
  Json j;
  std::string err;
  if (!Json::parse(text, &j, &err)) throw ManifestError{{path + ": cannot read: " + err}};
  std::vector<std::string> probs = manifest_problems(j);
  if (!probs.empty()) {
    for (std::string& x : probs) x = path + ": " + x;
    throw ManifestError{probs};
  }
  return j;
}

std::string Finder::path(const std::string& name) const {
  for (const std::string& d : dirs_) {
    std::string p = join(d, name + kSuffix);
    if (is_file(p)) return p;
  }
  std::string where;
  for (const std::string& d : dirs_) where += (where.empty() ? "" : ", ") + d;
  throw ManifestError{{"manifest '" + name + "' not found in: " + (where.empty() ? "(no directories)" : where)}};
}

Json Finder::get(const std::string& name) const { return load_manifest(path(name)); }

std::vector<ResolvedRoot> resolve_roots(const Finder& finder, const std::string& name, const std::string& arch) {
  if (!is_arch(arch)) throw ManifestError{{"arch must be one of " + arches_text()}};
  std::vector<Json> order;
  std::set<std::string> seen;
  std::function<void(const Json&, std::vector<std::string>)> visit = [&](const Json& m, std::vector<std::string> stack) {
    std::string n = m.get("name").as_string();
    if (std::find(stack.begin(), stack.end(), n) != stack.end()) {
      std::string chain;
      for (const std::string& s : stack) chain += s + " -> ";
      throw ManifestError{{"include cycle: " + chain + n}};
    }
    if (seen.count(n)) return;
    if (!wants(m.get("arches"), arch)) throw ManifestError{{"manifest " + n + " does not support " + arch}};
    stack.push_back(n);
    for (const Json& i : m.get("includes").arr()) visit(finder.get(i.as_string()), stack);
    seen.insert(n);
    order.push_back(m);
  };
  Json top = finder.get(name);
  visit(top, {});
  std::vector<std::string> roots;
  std::map<std::string, std::string> origin;
  std::vector<std::pair<std::string, std::pair<std::string, Json>>> comps;  // id -> (owner, component), in definition order
  for (const Json& m : order) {
    for (const Json& r : m.get("roots").arr()) {
      if (wants(r.get("arch"), arch) && !origin.count(r.get("ref").as_string())) {
        origin[r.get("ref").as_string()] = m.get("name").as_string();
        roots.push_back(r.get("ref").as_string());
      }
    }
    for (const Json& c : m.get("components").arr()) {
      for (const auto& d : comps)
        if (d.first == c.get("id").as_string())
          throw ManifestError{{"component " + d.first + " is defined by both " + d.second.first + " and " + m.get("name").as_string()}};
      comps.push_back({c.get("id").as_string(), {m.get("name").as_string(), c}});
    }
    std::set<std::string> removed;
    for (const Json& e : m.get("exclude").arr()) removed.insert(e.as_string());
    roots.erase(std::remove_if(roots.begin(), roots.end(), [&](const std::string& x) { return removed.count(x) != 0; }), roots.end());
  }
  for (const auto& d : comps) {
    const Json& c = d.second.second;
    if (!c.get("default").as_bool(false) || !wants(c.get("arch"), arch)) continue;
    for (const Json& r : c.get("roots").arr()) {
      if (wants(r.get("arch"), arch) && !origin.count(r.get("ref").as_string())) {
        origin[r.get("ref").as_string()] = d.second.first + ":" + d.first;
        roots.push_back(r.get("ref").as_string());
      }
    }
  }
  std::set<std::string> final_exclude;
  for (const Json& e : top.get("exclude").arr()) final_exclude.insert(e.as_string());
  std::vector<ResolvedRoot> out;
  for (const std::string& r : roots)
    if (!final_exclude.count(r)) out.push_back({r, origin[r]});
  return out;
}

}  // namespace repo
