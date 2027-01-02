// SPDX-License-Identifier: BSD-2-Clause
// `farmctl build world|ports|release` (see release_build.hpp and docs/release-builds.md).
#include "release_build.hpp"
#include "steps.hpp"

#include <fcntl.h>
#include <fnmatch.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <csignal>
#include <cstdarg>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <regex>
#include <set>
#include <sstream>
#include <thread>

#include "client.hpp"
#include "farm_args.hpp"
#include "farm_gc.hpp"
#include "host_reqs.hpp"
#include "release_graph.hpp"
#include "release_verify.hpp"
#include "release_ledger.hpp"
#include "release_progress.hpp"
#include "build_supervisor.hpp"
#include "release_dag.hpp"
#include "http.hpp"
#include "system/common/posix.hpp"

namespace farmd {
namespace drv {
namespace release {
namespace {

namespace fs = std::filesystem;

std::string fmt(const char* f, ...) __attribute__((format(printf, 1, 2)));
std::string fmt(const char* f, ...) {
  char b[2048];
  va_list ap;
  va_start(ap, f);
  vsnprintf(b, sizeof b, f, ap);
  va_end(ap);
  return b;
}
std::string trim(const std::string& s) {
  size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
std::vector<std::string> split(const std::string& s, char sep) {
  std::vector<std::string> out;
  std::stringstream ss(s);
  std::string x;
  while (std::getline(ss, x, sep)) if (!x.empty()) out.push_back(x);
  return out;
}
std::string read_all(const std::string& path, bool* ok = nullptr) {
  std::ifstream f(path, std::ios::binary);
  if (!f) { if (ok) *ok = false; return ""; }
  std::stringstream s;
  s << f.rdbuf();
  if (ok) *ok = true;
  return s.str();
}
bool show(Env& env, const std::string& commit, const std::string& path, std::string* text) {
  ExecResult r = env.git({"show", commit + ":" + path});
  if (r.rc != 0) return false;
  *text = r.out;
  return true;
}
Json strings(const std::vector<std::string>& v) { Json a = Json::array(); for (const auto& s : v) a.push(s); return a; }
std::vector<std::string> strings_of(const Json& j) { std::vector<std::string> v; for (const auto& x : j.arr()) v.push_back(x.str()); return v; }

const char* kRefPattern = "^(?:bazel:(?://[A-Za-z0-9_./+-]*(?::[A-Za-z0-9_./+=,@-]+)?)|port:[A-Za-z0-9_+.-]+/[A-Za-z0-9_+.@-]+|world:members)$";
const char* kNamePattern = "^[a-z0-9][a-z0-9._-]*$";

bool arch_ok(const Json& arch, const std::string& abi) {
  if (!arch.is_array() || arch.arr().empty()) return true;
  for (const auto& a : arch.arr()) if (a.str() == abi) return true;
  return false;
}

}  // namespace

std::string default_gate(const std::string& n) { return n == "base" || n == "desktop" ? "blocking" : "advisory"; }

// ---- manifests -------------------------------------------------------------------------------------------------------------------------------
std::vector<std::string> validate_manifest(const Json& m) {
  std::vector<std::string> p;
  if (!m.is_object()) return {"a manifest is a JSON object"};
  static const std::set<std::string> keys = {"format", "name", "version", "title", "description", "default", "arches", "includes", "installer", "roots",
                                             "components", "exclude", "build_dependencies", "signatures", "optional"};
  for (const auto& kv : m.obj()) if (!keys.count(kv.first)) p.push_back("unknown key '" + kv.first + "'");
  if (m.get("format").str() != "daemonarchy-manifest/1") p.push_back("format must be daemonarchy-manifest/1");
  std::regex name(kNamePattern), ref(kRefPattern), version("^[0-9]+(\\.[0-9]+)*([-+._a-z0-9]*)$");
  if (!std::regex_match(m.get("name").str(), name)) p.push_back("bad name '" + m.get("name").str() + "'");
  if (!std::regex_match(m.get("version").str(), version)) p.push_back("bad version '" + m.get("version").str() + "'");
  if (m.get("title").str().empty()) p.push_back("title is required");
  if (!m.get("arches").is_array() || m.get("arches").arr().empty()) p.push_back("arches needs at least one of amd64, aarch64");
  for (const auto& a : m.get("arches").arr()) if (a.str() != "amd64" && a.str() != "aarch64") p.push_back("unknown arch '" + a.str() + "'");
  for (const auto& i : m.get("includes").arr()) if (!std::regex_match(i.str(), name)) p.push_back("bad include '" + i.str() + "'");
  auto check_roots = [&](const Json& roots, const std::string& where, bool must_default) {
    std::set<std::string> seen;
    for (const auto& r : roots.arr()) {
      if (!std::regex_match(r.get("ref").str(), ref)) p.push_back(where + ": bad ref '" + r.get("ref").str() + "'");
      if (!seen.insert(r.get("ref").str()).second) p.push_back(where + ": ref '" + r.get("ref").str() + "' listed twice");
      if (must_default && r.has("default") && !r.get("default").as_bool(true)) p.push_back(where + ": a root cannot be default false (use optional)");
      for (const auto& kv : r.obj()) if (kv.first != "ref" && kv.first != "arch" && kv.first != "note" && kv.first != "default") p.push_back(where + ": unknown key '" + kv.first + "'");
    }
  };
  check_roots(m.get("roots"), "roots", true);
  check_roots(m.get("optional"), "optional", false);
  for (const auto& c : m.get("components").arr()) check_roots(c.get("roots"), "component " + c.get("id").str(), false);
  for (const auto& e : m.get("exclude").arr()) if (!std::regex_match(e.str(), ref)) p.push_back("exclude: bad ref '" + e.str() + "'");
  return p;
}

bool Loader::by_name(const std::string& name, Json* m, std::string* err) {
  auto it = cache_.find(name);
  if (it != cache_.end()) { *m = it->second; return true; }
  std::string text;
  bool got = false;
  for (const auto& d : dirs_) { text = read_all(d + "/" + name + ".manifest.json", &got); if (got) break; }
  if (!got) got = show(env_, commit_, "profiles/" + name + ".manifest.json", &text);
  if (!got) { *err = "no manifest named " + name + " (profiles/" + name + ".manifest.json at " + commit_.substr(0, 12) + ")"; return false; }
  std::string perr;
  if (!Json::parse(text, m, &perr)) { *err = "manifest " + name + ": " + perr; return false; }
  auto problems = validate_manifest(*m);
  if (!problems.empty()) { *err = "manifest " + name + ": " + problems[0] + (problems.size() > 1 ? fmt(" (and %zu more)", problems.size() - 1) : ""); return false; }
  cache_[name] = *m;
  return true;
}

bool Loader::load(const std::string& spec, Json* m, std::string* name, std::string* err) {
  bool is_file = spec.find('/') != std::string::npos || (spec.size() > 5 && spec.compare(spec.size() - 5, 5, ".json") == 0);
  if (!is_file) { if (!by_name(spec, m, err)) return false; *name = m->get("name").str(); return true; }
  bool ok = false;
  std::string text = read_all(spec, &ok);
  if (!ok) { *err = "cannot read manifest " + spec; return false; }
  std::string perr;
  if (!Json::parse(text, m, &perr)) { *err = spec + ": " + perr; return false; }
  auto problems = validate_manifest(*m);
  if (!problems.empty()) { *err = spec + ": " + problems[0]; return false; }
  *name = m->get("name").str();
  cache_[*name] = *m;
  size_t slash = spec.rfind('/');
  dirs_.push_back(slash == std::string::npos ? "." : spec.substr(0, slash));
  return true;
}

namespace {
bool collect(Loader& l, const Json& m, const std::string& abi, std::vector<std::string>* chain, std::set<std::string>* done, std::vector<std::string>* refs,
             std::set<std::string>* seen, std::set<std::string>* excluded, std::string* err) {
  std::string name = m.get("name").str();
  if (std::find(chain->begin(), chain->end(), name) != chain->end()) { *err = "manifest includes form a cycle at " + name; return false; }
  if (done->count(name)) return true;
  if (!arch_ok(m.get("arches"), abi)) { *err = "manifest " + name + " does not support " + abi; return false; }
  chain->push_back(name);
  for (const auto& inc : m.get("includes").arr()) {
    Json im;
    if (!l.by_name(inc.str(), &im, err)) return false;
    if (!collect(l, im, abi, chain, done, refs, seen, excluded, err)) return false;
  }
  auto add = [&](const Json& roots) {
    for (const auto& r : roots.arr()) {
      if (!r.get("default").as_bool(true) || !arch_ok(r.get("arch"), abi)) continue;
      if (seen->insert(r.get("ref").str()).second) refs->push_back(r.get("ref").str());
    }
  };
  add(m.get("roots"));
  for (const auto& c : m.get("components").arr())
    if (c.get("default").as_bool(false) && arch_ok(c.get("arch"), abi)) add(c.get("roots"));
  for (const auto& e : m.get("exclude").arr()) excluded->insert(e.str());
  chain->pop_back();
  done->insert(name);
  return true;
}
}  // namespace

bool resolve(Loader& loader, const Json& manifest, const std::string& abi, Resolved* out, std::string* err) {
  std::vector<std::string> chain, refs;
  std::set<std::string> done, seen, excluded;
  if (!collect(loader, manifest, abi, &chain, &done, &refs, &seen, &excluded, err)) return false;
  out->name = manifest.get("name").str();
  out->title = manifest.get("title").str();
  out->arches = strings_of(manifest.get("arches"));
  out->refs.clear();
  for (const auto& r : refs) if (!excluded.count(r)) out->refs.push_back(r);
  return true;
}

// ---- refs to labels --------------------------------------------------------------------------------------------------------------------------
std::vector<std::string> world_members(const std::string& text, const std::string& abi) {
  static const std::regex list("^(WORLD_MEMBERS[A-Z0-9_]*)\\s*=\\s*\\[");
  std::vector<std::string> out;
  std::istringstream is(text);
  std::string line, cur;
  const std::string mine = abi == "amd64" ? "WORLD_MEMBERS_AMD64" : "WORLD_MEMBERS_AARCH64";
  while (std::getline(is, line)) {
    std::smatch m;
    if (std::regex_search(line, m, list)) { cur = m[1].str(); continue; }
    if (trim(line) == "]") { cur.clear(); continue; }
    if (cur != "WORLD_MEMBERS" && cur != mine) continue;
    size_t a = line.find("\"//");
    if (a == std::string::npos) continue;
    size_t b = line.find('"', a + 1);
    if (b != std::string::npos) out.push_back(line.substr(a + 1, b - a - 1));
  }
  std::sort(out.begin(), out.end());
  out.erase(std::unique(out.begin(), out.end()), out.end());
  return out;
}

Targets targets_for(Env& env, const std::string& commit, const std::vector<std::string>& refs, const std::string& abi) {
  Targets t;
  std::set<std::string> labels;
  std::string members_text, ports_text;
  bool have_members = false, have_ports = false;
  Json ports;
  for (const auto& ref : refs) {
    if (ref.rfind("bazel:", 0) == 0) { labels.insert(ref.substr(6)); continue; }
    if (ref == "world:members") {
      if (!have_members) { have_members = true; if (!show(env, commit, "build/world_members.bzl", &members_text)) members_text.clear(); }
      auto m = world_members(members_text, abi);
      if (m.empty()) t.unbuilt.push_back(ref);
      labels.insert(m.begin(), m.end());
      continue;
    }
    if (ref.rfind("port:", 0) != 0) { t.unbuilt.push_back(ref); continue; }
    std::string origin = ref.substr(5), dir = "pkgs/" + origin;
    if (!have_ports) {
      have_ports = true;
      std::string perr;
      if (!show(env, commit, "build/ports/ports_index.json", &ports_text) || !Json::parse(ports_text, &ports, &perr)) ports = Json::object();
    }
    if (ports.has(origin) && !ports.get(origin).get("pkg").str().empty()) dir = ports.get(origin).get("pkg").str();
    else if (origin == "lang/lua54") dir = "pkgs/lang/lua";           // version aliases of differently named packages (closure.py NATIVE_ALIASES)
    else if (origin == "lang/python3") dir = "pkgs/lang/python312";
    std::string build;
    if (!show(env, commit, dir + "/BUILD.bazel", &build) && !show(env, commit, dir + "/BUILD", &build)) { t.unbuilt.push_back(ref); continue; }
    std::string base = origin.substr(origin.rfind('/') + 1), dbase = dir.substr(dir.rfind('/') + 1);
    auto has_name = [&](const std::string& n) { return build.find("name = \"" + n + "\"") != std::string::npos; };
    std::string pick = has_name(base) ? base : has_name(dbase) ? dbase : "";
    if (pick.empty()) { labels.insert("//" + dir + ":all"); continue; }
    labels.insert("//" + dir + ":" + pick);
    if (has_name(pick + "_nix")) labels.insert("//" + dir + ":" + pick + "_nix");
  }
  t.labels.assign(labels.begin(), labels.end());
  return t;
}

// ---- the everything manifest -----------------------------------------------------------------------------------------------------------------
std::string generate_everything(const std::string& tree, std::string* err) {
  std::vector<std::string> pruned;
  { bool ok = false; std::istringstream is(read_all(tree + "/.bazelignore", &ok)); std::string l;
    while (std::getline(is, l)) { l = trim(l); if (!l.empty() && l[0] != '#') pruned.push_back(l); } }
  auto is_pruned = [&](const std::string& rel) {
    for (const auto& p : pruned) if (rel == p || rel.rfind(p + "/", 0) == 0) return true;
    return false;
  };
  if (!fs::is_directory(tree + "/pkgs")) { *err = tree + "/pkgs is not a directory"; return ""; }
  static const std::regex rule("(?:^|\\n)(upstream_build|daemonarchy_pkg|nix_pkg)\\(\\s*name\\s*=\\s*\"([^\"]+)\"");
  static const std::regex label_ok("^//[A-Za-z0-9_./+-]*:[A-Za-z0-9_./+=,@-]+$");
  std::set<std::string> labels;
  for (auto it = fs::recursive_directory_iterator(tree + "/pkgs", fs::directory_options::skip_permission_denied); it != fs::recursive_directory_iterator(); ++it) {
    if (!it->is_regular_file() || it->path().filename() != "BUILD.bazel") continue;
    std::string rel = fs::relative(it->path().parent_path(), tree).generic_string();
    if (is_pruned(rel)) continue;
    std::string text = read_all(it->path().string());
    for (std::sregex_iterator i(text.begin(), text.end(), rule), end; i != end; ++i) {
      std::string label = "//" + rel + ":" + (*i)[2].str();
      if (std::regex_match(label, label_ok)) labels.insert(label);
    }
  }
  Json m = Json::object();
  m["format"] = "daemonarchy-manifest/1";
  m["name"] = "everything";
  m["version"] = "1.7.0";
  m["title"] = "Daemonarchy Everything";
  m["description"] = "Every package of the collection that is built: the base and desktop closures plus every upstream_build, daemonarchy_pkg and nix_pkg target of pkgs/ "
                     "that .bazelignore does not prune. Not a distribution to install: it is what `farmctl build ports` builds, to prove that everything builds before a release "
                     "(advisory; base and desktop are the blockers). Generated by `farmctl build everything-manifest --write`; do not edit by hand.";
  m["default"] = false;
  m["arches"] = Json(Json::Arr{Json("amd64"), Json("aarch64")});
  m["includes"] = Json(Json::Arr{Json("base"), Json("desktop")});
  Json roots = Json::array();
  for (const auto& l : labels) { Json r = Json::object(); r["ref"] = "bazel:" + l; r["default"] = true; roots.push(r); }
  m["roots"] = roots;
  std::string out = pretty(m, 2);
  return out + "\n";
}

// ---- the farm and the failures ---------------------------------------------------------------------------------------------------------------
std::string find_farm_config(const std::string& explicit_path, const std::string& repo, std::string* source) {
  if (!explicit_path.empty()) { *source = "--config"; return explicit_path; }
  const char* e = getenv("FARMCTL_FARM");
  if (e && *e) { *source = "$FARMCTL_FARM"; return e; }
  const char* home = getenv("HOME");
  std::vector<std::pair<std::string, std::string>> cands;
  if (home && *home) cands.push_back({std::string(home) + "/.config/farmd/farm.json", "~/.config/farmd/farm.json"});
  cands.push_back({repo + "/fleet/farm.local.json", "fleet/farm.local.json"});
  for (const auto& c : cands) if (fs::exists(c.first)) { *source = c.second; return c.first; }
  return "";
}

std::string abi_of_machine(const std::string& m) {
  if (m == "x86_64" || m == "amd64") return "amd64";
  if (m == "aarch64" || m == "arm64") return "aarch64";
  return "";
}

FarmConfig local_farm(const std::string& machine) {
  FarmConfig c;
  Worker w;
  w.name = "local";
  w.abi = abi_of_machine(machine);
  w.farmd = default_local_endpoint();
  w.ssh = {"sh", "-c"};
  w.cpus = std::max(1u, std::thread::hardware_concurrency());
  w.workdir = c.workdir;
  w.out_root = c.out_root;
  c.workers.push_back(w);
  return c;
}

std::vector<std::string> failed_labels(const std::string& log) { return fanout::failed_labels(log); }

double cache_hit_rate(const std::string& before, const std::string& after) {
  // bazel-remote counts requests by method, kind and status; a GET that answered OK is a hit, NotFound a miss.
  auto count = [](const std::string& text, double* hit, double* miss) {
    std::istringstream is(text);
    std::string line;
    *hit = *miss = 0;
    while (std::getline(is, line)) {
      if (line.empty() || line[0] == '#' || line.find("incoming_requests") == std::string::npos || line.find("method=\"GET\"") == std::string::npos) continue;
      if (line.find("_total") == std::string::npos) continue;
      size_t sp = line.rfind(' ');
      if (sp == std::string::npos) continue;
      double v = atof(line.c_str() + sp + 1);
      if (line.find("status=\"OK\"") != std::string::npos) *hit += v;
      else if (line.find("status=\"NotFound\"") != std::string::npos) *miss += v;
    }
  };
  double h0, m0, h1, m1;
  count(before, &h0, &m0);
  count(after, &h1, &m1);
  double h = h1 - h0, m = m1 - m0;
  if (h + m <= 0) return -1;
  return h / (h + m);
}

namespace {

const char* kHelp =
    "usage: farmctl build world|ports|release [options]      (aliases: farmctl world, farmctl ports, farmctl release)\n"
    "       farmctl build everything-manifest [--tree DIR] [--write]   regenerate profiles/everything.manifest.json\n"
    "\n"
    "  world    build the base manifest: //:world and the rest of the base closure          (gate: blocking)\n"
    "  ports    build the everything manifest: base, desktop and every buildable package     (gate: advisory)\n"
    "  release  build base and desktop (blocking) and, behind them at a lower priority, everything (advisory)\n"
    "\n"
    "  --config FILE        the farm (default: $FARMCTL_FARM, ~/.config/farmd/farm.json, fleet/farm.local.json, else the local farmd as a farm of one)\n"
    "  --commit REF         the commit to build (default HEAD); a dirty tree is refused unless --allow-dirty (only the commit is built)\n"
    "  --manifest NAME|FILE select manifests (repeatable): base, desktop, everything or a manifest file; replaces the command's default\n"
    "  --gate NAME=blocking|advisory   override the gate of a manifest\n"
    "  --targets FILE       build the labels of FILE (one per line) instead of a manifest's closure\n"
    "  --only PATTERN       only labels matching the glob (repeatable)\n"
    "  --abis amd64,aarch64 (default: the ABIs of the farm that the manifest supports)\n"
    "  --chunk N            labels per job (default 100)       --retries N   infrastructure retries per chunk (default 2)\n"
    "  --fail-fast          stop at the first failed chunk (default: keep going, report every failure at the end)\n"
    "  -v, --verbose        besides the steps (===> lines, always shown), everything each package's recipe prints and logs, as it is written\n"
    "  --resume REPORT|LEDGER|DIR   continue a previous run: what its ledger says is built is not built again (same commit), and the run appends to the\n"
    "                       same ledger and logs; a report without a ledger rebuilds only what failed or was left unfinished\n"
    "  --report FILE|DIR    the JSON report (rewritten every progress interval and when the run ends) and, beside it, the ledger FILE.ledger.jsonl of every\n"
    "                       event, written as it happens. A DIR holds release.json, release.ledger.jsonl, release.out and release.err (appended to on --resume).\n"
    "                       Default: ~/.local/state/farmctl/build-COMMAND-COMMIT.json\n"
    "  --supervise          run the driver as a child and start it again with --resume after a crash (a signal, the OOM killer), up to --max-restarts N\n"
    "                       (default 10) within an hour; a result (built, blockers failed, advisory failures, usage, interrupted) is never retried. The run\n"
    "                       directory is --report DIR or --resume DIR, else a new one under ~/.local/state/farmctl/runs; its supervisor.log says what happened\n"
    "  --json               print the JSON report instead of the table\n"
    "  --list               print the resolved targets per manifest and ABI and exit\n"
    "  --no-graph           build the flat list in chunks, without the dependency graph (default: leaves first, each node once, dependents blocked by a failure)\n"
    "  --list-graph         read the dependency graph and print its size, levels, ready set and roots; build nothing\n"
    "  --graph-from FILE    use a graph file (a cached graph: one node per line, then its dependencies, tab separated) instead of querying\n"
    "  --verify-graph       check the graph against `bazel cquery` per ABI on a sample of the labels (--sample N, default 30) and the schedule against the graph; build nothing\n"
    "  --abi-graph          read the graph of each ABI from `bazel cquery` under its platform (no other CPU's nodes, the toolchain's and implicit edges) instead of the union `query`; slower, cached per ABI\n"
    "  --why LABEL          (with --list-graph) print the chain from a manifest root that pulls LABEL in, and what a failure of LABEL would block\n"
    "  --pool               shared task pool (docs/farm-pool.md): the chunks are items of a pool hosted by one worker's farmd; every worker claims up to its slots plus\n"
    "                       --pool-overcommit N (default 2) and an idle worker takes what a busy one has not started; the farmd verifies each claim before work.\n"
    "                       --pool-home NAME (default: the first worker with a farmd)  --pool-claim-ttl S (120)  --pool-lease-ttl S (60). Needs farmds that serve /v1/pool.\n"
    "  --no-gc              do not clean the workers' disks before and after the run (farmctl farm gc --help)\n"
    "  --no-sync            do not distribute the tree         --poll S   seconds between polls (default 15)\n"
    "  --progress-dir DIR   where the progress snapshot for the fleet page is written (default $FARM_PROGRESS_DIR or ~/.local/state/farmd/progress);\n"
    "                       with --report DIR it is also DIR/release.progress.json. --no-progress turns it off.\n"
    "  --fleet-url URL      also publish the run's progress to the farmd-fleet service (POST URL/v1/builds/RUN_ID; default $FARM_FLEET_URL); its tasks\n"
    "                       carry the label build=RUN_ID. --fleet-token-file FILE (default $FARM_FLEET_TOKEN_FILE) holds the service's publish token.\n"
    "  --progress-interval S   seconds between the progress lines, one per manifest and ABI (default 15)\n"
    "  --no-background-everything   (release) do not build everything behind the blockers\n"
    "  --detach             run the build as a farmd job on the local farmd and return its task id (farmctl task attach ID)\n"
    "  --repo DIR           the checkout\n"
    "\n"
    "Exit: 0 every selected blocking manifest built (and advisory ones too), 1 a blocker failed or the build could not run, 2 usage,\n"
    "3 only advisory manifests failed, 130 cancelled. Ctrl-C cancels every submitted task.\n";

struct ManifestPlan {
  std::string name, title, gate;
  std::map<std::string, std::vector<std::string>> targets;   // by ABI
  std::vector<std::string> unbuilt;
  bool background = false;
};

struct Failure { std::string worker, task, note; size_t blocks = 0; std::vector<std::string> samples; };
struct Outcome {
  std::map<std::string, std::set<std::string>> built, pending;       // by ABI
  std::map<std::string, std::map<std::string, Failure>> failed;      // by ABI, by label
  std::map<std::string, std::map<std::string, std::string>> blocked; // by ABI, by label: the failed root it waits on
  std::map<std::string, std::string> excluded;
  std::set<std::string> away, workers_used;
};

std::mutex g_out_mu;

// Workers keep a few Bazel output bases per architecture, named "<prefix>-<abi>-<slot>" and reused to stay warm. Slots are counted inside one
// process, so two builds running at once would build in the same base, and one's clean-up removes what the other is using. Each build therefore
// takes the first prefix nobody holds: rel, rel2, rel3 ... (a lock file on this host, dropped when the process ends).
class BaseNames {
 public:
  BaseNames() {
    const char* home = getenv("HOME");
    if (!home || !*home) return;
    std::string dir = home;
    for (const char* part : {"/.local", "/state", "/farmctl", "/base-locks"}) { dir += part; mkdir(dir.c_str(), 0700); }
    for (int i = 1; i <= 16 && fd_ < 0; i++) {
      const std::string name = i == 1 ? "rel" : "rel" + std::to_string(i);
      int fd = open((dir + "/" + name).c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0600);
      if (fd < 0) return;
      if (flock(fd, LOCK_EX | LOCK_NB) == 0) { fd_ = fd; name_ = name; }
      else close(fd);
    }
  }
  ~BaseNames() { if (fd_ >= 0) close(fd_); }
  BaseNames(const BaseNames&) = delete;
  const std::string& prefix() const { return name_; }

