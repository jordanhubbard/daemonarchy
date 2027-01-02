// SPDX-License-Identifier: BSD-2-Clause
#include "release_verify.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

#include <tuple>

#include "release_graph.hpp"
#include "sched.hpp"

namespace farmd {
namespace drv {
namespace release {
namespace {
bool has_word(const std::string& s, const std::string& w) {   // w as a whole word: neighbours are not letters or digits
  for (size_t p = s.find(w); p != std::string::npos; p = s.find(w, p + 1)) {
    bool l = p == 0 || !isalnum(static_cast<unsigned char>(s[p - 1]));
    bool r = p + w.size() >= s.size() || !isalnum(static_cast<unsigned char>(s[p + w.size()]));
    if (l && r) return true;
  }
  return false;
}
std::vector<std::string> minus(const std::set<std::string>& a, const std::set<std::string>& b) {
  std::vector<std::string> out;
  for (const auto& x : a) if (!b.count(x)) out.push_back(x);
  return out;
}
}  // namespace

std::vector<std::string> pick_sample(const std::vector<std::string>& wanted, size_t n, const std::vector<std::string>& must) {
  std::set<std::string> all(wanted.begin(), wanted.end());
  std::vector<std::string> v(all.begin(), all.end());
  std::set<std::string> out;
  for (const auto& m : must) if (all.count(m)) out.insert(m);
  if (n >= v.size()) return v;
  for (size_t i = 0; out.size() < n && i < n * 2 && !v.empty(); i++) out.insert(v[(i * v.size()) / n % v.size()]);
  for (size_t i = 0; out.size() < n && i < v.size(); i++) out.insert(v[i]);
  return std::vector<std::string>(out.begin(), out.end());
}

std::set<std::string> parse_cquery_labels(const std::string& text) {
  std::set<std::string> out;
  std::istringstream is(text);
  std::string l;
  while (std::getline(is, l)) {
    size_t a = l.find_first_not_of(" \t\r");
    if (a == std::string::npos || l.compare(a, 2, "//") != 0) continue;
    size_t b = l.find(' ', a);   // "//x:y (abc123)": the label ends at the first space
    out.insert(l.substr(a, b == std::string::npos ? std::string::npos : b - a));
  }
  for (const auto& kv : parse_label_kinds(text)) out.insert(kv.first);   // label_kind lines: "cc_library rule //x:y (abc123)"
  return out;
}

std::map<std::string, std::string> parse_label_kinds(const std::string& text) {
  std::map<std::string, std::string> out;
  std::istringstream is(text);
  std::string l;
  while (std::getline(is, l)) {
    size_t a = l.find_first_not_of(" \t\r");
    if (a == std::string::npos) continue;
    std::istringstream ls(l.substr(a));
    std::string kind, rule, label;
    ls >> kind >> rule >> label;
    if (rule == "rule" && label.compare(0, 2, "//") == 0) out[label] = kind;   // "cc_library rule //x:y (config)"
  }
  return out;
}

bool is_configuration_kind(const std::string& kind) {
  static const std::set<std::string> k = {"platform", "constraint_setting", "constraint_value", "config_setting", "toolchain", "toolchain_type", "bool_flag", "string_flag"};
  return k.count(kind) != 0;
}

std::map<std::string, std::string> split_sections(const std::string& text) {
  std::map<std::string, std::string> out;
  std::istringstream is(text);
  std::string l, cur;
  bool in = false;
  while (std::getline(is, l)) {
    if (l.size() > 6 && l.compare(0, 3, "===") == 0 && l.compare(l.size() - 3, 3, "===") == 0) { cur = l.substr(3, l.size() - 6); in = true; out[cur]; continue; }
    if (in) out[cur] += l + "\n";
  }
  return out;
}

bool foreign_to_abi(const std::string& label, const std::string& abi) {
  if (abi == "amd64") return has_word(label, "arm64") || has_word(label, "aarch64");
  if (abi == "aarch64") return has_word(label, "amd64") || has_word(label, "x86_64");
  return false;
}

SampleCompare compare_closure(const std::string& abi, const std::string& label, const std::set<std::string>& graph_closure, const std::set<std::string>& cq,
                              const std::set<std::string>& implicit, bool queried, const std::string& error) {
  SampleCompare c;
  c.abi = abi;
  c.label = label;
  c.queried = queried;
  c.error = error;
  c.graph = graph_closure.size();
  c.cquery = cq.size();
  if (!queried) return c;
  c.extra = minus(graph_closure, cq);
  for (const auto& x : c.extra) if (foreign_to_abi(x, abi)) c.extra_foreign.push_back(x);
  c.missing = minus(cq, graph_closure);
  for (const auto& x : c.missing) if (implicit.count(x)) c.missing_implicit.push_back(x);
  return c;
}

std::vector<std::string> check_schedule(const DepMap& deps, size_t chunk_size, size_t* chunks) {
  std::vector<std::string> bad;
  sched::Scheduler s(deps, {});
  if (!s.cycle().empty()) { bad.push_back("cycle: " + s.cycle()); return bad; }
  std::set<std::string> built;
  std::map<std::string, int> taken;
  size_t rounds = 0;
  for (;;) {
    auto cs = s.take(8, chunk_size ? chunk_size : 1);
    if (cs.empty()) break;
    rounds++;
    for (const auto& c : cs) {
      std::set<std::string> inchunk(c.begin(), c.end());
      for (const auto& n : c) {
        if (++taken[n] > 1) bad.push_back(n + ": taken twice");
        auto it = deps.find(n);
        if (it == deps.end()) continue;
        for (const auto& d : it->second) {
          if (d == n || !deps.count(d)) continue;
          if (inchunk.count(d)) bad.push_back(n + ": in the same chunk as its dependency " + d);
          else if (!built.count(d)) bad.push_back(n + ": taken before its dependency " + d + " was built");
        }
      }
    }
    for (const auto& c : cs) { for (const auto& n : c) built.insert(n); s.built(c); }
  }
  for (const auto& kv : deps) if (!taken.count(kv.first)) bad.push_back(kv.first + ": never taken");
  if (chunks) *chunks = rounds;
  return bad;
}

std::vector<std::string> dangling_edges(const DepMap& deps) {
  std::vector<std::string> out;
  for (const auto& kv : deps)
    for (const auto& d : kv.second)
      if (d.rfind("//", 0) == 0 && !deps.count(d)) out.push_back(kv.first + " -> " + d);
  return out;
}

std::vector<std::string> parse_pc_requires(const std::string& text) {
  std::vector<std::string> out;
  std::istringstream is(text);
  std::string l;
  while (std::getline(is, l)) {
    size_t a = l.find_first_not_of(" \t");
    if (a == std::string::npos || l.compare(a, 8, "Requires") != 0) continue;
    size_t c = l.find(':', a);
    if (c == std::string::npos) continue;
    std::string head = l.substr(a, c - a);
    if (head != "Requires" && head != "Requires.private") continue;
    std::string tok;
    std::string rest = l.substr(c + 1);
    for (char& ch : rest) if (ch == ',') ch = ' ';
    std::istringstream ts(rest);
    while (ts >> tok) {
      if (tok.empty() || tok.find_first_of("<>=!$@%{}/\\") != std::string::npos || isdigit(static_cast<unsigned char>(tok[0])) || tok.back() == ':') continue;
      out.push_back(tok);
    }
  }
  return out;
}

PcMap scan_pc_files(const std::string& repo) {
  namespace fs = std::filesystem;
  PcMap out;
  std::error_code ec;
  for (fs::recursive_directory_iterator it(repo + "/pkgs", fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
    if (!it->is_regular_file(ec)) continue;
    std::string n = it->path().filename().string();
    if (n.size() > 3 && n.compare(n.size() - 3, 3, ".in") == 0) n.resize(n.size() - 3);
    if (n.size() <= 3 || n.compare(n.size() - 3, 3, ".pc") != 0) continue;
    std::string rel = fs::relative(it->path(), repo, ec).string();
    size_t s1 = rel.find('/'), s2 = s1 == std::string::npos ? s1 : rel.find('/', s1 + 1), s3 = s2 == std::string::npos ? s2 : rel.find('/', s2 + 1);
    if (s3 == std::string::npos) continue;
    std::ifstream f(it->path());
    std::stringstream ss;
    ss << f.rdbuf();
    n.resize(n.size() - 3);
    out[rel.substr(0, s3)][n] = parse_pc_requires(ss.str());
  }
  return out;
}

namespace {
std::string pc_norm(std::string s) {   // zlib / libz, glib-2.0 / glib20, libssl11 / openssl: names that mean one package
  for (char& c : s) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
  if (s == "zlib") return "z";
  if (s == "libssl11" || s == "libcrypto11" || s == "libssl" || s == "libcrypto") return "openssl";
  if (s.compare(0, 3, "lib") == 0 && s.size() > 3) s = s.substr(3);
  std::string o;
  for (char c : s) if (c != '-' && c != '.' && c != '_') o += c;
  while (!o.empty() && isdigit(static_cast<unsigned char>(o.back()))) o.pop_back();   // glib20 -> glib, glib-2.0 -> glib
  return o;
}
std::string pkg_dir_of(const std::string& label) {   // //pkgs/graphics/png:png -> pkgs/graphics/png
  size_t c = label.find(':');
  return label.substr(2, c == std::string::npos ? std::string::npos : c - 2);
}
}  // namespace

std::vector<PcGap> pc_requires_gaps(const DepMap& deps, const PcMap& pcs) {
  std::vector<PcGap> out;
  for (const auto& kv : deps) {
    if (kv.first.rfind("//pkgs/", 0) != 0) continue;
    std::set<std::string> provided;   // what the direct dependencies of this node install, normalised
    for (const auto& d : kv.second) {
      std::string pd = pkg_dir_of(d);
      provided.insert(pc_norm(pd.substr(pd.rfind('/') + 1)));
      provided.insert(pc_norm(d.substr(d.find(':') == std::string::npos ? 0 : d.find(':') + 1)));
      auto it = pcs.find(pd);
      if (it != pcs.end()) for (const auto& m : it->second) provided.insert(pc_norm(m.first));
    }
    for (const auto& d : kv.second) {
      std::string pd = pkg_dir_of(d);
      if (pd == pkg_dir_of(kv.first)) continue;
      auto it = pcs.find(pd);
      if (it == pcs.end()) continue;
      std::set<std::string> own;
      for (const auto& m : it->second) own.insert(pc_norm(m.first));
      for (const auto& m : it->second)
        for (const auto& r : m.second)
          if (!provided.count(pc_norm(r)) && !own.count(pc_norm(r))) out.push_back({kv.first, d, m.first, r});
    }
  }
  std::sort(out.begin(), out.end(), [](const PcGap& a, const PcGap& b) { return std::tie(a.via, a.needs, a.dependent, a.pc) < std::tie(b.via, b.needs, b.dependent, b.pc); });
  out.erase(std::unique(out.begin(), out.end(), [](const PcGap& a, const PcGap& b) { return a.dependent == b.dependent && a.via == b.via && a.needs == b.needs; }), out.end());
  return out;
}

bool VerifyReport::ok() const {
  if (!schedule_violations.empty() || !dangling.empty() || !query_errors.empty()) return false;
  for (const auto& kv : abis)
    for (const auto& c : kv.second)
      if (!c.queried || !c.extra_foreign.empty() || !c.missing.empty()) return false;
  return true;
}

std::string render_verify(const VerifyReport& r) {
  std::ostringstream o;
  o << "release graph: " << r.nodes << " nodes, " << r.edges << " edges\n";
  o << "schedule: " << (r.schedule_violations.empty() ? "sound" : "VIOLATIONS") << " (" << r.schedule_rounds << " rounds; every node taken once, after its dependencies)\n";
  for (const auto& v : r.schedule_violations) o << "  " << v << "\n";
  o << "dangling edges (dependency that is not a node): " << r.dangling.size() << "\n";
  for (size_t i = 0; i < r.dangling.size() && i < 20; i++) o << "  " << r.dangling[i] << "\n";
  o << "query errors (a dependency on a target that does not exist loses that edge): " << r.query_errors.size() << "\n";
  for (size_t i = 0; i < r.query_errors.size() && i < 20; i++) o << "  " << r.query_errors[i].substr(0, 300) << "\n";
  {
    std::map<std::pair<std::string, std::string>, size_t> by;
    for (const auto& g : r.pc_gaps) by[{g.via, g.needs}]++;
    o << "pkg-config gaps (advisory: a node lists A, whose .pc requires B, and lists no package that provides B): " << r.pc_gaps.size() << " in " << by.size() << " (A, B) pairs\n";
    std::vector<std::pair<size_t, std::pair<std::string, std::string>>> v;
    for (const auto& kv : by) v.push_back({kv.second, kv.first});
    std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
    for (size_t i = 0; i < v.size() && i < 10; i++) o << "  " << v[i].second.first << " requires " << v[i].second.second << ": " << v[i].first << " dependents\n";
  }
  for (const auto& kv : r.abis) {
    size_t unanswered = 0, ex = 0, fo = 0, mi = 0, mimp = 0, clean = 0;
    for (const auto& c : kv.second) {
      if (!c.queried) { unanswered++; continue; }
      ex += c.extra.size(); fo += c.extra_foreign.size(); mi += c.missing.size(); mimp += c.missing_implicit.size();
      if (c.extra.empty() && c.missing.empty()) clean++;
    }
    o << "[" << kv.first << "] " << kv.second.size() << " sampled labels: " << clean << " identical, " << unanswered << " cquery failed; extra in graph " << ex << " (foreign to the ABI "
      << fo << "), missing from graph " << mi << " (" << mimp << " of them implicit deps)\n";
    for (const auto& c : kv.second) {
      if (!c.queried) { o << "  " << c.label << ": cquery failed: " << c.error << "\n"; continue; }
      if (c.extra.empty() && c.missing.empty()) continue;
      o << "  " << c.label << ": graph " << c.graph << ", cquery " << c.cquery << "\n";
      auto show = [&](const char* what, const std::vector<std::string>& v) {
        if (v.empty()) return;
        o << "    " << what << " " << v.size() << ":";
        for (size_t i = 0; i < v.size() && i < 6; i++) o << " " << v[i];
        if (v.size() > 6) o << " ...";
        o << "\n";
      };
      show("extra (graph only)", c.extra);
      show("extra and foreign to the ABI", c.extra_foreign);
      show("missing (cquery only)", c.missing);
      show("missing, implicit deps", c.missing_implicit);
    }
    auto inc = r.incompatible.find(kv.first);
    if (inc != r.incompatible.end() && !inc->second.empty()) {
      o << "  " << inc->second.size() << " sampled labels are incompatible with " << kv.first << " (skipped by --skip_incompatible_explicit_targets, reported as targets_skipped, not built):";
      for (size_t i = 0; i < inc->second.size() && i < 6; i++) o << " " << inc->second[i];
      o << "\n";
    }
  }
  o << (r.ok() ? "graph verified" : "graph NOT verified: see above") << "\n";
  return o.str();
}

void run_verify_graph(Env& env, const FarmConfig& cfg, const Profile& prof, const std::string& commit, const DepMap& deps, const std::map<std::string, std::vector<std::string>>& sample_by_abi, VerifyReport* r) {
  const Worker* w = query_worker(cfg);
  for (const auto& kv : sample_by_abi) {
    if (!w) { for (const auto& l : kv.second) r->abis[kv.first].push_back(compare_closure(kv.first, l, {}, {}, {}, false, "no worker to run the query on")); continue; }
    auto d = dirs(cfg, *w, commit);
    std::string startup = "--host_jvm_args=-Dfile.encoding=UTF-8 --host_jvm_args=-Dsun.jnu.encoding=UTF-8 --output_user_root=" + d.second + "/verify";
    std::string plat = "//build/platforms:freebsd_" + kv.first;
    std::string flags = "--config=" + prof.config + " --platforms=" + plat + " --host_platform=" + plat + " --keep_going";
    // One server for the whole sample. Per label: the rule targets of its closure under the platform of the ABI (cquery: toolchains and implicit deps
    // included), then the same under `query` with implicit deps (to say which missing nodes the graph's --noimplicit_deps drops).
    std::string script = "cd " + d.first + " || { echo \"===rc-failed===\"; echo \"no tree at " + d.first + "\"; exit 0; }; export PATH=$HOME/bz/bin:$PATH LANG=C.UTF-8 LC_ALL=C.UTF-8; E=$(mktemp); "
        "while read L; do "
        "echo \"===$L===\"; bazel " + startup + " cquery " + flags + " --output=label_kind \"kind('rule', deps($L))\" 2>$E || { echo '===rc-failed==='; grep -h 'ERROR' $E | tail -n 3 | cut -c1-300; }; "
        "echo \"===IMPLICIT $L===\"; bazel " + startup + " query --config=" + prof.config + " --keep_going --output=label_kind \"kind('rule', deps($L))\" 2>/dev/null; done; "
        "bazel " + startup + " shutdown >/dev/null 2>&1; rm -f $E; true";
    std::string in;
    for (const auto& l : kv.second) in += "'" + l + "'\n";
    ExecResult res = env.rsh(*w, script, &in, 3600);
    auto sec = split_sections(res.out);
    for (const auto& l : kv.second) {
      auto it = sec.find("'" + l + "'"), im = sec.find("IMPLICIT '" + l + "'");
      // Nodes that configure the build and have no action (platforms, config_settings, flags) are not work: left out of both sides.
      std::map<std::string, std::string> kinds = parse_label_kinds(im == sec.end() ? "" : im->second);
      for (const auto& kk : parse_label_kinds(it == sec.end() ? "" : it->second)) kinds.insert(kk);
      auto work = [&](const std::set<std::string>& in) { std::set<std::string> o; for (const auto& x : in) { auto k = kinds.find(x); if (k == kinds.end() || !is_configuration_kind(k->second)) o.insert(x); } return o; };
      std::set<std::string> cl = closure_of(deps, {l}), gc;
      for (const auto& x : cl) if (deps.count(x)) gc.insert(x);
      gc = work(gc);
      bool ok = it != sec.end() && it->second.find("===rc-failed===") == std::string::npos && !parse_cquery_labels(it->second).empty();
      std::string why = it == sec.end() ? "no answer (script exit " + std::to_string(res.rc) + "): " + res.out.substr(0, 200) + res.err.substr(0, 200) : it->second;
      r->abis[kv.first].push_back(compare_closure(kv.first, l, gc, ok ? work(parse_cquery_labels(it->second)) : std::set<std::string>(),
                                                  im == sec.end() ? std::set<std::string>() : work(parse_cquery_labels(im->second)), ok,
                                                  ok ? "" : why.substr(0, 400)));
    }
  }
}

}  // namespace release
}  // namespace drv
}  // namespace farmd
