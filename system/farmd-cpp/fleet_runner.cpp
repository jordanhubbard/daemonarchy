// SPDX-License-Identifier: BSD-2-Clause
#include "fleet_runner.hpp"

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <ctime>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>

#include "config_file.hpp"
#include "farm_exec.hpp"

namespace farmd {
namespace {

const char* const kInvSchema = "daemonarchy-runners@1";
const char* const kProvSchema = "daemonarchy-runner-provider@1";
const char* const kNameChars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_.-";

enum { kOk = 0, kError = 1, kUsage = 2, kUnreachable = 4, kNotFound = 5 };

std::string trim(std::string s) {
  while (!s.empty() && isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
  size_t i = 0;
  while (i < s.size() && isspace(static_cast<unsigned char>(s[i]))) i++;
  return s.substr(i);
}
std::string tail(const std::string& s, size_t n) { return s.size() > n ? "..." + s.substr(s.size() - n) : s; }
std::string home() { const char* h = getenv("HOME"); return h ? h : ""; }
bool valid_name(const std::string& n) { return !n.empty() && n.size() <= 48 && n.find_first_not_of(kNameChars) == std::string::npos; }
bool valid_value(const std::string& v) { return v.size() <= 200 && v.find_first_not_of(std::string(kNameChars) + ":/@+=,") == std::string::npos; }
bool valid_abi(const std::string& a) { return a == "amd64" || a == "aarch64" || a == "armv7" || a == "riscv64"; }
std::string canon_abi(std::string a) {
  if (a == "x86_64" || a == "x86-64") return "amd64";
  if (a == "arm64") return "aarch64";
  return a;
}
std::string join_cmd(const std::vector<std::string>& av) {
  std::string s;
  for (const auto& a : av) s += (s.empty() ? "" : " ") + sh_quote(a);
  return s;
}
std::string iso(long long t) {
  time_t tt = static_cast<time_t>(t);
  struct tm tmv;
  gmtime_r(&tt, &tmv);
  char b[32];
  strftime(b, sizeof b, "%Y-%m-%dT%H:%M:%SZ", &tmv);
  return b;
}
long long to_ll(const std::string& s, bool* ok = nullptr) {
  char* e = nullptr;
  long long v = strtoll(s.c_str(), &e, 10);
  if (ok) *ok = !s.empty() && e && !*e && v >= 0;
  return v;
}

bool mkdir_p(const std::string& dir) {
  for (size_t p = 1; (p = dir.find('/', p)) != std::string::npos; p++) mkdir(dir.substr(0, p).c_str(), 0700);
  return mkdir(dir.c_str(), 0700) == 0 || errno == EEXIST;
}
bool write_json_atomic(const std::string& path, const Json& j, std::string* err) {
  size_t sl = path.rfind('/');
  if (sl != std::string::npos && sl > 0) mkdir_p(path.substr(0, sl));
  std::string tmp = path + ".tmp." + std::to_string(getpid()), body = j.dump() + "\n";
  int fd = open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
  if (fd < 0 || write(fd, body.data(), body.size()) != static_cast<ssize_t>(body.size())) {
    if (fd >= 0) close(fd);
    unlink(tmp.c_str());
    *err = "cannot write " + path;
    return false;
  }
  close(fd);
  if (rename(tmp.c_str(), path.c_str()) != 0) { unlink(tmp.c_str()); *err = "cannot replace " + path; return false; }
  return true;
}
bool is_lua(const std::string& p) { return p.size() > 4 && p.compare(p.size() - 4, 4, ".lua") == 0; }

// ---- argument parsing ----
struct Opts {
  std::map<std::string, std::vector<std::string>> kv;
  std::set<std::string> flags;
  std::vector<std::string> pos;
  std::string bad;
  bool has(const std::string& k) const { return kv.count(k) != 0 || flags.count(k) != 0; }
  std::string get(const std::string& k, const std::string& d = "") const { auto it = kv.find(k); return it == kv.end() ? d : it->second.back(); }
  const std::vector<std::string>& all(const std::string& k) const { static const std::vector<std::string> e; auto it = kv.find(k); return it == kv.end() ? e : it->second; }
};
Opts parse_opts(const std::vector<std::string>& args) {
  static const std::set<std::string> bools = {"dry-run", "json", "no-bootstrap", "no-register", "rc", "force", "no-history"};
  Opts o;
  for (size_t i = 0; i < args.size(); i++) {
    const std::string& a = args[i];
    if (a.rfind("--", 0) != 0 || a.size() < 3) { o.pos.push_back(a); continue; }
    std::string k = a.substr(2), v;
    size_t eq = k.find('=');
    if (eq != std::string::npos) { v = k.substr(eq + 1); k = k.substr(0, eq); o.kv[k].push_back(v); continue; }
    if (bools.count(k)) { o.flags.insert(k); continue; }
    if (i + 1 >= args.size()) { o.bad = a + " needs a value"; return o; }
    o.kv[k].push_back(args[++i]);
  }
  return o;
}

// ---- the process runner with dry-run ----
struct Ctx {
  RunnerEnv& env;
  std::string inv_path, farm_path, registry_path;
  Json inv;                      // the inventory document
  long long now() const { return env.now ? env.now() : static_cast<long long>(time(nullptr)); }
  void say(const std::string& s) { env.out += s + "\n"; }
  void warn(const std::string& s) { env.err += "farmctl: " + s + "\n"; }
  Proc run(const std::vector<std::string>& argv, const std::string& input = "", int timeout = 0) {
    if (env.dry_run) { say("would run: " + join_cmd(argv)); Proc p; p.code = 0; p.started = true; return p; }
    return env.run ? env.run(argv, input, timeout) : run_argv(argv, input, timeout);
  }
};

bool load_json(const std::string& path, Json* out, std::string* err, bool must_exist) {
  if (access(path.c_str(), F_OK) != 0) {
    if (must_exist) { *err = path + ": no such file"; return false; }
    *out = Json::object();
    return true;
  }
  if (!load_config_file(path, out, err)) return false;
  if (!out->is_object()) { *err = path + ": not an object"; return false; }
  return true;
}

bool load_inventory(Ctx& c, std::string* err) {
  if (!load_json(c.inv_path, &c.inv, err, false)) return false;
  if (!c.inv.has("schema")) c.inv["schema"] = kInvSchema;
  if (!c.inv.get("runners").is_array()) c.inv["runners"] = Json::array();
  return true;
}
// Inventories are plain JSON files, written back as JSON; a Lua inventory is read-only here.
bool save_inventory(Ctx& c, std::string* err) {
  if (c.env.dry_run) return true;
  if (is_lua(c.inv_path)) { *err = c.inv_path + " is a Lua inventory: edit it by hand (this command writes JSON)"; return false; }
  if (!c.inv.has("inventory_id")) {
    char b[48];
    snprintf(b, sizeof b, "inv-%llx-%x", static_cast<unsigned long long>(c.now()), static_cast<unsigned>(getpid()));
    c.inv["inventory_id"] = b;
  }
  return write_json_atomic(c.inv_path, c.inv, err);
}
Json* find_runner(Ctx& c, const std::string& name) {
  for (auto& r : c.inv["runners"].arr()) if (r.get("name").str() == name) return &r;
  return nullptr;
}
std::string inventory_id(Ctx& c) {
  if (!c.inv.has("inventory_id")) {
    char b[48];
    snprintf(b, sizeof b, "inv-%llx-%x", static_cast<unsigned long long>(c.now()), static_cast<unsigned>(getpid()));
    c.inv["inventory_id"] = b;
  }
  return c.inv.get("inventory_id").str();
}
void mark_step(Json* r, const std::string& step) {
  Json& s = (*r)["steps"];
  if (!s.is_array()) s = Json::array();
  for (const auto& x : s.arr()) if (x.str() == step) return;
  s.push(step);
}
bool step_done(const Json& r, const std::string& step) {
  for (const auto& x : r.get("steps").arr()) if (x.str() == step) return true;
  return false;
}
void unmark_steps(Json* r, const std::set<std::string>& drop) {
  Json n = Json::array();
  for (const auto& x : r->get("steps").arr()) if (!drop.count(x.str())) n.push(x);
  (*r)["steps"] = n;
}

std::vector<std::string> strings_of(const Json& a) {
  std::vector<std::string> v;
  for (const auto& x : a.arr()) v.push_back(x.str());
  return v;
}

}  // namespace

// ================= placeholders =================
bool render_tokens(const std::vector<std::string>& tpl, const std::map<std::string, std::string>& vars, std::vector<std::string>* out, std::string* err) {
  out->clear();
  for (const auto& t : tpl) {
    std::string r;
    for (size_t i = 0; i < t.size(); i++) {
      char ch = t[i];
      if (ch == '{' && i + 1 < t.size() && t[i + 1] == '{') { r += '{'; i++; }
      else if (ch == '}' && i + 1 < t.size() && t[i + 1] == '}') { r += '}'; i++; }
      else if (ch == '{') {
        size_t e = t.find('}', i);
        if (e == std::string::npos) { *err = "unclosed { in \"" + t + "\""; return false; }
        std::string k = t.substr(i + 1, e - i - 1);
        auto it = vars.find(k);
        if (it == vars.end()) { *err = "unknown placeholder {" + k + "} in \"" + t + "\""; return false; }
        r += it->second;
        i = e;
      } else r += ch;
    }
    out->push_back(r);
  }
  return true;
}

std::vector<std::string> runner_ssh_argv(const Json& r) {
  if (r.get("ssh_argv").is_array() && !r.get("ssh_argv").arr().empty()) return strings_of(r.get("ssh_argv"));
  const Json& s = r.get("ssh");
  std::vector<std::string> av = {"ssh", "-o", "BatchMode=yes"};
  if (!s.get("jump").str().empty()) { av.push_back("-J"); av.push_back(s.get("jump").str()); }
  if (s.get("port").as_int() > 0) { av.push_back("-p"); av.push_back(std::to_string(s.get("port").as_int())); }
  if (!s.get("key").str().empty()) { av.push_back("-i"); av.push_back(s.get("key").str()); }
  for (const auto& o : s.get("options").arr()) { av.push_back("-o"); av.push_back(o.str()); }
  std::string host = s.get("host").str();
  av.push_back(s.get("user").str().empty() ? host : s.get("user").str() + "@" + host);
  return av;
}

// ================= sizing =================
namespace {

struct Hist { double mem_peak = 0, disk_used_gb = 0, lost = 0; int files = 0; };

bool read_capped(const std::string& p, std::string* out) {
  struct stat st;
  if (stat(p.c_str(), &st) != 0 || st.st_size > (64ll << 20)) return false;
  std::ifstream f(p, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  *out = ss.str();
  return true;
}
std::vector<std::string> list_dir(const std::string& d) {
  std::vector<std::string> v;
  DIR* dp = opendir(d.c_str());
  if (!dp) return v;
  while (auto* e = readdir(dp)) if (e->d_name[0] != '.') v.push_back(e->d_name);
  closedir(dp);
  std::sort(v.begin(), v.end());
  return v;
}
// Peak memory utilization, peak disk used and lost tasks from the newest runs' scraped metrics of workers of this ABI.
Hist scan_history(const std::string& dir, const std::string& abi) {
  Hist h;
  std::vector<std::string> runs = list_dir(dir);
  std::reverse(runs.begin(), runs.end());
  int used_runs = 0;
  std::string prefix = abi == "aarch64" ? "arm64" : abi;
  for (const auto& run : runs) {
    std::string md = dir + "/" + run + "/metrics";
    std::vector<std::string> files = list_dir(md);
    bool any = false;
    for (const auto& f : files) {
      if (f.size() < 6 || f.compare(f.size() - 5, 5, ".prom") != 0) continue;
      if (f.rfind(prefix + "-", 0) != 0 && f.rfind(abi + "-", 0) != 0) continue;
      std::string body;
      if (!read_capped(md + "/" + f, &body)) continue;
      any = true;
      h.files++;
      std::istringstream in(body);
      std::string ln;
      while (std::getline(in, ln)) {
        size_t sp = ln.rfind(' ');
        if (ln.empty() || ln[0] == '#' || sp == std::string::npos) continue;
        double v = atof(ln.c_str() + sp + 1);
        if (ln.rfind("farmd_utilization{resource=\"mem\"}", 0) == 0) h.mem_peak = std::max(h.mem_peak, v);
        else if (ln.rfind("farmd_disk_bytes{kind=\"used\"}", 0) == 0) h.disk_used_gb = std::max(h.disk_used_gb, v / 1e9);
        else if (ln.rfind("farmd_tasks_lost_total", 0) == 0) h.lost = std::max(h.lost, v);
      }
    }
    if (any && ++used_runs >= 12) break;
  }
  return h;
}
long long round_up(double v, long long step) { return static_cast<long long>(std::ceil(v / static_cast<double>(step))) * step; }

}  // namespace

Sizing plan_sizing(const std::string& abi_in, const std::string& workload, long long cpus_hint, const std::string& history_dir) {
  std::string abi = canon_abi(abi_in);
  Sizing s;
  bool big = workload == "world" || workload == "chromium";
  if (big) {
    // Measured: 24 vCPU / 48 GiB / 400 GB runs the amd64 chromium and world builds; aarch64 VMs of ~6 CPU / 11 GiB were too small and
    // fragile on disk, so aarch64 starts from two thirds of the amd64 size.
    if (abi == "amd64") { s.cpus = 24; s.mem_gib = 48; s.disk_gb = 400; s.notes.push_back("amd64 world/chromium: 24 vCPU, 48 GiB, 400 GB measured to work"); }
    else { s.cpus = 16; s.mem_gib = 32; s.disk_gb = 300; s.notes.push_back(abi + " world/chromium: 16 vCPU, 32 GiB, 300 GB (6 CPU / 11 GiB VMs were too small and disk-fragile)"); }
    if (cpus_hint > 0) { s.cpus = cpus_hint; s.notes.push_back("cpus fixed by --cpus"); }
    s.jobs = s.cpus;
    long long by_mem = s.mem_gib / 2;
    if (s.jobs > by_mem) s.jobs = by_mem;
  } else if (workload == "ports") {
    s.cpus = cpus_hint > 0 ? cpus_hint : 8;
    s.mem_gib = 2 * s.cpus + 4;
    s.disk_gb = 150;
    s.jobs = s.cpus;
    s.notes.push_back("ports: about 2 GiB per job, plus 4 GiB for the system and ccache");
  } else {
    s.cpus = cpus_hint > 0 ? cpus_hint : 4;
    s.mem_gib = std::max<long long>(8, 2 * s.cpus);
    s.disk_gb = 80;
    s.jobs = std::max<long long>(1, s.cpus / 2);
    s.notes.push_back(workload == "test" ? "test: a small runner, two CPUs per Bazel test job" : "general purpose runner");
  }
  if (!history_dir.empty()) {
    Hist h = scan_history(history_dir, abi);
    if (h.files > 0) {
      char b[160];
      snprintf(b, sizeof b, "history (%d scrape files, %s): peak memory %.0f%%, peak disk used %.0f GB, %.0f lost tasks", h.files, abi.c_str(),
               h.mem_peak * 100, h.disk_used_gb, h.lost);
      s.notes.push_back(b);
      if (h.mem_peak >= 0.85) { s.mem_gib = round_up(static_cast<double>(s.mem_gib) * 1.5, 4); s.notes.push_back("memory peaked at or above 85%: +50% memory"); }
      if (big && h.disk_used_gb * 1.2 > static_cast<double>(s.disk_gb)) {
        s.disk_gb = round_up(h.disk_used_gb * 1.2, 50);
        s.notes.push_back("observed disk use plus 20% headroom exceeds the baseline: disk raised");
      }
      if (h.lost > 0) s.notes.push_back("tasks were lost in earlier runs: prefer fewer jobs per runner (--maxrun) over a smaller runner");
    } else s.notes.push_back("no usable history under " + history_dir + ": measured baseline only");
  }
  return s;
}

namespace {

// ================= provider specs =================
struct Step { std::vector<std::string> argv; bool ignore_failure = false; };

bool load_provider(Ctx& c, const std::string& ref, Json* spec, std::string* err) {
  std::vector<std::string> tries;
  if (ref.find('/') != std::string::npos || ref.find('.') != std::string::npos) tries.push_back(ref);
  else for (const char* ext : {".json", ".lua"}) tries.push_back(c.env.providers_dir + "/" + ref + ext);
  for (const auto& p : tries) {
    if (access(p.c_str(), R_OK) != 0) continue;
    if (!load_config_file(p, spec, err)) return false;
    if (spec->get("schema").str() != kProvSchema) { *err = p + ": schema must be " + kProvSchema; return false; }
    if (!spec->has("name")) (*spec)["name"] = ref;
    return true;
  }
  *err = "no provider spec \"" + ref + "\" (looked in " + c.env.providers_dir + "; pass a file path to use another)";
  return false;
}

// A command is an argv array, an object {argv, ignore_failure}, or an array of those (steps run in order).
bool steps_of(const Json& v, const std::map<std::string, std::string>& vars, std::vector<Step>* out, std::string* err) {
  out->clear();
  if (v.is_null()) return true;
  if (!v.is_array() || v.arr().empty()) { *err = "a command must be an argument array or a list of them"; return false; }
  std::vector<Json> items;
  if (v.arr()[0].is_string()) items.push_back(v); else items = v.arr();
  for (const auto& it : items) {
    Step st;
    const Json& a = it.is_object() ? it.get("argv") : it;
    st.ignore_failure = it.is_object() && it.get("ignore_failure").as_bool();
    if (!a.is_array() || a.arr().empty()) { *err = "a command step needs a non-empty argv array"; return false; }
    for (const auto& x : a.arr()) if (!x.is_string()) { *err = "command tokens must be strings"; return false; }
    if (!render_tokens(strings_of(a), vars, &st.argv, err)) return false;
    out->push_back(st);
  }
  return true;
}

std::map<std::string, std::string> vars_for(const Json& r, const Json& spec, const std::string& host_name) {
  std::map<std::string, std::string> v;
  for (const auto& kv : spec.get("vars").obj()) v[kv.first] = kv.second.str();
  for (const auto& kv : r.get("vars").obj()) v[kv.first] = kv.second.str();
  long long mem = r.get("mem_gib").as_int();
  v["name"] = r.get("name").str();
  v["id"] = r.get("instance_id").str().empty() ? r.get("name").str() : r.get("instance_id").str();
  v["abi"] = r.get("abi").str();
  v["cpus"] = std::to_string(r.get("cpus").as_int());
  v["mem_gib"] = std::to_string(mem);
  v["mem_mib"] = std::to_string(mem * 1024);
  v["disk_gb"] = std::to_string(r.get("disk_gb").as_int());
  v["image"] = r.get("image").str().empty() ? spec.get("image").str() : r.get("image").str();
  v["host"] = host_name;
  v["workload"] = r.get("workload").str();
  v["farmd_port"] = std::to_string(r.get("farmd_port").as_int());
  v["ssh_port"] = std::to_string(r.get("farmd_port").as_int() + 5000);
  return v;
}

// Pulls a value out of JSON by a dotted path; array elements by number.
bool json_path(const Json& j, const std::string& path, std::string* out) {
  const Json* cur = &j;
  size_t i = 0;
  while (i <= path.size()) {
    size_t d = path.find('.', i);
    std::string k = path.substr(i, d == std::string::npos ? std::string::npos : d - i);
    if (cur->is_array()) { size_t idx = static_cast<size_t>(atoll(k.c_str())); if (idx >= cur->arr().size()) return false; cur = &cur->arr()[idx]; }
    else if (cur->is_object() && cur->has(k)) cur = &cur->get(k);
    else return false;
    if (d == std::string::npos) break;
    i = d + 1;
  }
  if (cur->is_string()) *out = cur->as_string();
  else if (cur->is_int()) *out = std::to_string(cur->as_int());
  else return false;
  return true;
}
Json parse_info(const std::string& text) {
  Json j;
  std::string e;
  if (Json::parse(trim(text), &j, &e) && (j.is_object() || j.is_array())) return j;
  Json o = Json::object();
  std::istringstream in(text);
  std::string ln;
  while (std::getline(in, ln)) {
    size_t p = ln.find_first_of("=:");
    if (p == std::string::npos) continue;
    o[trim(ln.substr(0, p))] = trim(ln.substr(p + 1));
  }
  return o;
}

std::string instance_id_from(const Json& spec, const std::string& out, const std::string& dflt) {
  std::string how = spec.get("id_from").str("none"), v;
  if (how == "trim") v = trim(out);
  else if (how.rfind("json:", 0) == 0) { Json j = parse_info(out); json_path(j, how.substr(5), &v); }
  else if (how.rfind("regex:", 0) == 0) {
    try { std::smatch m; std::regex re(how.substr(6)); if (std::regex_search(out, m, re) && m.size() > 1) v = m[1].str(); } catch (const std::regex_error&) {}
  }
  v = trim(v);
  return v.empty() || !valid_value(v) ? dflt : v;
}

// ================= farm config and registry =================
bool register_runner(Ctx& c, Json* r, std::string* err) {
  std::string fp = c.farm_path;
  if (is_lua(fp)) { *err = fp + " is Lua: edit it by hand (registration writes JSON)"; return false; }
  Json cfg;
  if (!load_json(fp, &cfg, err, false)) return false;
  if (!cfg.has("workdir")) cfg["workdir"] = "~/bz/farm";
  if (!cfg.has("out_root")) cfg["out_root"] = "~/bz/farm-out";
  Json list = Json::array();
  for (const auto& w : cfg.get("workers").arr()) if (w.get("name").str() != r->get("name").str()) list.push(w);
  Json w = Json::object();
  w["name"] = r->get("name");
  w["abi"] = r->get("abi");
  w["cpus"] = r->get("cpus");
  w["jobs"] = r->get("jobs").as_int() > 0 ? r->get("jobs") : r->get("cpus");
  if (r->get("mem_gib").as_int() > 0) w["mem_gib"] = r->get("mem_gib");
  // The control endpoint is the runner's own URL (physical hosts, bridged VMs). Only an unbridged VM has none: it falls back to a
  // loopback tunnel end that `fleet monitor` keeps up.
  w["farmd"] = !r->get("farmd_url").str().empty() ? r->get("farmd_url").str() : "http://127.0.0.1:" + std::to_string(r->get("farmd_port").as_int());
  Json ssh = Json::array();
  for (const auto& a : runner_ssh_argv(*r)) ssh.push(a);
  w["ssh"] = ssh;
  if (!r->get("cache_url").str().empty()) w["cache_url"] = r->get("cache_url");
  if (!r->get("store_url").str().empty()) w["store_url"] = r->get("store_url");
  w["runner"] = r->get("name");   // the inventory entry this worker came from
  list.push(w);
  cfg["workers"] = list;
  if (!c.env.dry_run && !write_json_atomic(fp, cfg, err)) return false;
  if (c.env.dry_run) c.say("would register " + r->get("name").str() + " in " + fp);
  // The fleet registry (JSON) takes the tunnel end as well, when there is one.
  std::string rp = c.registry_path;
  if (!rp.empty() && !is_lua(rp) && access(rp.c_str(), F_OK) == 0 && !c.env.dry_run) {
    Json reg;
    if (load_json(rp, &reg, err, true)) {
      Json wl = Json::array();
      for (const auto& e : reg.get("workers").arr()) if (e.get("name").str() != r->get("name").str()) wl.push(e);
      Json e = Json::object();
      e["name"] = r->get("name");
      e["endpoint"] = w.get("farmd");
      wl.push(e);
      reg["workers"] = wl;
      if (!write_json_atomic(rp, reg, err)) return false;
    } else return false;
  }
  (*r)["registered"] = true;
  mark_step(r, "register");
  return true;
}
bool unregister_runner(Ctx& c, const std::string& name, std::string* err) {
  for (const std::string& path : {c.farm_path, c.registry_path}) {
    if (path.empty() || access(path.c_str(), F_OK) != 0) continue;
    if (is_lua(path)) { c.warn(path + " is Lua: remove " + name + " by hand"); continue; }
    Json cfg;
    if (!load_json(path, &cfg, err, true)) return false;
    Json list = Json::array();
    bool had = false;
    for (const auto& w : cfg.get("workers").arr()) { if (w.get("name").str() == name) had = true; else list.push(w); }
    if (!had) continue;
    cfg["workers"] = list;
    if (c.env.dry_run) { c.say("would remove " + name + " from " + path); continue; }
    if (!write_json_atomic(path, cfg, err)) return false;
  }
  return true;
}

// ================= remote probes =================
const char* const kProbe =
    "echo os=$(uname -s); echo machine=$(uname -m); "
    "echo ncpu=$(sysctl -n hw.ncpu 2>/dev/null || nproc); "
    "echo mem_bytes=$(sysctl -n hw.physmem 2>/dev/null || awk '/MemTotal/{print $2*1024}' /proc/meminfo); "
    "echo disk_kb=$(df -k \"$HOME\" | awk 'NR==2{print $2}'); "
    "if \"$HOME/farmd/bin/farmctl\" --endpoint http://127.0.0.1:7391 status >/dev/null 2>&1; then echo farmd=up; else echo farmd=down; fi";
const char* const kDrain = "\"$HOME/farmd/bin/farmctl\" --endpoint http://127.0.0.1:7391 ";

struct Probe { bool reachable = false, farmd_up = false; std::string os, machine, abi, error; long long ncpu = 0, mem_gib = 0, disk_gb = 0; };
Probe probe(Ctx& c, const Json& r) {
  Probe p;
  Proc x = c.run([&] { auto av = runner_ssh_argv(r); av.push_back(kProbe); return av; }(), "", 60);
  if (c.env.dry_run) { p.reachable = true; return p; }
  if (x.code != 0) { p.error = "ssh failed (exit " + std::to_string(x.code) + "): " + tail(trim(x.err), 200); return p; }
  p.reachable = true;
  Json kv = parse_info(x.out);
  p.os = kv.get("os").str();
  p.machine = kv.get("machine").str();
  p.abi = canon_abi(p.machine);
  p.ncpu = atoll(kv.get("ncpu").str().c_str());
  p.mem_gib = static_cast<long long>(std::llround(atof(kv.get("mem_bytes").str().c_str()) / 1073741824.0));
  p.disk_gb = static_cast<long long>(atof(kv.get("disk_kb").str().c_str()) * 1024 / 1e9);
  p.farmd_up = kv.get("farmd").str() == "up";
  return p;
}

// ================= runner record rendering =================
std::string row(const Json& r) {
  char b[400];
  snprintf(b, sizeof b, "%-18s %-7s %-8s %4lld %5lld %6lld  %-11s %-14s %s", r.get("name").str().c_str(), r.get("kind").str().c_str(), r.get("abi").str().c_str(),
           r.get("cpus").as_int(), r.get("mem_gib").as_int(), r.get("disk_gb").as_int(), r.get("state").str().c_str(),
           r.get("provider").str("-").c_str(), r.get("registered").as_bool() ? ("port " + std::to_string(r.get("farmd_port").as_int())).c_str() : "unregistered");
  return b;
}
long long next_port(Ctx& c) {
  long long base = c.inv.get("port_base").as_int(17391);
  std::set<long long> used;
  for (const auto& r : c.inv.get("runners").arr()) used.insert(r.get("farmd_port").as_int());
  while (used.count(base)) base++;
  return base;
}

// Fills ssh/cpus/mem/jobs etc. on R from options (add and update).
bool apply_fields(const Opts& o, Json* r, std::string* err) {
  auto num = [&](const char* opt, const char* key, long long lo, long long hi) {
    if (!o.has(opt)) return true;
    bool ok;
    long long v = to_ll(o.get(opt), &ok);
    if (!ok || v < lo || v > hi) { *err = std::string("--") + opt + " must be a number from " + std::to_string(lo) + " to " + std::to_string(hi); return false; }
    (*r)[key] = v;
    return true;
  };
  if (!num("cpus", "cpus", 1, 4096) || !num("mem-gib", "mem_gib", 1, 65536) || !num("mem", "mem_gib", 1, 65536) || !num("disk-gb", "disk_gb", 1, 1000000) ||
      !num("disk", "disk_gb", 1, 1000000) || !num("maxrun", "jobs", 1, 4096) || !num("farmd-port", "farmd_port", 1024, 65535))
    return false;
  if (o.has("abi")) {
    std::string a = canon_abi(o.get("abi"));
    if (!valid_abi(a)) { *err = "--abi must be amd64, aarch64, armv7 or riscv64"; return false; }
    (*r)["abi"] = a;
  }
  Json& s = (*r)["ssh"];
  if (!s.is_object()) s = Json::object();
  for (const char* k : {"host", "user", "jump", "key"}) {
    if (!o.has(k)) continue;
    std::string v = o.get(k);
    if (v.find_first_of(" \t\n'\"`$;&|<>\\") != std::string::npos || v.empty()) { *err = std::string("--") + k + " has characters ssh arguments never need"; return false; }
    s[k] = v;
  }
  if (o.has("farmd-url")) {
    std::string v = o.get("farmd-url");
    if (v.rfind("http://", 0) != 0 && v.rfind("https://", 0) != 0) { *err = "--farmd-url must be an http(s) URL such as http://host.local:7391"; return false; }
    if (v.find_first_of(" \t\n'\"`$;&|<>\\") != std::string::npos) { *err = "--farmd-url has characters a URL never needs"; return false; }
    (*r)["farmd_url"] = v;
  }
  if (o.has("port")) { bool ok; long long v = to_ll(o.get("port"), &ok); if (!ok || v < 1 || v > 65535) { *err = "--port must be 1-65535"; return false; } s["port"] = v; }
  if (!o.all("ssh-arg").empty()) { Json a = Json::array(); for (const auto& x : o.all("ssh-arg")) a.push(x); (*r)["ssh_argv"] = a; }
  for (const char* k : {"cache-url", "store-url"}) if (o.has(k)) {
    std::string v = o.get(k);
    if (!v.empty() && v.rfind("http", 0) != 0 && v.rfind("s3://", 0) != 0) { *err = std::string("--") + k + " must be an http(s) or s3 URL"; return false; }
    (*r)[std::string(k) == "cache-url" ? "cache_url" : "store_url"] = v;
  }
  for (const auto& l : o.all("label")) {
    size_t eq = l.find('=');
    if (eq == std::string::npos || !valid_value(l)) { *err = "--label needs KEY=VALUE"; return false; }
    (*r)["labels"][l.substr(0, eq)] = l.substr(eq + 1);
  }
  return true;
}

// ================= subcommands =================
int cmd_plan(Ctx& c, const Opts& o) {
  std::string abi = canon_abi(o.get("abi", "amd64"));
  if (!valid_abi(abi)) { c.warn("plan: --abi must be amd64 or aarch64"); return kUsage; }
  std::string wl = o.get("workload", "world");
  if (wl != "world" && wl != "chromium" && wl != "ports" && wl != "test" && wl != "general") { c.warn("plan: --workload is world, chromium, ports, test or general"); return kUsage; }
  long long cpus = o.has("cpus") ? to_ll(o.get("cpus")) : 0;
  Sizing s = plan_sizing(abi, wl, cpus, o.has("no-history") ? "" : c.env.history_dir);
  if (c.env.json) {
    Json j = Json::object();
    j["abi"] = abi; j["workload"] = wl; j["cpus"] = s.cpus; j["mem_gib"] = s.mem_gib; j["disk_gb"] = s.disk_gb; j["jobs"] = s.jobs;
    Json n = Json::array();
    for (const auto& x : s.notes) n.push(x);
    j["notes"] = n;
    c.say(j.dump());
  } else {
    c.say("abi " + abi + "  workload " + wl + "\n  --cpus " + std::to_string(s.cpus) + " --mem-gib " + std::to_string(s.mem_gib) + " --disk-gb " + std::to_string(s.disk_gb) +
          "  (farmd max_running " + std::to_string(s.jobs) + ")");
    for (const auto& x : s.notes) c.say("  - " + x);
  }
  return kOk;
}

int cmd_list(Ctx& c) {
  const auto& rs = c.inv.get("runners").arr();
  if (c.env.json) { Json j = Json::object(); j["runners"] = c.inv.get("runners"); c.say(j.dump()); return kOk; }
  if (rs.empty()) { c.say("no runners in " + c.inv_path); return kOk; }
  c.say("NAME               KIND    ABI      CPUS   MEM   DISK  STATE       PROVIDER       FARM");
  for (const auto& r : rs) c.say(row(r));
  return kOk;
}

int cmd_show(Ctx& c, const Opts& o) {
  if (o.pos.size() != 1) { c.warn("usage: farmctl fleet runner show NAME"); return kUsage; }
  Json* r = find_runner(c, o.pos[0]);
  if (!r) { c.warn("no runner named " + o.pos[0]); return kNotFound; }
  c.say(r->dump());
  return kOk;
}

int cmd_add(Ctx& c, const Opts& o) {
  std::string err;
  if (o.pos.size() != 1 || !valid_name(o.pos[0])) { c.warn("usage: farmctl fleet runner add NAME (--host H | --ssh-arg ARG...) --abi A [--user U --port P --key PATH --jump J --cpus N --mem-gib N --disk-gb N --farmd-url U --cache-url U --store-url U --label K=V]"); return kUsage; }
  if (find_runner(c, o.pos[0])) { c.warn(o.pos[0] + " is already in the inventory (use update)"); return kError; }
  Json r = Json::object();
  r["name"] = o.pos[0]; r["kind"] = "static"; r["state"] = "declared"; r["created_by_inventory"] = false; r["registered"] = false;
  if (!apply_fields(o, &r, &err)) { c.warn(err); return kUsage; }
  if (!r.get("ssh").has("host") && r.get("ssh_argv").is_null()) { c.warn("add needs --host (or --ssh-arg ARG... for a full ssh invocation)"); return kUsage; }
  if (!r.has("abi")) { c.warn("add needs --abi"); return kUsage; }
  if (!r.has("farmd_port")) r["farmd_port"] = next_port(c);
  r["declared_at"] = iso(c.now());
  c.inv["runners"].push(r);
  if (!save_inventory(c, &err)) { c.warn(err); return kError; }
  c.say("added " + o.pos[0] + " (static, " + r.get("abi").str() + ", " + (r.get("farmd_url").str().empty() ? "tunnel fallback on port " + std::to_string(r.get("farmd_port").as_int()) : "farmd at " + r.get("farmd_url").str()) + "); next: farmctl fleet runner verify " + o.pos[0] +
        ", then bootstrap");
  return kOk;
}

int cmd_update(Ctx& c, const Opts& o) {
  std::string err;
  if (o.pos.size() != 1) { c.warn("usage: farmctl fleet runner update NAME [the options of add]"); return kUsage; }
  Json* r = find_runner(c, o.pos[0]);
  if (!r) { c.warn("no runner named " + o.pos[0]); return kNotFound; }
  if (r->get("created_by_inventory").as_bool() && (o.has("abi") || o.has("host") || o.has("ssh-arg")))
    { c.warn("a created runner's abi and address come from its provider; delete and create it again, or run repair"); return kError; }
  Json before = *r;
  if (!apply_fields(o, r, &err)) { c.warn(err); return kUsage; }
  if (r->dump() == before.dump()) { c.say(o.pos[0] + ": nothing changed"); return kOk; }
  (*r)["updated_at"] = iso(c.now());
  if (r->get("registered").as_bool() && !o.has("no-register")) {
    if (!register_runner(c, r, &err)) { c.warn(err); return kError; }
    c.say("registration refreshed");
  }
  if (!save_inventory(c, &err)) { c.warn(err); return kError; }
  c.say("updated " + o.pos[0]);
  return kOk;
}

int cmd_remove(Ctx& c, const Opts& o) {
  std::string err;
  if (o.pos.size() != 1) { c.warn("usage: farmctl fleet runner remove NAME"); return kUsage; }
  Json* r = find_runner(c, o.pos[0]);
  if (!r) { c.warn("no runner named " + o.pos[0]); return kNotFound; }
  if (r->get("created_by_inventory").as_bool()) { c.warn(o.pos[0] + " was created by this inventory: use `delete`, which frees its storage; remove only drops records of hosts you declared"); return kError; }
  if (!unregister_runner(c, o.pos[0], &err)) { c.warn(err); return kError; }
  Json keep = Json::array();
  for (const auto& x : c.inv["runners"].arr()) if (x.get("name").str() != o.pos[0]) keep.push(x);
  c.inv["runners"] = keep;
  if (!save_inventory(c, &err)) { c.warn(err); return kError; }
  c.say("removed " + o.pos[0] + " from the inventory and the farm config (the host itself is untouched)");
  return kOk;
}

int cmd_drain(Ctx& c, const Opts& o, bool drain) {
  if (o.pos.size() != 1) { c.warn(std::string("usage: farmctl fleet runner ") + (drain ? "drain" : "undrain") + " NAME"); return kUsage; }
  Json* r = find_runner(c, o.pos[0]);
  if (!r) { c.warn("no runner named " + o.pos[0]); return kNotFound; }
  auto av = runner_ssh_argv(*r);
  av.push_back(std::string(kDrain) + (drain ? "drain" : "undrain"));
  Proc p = c.run(av, "", 60);
  if (p.code != 0) { c.warn("drain: ssh/farmctl failed (exit " + std::to_string(p.code) + "): " + tail(trim(p.err), 200)); return kUnreachable; }
  if (!c.env.dry_run) {
    (*r)["state"] = drain ? "draining" : (r->get("registered").as_bool() ? "ready" : "bootstrapped");
    std::string err;
    save_inventory(c, &err);
  }
  c.say(o.pos[0] + (drain ? " is draining: running tasks finish, no new work" : " accepts work again"));
  return kOk;
}

int cmd_register(Ctx& c, const Opts& o, bool reg) {
  std::string err;
  if (o.pos.size() != 1) { c.warn("usage: farmctl fleet runner register|unregister NAME"); return kUsage; }
  Json* r = find_runner(c, o.pos[0]);
  if (!r) { c.warn("no runner named " + o.pos[0]); return kNotFound; }
  if (reg) {
    if (!register_runner(c, r, &err)) { c.warn(err); return kError; }
    (*r)["state"] = "registered";
  } else {
    if (!unregister_runner(c, o.pos[0], &err)) { c.warn(err); return kError; }
    (*r)["registered"] = false;
    unmark_steps(r, {"register"});
  }
  if (!save_inventory(c, &err)) { c.warn(err); return kError; }
  c.say(std::string(reg ? "registered " : "unregistered ") + o.pos[0] + (reg ? " in " + c.farm_path + (r->get("farmd_url").str().empty() ? " (no farmd URL: `farmctl fleet monitor` keeps a tunnel on port " + std::to_string(r->get("farmd_port").as_int()) + ")" : " (farmd at " + r->get("farmd_url").str() + ", reached directly)") : ""));
  return kOk;
}

// Lays farmd down on the runner. BINDIR must hold farmd and farmctl built for the runner's ABI.
bool bootstrap(Ctx& c, Json* r, const std::string& bindir, bool rc, std::string* err) {
  if (bindir.empty()) { *err = "bootstrap needs --bindir DIR with the farmd and farmctl built for " + r->get("abi").str() + " (never the controller's own binaries)"; return false; }
  DeployOptions d;
  d.node = r->get("name").str();
  d.maxrun = r->get("jobs").as_int() > 0 ? r->get("jobs").as_int() : std::max<long long>(1, r->get("cpus").as_int());
  d.bindir = bindir;
  d.etc_dir = c.env.etc_dir;
  d.version_file = "";
  auto ssh = runner_ssh_argv(*r);
  if (c.env.dry_run) {
    c.say("would deploy farmd from " + bindir + " to " + d.node + " (max_running " + std::to_string(d.maxrun) + ") with: " + join_cmd(ssh));
    return true;
  }
  std::string out, e;
  int rc_ = fleet_deploy(d, ssh, &out, &e);
  c.env.out += out;
  if (rc_ != 0) { *err = "deploy failed: " + tail(trim(e), 300); return false; }
  if (rc) {
    std::string o2, e2;
    if (fleet_rc_install(c.env.etc_dir, ssh, &o2, &e2) != 0) { *err = "rc-install failed: " + tail(trim(e2), 300); return false; }
    c.env.out += o2;
  }
  mark_step(r, "bootstrap");
  (*r)["state"] = "bootstrapped";
  return true;
}

int cmd_bootstrap(Ctx& c, const Opts& o) {
  std::string err;
  if (o.pos.size() != 1) { c.warn("usage: farmctl fleet runner bootstrap NAME --bindir DIR [--rc] [--maxrun N]"); return kUsage; }
  Json* r = find_runner(c, o.pos[0]);
  if (!r) { c.warn("no runner named " + o.pos[0]); return kNotFound; }
  std::string e2;
  if (!apply_fields(o, r, &e2)) { c.warn(e2); return kUsage; }
  if (!bootstrap(c, r, o.get("bindir", c.env.bindir), o.flags.count("rc") != 0, &err)) { c.warn(err); return kError; }
  if (!save_inventory(c, &err)) { c.warn(err); return kError; }
  c.say("bootstrapped " + o.pos[0]);
  return kOk;
}

// verify: ssh reaches it, the ABI is the recorded one, the CPUs and memory are at least what the record says, farmd answers.
int verify_runner(Ctx& c, Json* r, bool adopt, std::vector<std::string>* problems) {
  Probe p = probe(c, *r);
  if (c.env.dry_run) return kOk;
  if (!p.reachable) { problems->push_back("unreachable: " + p.error); return kUnreachable; }
  std::string name = r->get("name").str();
  c.say(name + ": " + p.os + " " + p.machine + ", " + std::to_string(p.ncpu) + " cpus, " + std::to_string(p.mem_gib) + " GiB, " + std::to_string(p.disk_gb) + " GB home filesystem, farmd " +
        (p.farmd_up ? "up" : "down"));
  if (r->get("abi").str() != p.abi) problems->push_back("abi is " + p.abi + ", the record says " + r->get("abi").str());
  if (r->get("cpus").as_int() > p.ncpu && p.ncpu > 0) problems->push_back("has " + std::to_string(p.ncpu) + " cpus, the record says " + std::to_string(r->get("cpus").as_int()));
  if (r->get("mem_gib").as_int() > 0 && p.mem_gib * 10 < r->get("mem_gib").as_int() * 9) problems->push_back("has " + std::to_string(p.mem_gib) + " GiB, the record says " + std::to_string(r->get("mem_gib").as_int()));
  if (r->get("disk_gb").as_int() > 0 && p.disk_gb > 0 && p.disk_gb * 10 < r->get("disk_gb").as_int() * 8) problems->push_back("home filesystem is " + std::to_string(p.disk_gb) + " GB, the record says " + std::to_string(r->get("disk_gb").as_int()));
  if (step_done(*r, "bootstrap") && !p.farmd_up) problems->push_back("farmd is bootstrapped but does not answer on 127.0.0.1:7391 (repair redeploys it)");
  if (adopt || r->get("cpus").as_int() == 0) { if (r->get("cpus").as_int() == 0) (*r)["cpus"] = p.ncpu; }
  if (r->get("mem_gib").as_int() == 0) (*r)["mem_gib"] = p.mem_gib;
  if (r->get("disk_gb").as_int() == 0) (*r)["disk_gb"] = p.disk_gb;
  (*r)["last_verified"] = iso(c.now());
  (*r)["verify_ok"] = problems->empty();
  if (problems->empty() && (r->get("state").str() == "declared" || r->get("state").str() == "registered" || r->get("state").str() == "bootstrapped")) {
    if (p.farmd_up && r->get("registered").as_bool()) (*r)["state"] = "ready";
  }
  return problems->empty() ? kOk : kError;
}

int cmd_verify(Ctx& c, const Opts& o) {
  std::string err;
  if (o.pos.size() > 1) { c.warn("usage: farmctl fleet runner verify [NAME]"); return kUsage; }
  int worst = kOk;
  bool any = false;
  for (auto& r : c.inv["runners"].arr()) {
    if (!o.pos.empty() && r.get("name").str() != o.pos[0]) continue;
    any = true;
    std::vector<std::string> problems;
    int rc = verify_runner(c, &r, true, &problems);
    for (const auto& pr : problems) c.say(r.get("name").str() + ": PROBLEM " + pr);
    if (rc == kOk) c.say(r.get("name").str() + ": ok");
    worst = std::max(worst, rc);
  }
  if (!any) { c.warn(o.pos.empty() ? "the inventory is empty" : "no runner named " + o.pos[0]); return kNotFound; }
  if (!save_inventory(c, &err)) { c.warn(err); return kError; }
  return worst;
}

// ssh details of an on-demand or cloud runner from its provider's ssh_info (or ssh_static).
bool fill_ssh(Ctx& c, Json* r, const Json& spec, const std::string& host_name, const Json* on, const Opts& o, std::string* err);

// Runs a provider command (through the on-host's ssh when there is one). Returns false when a step without ignore_failure fails.
bool run_provider(Ctx& c, const std::vector<Step>& steps, const Json* on, std::string* last_out, std::string* err, int timeout) {
  for (const auto& st : steps) {
    std::vector<std::string> av = st.argv;
    if (on) { auto via = runner_ssh_argv(*on); via.push_back(join_cmd(st.argv)); av = via; }
    Proc p = c.run(av, "", timeout);
    if (last_out) *last_out = p.out;
    if (p.code != 0 && !st.ignore_failure) {
      *err = "`" + join_cmd(st.argv) + "` failed (exit " + std::to_string(p.code) + "): " + tail(trim(p.err.empty() ? p.out : p.err), 300);
      return false;
    }
  }
  return true;
}

bool fill_ssh(Ctx& c, Json* r, const Json& spec, const std::string& host_name, const Json* on, const Opts& o, std::string* err) {
  auto vars = vars_for(*r, spec, host_name);
  Json info = Json::object();
  if (spec.has("ssh_info")) {
    std::vector<Step> st;
    if (!steps_of(spec.get("ssh_info"), vars, &st, err)) return false;
    std::string out;
    if (!run_provider(c, st, on, &out, err, 120)) return false;
    if (c.env.dry_run) { (*r)["ssh"]["host"] = "<address-from-provider>"; return true; }
    info = parse_info(out);
    for (const auto& kv : spec.get("ssh_info_regex").obj()) {   // key -> regex with one capture group
      try { std::smatch m; std::regex re(kv.second.str()); if (std::regex_search(out, m, re) && m.size() > 1) info[kv.first] = m[1].str(); }
      catch (const std::regex_error&) { *err = "bad ssh_info_regex for " + kv.first; return false; }
    }
  }
  if (spec.has("ssh_static")) {
    for (const auto& kv : spec.get("ssh_static").obj()) {
      std::vector<std::string> o2;
      if (!render_tokens({kv.second.str()}, vars, &o2, err)) return false;
      info[kv.first] = o2[0];
    }
  }
  if (c.env.dry_run) { (*r)["ssh"]["host"] = "<address-from-provider>"; return true; }
  auto get = [&](const std::string& key) {
    std::string path = spec.get("ssh_info_map").get(key).str(key), v;
    return json_path(info, path, &v) ? v : std::string();
  };
  Json& s = (*r)["ssh"];
  if (!s.is_object()) s = Json::object();
  std::string host = get("host");
  if (host.empty() || !valid_value(host)) { *err = "the provider's ssh_info gave no usable host"; return false; }
  s["host"] = host;
  std::string user = o.get("user", get("user"));
  if (user.empty()) user = spec.get("default_user").str();
  if (!user.empty()) s["user"] = user;
  std::string port = get("port");
  if (!port.empty() && to_ll(port) > 0) s["port"] = to_ll(port);
  std::string key = o.get("key", spec.get("default_key").str());
  if (!key.empty()) s["key"] = key;
  std::string jump = o.get("jump");
  if (jump.empty() && on && spec.get("jump_via_host").as_bool()) {
    const Json& os = on->get("ssh");
    jump = (os.get("user").str().empty() ? "" : os.get("user").str() + "@") + os.get("host").str();
    if (os.get("port").as_int() > 0) jump += ":" + std::to_string(os.get("port").as_int());
    if (!os.get("jump").str().empty()) jump = os.get("jump").str() + "," + jump;
  }
  if (!jump.empty()) s["jump"] = jump;
  return true;
}

bool wait_ssh(Ctx& c, const Json& r, long long seconds, std::string* err) {
  if (c.env.dry_run) { c.say("would wait up to " + std::to_string(seconds) + " s for ssh to answer"); return true; }
  long long start = c.now();
  for (;;) {
    auto av = runner_ssh_argv(r);
    av.push_back("true");
    Proc p = c.run(av, "", 20);
    if (p.code == 0) return true;
    if (c.now() - start >= seconds) { *err = "ssh did not answer within " + std::to_string(seconds) + " s: " + tail(trim(p.err), 200); return false; }
    sleep(5);
  }
}

// Which runner hosts an on-demand instance (--on NAME or the record's "on").
const Json* host_runner(Ctx& c, const std::string& on) {
  if (on.empty()) return nullptr;
  return find_runner(c, on);
}

int fail_runner(Ctx& c, Json* r, const std::string& msg) {
  c.warn(msg);
  if (r && !c.env.dry_run) {
    (*r)["state"] = "failed";
    (*r)["error"] = tail(msg, 300);
    std::string e;
    save_inventory(c, &e);
  }
  return kError;
}

int cmd_create(Ctx& c, const Opts& o) {
  std::string err;
  if (o.pos.size() != 1 && !o.has("name")) { c.warn("usage: farmctl fleet runner create NAME --provider SPEC --abi A [--cpus N --mem-gib N --disk-gb N --workload W] [--on RUNNER] [--image I] [--var K=V]... [--bindir DIR] [--rc] [--no-bootstrap] [--dry-run]"); return kUsage; }
  std::string name = o.pos.empty() ? o.get("name") : o.pos[0];
  if (!valid_name(name)) { c.warn("bad runner name"); return kUsage; }
  if (!o.has("provider")) { c.warn("create needs --provider SPEC (a name under " + c.env.providers_dir + " or a file)"); return kUsage; }
  Json spec;
  if (!load_provider(c, o.get("provider"), &spec, &err)) { c.warn(err); return kUsage; }
  Json* existing = find_runner(c, name);
  Json r = existing ? *existing : Json::object();
  bool resume = existing != nullptr;
  if (resume && (!r.get("created_by_inventory").as_bool() || r.get("provider").str() != spec.get("name").str())) {
    c.warn(name + " is already in the inventory and was not created by provider " + spec.get("name").str() + ": pick another name");
    return kError;
  }
  std::string abi = canon_abi(o.get("abi", r.get("abi").str()));
  if (!valid_abi(abi)) { c.warn("create needs --abi (amd64 or aarch64)"); return kUsage; }
  if (spec.get("abis").is_array() && !spec.get("abis").arr().empty()) {
    bool ok = false;
    for (const auto& a : spec.get("abis").arr()) ok = ok || canon_abi(a.str()) == abi;
    if (!ok) { c.warn("provider " + spec.get("name").str() + " does not make " + abi + " runners"); return kUsage; }
  }
  std::string wl = o.get("workload", r.get("workload").str("world"));
  Sizing sz = plan_sizing(abi, wl, o.has("cpus") ? to_ll(o.get("cpus")) : 0, c.env.history_dir);
  if (!resume) {
    r["name"] = name; r["kind"] = spec.get("kind").str("vm"); r["provider"] = spec.get("name").str(); r["abi"] = abi; r["workload"] = wl;
    r["cpus"] = sz.cpus; r["mem_gib"] = sz.mem_gib; r["disk_gb"] = sz.disk_gb; r["jobs"] = sz.jobs;
    r["farmd_port"] = next_port(c);
    r["created_by_inventory"] = true; r["registered"] = false; r["state"] = "creating";
    r["created_at"] = iso(c.now());
    r["steps"] = Json::array();
  }
  if (!apply_fields(o, &r, &err)) { c.warn(err); return kUsage; }
  if (o.has("image")) { if (!valid_value(o.get("image"))) { c.warn("--image has odd characters"); return kUsage; } r["image"] = o.get("image"); }
  std::string on = o.get("on", r.get("on").str());
  const Json* on_runner = nullptr;
  Json on_json;   // a copy: pushing to the inventory moves its entries
  if (!on.empty()) {
    const Json* h = host_runner(c, on);
    if (!h) { c.warn("--on " + on + ": no such runner in the inventory (add the host first)"); return kNotFound; }
    on_json = *h;
    on_runner = &on_json;
    r["on"] = on;
  } else if (spec.get("needs_host").as_bool()) { c.warn("provider " + spec.get("name").str() + " runs on a host you name: pass --on RUNNER"); return kUsage; }
  for (const auto& kv : o.all("var")) {
    size_t eq = kv.find('=');
    if (eq == std::string::npos || !valid_value(kv)) { c.warn("--var needs KEY=VALUE without shell characters"); return kUsage; }
    r["vars"][kv.substr(0, eq)] = kv.substr(eq + 1);
  }
  for (const auto& rq : spec.get("requires").arr()) if (!r.get("vars").has(rq.str()) && !spec.get("vars").has(rq.str())) { c.warn("provider " + spec.get("name").str() + " needs --var " + rq.str() + "=VALUE"); return kUsage; }
  bool boot = !o.flags.count("no-bootstrap");
  std::string bindir = o.get("bindir", c.env.bindir);
  if (boot && bindir.empty()) { c.warn("create bootstraps farmd on the new runner: give --bindir DIR (farmd and farmctl built for " + abi + ") or --no-bootstrap"); return kUsage; }
  // Everything renders before anything runs: a typo in a template fails here, not after the VM exists.
  auto vars = vars_for(r, spec, on);
  std::vector<Step> create_steps, install_steps, delete_steps;
  if (!steps_of(spec.get("create"), vars, &create_steps, &err) || create_steps.empty()) { c.warn("provider create: " + (err.empty() ? std::string("missing") : err)); return kUsage; }
  if (!steps_of(spec.get("install"), vars, &install_steps, &err) || !steps_of(spec.get("delete"), vars, &delete_steps, &err) || delete_steps.empty()) { c.warn("provider spec: " + (err.empty() ? std::string("a delete command is required") : err)); return kUsage; }
  if (!spec.has("ssh_info") && !spec.has("ssh_static")) { c.warn("provider spec needs ssh_info or ssh_static"); return kUsage; }
  r["owner"] = inventory_id(c);
  if (!c.env.dry_run) {
    if (existing) *existing = r; else c.inv["runners"].push(r);
    if (!save_inventory(c, &err)) { c.warn(err); return kError; }
    existing = find_runner(c, name);
  }
  Json* rec = (existing && !c.env.dry_run) ? existing : &r;
  auto commit = [&] { if (!c.env.dry_run) { std::string e; save_inventory(c, &e); } };
  if (resume) c.say("resuming " + name + " (steps done: " + std::to_string(rec->get("steps").arr().size()) + ")");
  std::string out;
  if (!step_done(*rec, "create")) {
    c.say("create " + name + " (" + std::to_string(rec->get("cpus").as_int()) + " cpus, " + std::to_string(rec->get("mem_gib").as_int()) + " GiB, " + std::to_string(rec->get("disk_gb").as_int()) + " GB) with " + spec.get("name").str());
    if (!run_provider(c, create_steps, on_runner, &out, &err, static_cast<int>(spec.get("timeout").as_int(1800)))) return fail_runner(c, rec, "create failed: " + err + " (the record stays: `delete " + name + "` cleans up what was made)");
    (*rec)["instance_id"] = instance_id_from(spec, out, name);
    mark_step(rec, "create");
    (*rec)["state"] = "created";
    commit();
  }
  if (!step_done(*rec, "install") && !install_steps.empty()) {
    auto v2 = vars_for(*rec, spec, on);
    std::vector<Step> st2;
    if (!steps_of(spec.get("install"), v2, &st2, &err)) return fail_runner(c, rec, "install: " + err);
    c.say("install the image on " + name);
    if (!run_provider(c, st2, on_runner, nullptr, &err, static_cast<int>(spec.get("timeout").as_int(1800)))) return fail_runner(c, rec, "install failed: " + err);
    mark_step(rec, "install");
    (*rec)["state"] = "installed";
    commit();
  }
  if (!step_done(*rec, "ssh")) {
    if (!fill_ssh(c, rec, spec, on, on_runner, o, &err)) return fail_runner(c, rec, "ssh info: " + err);
    if (!wait_ssh(c, *rec, spec.get("ssh_wait").as_int(300), &err)) return fail_runner(c, rec, err);
    mark_step(rec, "ssh");
    commit();
  }
  if (boot && !step_done(*rec, "bootstrap")) {
    if (!bootstrap(c, rec, bindir, o.flags.count("rc") != 0, &err)) return fail_runner(c, rec, err);
    commit();
  }
  if (!o.flags.count("no-register") && boot && !step_done(*rec, "register")) {
    if (!register_runner(c, rec, &err)) return fail_runner(c, rec, err);
    (*rec)["state"] = "registered";
    commit();
  }
  if (!c.env.dry_run) {
    std::vector<std::string> problems;
    int rc = verify_runner(c, rec, false, &problems);
    for (const auto& p : problems) c.say(name + ": PROBLEM " + p);
    if (rc != kOk) { commit(); c.warn(name + " was created but does not verify; fix it and run `farmctl fleet runner repair " + name + "`"); return kError; }
    (*rec)["state"] = rec->get("registered").as_bool() ? "ready" : "bootstrapped";
    commit();
  }
  c.say(name + (c.env.dry_run ? ": dry run done, nothing changed" : ": ready"));
  return kOk;
}

int cmd_delete(Ctx& c, const Opts& o) {
  std::string err;
  if (o.pos.size() != 1) { c.warn("usage: farmctl fleet runner delete NAME [--dry-run]"); return kUsage; }
  std::string name = o.pos[0];
  Json* r = find_runner(c, name);
  if (!r) { c.warn("no runner named " + name); return kNotFound; }
  if (!r->get("created_by_inventory").as_bool() || r->get("provider").str().empty() || r->get("owner").str() != c.inv.get("inventory_id").str()) {
    c.warn("refusing to delete " + name + ": it is not recorded as created by this inventory (static hosts are dropped with `remove`, and never destroyed)");
    return kError;
  }
  Json spec;
  if (!load_provider(c, r->get("provider").str(), &spec, &err)) { c.warn(err); return kError; }
  const Json* on_runner = host_runner(c, r->get("on").str());
  if (!r->get("on").str().empty() && !on_runner) { c.warn("the host runner " + r->get("on").str() + " is not in the inventory: add it back first"); return kError; }
  auto vars = vars_for(*r, spec, r->get("on").str());
  std::vector<Step> dsteps, lsteps;
  if (!steps_of(spec.get("delete"), vars, &dsteps, &err) || !steps_of(spec.get("list"), vars, &lsteps, &err)) { c.warn("provider spec: " + err); return kError; }
  if (dsteps.empty()) { c.warn("provider spec has no delete command"); return kError; }
  (*r)["state"] = "destroying";
  if (!save_inventory(c, &err)) { c.warn(err); return kError; }
  // drain: running tasks finish. A runner that is already gone cannot be drained and that is fine.
  if (r->get("registered").as_bool() || step_done(*r, "bootstrap")) {
    auto av = runner_ssh_argv(*r);
    av.push_back(std::string(kDrain) + "drain");
    Proc p = c.run(av, "", 30);
    if (p.code != 0) c.warn("drain: " + name + " did not answer (exit " + std::to_string(p.code) + "); continuing with the delete");
    else if (!c.env.dry_run) {   // let running tasks finish, up to 10 minutes
      auto st = runner_ssh_argv(*r);
      st.push_back(std::string(kDrain) + "--json status");
      for (int i = 0; i < 120; i++) {
        Proc q = c.run(st, "", 30);
        Json j = parse_info(q.out);
        if (q.code != 0 || j.get("running").as_int() == 0) break;
        if (i == 0) c.say("waiting for " + std::to_string(j.get("running").as_int()) + " running task(s) to finish");
        sleep(5);
      }
    }
  }
  if (!unregister_runner(c, name, &err)) { c.warn(err); return kError; }
  std::string out;
  bool ok = run_provider(c, dsteps, on_runner, &out, &err, static_cast<int>(spec.get("timeout").as_int(1800)));
  // Storage is reclaimed when the provider no longer lists the instance. A failed delete that already left nothing behind counts.
  bool gone = true;
  if (!lsteps.empty()) {
    std::string listing;
    if (!run_provider(c, lsteps, on_runner, &listing, &err, 300) && ok) ok = false;
    if (!c.env.dry_run) {
      std::string id = vars["id"];
      gone = listing.find(name) == std::string::npos && (id == name || listing.find(id) == std::string::npos);
    }
  }
  if (!ok && !gone) { (*r)["state"] = "delete_failed"; (*r)["error"] = tail(err, 300); save_inventory(c, &err); c.warn("delete failed: " + (*r).get("error").str() + " (the record stays; fix and run delete again)"); return kError; }
  if (!gone) { (*r)["state"] = "delete_failed"; (*r)["error"] = "the provider still lists the instance after delete"; save_inventory(c, &err); c.warn("the provider still lists " + name + " after delete: storage may not be reclaimed; the record stays"); return kError; }
  if (c.env.dry_run) { c.say(name + ": dry run done, nothing changed"); return kOk; }
  Json keep = Json::array();
  for (const auto& x : c.inv["runners"].arr()) if (x.get("name").str() != name) keep.push(x);
  c.inv["runners"] = keep;
  if (!save_inventory(c, &err)) { c.warn(err); return kError; }
  c.say("deleted " + name + ": drained, unregistered, instance and storage removed (" + (lsteps.empty() ? "no list command to confirm it" : "the provider no longer lists it") + ")");
  return kOk;
}

int cmd_repair(Ctx& c, const Opts& o) {
  std::string err;
  if (o.pos.size() != 1) { c.warn("usage: farmctl fleet runner repair NAME [--bindir DIR]"); return kUsage; }
  Json* r = find_runner(c, o.pos[0]);
  if (!r) { c.warn("no runner named " + o.pos[0]); return kNotFound; }
  std::vector<std::string> problems;
  Probe p = probe(c, *r);
  if (!p.reachable && !c.env.dry_run) {
    c.say(o.pos[0] + ": not reachable (" + p.error + ")");
    if (r->get("created_by_inventory").as_bool() && !r->get("provider").str().empty()) {
      Json spec;
      if (load_provider(c, r->get("provider").str(), &spec, &err)) {
        const Json* on = host_runner(c, r->get("on").str());
        Opts none;
        c.say("asking the provider for the current address");
        if (fill_ssh(c, r, spec, r->get("on").str(), on, none, &err)) { p = probe(c, *r); if (p.reachable) c.say("address refreshed"); }
        else c.warn("ssh info: " + err);
      }
    }
    if (!p.reachable) { std::string e2; save_inventory(c, &e2); c.warn(o.pos[0] + " is still unreachable"); return kUnreachable; }
  }
  bool redeploy = !c.env.dry_run && step_done(*r, "bootstrap") && !p.farmd_up;
  if (!c.env.dry_run && !step_done(*r, "bootstrap") && p.reachable && o.has("bindir")) redeploy = true;
  if (redeploy) {
    c.say("farmd is not answering: redeploying");
    if (!bootstrap(c, r, o.get("bindir", c.env.bindir), false, &err)) { c.warn(err); return kError; }
  }
  if (!register_runner(c, r, &err)) { c.warn(err); return kError; }   // rewrites the farm config entry from the record (address changes)
  int rc = verify_runner(c, r, false, &problems);
  for (const auto& pr : problems) c.say(o.pos[0] + ": PROBLEM " + pr);
  if (rc == kOk) (*r)["state"] = "ready";
  if (!save_inventory(c, &err)) { c.warn(err); return kError; }
  c.say(o.pos[0] + (rc == kOk ? ": repaired, ok" : ": still has problems"));
  return rc;
}

int cmd_provider(Ctx& c, const Opts& o) {
  if (o.pos.empty()) { c.warn("usage: farmctl fleet runner provider list | check SPEC"); return kUsage; }
  if (o.pos[0] == "list") {
    for (const auto& f : list_dir(c.env.providers_dir)) {
      if (!is_lua(f) && !(f.size() > 5 && f.compare(f.size() - 5, 5, ".json") == 0)) continue;
      Json s;
      std::string e;
      if (!load_config_file(c.env.providers_dir + "/" + f, &s, &e) || s.get("schema").str() != kProvSchema) continue;
      c.say(s.get("name").str(f) + "  " + s.get("kind").str("vm") + "  " + s.get("description").str());
    }
    return kOk;
  }
  if (o.pos[0] == "check" && o.pos.size() == 2) {
    Json spec;
    std::string err;
    if (!load_provider(c, o.pos[1], &spec, &err)) { c.warn(err); return kError; }
    Json r = Json::object();
    r["name"] = "check"; r["abi"] = "amd64"; r["cpus"] = 2; r["mem_gib"] = 4; r["disk_gb"] = 20; r["farmd_port"] = 17391;
    for (const auto& rq : spec.get("requires").arr()) r["vars"][rq.str()] = "x";
    auto vars = vars_for(r, spec, "host");
    int bad = 0;
    for (const char* k : {"create", "install", "ssh_info", "list", "delete"}) {
      std::vector<Step> st;
      if (!steps_of(spec.get(k), vars, &st, &err)) { c.say(std::string(k) + ": " + err); bad++; }
      else if (!spec.has(k)) c.say(std::string(k) + ": not set");
      else for (const auto& s : st) c.say(std::string(k) + ": " + join_cmd(s.argv) + (s.ignore_failure ? "   (failure ignored)" : ""));
    }
    if (!spec.has("create") || !spec.has("delete")) { c.say("create and delete are required"); bad++; }
    if (!spec.has("ssh_info") && !spec.has("ssh_static")) { c.say("ssh_info or ssh_static is required"); bad++; }
    if (!spec.has("list")) c.say("note: without a list command, delete cannot confirm that storage was reclaimed");
    c.say(bad ? "provider spec has problems" : "provider spec ok");
    return bad ? kError : kOk;
  }
  c.warn("usage: farmctl fleet runner provider list | check SPEC");
  return kUsage;
}

const char* const kHelp =
    "usage: farmctl fleet runner COMMAND [options]   (options: --inventory FILE --farm-config FILE --registry FILE --providers DIR --dry-run --json)\n"
    "  plan --abi amd64|aarch64 [--workload world|chromium|ports|test|general] [--cpus N]   propose cpus, memory, disk and jobs\n"
    "  add NAME --host H --abi A [--user U --port P --key PATH --jump J | --ssh-arg ARG...] [--cpus N --mem-gib N --disk-gb N --farmd-url U --cache-url U --store-url U --label K=V]\n"
    "  list | show NAME | update NAME [options of add] | remove NAME\n"
    "  verify [NAME]          ssh, abi, cpus, memory, disk, farmd answering; fills in unset sizes\n"
    "  repair NAME [--bindir DIR]   refresh the address from the provider, redeploy farmd, rewrite the registration, verify\n"
    "  bootstrap NAME --bindir DIR [--rc] [--maxrun N]   install farmd (and farmctl) on it\n"
    "  register NAME | unregister NAME | drain NAME | undrain NAME\n"
    "  create NAME --provider SPEC --abi A [--cpus --mem-gib --disk-gb --workload W --on RUNNER --image I --var K=V --bindir DIR --rc --no-bootstrap]\n"
    "  delete NAME            drain, unregister, run the provider's delete, confirm storage is gone; only what this inventory created\n"
    "  provider list | check SPEC\n";

}  // namespace

int runner_run(RunnerEnv& env, const std::vector<std::string>& args) {
  if (env.inventory.empty()) { const char* e = getenv("FARMD_RUNNERS"); env.inventory = e ? e : home() + "/.config/farmd-fleet/runners.json"; }
  if (env.farm_config.empty()) env.farm_config = access("fleet/farm.local.json", R_OK) == 0 ? "fleet/farm.local.json" : home() + "/.config/farmd-fleet/farm.json";
  if (env.registry.empty()) env.registry = home() + "/.config/farmctl/fleet.json";
  if (env.providers_dir.empty()) {
    const char* e = getenv("FARMD_RUNNER_PROVIDERS");
    env.providers_dir = e ? e : (access("fleet/runner-providers", R_OK) == 0 ? "fleet/runner-providers" : home() + "/.config/farmd-fleet/providers");
  }
  if (env.history_dir.empty()) env.history_dir = home() + "/.local/share/farm-o13y";
  Ctx c{env, env.inventory, env.farm_config, env.registry, Json::object()};
  Opts o = parse_opts(args);
  if (!o.bad.empty()) { c.warn(o.bad); return kUsage; }
  if (o.has("dry-run")) env.dry_run = true;
  if (o.has("json")) env.json = true;
  if (o.has("inventory")) c.inv_path = o.get("inventory");
  if (o.has("farm-config")) c.farm_path = o.get("farm-config");
  if (o.has("registry")) c.registry_path = o.get("registry");
  if (o.has("providers")) env.providers_dir = o.get("providers");
  if (o.has("history")) env.history_dir = o.get("history");
  if (o.has("bindir")) env.bindir = o.get("bindir");
  if (o.has("etc")) env.etc_dir = o.get("etc");
  if (o.pos.empty()) { env.out += kHelp; return kUsage; }
  std::string cmd = o.pos[0];
  o.pos.erase(o.pos.begin());
  std::string err;
  if (cmd == "help") { env.out += kHelp; return kOk; }
  if (cmd == "plan") return cmd_plan(c, o);
  if (cmd == "provider") return cmd_provider(c, o);
  if (!load_inventory(c, &err)) { c.warn(err); return kUsage; }
  if (cmd == "add") return cmd_add(c, o);
  if (cmd == "list" || cmd == "ls") return cmd_list(c);
  if (cmd == "show") return cmd_show(c, o);
  if (cmd == "update") return cmd_update(c, o);
  if (cmd == "remove" || cmd == "rm") return cmd_remove(c, o);
  if (cmd == "verify") return cmd_verify(c, o);
  if (cmd == "repair") return cmd_repair(c, o);
  if (cmd == "bootstrap") return cmd_bootstrap(c, o);
  if (cmd == "register") return cmd_register(c, o, true);
  if (cmd == "unregister") return cmd_register(c, o, false);
  if (cmd == "drain") return cmd_drain(c, o, true);
  if (cmd == "undrain") return cmd_drain(c, o, false);
  if (cmd == "create") return cmd_create(c, o);
  if (cmd == "delete" || cmd == "destroy") return cmd_delete(c, o);
  c.warn("unknown runner command \"" + cmd + "\"");
  env.out += kHelp;
  return kUsage;
}

int runner_main(const std::vector<std::string>& args) {
  RunnerEnv env;
  int rc = runner_run(env, args);
  fputs(env.out.c_str(), stdout);
  fputs(env.err.c_str(), stderr);
  return rc;
}

}  // namespace farmd