 private:
  int fd_ = -1;
  std::string name_ = "rel";
};
void sigint(int) { g_interrupted = 1; }

// Reads the chunk results into the outcome; the log of a failed chunk says which labels failed.
void evaluate(Env& env, const fanout::RunResult& rr, Outcome* o) {
  (void)env;
  for (const auto& ck : rr.chunks) {
    if (ck.worker) o->workers_used.insert(ck.worker->name);
    if (ck.state == "built") { o->built[ck.abi].insert(ck.targets.begin(), ck.targets.end()); continue; }
    if (ck.state != "failed") { o->pending[ck.abi].insert(ck.targets.begin(), ck.targets.end()); continue; }
    const std::vector<std::string>& bad = ck.failed_labels;   // read from the log when the chunk ended
    Failure f;
    f.worker = ck.worker ? ck.worker->name : "";
    f.task = ck.tid;
    if (bad.empty()) {   // the log did not say which: the whole chunk is suspect
      f.note = !ck.error.empty() ? ck.error : ck.failed.empty() ? "chunk failed" : "chunk failed: " + ck.failed[0];
      for (const auto& t : ck.targets) o->failed[ck.abi][t] = f;
      continue;
    }
    f.note = ck.error;
    for (const auto& l : bad) o->failed[ck.abi][l] = f;
    for (const auto& t : ck.targets) if (!std::count(bad.begin(), bad.end(), t)) o->pending[ck.abi].insert(t);   // skipped behind a failure: rebuilt on --resume
  }
  for (const auto& kv : rr.excluded) o->excluded[kv.first] = kv.second;
  for (const auto& kv : rr.away) o->away.insert(kv.first);
}

std::string join_names(const std::set<std::string>& s) {
  std::string o;
  for (const auto& x : s) o += (o.empty() ? "" : ",") + x;
  return o;
}

std::string scrape_metrics(const std::string& cache_url) {
  if (cache_url.empty()) return "";
  Response r;
  std::string err;
  if (!http_request(cache_url, "GET", "/metrics", {}, "", &r, &err, 10) || r.status != 200) return "";
  return r.body;
}

std::string iso_now(double t) {
  time_t tt = static_cast<time_t>(t);
  struct tm tmv;
  gmtime_r(&tt, &tmv);
  char b[40];
  strftime(b, sizeof b, "%Y-%m-%dT%H:%M:%SZ", &tmv);
  return b;
}

bool glob_any(const std::vector<std::string>& pats, const std::string& label) {
  if (pats.empty()) return true;
  for (const auto& p : pats) if (fnmatch(p.c_str(), label.c_str(), 0) == 0) return true;
  return false;
}

}  // namespace

// The highest pool_seq the ledger holds for a pool: a resumed run does not write the pool's earlier events again.
static long long max_pool_seq(const std::string& ledger_path, const std::string& pool_id) {
  std::ifstream in(ledger_path);
  std::string line;
  long long best = 0;
  while (std::getline(in, line)) {
    if (line.find("\"pool_seq\"") == std::string::npos) continue;
    Json j;
    if (Json::parse(line, &j, nullptr) && j.get("pool").str() == pool_id) best = std::max(best, j.get("pool_seq").as_int());
  }
  return best;
}

namespace {

const std::set<std::string>& build_value_flags() {
  static const std::set<std::string> kFlags = {
      "max-restarts", "config", "commit", "manifest", "gate", "targets", "only", "abis", "chunk", "retries", "resume",
      "report", "graph-from", "why", "sample", "poll", "progress-interval", "repo", "tree", "label", "progress-dir",
      "component", "fleet-url", "fleet-token-file", "pool-home", "pool-overcommit", "pool-claim-ttl", "pool-lease-ttl"};
  return kFlags;
}

const std::set<std::string>& build_bool_flags() {
  static const std::set<std::string> kFlags = {
      "supervise", "allow-dirty", "no-graph", "list-graph", "verify-graph", "abi-graph", "no-gc", "fail-fast",
      "keep-going", "json", "list", "no-sync", "no-background-everything", "no-progress", "detach", "write", "pool",
      "verbose", "json-events", "help", "h"};
  return kFlags;
}

struct ReportRow {
  std::string name, gate, abi, status;
  size_t targets, built, failed, blocked, pending;
};

struct ReportInfo {
  std::vector<ReportRow> rows;
  int rc = kOk;
  bool blocker_bad = false, advisory_bad = false, blocker_failed = false;
};

struct ReleaseBuildRunner {
  Env& env;
  const std::string& sub;
  const std::vector<std::string>& args;

