// SPDX-License-Identifier: BSD-2-Clause
// `farmctl farm gc` (see farm_gc.hpp and docs/release-builds.md).
#include "farm_gc.hpp"

#include <fnmatch.h>
#include <sys/stat.h>
#include <sys/utsname.h>

#include <algorithm>
#include <cstdarg>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <thread>

#include "client.hpp"
#include "farm_args.hpp"
#include "farm_reap.hpp"
#include "release_build.hpp"

namespace farmd {
namespace drv {
namespace gc {
namespace fs = std::filesystem;
namespace {

std::string fmt(const char* f, ...) __attribute__((format(printf, 1, 2)));
std::string fmt(const char* f, ...) {
  char b[1024];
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
std::vector<std::string> split_lines(const std::string& t) {
  std::vector<std::string> out;
  std::istringstream is(t);
  std::string l;
  while (std::getline(is, l)) out.push_back(l);
  return out;
}
std::vector<std::string> split_tabs(const std::string& l) {
  std::vector<std::string> out;
  size_t p = 0;
  for (;;) {
    size_t q = l.find('\t', p);
    if (q == std::string::npos) { out.push_back(l.substr(p)); break; }
    out.push_back(l.substr(p, q - p));
    p = q + 1;
  }
  return out;
}
std::string size_text(long long kb) {
  double g = static_cast<double>(kb) / (1024.0 * 1024.0);
  if (g >= 1) return fmt("%.1f GiB", g);
  return fmt("%.0f MiB", static_cast<double>(kb) / 1024.0);
}
// "rel-amd64-0/ab12..." : every component valid.
bool valid_path(const std::string& p) {
  size_t a = 0;
  for (;;) {
    size_t b = p.find('/', a);
    if (!valid_name(p.substr(a, b == std::string::npos ? std::string::npos : b - a))) return false;
    if (b == std::string::npos) return true;
    a = b + 1;
  }
}

struct Entry { std::string name; long long mtime = 0, kb = 0; bool stale_ws = false; };

// What one rsh prints: the worker's clock, its disk and every entry of the output root with its age and size; for the stable output bases
// (rel-*), the Bazel output bases inside and whether their tree still exists.
std::string listing_script(const std::string& root) {
  return "cd \"" + root + "\" 2>/dev/null || { echo NODIR; exit 0; }; echo \"NOW $(date +%s)\"; echo \"DF $(df -Pk . | tail -1)\"; "
         "if [ \"$(uname)\" = Linux ]; then M='stat -c %Y'; else M='stat -f %m'; fi; "
         "for d in *; do [ -d \"$d\" ] || continue; printf 'ENT\\t%s\\t%s\\t%s\\n' \"$d\" \"$($M \"$d\" 2>/dev/null)\" \"$(du -sk \"$d\" 2>/dev/null | tail -1 | cut -f1)\"; done; "
         "for d in rel-*/*; do [ -f \"$d/DO_NOT_BUILD_HERE\" ] || continue; ws=$(cat \"$d/DO_NOT_BUILD_HERE\"); if [ -d \"$ws\" ]; then st=live; else st=gone; fi; "
         "printf 'WS\\t%s\\t%s\\t%s\\n' \"$d\" \"$st\" \"$(du -sk \"$d\" 2>/dev/null | tail -1 | cut -f1)\"; done; true";
}

struct Df { long long total = 0, used = 0; int pct = -1; };
Df parse_df(const std::string& line) {   // "Filesystem 1024-blocks Used Available Capacity Mounted"
  Df d;
  std::istringstream is(line);
  std::vector<std::string> f;
  std::string x;
  while (is >> x) f.push_back(x);
  if (f.size() >= 5) { d.total = atoll(f[1].c_str()); d.used = atoll(f[2].c_str()); d.pct = atoi(f[4].c_str()); }
  return d;
}

}  // namespace

bool valid_name(const std::string& n) {
  if (n.empty() || n == "." || n == "..") return false;
  for (unsigned char c : n) if (!(isalnum(c) || c == '.' || c == '_' || c == '-')) return false;
  return true;
}

bool protected_name(const std::string& n, const std::vector<std::string>& keep) {
  if (n.rfind("chromium", 0) == 0 || n.rfind("farmd-build", 0) == 0 || n == "cache" || n == "install") return true;
  for (const auto& g : keep) if (fnmatch(g.c_str(), n.c_str(), 0) == 0) return true;
  return false;
}

std::string family_of(const std::string& name) {
  size_t i = 0;
  while (i < name.size() && !isdigit(static_cast<unsigned char>(name[i]))) i++;
  return name.substr(0, i);
}

Result gc_worker(Env& env, const FarmConfig& c, const Worker& w, const Options& o) {
  Result R;
  R.worker = w.name;
  R.dry_run = o.dry_run;
  std::string root = tilde_home(w.out_root);
  std::vector<std::string> keep = o.keep;
  for (const auto& k : c.farm.get("gc_keep").arr()) keep.push_back(k.str());

  // the tasks that are running or queued: the bases and trees their arguments name are in use. Without that knowledge nothing is removed.
  std::string busy_text;
  bool farmd_ok = true;
  for (const char* st : {"running", "queued"}) {
    FarmdReply r = env.farmd(w, "GET", std::string("/v1/tasks?state=") + st + "&limit=1000", "");
    Json j;
    std::string perr;
    if (!r.answered || r.status != 200 || !Json::parse(r.body, &j, &perr)) { farmd_ok = false; break; }
    for (const auto& t : j.get("tasks").arr()) for (const auto& a : t.get("args").arr()) busy_text += a.str() + "\n";
  }
  if (!farmd_ok) {
    // A loaded worker's farmd answers slowly or not at all: the tasks' shells name their output bases and trees on the worker's own process list, which
    // the ssh path can read. Without either nothing is removed.
    busy_text.clear();
    ExecResult pr = env.rsh(w, reap::ps_script(), nullptr, 60);
    bool have = false;
    for (const auto& l : split_lines(pr.out)) if (l.rfind("HOME ", 0) == 0) have = true;
    if (!have) { R.error = "cannot read the running tasks (farmd does not answer and neither does the process list); nothing was removed"; return R; }
    for (const auto& p : reap::parse_ps(pr.out)) if (p.args.rfind("sh -c", 0) == 0 || p.args.rfind("/bin/sh", 0) == 0) busy_text += p.args + "\n";
    R.trees_note = "its farmd did not answer: busy bases were read from the process list";
  }
  auto busy = [&](const std::string& name) { return srcsync::mentions_tree(busy_text, name); };

  // orphaned Bazel servers first: they hold their output bases open
  if (o.reap_orphans) {
    ExecResult pr = env.rsh(w, reap::ps_script(), nullptr, 60);
    std::string home;
    for (const auto& l : split_lines(pr.out)) if (l.rfind("HOME ", 0) == 0) home = l.substr(5);
    std::string abs_root = root.rfind("$HOME", 0) == 0 ? home + root.substr(5) : root;
    std::set<std::string> done;
    for (const auto& sv : reap::servers(reap::parse_ps(pr.out))) {
      if (home.empty() || sv.root.rfind(abs_root + "/", 0) != 0) continue;
      std::string base = sv.root.substr(abs_root.size() + 1);
      base = base.substr(0, base.find('/'));
      if (!valid_name(base) || protected_name(base, keep) || busy(base) || !done.insert(base).second) continue;
      // idle: the newest command log of the base's output bases (Bazel writes one for every command it runs)
      std::string q = "M='stat -f %m'; [ \"$(uname)\" = Linux ] && M='stat -c %Y'; for f in \"" + root + "/" + base + "\"/*/command.log; do [ -f \"$f\" ] && $M \"$f\"; done | sort -n | tail -1; date +%s";
      ExecResult mt = env.rsh(w, q, nullptr, 60);
      auto ml = split_lines(mt.out);
      long long last = 0, nowt = 0;
      if (ml.size() == 2) { last = atoll(ml[0].c_str()); nowt = atoll(ml[1].c_str()); } else if (ml.size() == 1) nowt = atoll(ml[0].c_str());
      if (nowt == 0 || last == 0 || static_cast<double>(nowt - last) < o.orphan_minutes * 60) continue;   // used recently, or its idleness cannot be told: leave it
      reap::Outcome ro = reap::reap_base(env, c, w, base, "", o.dry_run);
      if (!ro.skipped && !ro.killed.empty()) R.reaped.push_back(base + ": " + std::to_string(ro.killed.size()) + " processes");
    }
  }

  ExecResult ls = env.rsh(w, listing_script(root), nullptr, 300);
  // best effort: a du that races with an rm on the worker, or a vanished directory, makes the listing partial but not useless; only a listing with no
  // clock line at all is given up on
  if (ls.out.find("NOW ") == std::string::npos) { R.error = "cannot list " + root + ": " + trim(ls.err).substr(0, 200); return R; }
  long long now = 0;
  Df before;
  std::vector<Entry> entries;
  for (const auto& line : split_lines(ls.out)) {
    if (line.rfind("NOW ", 0) == 0) now = atoll(line.c_str() + 4);
    else if (line.rfind("DF ", 0) == 0) before = parse_df(line.substr(3));
    else if (line.rfind("ENT\t", 0) == 0) {
      auto f = split_tabs(line);
      if (f.size() == 4 && valid_name(f[1]) && atoll(f[2].c_str()) > 0) { Entry e; e.name = f[1]; e.mtime = atoll(f[2].c_str()); e.kb = atoll(f[3].c_str()); entries.push_back(e); }
    } else if (line.rfind("WS\t", 0) == 0) {
      auto f = split_tabs(line);
      if (f.size() == 4 && f[2] == "gone" && valid_path(f[1])) { Entry e; e.name = f[1]; e.kb = atoll(f[3].c_str()); e.stale_ws = true; entries.push_back(e); }
    }
  }
  if (now == 0) { R.error = "the worker did not report its clock"; return R; }
  R.used_before_pct = before.pct;

  std::set<std::string> gone;
  long long projected = before.used;
  auto take = [&](const Entry& e, const std::string& why) { if (gone.insert(e.name).second) { R.removed.push_back({e.name, why, e.kb}); projected -= e.kb; } };
  std::vector<Entry*> cand;
  for (auto& e : entries) {
    if (e.stale_ws) { if (!protected_name(e.name.substr(0, e.name.find('/')), keep)) take(e, "its tree is gone"); continue; }
    if (protected_name(e.name, keep) || busy(e.name)) continue;
    cand.push_back(&e);
  }
  std::map<std::string, std::vector<Entry*>> fam;
  for (Entry* e : cand) fam[family_of(e->name)].push_back(e);
  std::set<std::string> recent;
  for (auto& kv : fam) {
    std::sort(kv.second.begin(), kv.second.end(), [](const Entry* a, const Entry* b) { return a->mtime > b->mtime; });
    for (size_t i = 0; i < kv.second.size() && static_cast<int>(i) < o.keep_recent; i++) recent.insert(kv.second[i]->name);
  }
  for (Entry* e : cand)
    if (!recent.count(e->name) && static_cast<double>(now - e->mtime) >= o.max_age) take(*e, fmt("not used for %.0f minutes", static_cast<double>(now - e->mtime) / 60));
  if (o.max_used_pct > 0 && before.pct >= o.max_used_pct && before.total > 0) {   // over the budget: the oldest first, the recent ones too
    long long target = before.total / 100 * o.max_used_pct;
    std::vector<Entry*> rest;
    for (Entry* e : cand) if (!gone.count(e->name) && static_cast<double>(now - e->mtime) >= 300) rest.push_back(e);
    std::sort(rest.begin(), rest.end(), [](const Entry* a, const Entry* b) { return a->mtime < b->mtime; });
    for (Entry* e : rest) { if (projected < target) break; take(*e, fmt("the disk is %d%% full (budget %d%%)", before.pct, o.max_used_pct)); }
  }
  long long sum = 0;
  for (const auto& r : R.removed) sum += r.kb;

  std::string rm_warn;
  if (!R.removed.empty() && !o.dry_run) {
    // Bazel leaves read-only directories and files in its output trees: make them writable first. Failures are warnings, never an exclusion.
    std::string names;
    for (const auto& r : R.removed) names += " " + sh_quote(r.name);   // each name was validated above
    ExecResult rm = env.rsh(w, "cd \"" + root + "\" && { chmod -R u+w --" + names + " 2>/dev/null; rm -rf --" + names + " 2>&1 | tail -3; }", nullptr, 900);
    if (rm.rc != 0 || !trim(rm.out).empty()) rm_warn = "some files could not be removed (" + trim(rm.out + rm.err).substr(0, 120) + ")";
  }
  // the trees under the workdir and the shard cache: farmd's own gc, which keeps the newest and the busy ones
  if (o.trees) {
    if (o.dry_run) R.trees_note = fmt("would drop old trees and shards (srcsync gc, keeping %d trees)", o.keep_trees);
    else {
      try {
        ExecResult p = env.rsh(w, "printf '%s\\n' \"$HOME\"; cd \"" + tilde_home(w.workdir) + "\" 2>/dev/null && pwd", nullptr, 60);
        std::vector<std::string> l;
        for (const auto& x : split_lines(p.out)) if (!trim(x).empty()) l.push_back(trim(x));
        if (l.size() != 2) throw std::runtime_error("cannot resolve " + w.workdir);
        Json g = srcsync_gc(env, w, l[1], l[0] + "/bz/shards", o.keep_trees);
        R.trees_note = fmt("srcsync gc: %lld trees, %lld shards removed", g.get("trees_removed").as_int(), g.get("shards_removed").as_int());
      } catch (const std::exception& e) { R.trees_note = std::string("srcsync gc skipped: ") + e.what(); }
    }
  }
  if (!rm_warn.empty()) R.trees_note += (R.trees_note.empty() ? "" : "; ") + rm_warn;
  Df after = before;
  if (!o.dry_run) {
    ExecResult d = env.rsh(w, "cd \"" + root + "\" 2>/dev/null && echo \"DF $(df -Pk . | tail -1)\"", nullptr, 60);
    for (const auto& line : split_lines(d.out)) if (line.rfind("DF ", 0) == 0) after = parse_df(line.substr(3));
  }
  R.used_after_pct = o.dry_run ? -1 : after.pct;
  R.freed_kb = !o.dry_run && before.used > 0 && after.used > 0 && before.used >= after.used ? before.used - after.used : sum;
  return R;
}

std::vector<Result> gc_all(Env& env, const FarmConfig& c, const std::vector<Worker>& workers, const Options& o) {
  std::vector<Result> out(workers.size());
  std::vector<std::thread> th;
  for (size_t i = 0; i < workers.size(); i++) th.emplace_back([&, i] {
    try { out[i] = gc_worker(env, c, workers[i], o); } catch (const std::exception& e) { out[i].worker = workers[i].name; out[i].error = e.what(); }
  });
  for (auto& t : th) t.join();
  return out;
}

Json to_json(const Result& r) {
  Json j = Json::object();
  j["worker"] = r.worker;
  j["dry_run"] = r.dry_run;
  j["freed_kb"] = r.freed_kb;
  j["used_before_pct"] = static_cast<long long>(r.used_before_pct);
  j["used_after_pct"] = static_cast<long long>(r.used_after_pct);
  if (!r.error.empty()) j["error"] = r.error;
  if (!r.trees_note.empty()) j["trees"] = r.trees_note;
  { Json rp = Json::array(); for (const auto& x : r.reaped) rp.push(x); j["reaped"] = rp; }
  Json rm = Json::array();
  for (const auto& x : r.removed) { Json e = Json::object(); e["name"] = x.name; e["kb"] = x.kb; e["reason"] = x.reason; rm.push(e); }
  j["removed"] = rm;
  return j;
}

std::string summary_line(const Result& r) {
  if (!r.error.empty()) return r.worker + ": " + r.error;
  std::string orphans = r.reaped.empty() ? "" : fmt("; %zu orphaned Bazel servers %s", r.reaped.size(), r.dry_run ? "to stop" : "stopped");
  std::string disk = r.used_before_pct < 0 ? "" : r.used_after_pct < 0 ? fmt(" (disk %d%%)", r.used_before_pct) : fmt(" (disk %d%% -> %d%%)", r.used_before_pct, r.used_after_pct);
  return r.worker + ": " + (r.dry_run ? "would free " : "freed ") + size_text(r.freed_kb) + disk + fmt(", %zu output bases %s", r.removed.size(), r.dry_run ? "to remove" : "removed") +
         orphans + (r.trees_note.empty() ? "" : "; " + r.trees_note);
}

// ---- the dispatcher's own host -------------------------------------------------------------------------------------------------------------
namespace {
long long tree_kb(const fs::path& p) {
  std::error_code ec;
  long long n = 0;
  if (fs::is_regular_file(p, ec)) return static_cast<long long>(fs::file_size(p, ec)) / 1024;
  for (auto it = fs::recursive_directory_iterator(p, fs::directory_options::skip_permission_denied, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
    if (it->is_regular_file(ec)) n += static_cast<long long>(it->file_size(ec)) / 1024;
  return n;
}
double age_of(const fs::path& p, double now) {
  std::error_code ec;
  auto t = fs::last_write_time(p, ec);
  if (ec) return 0;   // unknown: treated as new
  double mt = static_cast<double>(std::chrono::duration_cast<std::chrono::seconds>(t.time_since_epoch()).count());
  // file_time_type's epoch is not the Unix epoch before C++20 on every library: compare with the clock's own now
  double fnow = static_cast<double>(std::chrono::duration_cast<std::chrono::seconds>(fs::file_time_type::clock::now().time_since_epoch()).count());
  (void)now;
  return fnow - mt;
}
bool in_use(const std::string& ps, const std::string& name, const std::string& path) {
  return (!name.empty() && ps.find(name) != std::string::npos) || (!path.empty() && ps.find(path) != std::string::npos);
}
}  // namespace

std::vector<Candidate> local_candidates(const LocalOptions& o) {
  std::vector<Candidate> out;
  std::error_code ec;
  auto consider = [&](const fs::path& p, const std::string& why) {
    std::string name = p.filename().string();
    if (age_of(p, o.now) < o.min_age) return;                 // nothing newer than min_age is touched
    if (in_use(o.ps_output, name, p.string())) return;        // nor anything a running process names
    Candidate c;
    c.path = p.string(); c.why = why; c.kb = tree_kb(p);
    out.push_back(c);
  };
  if (!o.output_user_root.empty() && fs::is_directory(o.output_user_root, ec)) {
    for (const auto& e : fs::directory_iterator(o.output_user_root, ec)) {
      if (!e.is_directory(ec) || e.path().filename() == "install" || e.path().filename() == "cache") continue;
      std::ifstream f(e.path() / "DO_NOT_BUILD_HERE");
      std::string ws;
      if (!f || !std::getline(f, ws)) continue;
      ws = trim(ws);
      if (!ws.empty() && !fs::exists(ws, ec)) consider(e.path(), "Bazel output base of a worktree that is gone (" + ws + ")");
    }
  }
  for (const auto& d : o.scratch_dirs) {
    if (!fs::is_directory(d, ec)) continue;
    for (const auto& e : fs::directory_iterator(d, ec)) consider(e.path(), "older than " + std::to_string(static_cast<long long>(o.min_age / 3600)) + " h in " + d);
  }
  std::sort(out.begin(), out.end(), [](const Candidate& a, const Candidate& b) { return a.path < b.path; });
  if (o.yes) for (auto& c : out) { std::error_code rec; fs::remove_all(c.path, rec); c.removed = !rec; }
  return out;
}

// ---- the command -------------------------------------------------------------------------------------------------------------------------
namespace {
const char* kHelp =
    "usage: farmctl farm gc [--config FILE] [--worker NAME]... [--max-age S] [--keep-recent N] [--keep-trees N] [--max-used PCT] [--keep GLOB]... [--dry-run] [--json]\n"
    "       farmctl farm gc --local [--output-user-root DIR] [--scratch DIR]... [--yes]\n"
    "\n"
    "Removes what builds leave on the workers' disks, on every worker at once (bare metal, VMs and guests alike):\n"
    "  - Bazel output bases under ~/bz/farm-out that no running or queued task names and that were not used for --max-age seconds (default 3600),\n"
    "    except the --keep-recent N (default 2) most recent of each family, names starting chromium or farmd-build, cache, install, and the names\n"
    "    matching --keep or the farm config's farm.gc_keep; and bases inside rel-<abi>-<slot> whose tree no longer exists;\n"
    "  - old trees and shards, through the worker's farmd (srcsync gc, keeping --keep-trees trees and the busy ones);\n"
    "  - with --max-used PCT: when the disk is that full, the oldest bases first (recent ones too) until it is below.\n"
    "  - Bazel servers (and their compilers) of a base that no running or queued task names and that has been idle --orphan-minutes (default 30)\n"
    "    are stopped (--no-reap leaves them): a cancelled build leaves its server running outside the task's process group.\n"
    "--dry-run lists only. It removes nothing when it cannot read a worker's running tasks.\n"
    "--local is for the host you run farmctl on: it lists Bazel output bases of worktrees that are gone and entries of ~/bz/farm and ~/bz/shards older than 24 h,\n"
    "never anything newer or named in a running process, and removes them only with --yes.\n";
}

int command(Env& env, const std::vector<std::string>& args) {
  ParsedArgs a;
  std::string err;
  if (!parse_args(args, {"config", "worker", "max-age", "keep-recent", "keep-trees", "max-used", "keep", "repo", "output-user-root", "scratch", "orphan-minutes"}, {"no-reap", "dry-run", "json", "local", "yes", "help", "h"}, false, &a, &err)) {
    fprintf(stderr, "farmctl: %s\n%s", err.c_str(), kHelp);
    return 2;
  }
  if (a.has("help") || a.has("h")) { fputs(kHelp, stdout); return 0; }
  if (a.has("local")) {
    LocalOptions lo;
    const char* home = getenv("HOME");
    const char* user = getenv("USER");
    std::string h = home ? home : "";
    lo.output_user_root = a.has("output-user-root") ? a.get("output-user-root") : getenv("BAZEL_OUTPUT_USER_ROOT") ? getenv("BAZEL_OUTPUT_USER_ROOT") : h + "/.cache/bazel/_bazel_" + (user ? user : "");
    lo.scratch_dirs = a.has("scratch") ? a.all("scratch") : std::vector<std::string>{h + "/bz/farm", h + "/bz/shards"};
    lo.yes = a.has("yes");
    ExecResult ps = exec_capture({"ps", "-axww", "-o", "args="});
    lo.ps_output = ps.out;
    auto c = local_candidates(lo);
    long long kb = 0;
    for (const auto& x : c) {
      kb += x.kb;
      printf("%s %s  %s  (%s)\n", lo.yes ? (x.removed ? "removed" : "FAILED ") : "candidate", x.path.c_str(), size_text(x.kb).c_str(), x.why.c_str());
    }
    printf("%zu entries, %s%s\n", c.size(), size_text(kb).c_str(), lo.yes ? " freed" : "; nothing removed (this is your own machine: pass --yes to remove them)");
    return 0;
  }
  FarmConfig cfg;
  std::string source, path = release::find_farm_config(a.get("config"), env.repo, &source);
  if (!path.empty()) { if (!load_config(path, &cfg, &err)) { fprintf(stderr, "farmctl: %s\n", err.c_str()); return 1; } }
  else { struct utsname u {}; uname(&u); cfg = release::local_farm(u.machine); }
  std::vector<Worker> workers;
  for (const auto& w : cfg.workers) if (a.all("worker").empty() || std::find(a.all("worker").begin(), a.all("worker").end(), w.name) != a.all("worker").end()) workers.push_back(w);
  if (workers.empty()) { fprintf(stderr, "farmctl: no matching workers\n"); return 1; }
  Options o;
  o.max_age = atof(a.get("max-age", "3600").c_str());
  o.keep_recent = atoi(a.get("keep-recent", "2").c_str());
  o.keep_trees = atoi(a.get("keep-trees", "2").c_str());
  o.max_used_pct = atoi(a.get("max-used", "0").c_str());
  o.dry_run = a.has("dry-run");
  o.keep = a.all("keep");
  o.reap_orphans = !a.has("no-reap");
  o.orphan_minutes = atof(a.get("orphan-minutes", "30").c_str());
  auto results = gc_all(env, cfg, workers, o);
  bool bad = false;
  if (a.has("json")) { Json arr = Json::array(); for (const auto& r : results) arr.push(to_json(r)); printf("%s\n", arr.dump().c_str()); }
  else for (const auto& r : results) {
    printf("%s\n", summary_line(r).c_str());
    for (const auto& x : r.reaped) printf("  %s orphaned Bazel server of %s\n", o.dry_run ? "would stop" : "stopped", x.c_str());
    for (const auto& x : r.removed) printf("  %s %s  %s  (%s)\n", o.dry_run ? "would remove" : "removed", x.name.c_str(), size_text(x.kb).c_str(), x.reason.c_str());
  }
  for (const auto& r : results) if (!r.error.empty()) bad = true;
  return bad ? 1 : 0;
}

}  // namespace gc
}  // namespace drv
}  // namespace farmd