  ParsedArgs a;
  std::string err;

  std::string resume_ledger;
  LedgerState lstate0;
  bool ledger_resume = false;
  bool report_resume = false;

  std::string commit;
  FarmConfig cfg;
  Profile prof;
  std::string config_path;

  std::vector<ManifestPlan> plans;
  std::string report_arg, report_path, ledger_path;
  bool dir_mode = false;
  bool verify_graph = false;
  bool dry = false;

  Ledger ledger;
  Progress prog;
  RateTracker rates;

  std::map<std::string, std::set<std::string>> seeded;               // manifest targets an earlier run built, by ABI
  std::map<std::string, std::set<std::string>> ledger_built;         // every node the ledger records as built on this commit, by ABI
  std::unique_ptr<Heartbeat> beat;                                   // declared after prog: stops before it is destroyed
  size_t seeded_n = 0;
  std::map<std::string, std::vector<std::string>> label_manifests;
  std::set<std::string> excluded_logged, ledgered, early;
  std::mutex early_mu;

  size_t chunk = 100;
  int retries = 2;
  double poll = 15;
  double t0 = 0;
  std::vector<Worker> all_workers;
  std::map<std::string, long long> freed_kb;
  Json gc_log = Json::array();
  std::mutex gc_mu;
  std::map<std::string, std::string> sync_excluded;

  std::map<std::string, std::vector<std::string>> fg, bg;
  std::string cache_url, metrics_before, metrics_after;
  std::unique_ptr<GraphFeed> gfeed;
  std::function<bool(const std::string&, const std::vector<std::string>&, std::set<std::string>*)> closure_fn;

  std::atomic<bool> failed_any{false};
  fanout::Shared shared;
  std::map<std::string, double> gc_started;
  std::vector<std::thread> gc_threads;
  std::mutex pmu;
  std::map<std::string, std::map<std::string, char>> lstate;
  std::map<std::string, std::string> live_ex;
  Outcome last_outcome;
  std::map<std::string, std::array<double, 4>> capinfo;
  size_t last_up = 0;
  std::map<std::string, Json> stalls;
  std::set<std::string> last_low;
  bool snap_on_signal = false;
  double last_print = -1e18;
  double interval = 15;

  std::mutex view_mu;
  std::map<std::string, steps::View> views;
  bool json_events = false;
  bool verbose = false;
  double last_running_line = -1e18;

  std::unique_ptr<BaseNames> bases;
  HostRequirements reqs;   // what each job requires of its worker: the baseline of fleet/config.json and the declarations of its build-time closure
  std::vector<std::unique_ptr<pool::JsonAuthority>> pool_auths;
  std::mutex pool_mu;
  std::string label;
  fanout::Hooks hfg, hbg;
  fanout::RunResult rfg, rbg;
  Outcome final_out;
  bool interrupted = false;

  ReleaseBuildRunner(Env& env_, const std::string& sub_, const std::vector<std::string>& args_)
      : env(env_), sub(sub_), args(args_) {}

  int fail(const std::string& m) const {
    fprintf(stderr, "farmctl build: %s\n", m.c_str());
    return static_cast<int>(kBlockerFailed);
  }

  void node_event(const std::string& ev, const std::string& abi, const std::string& lbl,
                  const std::string& worker, const std::string& task, const std::string& note, const std::string& by) {
    if (!ledger.is_open()) return;
    Json j = Json::object();
    j["commit"] = commit; j["abi"] = abi; j["label"] = lbl;
    Json ms = Json::array();
    auto it = label_manifests.find(abi + "\n" + lbl);
    if (it != label_manifests.end()) for (const auto& m : it->second) ms.push(m);
    j["manifests"] = ms;
    if (!worker.empty()) j["worker"] = worker;
    if (!task.empty()) j["task"] = task;
    if (!note.empty()) j["note"] = note;
    if (!by.empty()) j["by"] = by;
    ledger.append(ev, j);
  }

  void note_excluded(const std::string& w, const std::string& why) {
    if (!ledger.is_open() || !excluded_logged.insert(w + "|" + why).second) return;
    Json j = Json::object();
    j["worker"] = w; j["reason"] = why;
    ledger.append("worker_excluded", j);
  }

  void note_gc(const std::string& when, const std::vector<gc::Result>& rs) {
    std::lock_guard<std::mutex> l(gc_mu);
    for (const auto& r : rs) {
      env.log("gc " + when + ": " + gc::summary_line(r));
      for (const auto& x : r.removed) env.log("gc " + when + ":   " + r.worker + " removed " + x.name + " (" + x.reason + ")");
      freed_kb[r.worker] += r.freed_kb;
      Json j = gc::to_json(r);
      j["when"] = when;
      gc_log.push(j);
      if (ledger.is_open()) { Json e = j; e["summary"] = gc::summary_line(r); ledger.append("gc", e); }
    }
  }

  // Returns false when the command has finished early (exit_code is set).
  bool parse_cli(int* exit_code) {
    if (sub == "--help" || sub == "-h" || sub == "help") { fputs(kHelp, stdout); *exit_code = 0; return false; }
    std::vector<std::string> argv = args;
    for (auto& x : argv) if (x == "-v") x = "--verbose";
    if (!parse_args(argv, build_value_flags(), build_bool_flags(), false, &a, &err)) {
      fprintf(stderr, "farmctl: %s\n%s", err.c_str(), kHelp);
      *exit_code = kUsage;
      return false;
    }
    if (a.has("help") || a.has("h")) { fputs(kHelp, stdout); *exit_code = 0; return false; }
    if (sub == "everything-manifest") {
      std::string tree = a.has("tree") ? a.get("tree") : env.repo;
      std::string text = generate_everything(tree, &err);
      if (text.empty()) { *exit_code = fail(err); return false; }
      if (a.has("write")) {
        std::ofstream f(tree + "/profiles/everything.manifest.json");
        f << text;
        fprintf(stderr, "wrote %s/profiles/everything.manifest.json\n", tree.c_str());
      } else {
        fputs(text.c_str(), stdout);
      }
      *exit_code = 0;
      return false;
    }
    if (sub != "world" && sub != "ports" && sub != "release") { fputs(kHelp, stderr); *exit_code = kUsage; return false; }
    if (a.has("supervise")) { *exit_code = supervise_build(sub, args); return false; }   // the driver runs as a child of this process and is resumed after a crash (build_supervisor.hpp)
    if (!a.pos.empty()) { fprintf(stderr, "farmctl build: unexpected argument %s\n", a.pos[0].c_str()); *exit_code = kUsage; return false; }
    return true;
  }

  bool load_resume_ledger(int* exit_code) {
    // --resume names a report, a ledger or the directory of a run; when its ledger exists the run continues it (the same commit unless --commit says
    // otherwise, the built nodes are not scheduled again, new events and logs are appended). Without a ledger the report says what to rebuild.
    if (a.has("resume")) {
      std::string lp = ledger_path_for(a.get("resume"));
      if (fs::is_regular_file(lp)) {
        std::string rerr;
        if (!replay_ledger(lp, &lstate0, &rerr)) { *exit_code = fail(rerr); return false; }
        ledger_resume = true;
        resume_ledger = lp;
      }
    }
    report_resume = a.has("resume") && !ledger_resume;
    return true;
  }

  bool resolve_commit_and_check_dirty(int* exit_code) {
    std::string ref = a.has("commit") || !ledger_resume || lstate0.commit.empty() ? a.get("commit", "HEAD") : lstate0.commit;
    try { commit = resolve_commit(env, ref); } catch (const std::exception& e) { *exit_code = fail(e.what()); return false; }
    std::string head;
    try { head = resolve_commit(env, "HEAD"); } catch (const std::exception&) {}
    ExecResult st = env.git({"status", "--porcelain", "--untracked-files=no"});
    bool dirty = st.rc == 0 && !trim(st.out).empty();
    if (dirty && commit == head) {
      if (!a.has("allow-dirty")) {
        fprintf(stderr, "farmctl build: the working tree has uncommitted changes, and the farm builds a commit, not your files.\n"
                        "  Commit them, build another commit with --commit, or pass --allow-dirty to build %s without them.\n", commit.substr(0, 12).c_str());
        *exit_code = kUsage;
        return false;
      }
      fprintf(stderr, "farmctl build: warning: uncommitted changes are NOT built; only commit %s is\n", commit.substr(0, 12).c_str());
    }
    return true;
  }

  bool load_farm_and_profile(int* exit_code) {
    std::string source;
    config_path = find_farm_config(a.get("config"), env.repo, &source);
    if (!load_profile(env.repo, &prof, &err)) { *exit_code = fail(err); return false; }
    if (!config_path.empty()) {
      if (!load_config(config_path, &cfg, &err)) { *exit_code = fail(err); return false; }
    } else {
      struct utsname u {};
      uname(&u);
      cfg = local_farm(u.machine);
      source = "the local farmd (a farm of one)";
      if (cfg.workers[0].abi.empty()) { *exit_code = fail(std::string("cannot tell the ABI of this host (") + u.machine + "): give a farm with --config"); return false; }
    }
    env.log("farm: " + (config_path.empty() ? source : config_path + " (" + source + ")"));
    return true;
  }

  bool handle_detach(int* exit_code) {
    if (!a.has("detach")) return true;
    const auto& kBoolFlags = build_bool_flags();
    std::string cmd = "farmctl build " + sub + " --commit " + commit + " --repo " + sh_quote(env.repo);
    if (!config_path.empty()) { std::string abs = fs::absolute(config_path).string(); cmd += " --config " + sh_quote(abs); }
    for (const auto& kv : a.opt) {
      static const std::set<std::string> skip = {"detach", "commit", "repo", "config", "report", "help", "h"};
      if (skip.count(kv.first)) continue;
      for (const auto& v : kv.second) cmd += " --" + kv.first + (kBoolFlags.count(kv.first) ? "" : " " + sh_quote(v));
    }
    std::string report = a.has("report") ? a.get("report") : "$HOME/.local/state/farmctl/build-" + sub + "-" + commit.substr(0, 12) + ".json";
    std::string script = "mkdir -p $HOME/.local/state/farmctl && exec " + cmd + " --report " + (a.has("report") ? sh_quote(report) : report);
    Worker local;
    local.name = "local"; local.farmd = default_local_endpoint();
    Submitted s = env.submit(local, "build-" + sub + "-" + commit.substr(0, 12) + "-" + std::to_string(static_cast<long long>(env.now())), 7 * 24 * 3600, "origin", "build", script);
    if (s.kind != Sub::Ok) { *exit_code = fail("the local farmd did not take the job (" + s.error + "); is it running? (farmctl status)"); return false; }
    printf("%s\n", s.id.c_str());
    fprintf(stderr, "farmctl build: running as farmd task %s on the local farmd; follow it with `farmctl task attach %s` (the detach key leaves it running).\n"
                    "The report will be %s on the host of that farmd.\n", s.id.c_str(), s.id.c_str(), report.c_str());
    *exit_code = 0;
    return false;
  }

  bool resolve_manifests_and_plans(int* exit_code) {
    std::vector<std::string> specs = a.all("manifest");
    bool background = false;
    if (specs.empty()) {
      if (sub == "world") specs = {"base"};
      else if (sub == "ports") specs = {"everything"};
      else { specs = {"base", "desktop"}; background = !a.has("no-background-everything"); }
    }
    std::map<std::string, std::string> gates;
    for (const auto& g : a.all("gate")) {
      size_t eq = g.find('=');
      if (eq == std::string::npos || (g.substr(eq + 1) != "blocking" && g.substr(eq + 1) != "advisory")) {
        fprintf(stderr, "farmctl build: --gate wants NAME=blocking|advisory\n");
        *exit_code = kUsage;
        return false;
      }
      gates[g.substr(0, eq)] = g.substr(eq + 1);
    }
    std::vector<std::string> only = a.all("only");

    // a previous report: what failed or was left, per manifest and ABI
    std::map<std::string, std::map<std::string, std::vector<std::string>>> resume;   // manifest -> abi -> labels
    std::map<std::string, std::string> resume_gate;
    if (a.has("resume") && ledger_resume) {   // the ledger names the manifests; their targets are resolved again and what is built is taken out below
      if (a.all("manifest").empty() && !a.has("targets")) {
        specs.clear();
        background = false;
        for (const auto& m : lstate0.manifests) {
          if (m.name == "targets") { *exit_code = fail("the run being continued built a --targets file: give it again with --targets FILE"); return false; }
          resume_gate[m.name] = m.gate;
          if (m.background) background = !a.has("no-background-everything"); else specs.push_back(m.name);
        }
        if (specs.empty() && !background) { *exit_code = fail("the ledger " + resume_ledger + " has no run to continue (no run_start)"); return false; }
      }
    } else if (a.has("resume")) {
      bool ok = false;
      std::string text = read_all(a.get("resume"), &ok), perr;
      Json rj;
      if (!ok || !Json::parse(text, &rj, &perr)) { *exit_code = fail("cannot read the report " + a.get("resume") + (perr.empty() ? "" : ": " + perr)); return false; }
      for (const auto& m : rj.get("manifests").arr()) {
        std::string n = m.get("name").str();
        resume_gate[n] = m.get("gate").str();
        for (const auto& kv : m.get("abis").obj()) {
          std::vector<std::string> labels;
          for (const auto& f : kv.second.get("failed").arr()) labels.push_back(f.get("label").str());
          for (const auto& p : kv.second.get("pending").arr()) labels.push_back(p.str());
          for (const auto& b : kv.second.get("blocked").arr()) labels.push_back(b.get("label").str());
          if (!labels.empty()) resume[n][kv.first] = labels;
        }
      }
      if (a.all("manifest").empty()) { specs.clear(); for (const auto& kv : resume_gate) specs.push_back(kv.first); background = false; }
      if (resume.empty()) { fprintf(stderr, "farmctl build: nothing failed or unfinished in %s: nothing to resume\n", a.get("resume").c_str()); *exit_code = kOk; return false; }
    }

    std::set<std::string> farm_abis;
    for (const auto& w : cfg.workers) farm_abis.insert(w.abi);
    std::vector<std::string> want_abis = a.has("abis") ? split(a.get("abis"), ',') : std::vector<std::string>(farm_abis.begin(), farm_abis.end());
    for (const auto& x : want_abis) if (x != "amd64" && x != "aarch64") { fprintf(stderr, "farmctl build: unknown ABI %s\n", x.c_str()); *exit_code = kUsage; return false; }
    {
      // A worker of an ABI this run does not build gets no chunk, so it is not given a tree, its disk is not cleaned and it does not count as away: with
      // --abis aarch64 the amd64 workers (a cloud node with a small disk, say) are left alone entirely.
      std::vector<Worker> mine;
      for (const auto& w : cfg.workers) {
        if (std::count(want_abis.begin(), want_abis.end(), w.abi)) mine.push_back(w);
        else env.log(w.name + ": not part of this run (it is " + w.abi + "; the run builds " + join_names(std::set<std::string>(want_abis.begin(), want_abis.end())) + ")");
      }
      cfg.workers = mine;
    }

    std::vector<std::string> list_specs = specs;
    if (background) list_specs.push_back("everything");
    Loader loader(env, commit);
    if (a.has("targets")) {
      bool ok = false;
      std::string text = read_all(a.get("targets"), &ok);
      if (!ok) { *exit_code = fail("cannot read " + a.get("targets")); return false; }
      ManifestPlan p;
      p.name = "targets";
      p.title = "targets of " + a.get("targets");
      std::vector<std::string> labels;
      for (const auto& l : split(text, '\n')) { std::string t = trim(l); if (!t.empty() && t[0] != '#') labels.push_back(t); }
      for (const auto& abi : want_abis) p.targets[abi] = labels;
      plans.push_back(p);
    } else {
      for (size_t i = 0; i < list_specs.size(); i++) {
        Json m;
        std::string name;
        if (!loader.load(list_specs[i], &m, &name, &err)) { *exit_code = fail(err); return false; }
        ManifestPlan p;
        p.name = name;
        p.title = m.get("title").str();
        p.background = background && i + 1 == list_specs.size();
        for (const auto& abi : want_abis) {
          if (!arch_ok(m.get("arches"), abi)) continue;
          Resolved r;
          if (!resolve(loader, m, abi, &r, &err)) { *exit_code = fail(err); return false; }
          Targets t = targets_for(env, commit, r.refs, abi);
          p.targets[abi] = t.labels;
          for (const auto& u : t.unbuilt) if (std::find(p.unbuilt.begin(), p.unbuilt.end(), u) == p.unbuilt.end()) p.unbuilt.push_back(u);
        }
        plans.push_back(p);
      }
    }
    for (auto& p : plans) {
      if (p.name == "targets") p.gate = sub == "ports" ? "advisory" : "blocking";
      else p.gate = gates.count(p.name) ? gates[p.name] : resume_gate.count(p.name) && !resume_gate[p.name].empty() ? resume_gate[p.name] : default_gate(p.name);
      for (auto& kv : p.targets) {
        std::vector<std::string> keep;
        std::set<std::string> res;
        bool resuming = a.has("resume") && !ledger_resume;
        if (resuming) { auto it = resume.find(p.name); if (it != resume.end() && it->second.count(kv.first)) res.insert(it->second[kv.first].begin(), it->second[kv.first].end()); }
        for (const auto& l : kv.second) if (glob_any(only, l) && (!resuming || res.count(l))) keep.push_back(l);
        kv.second = keep;
      }
    }
    if (a.has("list")) {
      for (const auto& p : plans) {
        printf("# %s (%s)\n", p.name.c_str(), p.gate.c_str());
        for (const auto& kv : p.targets) { printf("# %s: %zu targets\n", kv.first.c_str(), kv.second.size()); for (const auto& l : kv.second) printf("%s %s\n", kv.first.c_str(), l.c_str()); }
        for (const auto& u : p.unbuilt) printf("# no target yet: %s\n", u.c_str());
      }
      *exit_code = kOk;
      return false;
    }
    size_t total = 0;
    for (const auto& p : plans) for (const auto& kv : p.targets) total += kv.second.size();
    if (total == 0) { *exit_code = fail("no targets to build (check --manifest, --only and --abis)"); return false; }
    return true;
  }

  std::set<std::string> cache_urls() const {   // the remote caches this run's workers fill and read
    std::set<std::string> out;
    for (const auto& w : cfg.workers) {
      const std::string& u = w.cache_url.empty() ? cfg.cache_url : w.cache_url;
      if (!u.empty()) out.insert(u);
    }
    return out;
  }

  bool init_ledger_and_progress(int* exit_code) {
    // The report is rewritten as the run goes; the ledger records every event as it happens, so a run that is killed leaves both. A --report DIR keeps
    // release.json, release.ledger.jsonl and the logs release.out and release.err together; a restart into it appends to all of them.
    report_arg = a.get("report");
    if (report_arg.empty() && ledger_resume) report_arg = a.get("resume").size() > 13 && a.get("resume").compare(a.get("resume").size() - 13, 13, ".ledger.jsonl") == 0 ? report_path_for(a.get("resume")) : a.get("resume");
    dir_mode = !report_arg.empty() && (report_arg.back() == '/' || fs::is_directory(report_arg));
    report_path = report_arg;
    if (report_path.empty()) { const char* home = getenv("HOME"); report_path = std::string(home ? home : ".") + "/.local/state/farmctl/build-" + sub + "-" + commit.substr(0, 12) + ".json"; }
    else if (dir_mode) report_path = report_path_for(report_arg);
    ledger_path = ledger_resume ? resume_ledger : dir_mode ? ledger_path_for(report_arg) : ledger_path_for(report_path);
    verify_graph = a.has("verify-graph");
    dry = a.has("list-graph") || verify_graph;
    if (!dry) {
      std::error_code ec;
      fs::create_directories(fs::path(report_path).parent_path(), ec);
      if (dir_mode) {   // the logs of every run of the release in one place
        std::string d = report_path_for(report_arg);
        d = d.substr(0, d.size() - std::string("/release.json").size());
        if (!freopen((d + "/release.out").c_str(), "a", stdout) || !freopen((d + "/release.err").c_str(), "a", stderr)) { *exit_code = fail("cannot open the logs in " + d); return false; }
        setvbuf(stderr, nullptr, _IOLBF, 0);
      }
      if (!ledger.open(ledger_path, &err)) { *exit_code = fail(err); return false; }
    }
    // The progress snapshot the fleet page reads (release_progress.hpp): the stage of the run and how far it is from its goal.
    {
      // A component build (farmctl build --farm) is not a release: it has a name of its own, so two of them on one commit stay two.
      std::string rid = a.has("component") ? "build-" + commit.substr(0, 12) + "-" + std::to_string(getpid())
                        : dir_mode ? fs::path(report_path).parent_path().filename().string() : sub + "-" + commit.substr(0, 12);
      if (rid.empty()) rid = sub + "-" + commit.substr(0, 12);
      for (auto& ch : rid) if (!isalnum(static_cast<unsigned char>(ch)) && ch != '-' && ch != '_' && ch != '.') ch = '_';
      std::vector<std::string> pp;
      if (!dry && !a.has("no-progress")) {
        std::string pd = a.has("progress-dir") ? a.get("progress-dir") : default_progress_dir();
        pp.push_back(pd + "/" + rid + ".json");
        if (dir_mode) pp.push_back(fs::path(report_path).parent_path().string() + "/release.progress.json");
      }
      Json base = Json::object();
      char hn[256] = "";
      gethostname(hn, sizeof hn);
      base["run_id"] = rid; base["command"] = sub; base["commit"] = commit; base["host"] = std::string(hn); base["pid"] = static_cast<long long>(getpid());
      base["report"] = report_path; base["resumed"] = ledger_resume;
      if (a.has("component")) base["component"] = a.get("component");
      base["started"] = static_cast<long long>(std::time(nullptr));
      prog.open(pp, base);
      beat.reset(new Heartbeat(prog));   // the end-of-run disk clean-up can take minutes with nothing else to report
      const char* fu = getenv("FARM_FLEET_URL");
      const char* ft = getenv("FARM_FLEET_TOKEN_FILE");
      prog.set_fleet(a.has("fleet-url") ? a.get("fleet-url") : std::string(fu ? fu : ""), a.has("fleet-token-file") ? a.get("fleet-token-file") : std::string(ft ? ft : ""));
      env.build_label = rid;   // every chunk task carries build=RUN_ID, so the fleet page groups them
    }
    // What the ledger says is built on this commit is not built again. On another commit nothing is taken on trust: the nodes are scheduled again and
    // the remote cache answers for what did not change.
    if (ledger_resume) {
      if (lstate0.commit != commit && !lstate0.commit.empty())
        env.log("resume: the ledger " + resume_ledger + " is for commit " + lstate0.commit.substr(0, 12) + ", this run is on " + commit.substr(0, 12) +
                ": nothing is taken as built; the remote cache answers for what did not change");
      // A node is "built" because its outputs are in the remote cache. A run that uses none of the caches the earlier runs filled cannot get them, so
      // it takes nothing as built. (A ledger from before caches were recorded is trusted; an entry evicted since is simply rebuilt by whatever needs it.)
      const std::set<std::string>& filled = lstate0.caches[commit];
      bool obtainable = filled.empty();
      for (const auto& u : cache_urls()) obtainable = obtainable || filled.count(u) != 0;
      if (!obtainable) env.log("resume: this run uses none of the remote caches that the earlier runs filled: nothing is taken as built");
      else for (const auto& p : plans) for (const auto& kv : p.targets) {
        ledger_built[kv.first] = lstate0.built_for(commit, kv.first);
        for (const auto& l : kv.second) if (ledger_built[kv.first].count(l) && seeded[kv.first].insert(l).second) seeded_n++;
      }
      env.log(fmt("resume: %zu nodes already built on %s per %s (%zu runs, %zu events%s)", seeded_n, commit.substr(0, 12).c_str(), resume_ledger.c_str(), lstate0.runs, lstate0.events,
                  lstate0.torn ? fmt(", %zu damaged lines skipped", lstate0.torn).c_str() : ""));
    }
    { Json pj = Json::object(); pj["already_built"] = static_cast<long long>(seeded_n); prog.merge(pj); }
    {
      Json j = Json::object();
      j["command"] = sub; j["commit"] = commit; j["pid"] = static_cast<long long>(getpid());
      j["resumed"] = ledger_resume; j["already_built"] = static_cast<long long>(seeded_n);
      { Json cl = Json::array(); for (const auto& u : cache_urls()) cl.push(u); j["caches"] = cl; }
      j["farm"] = config_path.empty() ? "local" : config_path;
      Json wl = Json::array();
      for (const auto& w : cfg.workers) wl.push(w.name);
      j["workers"] = wl;
      Json ms = Json::array();
      for (const auto& p : plans) {
        Json m = Json::object();
        m["name"] = p.name; m["gate"] = p.gate; m["background"] = p.background;
        Json ab = Json::object();
        for (const auto& kv : p.targets) ab[kv.first] = static_cast<long long>(kv.second.size());
        m["targets"] = ab;
        ms.push(m);
      }
      j["manifests"] = ms;
      j["chunk"] = static_cast<long long>(std::max(1, atoi(a.get("chunk", "100").c_str())));
      j["report"] = report_path;
      if (ledger.is_open()) ledger.append("run_start", j);
    }
    for (const auto& p : plans) for (const auto& kv : p.targets) for (const auto& l : kv.second) label_manifests[kv.first + "\n" + l].push_back(p.name);
    return true;
  }

  bool sync_and_prepare_targets(int* exit_code) {
    chunk = static_cast<size_t>(std::max(1, atoi(a.get("chunk", "100").c_str())));
    retries = atoi(a.get("retries", "2").c_str());
    poll = atof(a.get("poll", "15").c_str());
    t0 = env.now();
    // Disk space is part of the release cycle: what earlier runs left on the workers is removed first (output bases unused for two hours; trees go through
    // the shard sync's own gc), and again when the run ends, however it ends. What was freed is reported per worker.
    all_workers = cfg.workers;
    if (!a.has("no-gc") && !a.has("list-graph")) {
      prog.stage("gc", "removing what earlier runs left on the workers");
      gc::Options go;
      go.max_age = 7200; go.trees = false;
      note_gc("before", gc::gc_all(env, cfg, all_workers, go));
    }
    if (!a.has("no-sync")) {
      // Every worker is given the tree: a worker whose farmd answers slowly under load (it may take longer than a status call is given) is still a worker.
      // Only a worker that cannot get the tree is left out, and the run says why.
      std::vector<Worker> live = cfg.workers;
      prog.stage("sync", "giving every worker the source tree");
      prepare_shards(env, cfg, commit, true);   // on demand: a chunk is given the shards of its closure (the whole tree when there is none, below)
      if (cfg.lazy_shards) {   // the repository rules that read the workspace (@freebsd_sysroot, @systree): no query sees their files, every worker needs them
        std::string mf = env.git({"show", commit + ":build/sysroot/manifest.txt"}).out, mb = env.git({"show", commit + ":MODULE.bazel"}).out;
        if (mf.empty()) { cfg.lazy_shards = false; env.log("source: the sysroot manifest of the commit cannot be read; giving every worker the whole tree"); }
        else {
          cfg.lazy_extra_base = workspace_repo_shards(srcsync::ShardMap(cfg.manifest), mf, mb);
          env.log(fmt("source: %zu shards that the sysroot and @systree repository rules read are in every worker's baseline", cfg.lazy_extra_base.size()));
        }
      }
      std::map<std::string, Json> res;
      std::map<std::string, std::string> errs;
      parallel(live, [&](const Worker& w) { return sync_one(env, cfg, w, commit); }, &res, &errs);
      for (const auto& kv : errs) { sync_excluded[kv.first] = "sync failed: " + kv.second.substr(0, 100); env.log("excluded: " + kv.first + " (" + sync_excluded[kv.first] + ")"); note_excluded(kv.first, sync_excluded[kv.first]); }
      cfg.workers.clear();
      for (const auto& w : live) if (!errs.count(w.name)) cfg.workers.push_back(w);
      if (cfg.workers.empty()) { *exit_code = fail("no worker could be given the tree: " + (sync_excluded.empty() ? std::string("is farmd running? (farmctl status)") : sync_excluded.begin()->second)); return false; }
      env.log(fmt("workers up: %zu of %zu", cfg.workers.size(), live.size() + 0));
      { Json pj = Json::object(), w = Json::object(); w["up"] = static_cast<long long>(cfg.workers.size()); w["total"] = static_cast<long long>(live.size()); pj["workers"] = w; prog.merge(pj); }
    }

    std::map<std::string, std::set<std::string>> fgset;
    for (const auto& p : plans) if (!p.background) for (const auto& kv : p.targets) fgset[kv.first].insert(kv.second.begin(), kv.second.end());
    for (const auto& kv : fgset) fg[kv.first].assign(kv.second.begin(), kv.second.end());
    for (const auto& p : plans) if (p.background) for (const auto& kv : p.targets) for (const auto& l : kv.second) if (!fgset[kv.first].count(l)) bg[kv.first].push_back(l);
    for (auto it = bg.begin(); it != bg.end();) it = it->second.empty() ? bg.erase(it) : std::next(it);
    if (!seeded.empty()) {   // the flat list is built in chunks: what is built is not put in one
      for (auto* m : {&fg, &bg}) {
        for (auto& kv : *m) { std::vector<std::string> keep; for (const auto& l : kv.second) if (!seeded[kv.first].count(l)) keep.push_back(l); kv.second = keep; }
        for (auto it = m->begin(); it != m->end();) it = it->second.empty() ? m->erase(it) : std::next(it);
      }
    }
    cache_url = cfg.cache_url;
    for (const auto& w : cfg.workers) if (cache_url.empty()) cache_url = w.cache_url;
    metrics_before = scrape_metrics(cache_url);
    return true;
  }

  int run_verify_graph_mode(const GraphResult& g, const std::map<std::string, GraphResult>& gabi,
                            const std::set<std::string>& abis_in,
                            const std::map<std::string, std::vector<std::string>>& wanted_abi,
                            const std::map<std::string, DepMap>& abi_deps) {
    auto deps_of = [&](const std::string& abi) -> const DepMap& { auto it = gabi.find(abi); return it == gabi.end() ? g.deps : it->second.deps; };
    VerifyReport vr;
    vr.nodes = g.deps.size();
    vr.edges = g.edges;
    size_t n = a.has("sample") ? static_cast<size_t>(std::max(1, atoi(a.get("sample").c_str()))) : 30;
    std::map<std::string, std::vector<std::string>> sample;
    for (const auto& abi : abis_in) {
      for (const auto& l : pick_sample(wanted_abi.at(abi), n)) if (abi_deps.at(abi).count(l)) sample[abi].push_back(l);
      vr.schedule_violations = check_schedule(abi_deps.at(abi), chunk, &vr.schedule_rounds);
      if (!vr.schedule_violations.empty()) break;
    }
    vr.dangling = dangling_edges(g.deps);
    vr.query_errors = g.query_errors;
    vr.pc_gaps = pc_requires_gaps(g.deps, scan_pc_files(env.repo));
    env.log(fmt("verify-graph: %zu labels per ABI against cquery under //build/platforms:freebsd_<abi> (read only, on %s)", n, query_worker(cfg) ? query_worker(cfg)->name.c_str() : "?"));
    for (const auto& abi : abis_in) run_verify_graph(env, cfg, prof, commit, deps_of(abi), {{abi, sample[abi]}}, &vr);
    std::string text = render_verify(vr);
    fputs(text.c_str(), stdout);
    return vr.ok() ? kOk : 1;
  }

  int run_list_graph_mode(const GraphResult& g, const std::map<std::string, GraphResult>& gabi,
                          const std::set<std::string>& abis_in,
                          const std::map<std::string, std::vector<std::string>>& wanted_abi,
                          const std::map<std::string, DagReport>& dags,
                          const std::map<std::string, DepMap>& abi_deps) {
    auto deps_of = [&](const std::string& abi) -> const DepMap& { auto it = gabi.find(abi); return it == gabi.end() ? g.deps : it->second.deps; };
    for (const auto& abi : abis_in) {
      sched::Scheduler& sc = *gfeed->sched[abi];
      std::map<size_t, size_t> levels;
      std::vector<std::string> roots;
      size_t edges = 0;
      for (const auto& l : sc.labels()) { levels[sc.level(l)]++; if (sc.height(l) == 0) roots.push_back(l); }
      for (const auto& kv : deps_of(abi)) if (sc.has(kv.first)) edges += kv.second.size();
      printf("[%s] %zu nodes, %zu edges, %zu levels, ready set %zu, %zu roots\n", abi.c_str(), sc.stats().total, edges, levels.size(), sc.ready(), roots.size());
      printf("  level histogram (level: nodes; level 0 are the leaves, built first):\n");
      for (const auto& kv : levels) printf("    %3zu: %zu\n", kv.first, kv.second);
      const DagReport& dag = dags.at(abi);
      printf("  %zu wanted labels, %zu unresolved, %zu cycles\n", wanted_abi.at(abi).size(), dag.unresolved.size(), dag.cycles.size());
      for (const auto& u : dag.unresolved) printf("    unresolved: %s\n", u.c_str());
      for (const auto& cy : dag.cycles) { printf("    cycle of %zu:", cy.size()); for (size_t k = 0; k < cy.size() && k < 8; k++) printf(" %s", cy[k].c_str()); printf("\n"); }
      if (a.has("why")) {
        std::string w = a.get("why");
        auto path = inclusion_path(dag, w);
        if (path.empty()) printf("  why %s: not in the closure of this ABI\n", w.c_str());
        else {
          printf("  why %s (level %zu), included through:\n", w.c_str(), dag.level.at(w));
          for (const auto& p : path) printf("    %s\n", p.c_str());
          auto blk = blocked_by_failure(abi_deps.at(abi), dag, w);
          printf("  a failure of %s blocks %zu nodes", w.c_str(), blk.size());
          size_t k = 0;
          for (const auto& x : blk) { if (k++ >= 8) { printf(" ..."); break; } printf("%s%s", k == 1 ? ": " : ", ", x.c_str()); }
          printf("\n");
        }
      }
      printf("  roots (nothing depends on them):\n");
      for (size_t k = 0; k < roots.size() && k < 15; k++) printf("    %s\n", roots[k].c_str());
      if (roots.size() > 15) printf("    ... and %zu more\n", roots.size() - 15);
    }
    return kOk;
  }

  bool acquire_and_prepare_graph(int* exit_code) {
    const bool list_graph = a.has("list-graph") || verify_graph;
    if (!a.has("no-graph") || list_graph) {
      bool any_blocking = false;
      std::set<std::string> abis_in;
      std::map<std::string, std::vector<std::string>> wanted_abi, blocking_abi;
      std::vector<std::string> wanted_all;
      for (const auto& p : plans) {
        any_blocking = any_blocking || p.gate == "blocking";
        for (const auto& kv : p.targets) {
          if (kv.second.empty()) continue;
          abis_in.insert(kv.first);
          wanted_abi[kv.first].insert(wanted_abi[kv.first].end(), kv.second.begin(), kv.second.end());
          if (p.gate == "blocking") blocking_abi[kv.first].insert(blocking_abi[kv.first].end(), kv.second.begin(), kv.second.end());
          wanted_all.insert(wanted_all.end(), kv.second.begin(), kv.second.end());
        }
      }
      prog.stage("graph", "reading the dependency graph");
      gfeed.reset(new GraphFeed(chunk, any_blocking ? -10 : 0));   // advisory work queues behind the blockers' at farmd
      gfeed->on_node = [&](const std::string& ev, const std::string& abi, const std::string& lbl, const FailInfo& w) {
        {
          std::lock_guard<std::mutex> l(early_mu);
          if (ev == "node_built" && !ledgered.insert("b|" + abi + "|" + lbl).second) return;   // written when its build event arrived
        }
        node_event(ev, abi, lbl, w.worker, w.task, w.note, "");
      };
      GraphResult g;
      std::map<std::string, GraphResult> gabi;   // --abi-graph: the graph of each ABI from cquery under its platform
      auto deps_of = [&](const std::string& abi) -> const DepMap& { auto it = gabi.find(abi); return it == gabi.end() ? g.deps : it->second.deps; };
      std::map<std::string, DagReport> dags;
      std::map<std::string, DepMap> abi_deps;
      std::string gerr, cyc;
      bool have = false;
      if (a.has("graph-from")) {
        have = load_graph_file(a.get("graph-from"), &g);
        if (!have) { *exit_code = fail("cannot read the graph file " + a.get("graph-from")); return false; }
        g.from_cache = true;
      } else if (a.has("abi-graph")) {   // one cquery per ABI: no foreign nodes, the toolchain's and the implicit edges (release_graph.hpp)
        have = true;
        for (const auto& abi : abis_in) {
          env.log("graph: reading the dependency graph of " + abi + " (bazel cquery under its platform on " + std::string(query_worker(cfg) ? query_worker(cfg)->name : "?") + "; cached per commit and ABI)");
          GraphResult x;
          if (cfg.lazy_shards) x.shard_map = std::make_shared<const srcsync::ShardMap>(cfg.manifest);   // each chunk is given the shards of its closure in THIS ABI's graph
          if (!acquire_graph(env, cfg, prof, commit, wanted_abi[abi], !report_resume, &x, &gerr, abi)) { have = false; break; }
          g.edges += x.edges;
          g.seconds += x.seconds;
          g.worker = x.worker;
          g.from_cache = (gabi.empty() || g.from_cache) && x.from_cache;
          g.unresolved.insert(x.unresolved.begin(), x.unresolved.end());
          g.query_errors.insert(g.query_errors.end(), x.query_errors.begin(), x.query_errors.end());
          for (const auto& kv : x.deps) g.deps[kv.first].insert(kv.second.begin(), kv.second.end());   // the union, only for the counts printed below
          gabi[abi] = std::move(x);
        }
      } else {
        const Worker* qw = query_worker(cfg);
        env.log("graph: reading the dependency graph (one bazel query on " + std::string(qw ? qw->name : "?") + ", the worker with the most memory; cached per commit)");
        if (cfg.lazy_shards) g.shard_map = std::make_shared<const srcsync::ShardMap>(cfg.manifest);
        have = acquire_graph(env, cfg, prof, commit, wanted_all, !report_resume, &g, &gerr);
      }
      if (!have && list_graph) { *exit_code = fail("the dependency graph could not be had: " + gerr); return false; }   // a dry mode never builds
      if (!have) { env.log("graph: " + gerr + "; building the flat list in chunks instead"); gfeed.reset(); }
      else {
        if (cfg.lazy_shards) {
          std::map<std::string, ClosureShards> by_abi;
          for (const auto& kv : gabi) if (!kv.second.shards.empty()) by_abi[kv.first] = kv.second.shards;   // --abi-graph: the closures of each ABI's own graph
          if (!g.shards.empty() || !by_abi.empty()) closure_fn = closure_shards_fn(std::move(by_abi), g.shards);
        }
        env.log(g.from_cache ? fmt("graph: %zu nodes, %zu edges, from the cache or file", g.deps.size(), g.edges)
                             : fmt("graph: %zu nodes, %zu edges, queried in %.0f s on %s", g.deps.size(), g.edges, g.seconds, g.worker.c_str()));
        {   // where the graph of each ABI is kept: the fleet page draws what this run still has to build from it
          Json files = Json::object();
          for (const auto& abi : abis_in) {
            const std::string& file = gabi.count(abi) ? gabi[abi].file : a.has("graph-from") ? a.get("graph-from") : g.file;
            if (!file.empty()) files[abi] = file;
          }
          Json pj = Json::object();
          pj["graph_files"] = files;
          prog.merge(pj);
        }
        for (const auto& abi : abis_in) {   // the graph does not depend on the ABI: each ABI takes the part its labels need
          const DepMap& gd = deps_of(abi);
          std::set<std::string> nodes = report_resume ? std::set<std::string>(wanted_abi[abi].begin(), wanted_abi[abi].end()) : closure_of(gd, wanted_abi[abi]);
          std::map<std::string, std::set<std::string>> deps;
          for (const auto& n : nodes) {
            auto& d = deps[n];
            auto it = gd.find(n);
            if (it != gd.end()) for (const auto& x : it->second) if (nodes.count(x)) d.insert(x);
          }
          if (gabi.count(abi)) {   // cquery's labels merge the configurations: the toolchain/sysroot bootstrap is a cycle (release_dag.hpp)
            auto broken = break_cycles(&deps);
            size_t members = 0;
            for (const auto& c : broken) members += c.size();
            if (!broken.empty()) env.log(fmt("graph [%s]: %zu cycles of %zu nodes in all (a bootstrap: toolchain and sysroot): edges inside them dropped, edges into and out of them kept", abi.c_str(), broken.size(), members));
          }
          DagReport dag = analyze_dag(deps, wanted_abi[abi], g.unresolved);
          if (!dag.unresolved.empty()) {
            env.log(fmt("graph [%s]: %zu wanted labels do not resolve to a target (not in the closure)", abi.c_str(), dag.unresolved.size()));
            for (size_t k = 0; k < dag.unresolved.size() && k < 20; k++) env.log("  unresolved: " + dag.unresolved[k]);
          }
          if (list_graph) { dags[abi] = dag; abi_deps[abi] = deps; }
          for (const auto& cy : dag.cycles) {   // every cycle, not only the first the scheduler names
            std::string m;
            for (size_t k = 0; k < cy.size() && k < 12; k++) m += " " + cy[k];
            env.log(fmt("graph [%s]: cycle of %zu nodes:%s%s", abi.c_str(), cy.size(), m.c_str(), cy.size() > 12 ? " ..." : ""));
          }
          if (!gfeed->add_abi(abi, deps, closure_of(deps, blocking_abi[abi]), &cyc)) { *exit_code = fail("the dependency graph has a cycle, nothing was built: " + cyc); return false; }
          if (ledger_built.count(abi)) {   // every node the ledger records, not only the manifests' targets: the dependencies are not walked again either
            std::vector<std::string> sl;
            for (const auto& l : ledger_built[abi]) if (deps.count(l)) { sl.push_back(l); ledgered.insert("b|" + abi + "|" + l); }   // not recorded a second time
            size_t n = gfeed->sched[abi]->seed_built(sl);
            env.log(fmt("graph [%s]: %zu nodes already built (ledger)", abi.c_str(), n));
          }
          env.log(fmt("graph [%s]: %zu nodes", abi.c_str(), deps.size()));
        }
        if (verify_graph) { *exit_code = run_verify_graph_mode(g, gabi, abis_in, wanted_abi, abi_deps); return false; }
        if (list_graph) { *exit_code = run_list_graph_mode(g, gabi, abis_in, wanted_abi, dags, abi_deps); return false; }
      }
    }

    if (cfg.lazy_shards && !closure_fn && !a.has("no-sync")) {   // no package closure (no graph, or --resume): the whole tree on every worker, as before
      env.log("source: no package closure; giving every worker the whole tree");
      std::set<std::string> all = srcsync_all_shards(cfg);
      std::vector<std::thread> th;
      for (const auto& w : cfg.workers) th.emplace_back([&, w] { std::string why = LazyTrees(env, cfg, commit).ensure(w, all); if (!why.empty()) env.log(w.name + ": the whole tree: " + why); });
      for (auto& t : th) t.join();
    }
    return true;
  }

  Json make_report(Outcome& out, bool final, bool was_interrupted, double rate, ReportInfo* ri) {
    Json rep = Json::object();
    rep["schema"] = "daemonarchy-release-build/1";
    rep["command"] = sub;
    rep["commit"] = commit;
    rep["updated"] = iso_now(std::time(nullptr));
    rep["complete"] = final;
    if (final) rep["finished"] = iso_now(std::time(nullptr));
    rep["seconds"] = static_cast<long long>(env.now() - t0);
    rep["interrupted"] = was_interrupted;
    Json farm = Json::object();
    farm["source"] = config_path.empty() ? "local" : config_path;
    Json wl = Json::array();
    for (const auto& w : cfg.workers) wl.push(w.name);
    farm["workers"] = wl;
    for (const auto& kv : sync_excluded) out.excluded[kv.first] = kv.second;
    Json ex = Json::object();
    for (const auto& kv : out.excluded) ex[kv.first] = kv.second;
    farm["excluded"] = ex;
    farm["away"] = strings(std::vector<std::string>(out.away.begin(), out.away.end()));
    farm["chunk"] = static_cast<long long>(chunk);
    rep["farm"] = farm;
    if (rate >= 0) { Json c = Json::object(); c["url"] = cache_url; c["hit_rate"] = std::round(rate * 1000) / 1000.0; rep["cache"] = c; }
    // Until the run has ended, what is not built yet is in progress: only a target that has failed (or waits on one that has) is a failure.
    bool blocker_bad = false, advisory_bad = false, blocker_failed = false;
    Json mj = Json::array();
    std::vector<ReportRow>& rows = ri->rows;
    for (const auto& p : plans) {
      Json m = Json::object();
      m["name"] = p.name; m["gate"] = p.gate; m["title"] = p.title;
      m["unbuilt_refs"] = strings(p.unbuilt);
      Json abis = Json::object();
      bool bad = false, unbuilt = false;
      for (const auto& kv : p.targets) {
        const std::string& abi = kv.first;
        Json e = Json::object();
        Json failed = Json::array(), pending = Json::array(), blockedj = Json::array();
        size_t built = 0, nf = 0, np = 0, nb = 0;
        std::set<std::string> roots_shown;
        auto show_root = [&](const std::string& l) {
          if (!roots_shown.insert(l).second) return;
          auto fi = out.failed[abi].find(l);
          if (fi == out.failed[abi].end()) return;
          Json f = Json::object();
          f["label"] = l; f["worker"] = fi->second.worker; f["task"] = fi->second.task;
          f["log"] = "farmctl --endpoint <farmd of " + fi->second.worker + "> task logs " + fi->second.task;
          if (!fi->second.note.empty()) f["note"] = fi->second.note;
          if (gfeed) { f["blocks"] = static_cast<long long>(fi->second.blocks); f["blocked_examples"] = strings(fi->second.samples); }
          failed.push(f);
        };
        for (const auto& l : kv.second) {
          auto fi = out.failed[abi].find(l);
          auto bi = out.blocked[abi].find(l);
          if (fi != out.failed[abi].end()) { show_root(l); nf++; }
          else if (bi != out.blocked[abi].end()) {   // never started: a dependency failed; the root cause is listed with it
            Json b = Json::object();
            b["label"] = l; b["by"] = bi->second;
            blockedj.push(b); nb++;
            show_root(bi->second);
          } else if (out.built[abi].count(l)) built++;
          else { pending.push(l); np++; }
        }
        e["targets"] = static_cast<long long>(kv.second.size());
        e["built"] = static_cast<long long>(built);
        e["failed"] = failed;
        e["blocked"] = blockedj;
        e["pending"] = pending;
        abis[abi] = e;
        std::string st = nf || nb ? "FAILED" : np ? (final ? "INCOMPLETE" : "BUILDING") : "ok";
        if (nf || nb) bad = true;
        if (np) unbuilt = true;
        rows.push_back({p.name, p.gate, abi, st, kv.second.size(), built, nf, nb, np});
      }
      m["abis"] = abis;
      m["status"] = bad ? "failed" : !unbuilt ? "passed" : final ? "incomplete" : "in_progress";
      if (bad && p.gate == "blocking") blocker_failed = true;
      if (bad || (final && unbuilt)) (p.gate == "blocking" ? blocker_bad : advisory_bad) = true;
      mj.push(m);
    }
    rep["manifests"] = mj;
    {
      std::lock_guard<std::mutex> l(gc_mu);
      rep["gc"] = gc_log;
      Json f = Json::object();
      for (const auto& kv : freed_kb) f[kv.first] = kv.second;
      rep["freed_kb"] = f;
    }
    ri->blocker_bad = blocker_bad; ri->advisory_bad = advisory_bad; ri->blocker_failed = blocker_failed;
    ri->rc = was_interrupted ? kInterrupted : blocker_bad ? kBlockerFailed : advisory_bad ? kAdvisoryFailed : kOk;
    // A run that has not ended has no exit status and no verdict on the blockers.
    rep["exit_status"] = final ? Json(static_cast<long long>(ri->rc)) : Json();
    rep["release_blockers_passed"] = final ? Json(!blocker_bad && !was_interrupted) : Json();
    return rep;
  }

  void write_report(const Json& rep) const {
    // Replaces the report file whole (a killed run never leaves half of one).
    (void)dposix::write_file_atomic(report_path, pretty(rep) + "\n");
  }

  void collect_graph(Outcome* out) {
    std::lock_guard<std::mutex> gl(gfeed->mu);
    for (auto& kv : gfeed->sched) {
      const std::string& abi = kv.first;
      sched::Scheduler& sc = *kv.second;
      for (const auto& l : sc.labels()) {
        switch (sc.state(l)) {
          case sched::State::Built: out->built[abi].insert(l); break;
          case sched::State::Failed: {
            Failure f;
            auto fi = gfeed->failed[abi].find(l);
            if (fi != gfeed->failed[abi].end()) { f.worker = fi->second.worker; f.task = fi->second.task; f.note = fi->second.note; }
            f.blocks = sc.blocked_count(l);
            f.samples = sc.blocked_samples(l, 5);
            out->failed[abi][l] = f;
            break;
          }
          case sched::State::Blocked: {
            std::string by = sc.blocked_by(l);
            if (by.empty()) out->pending[abi].insert(l); else out->blocked[abi][l] = by;
            break;
          }
          default: out->pending[abi].insert(l);
        }
      }
    }
  }

  void note_stalls(const std::string& tag, const std::deque<fanout::Chunk>& chunks) {
    for (const auto& c : chunks) {
      const std::string key = tag + "|" + c.abi + "|" + std::to_string(c.idx);
      if (c.state == "running" && c.quiet_s >= 0 && c.worker)
        stalls[key] = Json(Json::Obj{{"abi", Json(c.abi)}, {"worker", Json(c.worker->name)}, {"task", Json(c.tid)}, {"quiet_s", Json(c.quiet_s)}});
      else stalls.erase(key);
    }
  }

  void snapshot() {   // pmu held
    Outcome out;
    if (gfeed) collect_graph(&out);
    else for (const auto& ak : lstate) for (const auto& lk : ak.second) {
      if (lk.second == 'b') out.built[ak.first].insert(lk.first);
      else if (lk.second == 'f') out.failed[ak.first][lk.first] = Failure();
      else out.pending[ak.first].insert(lk.first);
    }
    out.excluded = live_ex;
    ReportInfo ri;
    write_report(make_report(out, false, g_interrupted != 0, -1, &ri));
    last_outcome = out;
  }

  void publish_progress(size_t up, const std::map<std::string, std::string>& exmap,
                        const std::set<std::string>& low, const std::deque<fanout::Chunk>* chunks) {
    if (!prog.enabled()) return;
    Json ms = Json::array(), par = Json::object();
    {
      std::unique_lock<std::mutex> gl;
      if (gfeed) gl = std::unique_lock<std::mutex>(gfeed->mu);
      for (const auto& p : plans)
        for (const auto& kv : p.targets) {
          long long n[6] = {0, 0, 0, 0, 0, 0};   // ready, running, built, failed, blocked, waiting
          auto sit = gfeed ? gfeed->sched.find(kv.first) : decltype(gfeed->sched.end())();
          for (const auto& t : kv.second) {
            if (gfeed) {
              if (sit == gfeed->sched.end()) { n[5]++; continue; }
              switch (sit->second->state(t)) {
                case sched::State::Ready: n[0]++; break;
                case sched::State::Running: n[early.count(kv.first + "|" + t) ? 2 : 1]++; break;
                case sched::State::Built: n[2]++; break;
                case sched::State::Failed: n[3]++; break;
                case sched::State::Blocked: n[4]++; break;
                default: n[5]++;
              }
            } else {
              auto& ls = lstate[kv.first];
              auto it = ls.find(t);
              char st = it == ls.end() ? 'q' : it->second;
              n[st == 'b' ? 2 : st == 'f' ? 3 : st == 'r' ? 1 : st == 's' ? 4 : 5]++;
            }
          }
          Json m = Json::object();
          m["name"] = p.name; m["gate"] = p.gate; m["abi"] = kv.first;
          m["targets"] = static_cast<long long>(kv.second.size());
          m["ready"] = n[0]; m["running"] = n[1]; m["built"] = n[2]; m["failed"] = n[3]; m["blocked"] = n[4]; m["waiting"] = n[5];
          ms.push(m);
        }
      if (gfeed)
        for (const auto& kv : capinfo) {
          size_t running = 0;
          if (chunks) for (const auto& c : *chunks) if (c.abi == kv.first && c.state == "running") running++;
          sched::Stats st = gfeed->sched.count(kv.first) ? gfeed->sched[kv.first]->stats() : sched::Stats();
          Json q = Json::object();
          q["chunks_running"] = static_cast<long long>(running); q["running_nodes"] = static_cast<long long>(st.running); q["waiting"] = static_cast<long long>(st.pending);
          q["free_slots"] = static_cast<long long>(kv.second[0]); q["ready_width"] = static_cast<long long>(kv.second[1]);
          q["cores_busy"] = static_cast<long long>(kv.second[2]); q["cores_total"] = static_cast<long long>(kv.second[3]);
          par[kv.first] = q;
        }
    }
    annotate_rates(&ms, &rates, static_cast<double>(std::time(nullptr)));
    Json roots = Json::array();
    {
      std::vector<std::pair<size_t, Json>> rs;
      for (const auto& ak : last_outcome.failed)
        for (const auto& lk : ak.second) {
          Json r = Json::object();
          r["abi"] = ak.first; r["label"] = lk.first; r["worker"] = lk.second.worker; r["task"] = lk.second.task;
          r["blocks"] = static_cast<long long>(lk.second.blocks);
          r["examples"] = strings(lk.second.samples);
          if (!lk.second.note.empty()) r["note"] = lk.second.note.substr(0, 1500);
          rs.emplace_back(lk.second.blocks, r);
        }
      std::stable_sort(rs.begin(), rs.end(), [](const std::pair<size_t, Json>& x, const std::pair<size_t, Json>& y) { return x.first > y.first; });
      for (size_t i = 0; i < rs.size() && i < 50; i++) roots.push(rs[i].second);
    }
    Json w = Json::object(), exj = Json::object(), lowj = Json::array();
    std::map<std::string, std::string> all_ex = sync_excluded;
    for (const auto& kv : exmap) all_ex[kv.first] = kv.second;
    for (const auto& kv : all_ex) exj[kv.first] = kv.second;
    for (const auto& n : low) lowj.push(n);
    w["up"] = static_cast<long long>(up); w["total"] = static_cast<long long>(all_workers.size()); w["excluded"] = exj; w["low_disk"] = lowj;
    Json pj = Json::object();
    pj["manifests"] = ms; pj["parallelism"] = par; pj["failed_roots"] = roots; pj["workers"] = w;
    Json stalled = Json::array();
    for (const auto& kv : stalls) stalled.push(kv.second);
    pj["stalled"] = stalled;
    prog.merge(pj);
  }

  void init_step_views() {
    interval = atof(a.get("progress-interval", "15").c_str());
    std::map<std::string, std::set<std::string>> view_targets;
    for (const auto& p : plans) for (const auto& kv : p.targets) view_targets[kv.first].insert(kv.second.begin(), kv.second.end());
    json_events = a.has("json-events");   // one JSON record per line on stdout, for scripts and the farm UI
    for (const auto& kv : view_targets) views.emplace(kv.first, steps::View(kv.second.size(), json_events));
    for (const auto& kv : seeded) for (const auto& l : kv.second) { auto it = views.find(kv.first); if (it != views.end()) it->second.finished(l, true, 0); }   // built by an earlier run
    verbose = a.has("verbose");
  }

  void say_steps(const std::string& abi, const std::vector<std::string>& lines) {
    for (const auto& l : lines) {
      if (json_events && !l.empty() && l[0] == '{') { printf("{\"abi\":\"%s\",%s\n", abi.c_str(), l.c_str() + 1); fflush(stdout); }
      else env.log(views.size() > 1 ? abi + " " + l : l);
    }
  }

  void step_text(const fanout::Chunk& c, const std::string& events, const std::string& output) {
    std::lock_guard<std::mutex> vl(view_mu);
    auto it = views.find(c.abi);
    if (it == views.end() || !c.worker) return;
    long long used = 0;
    say_steps(c.abi, it->second.feed(steps::parse(events, &used), c.worker->name, static_cast<long long>(env.now())));
    std::istringstream is(output);
    for (std::string l; std::getline(is, l);) {
      if (json_events) printf("%s\n", steps::output_record(c.worker->name, l).c_str());
      else env.log(c.worker->name + ": " + l);
    }
  }

  void steps_done(const std::deque<fanout::Chunk>& chunks) {
    std::lock_guard<std::mutex> vl(view_mu);
    const long long now = static_cast<long long>(env.now());
    for (const auto& c : chunks) {
      auto it = views.find(c.abi);
      if (it == views.end()) continue;
      for (const auto& t : c.done_labels) say_steps(c.abi, it->second.finished(t, true, now));
      if (c.state == "built") for (const auto& t : c.targets) say_steps(c.abi, it->second.finished(t, true, now));
      if (c.state == "failed") for (const auto& t : c.failed_labels) say_steps(c.abi, it->second.finished(t, false, now));
    }
  }

  void running_line() {
    std::lock_guard<std::mutex> vl(view_mu);
    if (env.now() - last_running_line < 60) return;
    last_running_line = env.now();
    for (const auto& kv : views) {
      const std::string s = kv.second.summary(static_cast<long long>(env.now()));
      if (!s.empty()) say_steps(kv.first, {s});
    }
  }

  std::string format_excluded(const std::map<std::string, std::string>& exmap) const {
    std::map<std::string, std::string> all_ex = sync_excluded;
    for (const auto& kv : exmap) all_ex[kv.first] = kv.second;
    std::string ex;
    for (const auto& kv : all_ex) ex += (ex.empty() ? "" : ", ") + kv.first + " (" + kv.second + ")";
    return ex;
  }

  bool read_host_requirements(int* exit_code) {
    std::set<std::string> all;
    for (const auto& p : plans) for (const auto& kv : p.targets) all.insert(kv.second.begin(), kv.second.end());
    std::string why;
    if (!prof.host_packages.empty()) prog.stage("graph", "reading the host requirements of the recipes");
    if (acquire_host_requirements(env, cfg, prof, commit, {all.begin(), all.end()}, &reqs, &why)) return true;
    *exit_code = fail("the host requirements could not be read, nothing was built: " + why);
    return false;
  }

  fanout::Hooks make_hooks(const std::string& tag, int prio, bool yield) {
    fanout::Hooks h;
    h.step_text = [this](const fanout::Chunk& c, const std::string& ev, const std::string& out) { step_text(c, ev, out); };
    h.verbose = verbose;
    h.priority = prio;
    h.closure_shards = closure_fn;
    if (reqs.active()) h.requirements = [this](const std::vector<std::string>& t) { return reqs.of(t); };
    h.base_prefix = bases->prefix();
    h.base_budget_mib = cfg.farm.get("base_budget_mib").as_int(6144);
    h.low_disk = [this](const Worker& w) {   // a worker too full to take a chunk is cleaned (oldest bases first, trees too) while the others work
      if (a.has("no-gc")) return;
      std::lock_guard<std::mutex> l(gc_mu);
      double now = env.now();
      if (gc_started.count(w.name) && now - gc_started[w.name] < 600) return;
      gc_started[w.name] = now;
      gc_threads.emplace_back([this, w] {
        gc::Options go;
        go.max_age = 600; go.keep_recent = 0; go.max_used_pct = 80;
        auto r = gc::gc_worker(env, cfg, w, go);
        note_gc("low disk", {r});
      });
    };
    h.shared = &shared;
    h.tag = tag;
    h.yield = yield;
    h.stop = [this]() {
      if (g_interrupted) return true;
      return a.has("fail-fast") && failed_any.load();
    };
    h.progress = [this, tag](const std::deque<fanout::Chunk>& chunks, size_t up, const std::map<std::string, std::string>& exmap, const std::set<std::string>& low) {
      std::lock_guard<std::mutex> l(pmu);
      for (const auto& c : chunks) {
        if (c.state == "failed") failed_any = true;
        char st = c.state == "built" ? 'b' : c.state == "failed" ? 'f' : c.state == "running" ? 'r' : 'q';
        for (const auto& t : c.targets) {
          char x = st;
          if (st == 'f' && !c.failed_labels.empty() && !std::count(c.failed_labels.begin(), c.failed_labels.end(), t)) x = 's';   // skipped behind a failure
          if (st != 'b' && c.done_labels.count(t)) x = 'b';   // Bazel reported it built while its chunk was still going
          if ((x == 'b' || x == 'f') && ledgered.insert(std::string(1, x) + "|" + c.abi + "|" + t).second)
            node_event(x == 'b' ? "node_built" : "node_failed", c.abi, t, c.worker ? c.worker->name : "", c.tid, x == 'f' ? c.note : "", "");
          lstate[c.abi][t] = x;
        }
      }
      live_ex = exmap; last_up = up; last_low = low;
      note_stalls(tag, chunks);
      steps_done(chunks);
      running_line();
      for (const auto& kv : exmap) note_excluded(kv.first, kv.second);
      double now = env.now();
      if (g_interrupted && !snap_on_signal) { snap_on_signal = true; snapshot(); }   // SIGINT or SIGTERM: the report is on disk before the run winds down
      if (now - last_print < interval) return;
      last_print = now;
      snapshot();
      publish_progress(up, exmap, low, &chunks);
      std::string ex = format_excluded(exmap);
      for (const auto& p : plans)
        for (const auto& kv : p.targets) {
          size_t n[5] = {0, 0, 0, 0, 0};   // built, failed, running, queued, skipped behind a failure
          for (const auto& t : kv.second) {
            auto it = lstate[kv.first].find(t);
            char st = it == lstate[kv.first].end() ? 'q' : it->second;
            n[st == 'b' ? 0 : st == 'f' ? 1 : st == 'r' ? 2 : st == 's' ? 4 : 3]++;
          }
          env.log(fmt("%-11s %-8s [%s] built %zu/%zu labels, %zu failed, %zu skipped, %zu running, %zu queued; workers up %zu%s%s%s%s", p.name.c_str(), p.gate.c_str(), kv.first.c_str(),
                      n[0], kv.second.size(), n[1], n[4], n[2], n[3], up, ex.empty() ? "" : "; excluded: ", ex.c_str(), low.empty() ? "" : "; low disk: ", join_names(low).c_str()));
        }
    };
    return h;
  }

  bool attach_pool(int* exit_code) {
    if (!a.has("pool")) return true;
    const Worker* home = nullptr;
    for (const Worker& w : cfg.workers) if (!w.farmd.empty() && (!a.has("pool-home") || w.name == a.get("pool-home"))) { home = &w; break; }
    if (!home) { *exit_code = fail("--pool needs a worker with a farmd endpoint" + (a.has("pool-home") ? " named " + a.get("pool-home") : std::string())); return false; }
    pool::PoolConfig pc;
    pc.overcommit = atoll(a.get("pool-overcommit", "2").c_str());
    pc.claim_ttl = atof(a.get("pool-claim-ttl", "120").c_str());
    pc.lease_ttl = atof(a.get("pool-lease-ttl", "60").c_str());
    pool::Transport tr = [this, home](const std::string& m, const std::string& path, const std::string& body, int* st, std::string* reply) {
      FarmdReply r = env.farmd(*home, m, path, body);
      if (!r.answered) return false;
      *st = r.status; *reply = r.body;
      return true;
    };
    auto attach = [&](fanout::Hooks& h, const std::string& id, const std::string& key) {
      pool_auths.emplace_back(new pool::JsonAuthority(tr, id));
      h.pool = pool_auths.back().get(); h.pool_home = home->farmd; h.pool_id = id; h.pool_overcommit = pc.overcommit;
      long long seen = ledger_resume ? max_pool_seq(ledger_path, id) : 0;   // a resumed run's ledger already has the pool events up to here
      h.pool_event = [this, seen](const std::string& ev, const Json& f) {
        if (!ledger.is_open() || f.get("seq").as_int() <= seen) return;
        Json j = f;
        j["pool_seq"] = f.get("seq").as_int();
        j.obj().erase("seq");
        ledger.append(ev, j);
      };
      h.pool_status = [this, key](const Json& st) { std::lock_guard<std::mutex> l(pool_mu); Json pj = Json::object(); pj[key] = st; prog.merge(pj); };
    };
    attach(hfg, label, "pool");
    if (!bg.empty()) attach(hbg, label + "e", "pool_background");
    for (auto& pa : pool_auths) if (!pa->open(pc)) { *exit_code = fail("the task pool cannot be opened on " + home->name + " (is its farmd new enough to serve /v1/pool?)"); return false; }
    env.log(fmt("task pool on %s: items are claimed by the workers (slots + %lld over-commit), claim deadline %.0fs, lease %.0fs", home->name.c_str(), pc.overcommit, pc.claim_ttl, pc.lease_ttl));
    return true;
  }

  void attach_graph_hooks() {
    if (!gfeed) return;
    hfg.feed = gfeed.get();
    hfg.capacity = [this](const std::string& abi, size_t free_slots, size_t ready, double busy, double total) {
      std::lock_guard<std::mutex> l(pmu);
      capinfo[abi] = {static_cast<double>(free_slots), static_cast<double>(ready), busy, total};
    };
    hfg.progress = [this](const std::deque<fanout::Chunk>& chunks, size_t up, const std::map<std::string, std::string>& exmap, const std::set<std::string>& low) {
      std::lock_guard<std::mutex> l(pmu);
      double now = env.now();
      {
        std::lock_guard<std::mutex> gl(gfeed->mu);
        for (const auto& kv : gfeed->failed) if (!kv.second.empty()) failed_any = true;
      }
      live_ex = exmap; last_up = up; last_low = low;
      note_stalls("graph", chunks);
      steps_done(chunks);
      running_line();
      for (const auto& c : chunks)
        for (const auto& t : c.done_labels) {
          bool fresh;
          {
            std::lock_guard<std::mutex> el(early_mu);
            fresh = early.insert(c.abi + "|" + t).second && ledgered.insert("b|" + c.abi + "|" + t).second;
          }
          if (fresh) node_event("node_built", c.abi, t, c.worker ? c.worker->name : "", c.tid, "", "");
        }
      for (const auto& kv : exmap) note_excluded(kv.first, kv.second);
      if (g_interrupted && !snap_on_signal) { snap_on_signal = true; snapshot(); }
      if (now - last_print < interval) return;
      last_print = now;
      snapshot();
      publish_progress(up, exmap, low, &chunks);
      std::string ex = format_excluded(exmap);
      std::lock_guard<std::mutex> gl(gfeed->mu);
      for (const auto& p : plans)
        for (const auto& kv : p.targets) {
          auto sit = gfeed->sched.find(kv.first);
          if (sit == gfeed->sched.end()) continue;
          size_t n[6] = {0, 0, 0, 0, 0, 0};   // ready, running, built, failed, blocked, waiting
          for (const auto& t : kv.second) {
            switch (sit->second->state(t)) {
              case sched::State::Ready: n[0]++; break;
              case sched::State::Running: n[early.count(kv.first + "|" + t) ? 2 : 1]++; break;
              case sched::State::Built: n[2]++; break;
              case sched::State::Failed: n[3]++; break;
              case sched::State::Blocked: n[4]++; break;
              default: n[5]++;
            }
          }
          env.log(fmt("%-11s %-8s [%s] ready %zu, running %zu, built %zu/%zu, failed %zu, blocked %zu, waiting %zu; workers up %zu%s%s%s%s", p.name.c_str(), p.gate.c_str(),
                      kv.first.c_str(), n[0], n[1], n[2], kv.second.size(), n[3], n[4], n[5], up, ex.empty() ? "" : "; excluded: ", ex.c_str(), low.empty() ? "" : "; low disk: ", join_names(low).c_str()));
        }
      for (const auto& kv : capinfo) {
        size_t running = 0;
        for (const auto& c : chunks) if (c.abi == kv.first && c.state == "running") running++;
        sched::Stats st = gfeed->sched.count(kv.first) ? gfeed->sched[kv.first]->stats() : sched::Stats();
        env.log(fmt("parallelism [%s]: %zu chunks running (%zu nodes), %.0f ready nodes for %.0f free slots (the ready set is the most that could start now), %zu waiting on dependencies; cores busy %.0f of %.0f",
                    kv.first.c_str(), running, st.running, kv.second[1], kv.second[0], st.pending, kv.second[2], kv.second[3]));
      }
    };
  }

  void run_build_and_gc(void (*old_int)(int), void (*old_term)(int)) {
    prog.stage("building", "building the manifests per ABI");
    std::thread bgt;
    if (!gfeed && !bg.empty()) bgt = std::thread([&] { rbg = fanout::run_abis(env, cfg, prof, commit, bg, chunk, retries, label + "e", poll, 0, &hbg); });
    if (gfeed) rfg = fanout::run_abis(env, cfg, prof, commit, {}, chunk, retries, label, poll, 0, &hfg);
    else if (!fg.empty()) rfg = fanout::run_abis(env, cfg, prof, commit, fg, chunk, retries, label, poll, 0, &hfg);
    if (bgt.joinable()) bgt.join();
    interrupted = g_interrupted != 0;
    signal(SIGINT, old_int);
    signal(SIGTERM, old_term);
    metrics_after = scrape_metrics(cache_url);

    evaluate(env, rfg, &final_out);
    evaluate(env, rbg, &final_out);
    if (gfeed) {   // the scheduler knows more than the chunks: what is built, the roots that failed, what each blocks, what was never started
      final_out.built.clear(); final_out.pending.clear(); final_out.failed.clear();
      collect_graph(&final_out);
    } else {   // flat: what the chunks did, recorded once each
      for (const auto& ak : final_out.built) for (const auto& l : ak.second) if (!seeded[ak.first].count(l) && ledgered.insert("b|" + ak.first + "|" + l).second) node_event("node_built", ak.first, l, "", "", "", "");
      for (const auto& ak : final_out.failed) for (const auto& lk : ak.second) if (ledgered.insert("f|" + ak.first + "|" + lk.first).second) node_event("node_failed", ak.first, lk.first, lk.second.worker, lk.second.task, lk.second.note, "");
      for (const auto& kv : seeded) final_out.built[kv.first].insert(kv.second.begin(), kv.second.end());
    }
    for (auto& t : gc_threads) t.join();
    if (!a.has("no-gc")) {   // also after Ctrl-C: the tasks that are still stopping are busy and stay
      gc::Options go;
      go.max_age = 3600;
      note_gc("after", gc::gc_all(env, cfg, all_workers, go));
    }
  }

  int finalize_and_print_report() {
    ReportInfo ri;
    double rate = cache_hit_rate(metrics_before, metrics_after);
    Json rep = make_report(final_out, true, interrupted, rate, &ri);
    std::vector<ReportRow>& rows = ri.rows;
    const bool blocker_bad = ri.blocker_bad;
    const int rc = ri.rc;
    {
      { std::lock_guard<std::mutex> l(pmu); last_outcome = final_out; publish_progress(last_up, live_ex, last_low, nullptr); }
      Json pj = Json::object();
      pj["exit_status"] = static_cast<long long>(rc);
      prog.merge(pj);
      prog.stage(interrupted ? "interrupted" : (rc == kOk || rc == kAdvisoryFailed) ? "finished" : "failed",
                 rc == kOk ? "all built" : interrupted ? "cancelled" : ri.blocker_failed ? "release blockers failed" : blocker_bad ? "release blockers incomplete: nothing failed, not everything was built" : "advisory failures only; release blockers passed");
    }
    std::string text = pretty(rep);
    write_report(rep);
    if (ledger.is_open()) {
      for (const auto& ak : final_out.blocked) for (const auto& lk : ak.second) node_event("node_blocked", ak.first, lk.first, "", "", "", lk.second);
      Json j = Json::object();
      j["commit"] = commit; j["interrupted"] = interrupted; j["exit_status"] = static_cast<long long>(rc);
      j["seconds"] = static_cast<long long>(env.now() - t0);
      size_t nb = 0, nf = 0, np = 0;
      for (const auto& kv : final_out.built) nb += kv.second.size();
      for (const auto& kv : final_out.failed) nf += kv.second.size();
      for (const auto& kv : final_out.pending) np += kv.second.size();
      j["built"] = static_cast<long long>(nb); j["failed"] = static_cast<long long>(nf); j["pending"] = static_cast<long long>(np);
      ledger.append("run_end", j);
    }
    if (json_events) {
      printf("%s\n", Json(Json::Obj{{"event", Json("result")}, {"ok", Json(rc == kOk)}, {"exit_status", Json(static_cast<long long>(rc))}, {"report", rep}}).dump().c_str());
    } else if (a.has("json")) {
      printf("%s\n", text.c_str());
    } else {
      printf("\n%-12s %-9s %-8s %-11s %8s %8s %7s %8s %8s\n", "MANIFEST", "GATE", "ABI", "STATUS", "TARGETS", "BUILT", "FAILED", "BLOCKED", "PENDING");
      for (const auto& r : rows) printf("%-12s %-9s %-8s %-11s %8zu %8zu %7zu %8zu %8zu\n", r.name.c_str(), r.gate.c_str(), r.abi.c_str(), r.status.c_str(), r.targets, r.built, r.failed, r.blocked, r.pending);
      for (const auto& m : rep.get("manifests").arr())
        for (const auto& kv : m.get("abis").obj())
          for (const auto& f : kv.second.get("failed").arr()) {
            std::string ex;
            for (const auto& x : f.get("blocked_examples").arr()) ex += (ex.empty() ? "" : ", ") + x.str();
            printf("  FAILED %s (%s) %s  (worker %s, task %s)\n", f.get("label").str().c_str(), kv.first.c_str(),
                   f.has("blocks") ? fmt("blocks %lld labels%s", static_cast<long long>(f.get("blocks").as_int()), ex.empty() ? "" : (" (" + ex + (f.get("blocked_examples").arr().size() < static_cast<size_t>(f.get("blocks").as_int()) ? ", ..." : "") + ")").c_str()).c_str() : m.get("name").str().c_str(),
                   f.get("worker").str().c_str(), f.get("task").str().c_str());
          }
      printf("\n%s in %llds on commit %s%s\n", rc == kOk ? "all built" : interrupted ? "cancelled" : ri.blocker_failed ? "RELEASE BLOCKERS FAILED" : blocker_bad ? "release blockers incomplete (nothing failed)" : "advisory failures only (release blockers passed)",
             static_cast<long long>(env.now() - t0), commit.substr(0, 12).c_str(), rate >= 0 ? fmt(", cache hit rate %.0f%%", rate * 100).c_str() : "");
      if (!freed_kb.empty()) {
        printf("disk freed on the workers:");
        for (const auto& kv : freed_kb) printf(" %s %.1f GiB;", kv.first.c_str(), static_cast<double>(kv.second) / (1024.0 * 1024.0));
        printf("\n");
      }
      printf("report: %s  ledger: %s\n  (continue or rebuild what failed: farmctl build %s --resume %s)\n", report_path.c_str(), ledger_path.c_str(), sub.c_str(), dir_mode ? report_path_for(report_arg).substr(0, report_path_for(report_arg).size() - 13).c_str() : report_path.c_str());
    }
    return rc;
  }

  int execute() {
    int rc = kOk;
    if (!parse_cli(&rc)) return rc;
    if (!load_resume_ledger(&rc)) return rc;
    if (!resolve_commit_and_check_dirty(&rc)) return rc;
    if (!load_farm_and_profile(&rc)) return rc;
    if (!handle_detach(&rc)) return rc;
    if (!resolve_manifests_and_plans(&rc)) return rc;
    if (!init_ledger_and_progress(&rc)) return rc;
    if (!sync_and_prepare_targets(&rc)) return rc;
    if (!acquire_and_prepare_graph(&rc)) return rc;
    if (!read_host_requirements(&rc)) return rc;

    g_interrupted = 0;
    auto old_int = signal(SIGINT, sigint), old_term = signal(SIGTERM, sigint);
    for (const auto& kv : seeded) for (const auto& l : kv.second) lstate[kv.first][l] = 'b';   // built by an earlier run of the release
    init_step_views();
    bases.reset(new BaseNames());   // held until this build ends: no other build of this host uses the same output bases on a worker
    // The task keys name the run (farmd treats a repeated key as the same task, so a second run of the same commit must not reuse the first one's).
    label = a.get("label");
    if (label.empty()) { char b[16]; snprintf(b, sizeof b, "rb%llx", static_cast<unsigned long long>(env.now()) & 0xffffffULL); label = b; }
    hfg = make_hooks("build", 0, false);
    hbg = make_hooks("everything", -10, true);
    if (!attach_pool(&rc)) {
      signal(SIGINT, old_int);
      signal(SIGTERM, old_term);
      return rc;
    }
    attach_graph_hooks();
    run_build_and_gc(old_int, old_term);
    return finalize_and_print_report();
  }
};

}  // namespace

int command(Env& env, const std::string& sub, const std::vector<std::string>& args) {
  return ReleaseBuildRunner(env, sub, args).execute();
}

int entry(const std::string& sub, const std::vector<std::string>& args) {
  std::string repo;
  for (size_t i = 0; i < args.size(); i++) {
    if (args[i] == "--repo" && i + 1 < args.size()) repo = args[i + 1];
    else if (args[i].rfind("--repo=", 0) == 0) repo = args[i].substr(7);
  }
  if (repo.empty()) {
    ExecResult r = exec_capture({"git", "rev-parse", "--show-toplevel"});
    repo = r.rc == 0 ? trim(r.out) : ".";
  }
  auto env = make_real_env(repo);
  return command(*env, sub, args);
}

}  // namespace release
}  // namespace drv
}  // namespace farmd
