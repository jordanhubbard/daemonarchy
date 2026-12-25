// SPDX-License-Identifier: BSD-2-Clause
#include "build/closure/check_targets.hpp"

#include <algorithm>
#include <cstdio>
#include <iostream>
#include <regex>
#include <set>
#include <stdexcept>

#include "build/closure/closure.hpp"
#include "build/closure/fsutil.hpp"
#include "build/closure/manifest.hpp"

namespace repo {

namespace {

using Re = std::regex;
const auto kI = std::regex::icase;

const Re kWrappers("tcp_wrappers|libwrap|\\btcpd\\b|hosts[._]allow|hosts_access", kI);
const Re kMta("sendmail|postfix|exim|opensmtpd|smtpd|msmtp|ssmtp|nullmailer|mailwrapper|(?:^|[/:_-])dma(?:$|[/:_-])", kI);
// Kerberos (MIT krb5, Heimdal, GSSAPI, pam_krb5, kgssapi) is optional, not default (operator decision 2026-12-21).
const Re kKrb5("krb5|kerberos|heimdal|gssapi|kgss|gssd|rpcsec_gss|pam_ksu|libcom_err|libkadm5|libk5crypto|libgssrpc|kdc\\b|kadmin", kI);
const Re kKrb5Enabled("^\\s*(?:kdc|kadmind|kpasswdd|kfd|ipropd_master|ipropd_slave|gssd)_enable=\"?YES", kI);
const Re kPamKrb5("^\\s*[^#\\s].*pam_krb5");
// Python is optional (operator decision 2026-12-21): no default entry is a Python port or needs one at run time.
const Re kPythonOrigin("^(?:lang/python[0-9]*|[a-z0-9-]+/py-[^/]+)$");
const Re kPythonUses("^USES[+:]?=.*?\\bpython(?::([^\\s]*))?(?=\\s|$)");
const Re kShareMk("share/mk|/mk:|bsd\\.[a-z.]*\\.mk");
const Re kMailEnabled("^\\s*(sendmail_\\w*enable|daily_(?:clean_hoststat|backup_aliases|status_mailq|status_mail_rejects|queuerun)_enable)=\"?YES", kI);
const Re kMailOutput("^\\s*(?:daily|weekly|monthly)(?:_status_security)?_output=\"?(?!/)\\w", kI);
const Re kInetdWrap("^\\s*inetd_flags=\"[^\"]*-\\w*[wW]");
const Re kMtaAccount("^\\s*(?:smmsp|mailnull)[:\\s]");
// Port Makefile dependency lines (the variable name decides: BUILD/TEST/FETCH/EXTRACT/PATCH_DEPENDS are build time, the rest run
// time; a prefixed name is an option's dependency and only counts outside the "unconditional" pass).
const Re kDepLine("^((?:[A-Z0-9_]+_)?(?:RUN|BUILD|LIB|TEST|FETCH|EXTRACT|PATCH)_DEPENDS)[?+]?=\\s*(.*)$");
const Re kDepOrigin(":(?:\\$\\{PORTSDIR\\}/)?([a-z0-9][a-z0-9-]*/[A-Za-z0-9][A-Za-z0-9._+-]*)(?:@[^\\s\\\\]*)?");
const Re kCondOpen("^\\.\\s*(?:if|for|ifdef|ifndef|ifmake)\\b");
const Re kCondClose("^\\.\\s*(?:endif|endfor)\\b");

const char* const kDistributions[2] = {"base", "desktop"};
const char* const kConfigDirs[] = {"overlay", "overlay-1.7", "profiles", "release"};
// Default configuration files of the base system (in the packages): no MTA service or mail-dependent job may be enabled in them.
const char* const kDefaultConfigs[] = {"pkgs/sysutils/rc/rc.conf", "pkgs/sysutils/periodic/periodic.conf", "pkgs/sysutils/rc/rc.d/inetd"};
// Default accounts and mtree specs must not create MTA users or directories (the optional MTA component adds them).
const char* const kAccountFiles[] = {"pkgs/core/etc/master.passwd", "pkgs/core/etc/group"};
const char* const kMtreeFiles[] = {"pkgs/core/etc/mtree/BSD.root.dist", "pkgs/core/etc/mtree/BSD.var.dist"};
const char* const kSkipSuffix[] = {".md", ".png", ".jpg", ".gz", ".xz", ".iso"};

bool found(const std::string& s, const Re& r) { return std::regex_search(s, r); }

std::string clip(const std::string& s, size_t n) { return trim(s).substr(0, n); }

std::string rel_of(const std::string& path, const std::string& tree) {
  std::string p = path;
  if (starts_with(p, tree)) p = p.substr(tree.size());
  while (!p.empty() && p[0] == '/') p.erase(0, 1);
  return p;
}

// ref -> sorted "dist/arch" list, for every default ref of the required distributions
std::map<std::string, std::set<std::string>> default_entries(const std::string& manifest_dir) {
  Finder finder({manifest_dir});
  std::map<std::string, std::set<std::string>> out;
  for (const char* name : kDistributions)
    for (const char* arch : kArches)
      for (const ResolvedRoot& r : resolve_roots(finder, name, arch)) out[r.ref].insert(std::string(name) + "/" + arch);
  return out;
}

// Every ref a manifest names anywhere, including optional, components, exclude and build dependencies.
std::set<std::string> all_manifest_refs(const std::string& manifest_dir) {
  std::set<std::string> refs;
  for (const std::string& fn : listdir(manifest_dir)) {
    if (!ends_with(fn, ".manifest.json")) continue;
    Json m = load_manifest(join(manifest_dir, fn));
    for (const char* key : {"roots", "optional", "build_dependencies"})
      for (const Json& r : m.get(key).arr()) refs.insert(r.get("ref").str());
    for (const Json& c : m.get("components").arr())
      for (const Json& r : c.get("roots").arr()) refs.insert(r.get("ref").str());
    for (const Json& e : m.get("exclude").arr()) refs.insert(e.str());
  }
  return refs;
}

// The labels of build/world_members.bzl (every line that starts a "//label" string); ok is false when the file is missing.
std::vector<std::string> world_labels(const std::string& tree, bool* ok) {
  std::string text;
  *ok = read_file(join(tree, "build/world_members.bzl"), &text);
  std::vector<std::string> out;
  if (!*ok) return out;
  static const Re line_re("^\\s*\"(//[^\"]+)\"");
  for (const std::string& l : lines_of(text)) {
    std::smatch m;
    if (std::regex_search(l, m, line_re)) out.push_back(m[1]);
  }
  return out;
}

RefState target_state(const Inputs& inp, const std::string& ref) {
  if (ref == "world:members") {
    bool ok;
    std::vector<std::string> labels = world_labels(inp.tree(), &ok);
    if (!ok) return {kMissing, "build/world_members.bzl is not in the tree"};
    if (labels.empty()) return {kMissing, "build/world_members.bzl lists no member"};
    return {kImported, std::to_string(labels.size()) + " members"};
  }
  return inp.eval_ref(ref);
}

bool has_test_component(const std::string& l) { return l.find("/tests") != std::string::npos; }

// //:world labels that match a pattern (a local MTA: mailwrapper dispatches to one, so it counts; Kerberos or GSSAPI), sorted.
std::vector<std::string> world_matching(const std::string& tree, const Re& r) {
  bool ok;
  std::set<std::string> out;
  for (const std::string& l : world_labels(tree, &ok))
    if (found(l, r) && !has_test_component(l)) out.insert(l);
  return std::vector<std::string>(out.begin(), out.end());
}

// ref<TAB>reason lines; a line without a reason is an error
std::map<std::string, std::string> read_reasons(const std::string& path, const char* what) {
  std::map<std::string, std::string> out;
  std::string text;
  if (!read_file(path, &text)) return out;
  int n = 0;
  for (const std::string& line : lines_of(text)) {
    ++n;
    if (trim(line).empty() || line[0] == '#') continue;
    size_t t = line.find('\t');
    std::string ref = trim(line.substr(0, t));
    std::string why = t == std::string::npos ? "" : trim(line.substr(t + 1));
    if (why.empty()) throw std::runtime_error(path + ":" + std::to_string(n) + ": " + what + " needs a reason");
    out[ref] = why;
  }
  return out;
}

std::vector<std::string> wrapper_problems(const std::string& tree, const std::string& manifest_dir) {
  std::vector<std::string> problems;
  for (const std::string& ref : all_manifest_refs(manifest_dir))
    if (found(ref, kWrappers)) problems.push_back("manifest ref " + ref + ": tcp_wrappers is not part of 1.7");
  for (const char* d : kConfigDirs) {
    for (const std::string& p : walk_files(join(tree, d))) {
      std::string fn = basename_of(p);
      bool skip = false;
      for (const char* s : kSkipSuffix) skip = skip || ends_with(fn, s);
      if (skip) continue;
      if (found(fn, kWrappers)) {
        problems.push_back(rel_of(p, tree) + " is a tcp_wrappers file (not part of 1.7)");
        continue;
      }
      std::string text;
      if (!read_file(p, &text) || !valid_utf8(text)) continue;
      int i = 0;
      for (const std::string& line : lines_of(text)) {
        ++i;
        if (found(line, kWrappers)) {
          problems.push_back(rel_of(p, tree) + ":" + std::to_string(i) + " expects tcp_wrappers (not part of 1.7): " + clip(line, 80));
          break;
        }
      }
    }
  }
  return problems;
}

// ({runtime origins}, {build origins}) named in the *_DEPENDS lines of a Makefile; variables are not expanded. With `unconditional`
// only the plain variables outside .if/.for blocks count; TEST_DEPENDS lines are ignored when !with_test. false: no such Makefile.
bool makefile_deps(const std::string& path, bool unconditional, bool with_test, std::set<std::string>* run, std::set<std::string>* build) {
  std::string text;
  if (!read_file(path, &text)) return false;
  std::vector<std::string> lines = split(text, '\n');
  static const std::set<std::string> plain = {"RUN_DEPENDS", "BUILD_DEPENDS", "LIB_DEPENDS", "TEST_DEPENDS", "FETCH_DEPENDS", "EXTRACT_DEPENDS", "PATCH_DEPENDS"};
  size_t i = 0;
  int depth = 0;
  while (i < lines.size()) {
    const std::string& ln = lines[i];
    if (found(ln, kCondOpen)) ++depth;
    else if (found(ln, kCondClose)) depth = std::max(0, depth - 1);
    std::smatch m;
    if (!std::regex_search(ln, m, kDepLine)) {
      ++i;
      continue;
    }
    std::string var = m[1], val = m[2];
    if ((unconditional && (depth || !plain.count(var))) || (!with_test && ends_with(var, "TEST_DEPENDS"))) {
      ++i;
      continue;
    }
    for (;;) {
      std::string t = val;
      while (!t.empty() && isspace(static_cast<unsigned char>(t.back()))) t.pop_back();
      if (!(ends_with(t, "\\") && i + 1 < lines.size())) break;
      ++i;
      val = t.substr(0, t.size() - 1) + " " + lines[i];
    }
    ++i;
    bool is_build = ends_with(var, "BUILD_DEPENDS") || ends_with(var, "TEST_DEPENDS") || ends_with(var, "FETCH_DEPENDS") ||
                    ends_with(var, "EXTRACT_DEPENDS") || ends_with(var, "PATCH_DEPENDS");
    for (std::sregex_iterator it(val.begin(), val.end(), kDepOrigin), end; it != end; ++it) (is_build ? build : run)->insert((*it)[1]);
  }
  return true;
}

// Unconditional USES=python (outside .if blocks, as the dependency scan does) without an argument, or with run or both; python:build,
// :test and :env do not count.
bool uses_python_at_run_time(const std::string& text) {
  int depth = 0;
  for (const std::string& line : split(text, '\n')) {
    if (found(line, kCondOpen)) {
      ++depth;
    } else if (found(line, kCondClose)) {
      depth = std::max(0, depth - 1);
    } else if (!depth) {
      std::smatch m;
      if (std::regex_search(line, m, kPythonUses)) {
        std::set<std::string> kinds;
        if (m[1].matched && m[1].length()) for (const std::string& k : split(m[1], ',')) kinds.insert(k);
        bool excluded = kinds.count("build") || kinds.count("test") || kinds.count("env");
        if (!excluded || kinds.count("run") || kinds.count("both")) return true;
      }
    }
  }
  return false;
}

// The Python origin that `origin` needs at run time (RUN_DEPENDS, LIB_DEPENDS or USES=python), through its run dependencies, or "".
std::string python_runtime(const std::string& ports_tree, const std::string& origin, std::map<std::string, std::string>* memo) {
  std::set<std::string> seen = {origin};
  std::vector<std::string> todo = {origin};
  while (!todo.empty()) {
    std::string o = todo.back();
    todo.pop_back();
    if (std::regex_match(o, kPythonOrigin)) return o;
    auto mm = memo->find(o);
    if (mm != memo->end()) {
      if (!mm->second.empty()) return mm->second;
      continue;
    }
    std::string mk = join(join(ports_tree, o), "Makefile");
    std::set<std::string> run, build;
    if (!makefile_deps(mk, true, false, &run, &build)) continue;
    std::string text;
    if (read_file(mk, &text) && uses_python_at_run_time(text)) return o + " (USES=python)";
    for (const std::string& dep : run) {
      if (seen.insert(dep).second) todo.push_back(dep);
    }
  }
  (*memo)[origin] = "";
  return "";
}

bool in_base(const std::set<std::string>& where) {
  for (const std::string& w : where)
    if (starts_with(w, "base/")) return true;
  return false;
}

// Base (and anything in it) may have no Python. A desktop-only default may need Python only through the allowlist, and Python itself
// (python3, py-*) is a desktop root only while the allowlist is not empty.
std::vector<std::string> python_problems(const std::map<std::string, std::set<std::string>>& entries, const std::string& ports_tree,
                                         const std::map<std::string, std::string>& allow) {
  std::vector<std::string> problems;
  std::map<std::string, std::string> memo;
  std::set<std::string> uses;
  for (const auto& e : entries) {
    const std::string& ref = e.first;
    std::string name = ref.substr(ref.find(':') == std::string::npos ? 0 : ref.find(':') + 1);
    bool base = in_base(e.second);
    if (starts_with(ref, "port:") && std::regex_match(name, kPythonOrigin)) {
      if (base) problems.push_back("default entry " + ref + " is Python in the base set: base has no Python (operator decision)");
      else if (allow.empty())
        problems.push_back("default entry " + ref + " is Python but the desktop Python allowlist is empty: remove it or allow a component");
    } else if (starts_with(ref, "port:") && !ports_tree.empty()) {
      std::string hit = python_runtime(ports_tree, name, &memo);
      if (!hit.empty() && base) {
        problems.push_back("default base entry " + ref + " needs Python at run time through " + hit + " (base has no Python)");
      } else if (!hit.empty() && !allow.count(ref)) {
        problems.push_back("default desktop entry " + ref + " needs Python at run time through " + hit +
                           ": add it to the Python allowlist with a reason, or drop the need");
      } else if (!hit.empty()) {
        uses.insert(ref);
      }
    }
  }
  for (const auto& a : allow)
    if (!entries.count(a.first)) problems.push_back(a.first + " is in the Python allowlist but is not a default entry: remove it");
  for (const auto& a : allow) {
    auto it = entries.find(a.first);
    if (it != entries.end() && in_base(it->second))
      problems.push_back(a.first + " is in the Python allowlist but is in the base set (no Python allowed there)");
  }
  if (!ports_tree.empty())
    for (const auto& a : allow)
      if (entries.count(a.first) && !uses.count(a.first))
        problems.push_back(a.first + " is in the Python allowlist but no run-time Python need was found: remove it");
  return problems;
}

// Default rc.conf and periodic.conf must not start or call an MTA, mail reports, or ask for libwrap.
std::vector<std::string> default_config_problems(const std::string& tree) {
  std::vector<std::string> problems;
  for (const char* rel : kDefaultConfigs) {
    std::string text;
    if (!read_file(join(tree, rel), &text)) continue;  // not a full checkout
    int i = 0;
    for (const std::string& line : lines_of(text)) {
      ++i;
      std::string what;
      if (found(line, kMailEnabled)) what = "enables a sendmail or mail-queue job by default (no MTA in 1.7 base)";
      else if (found(line, kMailOutput)) what = "mails periodic output by default (use a /var/log file)";
      else if (found(line, kKrb5Enabled)) what = "starts a Kerberos or GSSAPI daemon by default (Kerberos is optional)";
      else if (found(line, kInetdWrap)) what = "passes -w/-W (tcp_wrappers) to inetd (not part of 1.7)";
      else if (found(line, kWrappers) && ltrim(line).compare(0, 1, "#") != 0) what = "expects tcp_wrappers (not part of 1.7)";
      if (!what.empty()) problems.push_back(std::string(rel) + ":" + std::to_string(i) + " " + what + ": " + clip(line, 80));
    }
  }
  std::vector<std::string> files(std::begin(kAccountFiles), std::end(kAccountFiles));
  files.insert(files.end(), std::begin(kMtreeFiles), std::end(kMtreeFiles));
  for (const std::string& rel : files) {
    std::string text;
    if (!read_file(join(tree, rel), &text)) continue;
    bool mtree = std::find(std::begin(kMtreeFiles), std::end(kMtreeFiles), rel) != std::end(kMtreeFiles);
    int i = 0;
    for (const std::string& line : lines_of(text)) {
      ++i;
      std::string first;
      size_t a = 0;
      while (a < line.size() && isspace(static_cast<unsigned char>(line[a]))) ++a;
      size_t b = a;
      while (b < line.size() && !isspace(static_cast<unsigned char>(line[b]))) ++b;
      first = line.substr(a, b - a);
      if (found(line, kMtaAccount)) {
        problems.push_back(rel + ":" + std::to_string(i) + " defines an MTA account by default (smmsp, mailnull are optional): " + clip(line, 60));
      } else if (mtree && (first == "dma" || (first == "mail" && ends_with(rel, "BSD.root.dist")))) {
        problems.push_back(rel + ":" + std::to_string(i) +
                           " creates an MTA directory by default (/etc/mail, /etc/dma, /var/spool/dma are optional): " + clip(line, 60));
      }
    }
  }
  std::string pamd = join(tree, "pkgs/devel/libpam/pam.d");
  if (is_dir(pamd)) {
    for (const std::string& fn : listdir(pamd)) {
      std::string text;
      if (!read_file(join(pamd, fn), &text) || !valid_utf8(text)) continue;
      int i = 0;
      for (const std::string& line : lines_of(text)) {
        ++i;
        if (found(line, kPamKrb5))
          problems.push_back("pkgs/devel/libpam/pam.d/" + fn + ":" + std::to_string(i) + " enables pam_krb5 by default (Kerberos is optional)");
      }
    }
  }
  return problems;
}

}  // namespace

std::vector<std::string> check_targets(const std::string& tree, const std::string& manifest_dir, const std::string& pending_path,
                                       const std::string& ports_tree, const std::string& allow_path, TargetStates* out_states) {
  Inputs inp(tree, ports_tree);
  auto entries = default_entries(manifest_dir);
  auto pending = read_reasons(pending_path, "a pending entry");
  std::vector<std::string> problems;
  TargetStates local;
  TargetStates& states = out_states ? *out_states : local;
  auto pend = [&](const std::string& k) { auto it = pending.find(k); return it == pending.end() ? std::string() : it->second; };
  for (const auto& e : entries) {
    const std::string& ref = e.first;
    RefState st = target_state(inp, ref);
    std::string name = ref.substr(ref.find(':') == std::string::npos ? 0 : ref.find(':') + 1);
    if (found(name, kKrb5)) problems.push_back("default entry " + ref + " is Kerberos or GSSAPI: optional only (operator decision)");
    if (found(name, kMta) || found(ref, kShareMk))
      problems.push_back("default entry " + ref + " is a local MTA or share/mk: optional only (operator decision)");
    states.states[ref] = {st.state, st.detail, pend(ref)};
    if (st.has_target() && pending.count(ref)) {
      problems.push_back(ref + " now has a target (" + st.detail + "): remove it from " + basename_of(pending_path));
    } else if (!st.has_target() && !pending.count(ref)) {
      std::string where;
      for (const std::string& w : e.second) where += (where.empty() ? "" : ", ") + w;
      problems.push_back("default entry " + ref + " (" + where + ") has no target: " + st.state + " - " + st.detail);
    }
  }
  std::map<std::string, std::string> members;
  if (entries.count("world:members"))
    for (const std::string& l : world_matching(tree, kMta)) members["world-member:" + l] = l;
  for (const auto& m : members) {
    states.states[m.first] = {"local-mta", m.second, pend(m.first)};
    if (!pending.count(m.first)) problems.push_back("//:world member " + m.second + " is a local MTA in the default set (operator decision: optional)");
  }
  for (const std::string& l : world_matching(tree, kKrb5))
    problems.push_back("//:world member " + l +
                       " is Kerberos or GSSAPI in the default set (operator decision: optional); add it to build/world_exclusions.txt");
  for (const auto& p : pending)
    if (!entries.count(p.first) && !members.count(p.first))
      problems.push_back(p.first + " is in " + basename_of(pending_path) + " but is not a default entry of base or desktop: remove it");
  for (const std::string& p : wrapper_problems(tree, manifest_dir)) problems.push_back(p);
  for (const std::string& p : default_config_problems(tree)) problems.push_back(p);
  auto allow = read_reasons(allow_path.empty() ? join(tree, "build/closure/python-allowlist.txt") : allow_path, "an allowlist entry");
  for (const std::string& p : python_problems(entries, ports_tree, allow)) problems.push_back(p);
  return problems;
}

int check_targets_main(const std::vector<std::string>& args) {
  std::string tree = ".", manifests, pending, ports_tree;
  bool write_pending = false;
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string& a = args[i];
    auto val = [&](std::string* dst) {
      if (i + 1 >= args.size()) throw std::runtime_error("missing value for " + a);
      *dst = args[++i];
    };
    if (a == "--tree") val(&tree);
    else if (a == "--manifests") val(&manifests);
    else if (a == "--pending") val(&pending);
    else if (a == "--ports-tree") val(&ports_tree);
    else if (a == "--write-pending") write_pending = true;
    else {
      std::cerr << "usage: check_targets --tree DIR [--manifests DIR] [--pending FILE] [--ports-tree DIR] [--write-pending]\n";
      return 2;
    }
  }
  std::string mdir = manifests.empty() ? join(tree, "profiles") : manifests;
  std::string pend = pending.empty() ? join(tree, "build/closure/pending-targets.txt") : pending;
  try {
    if (write_pending) {
      Inputs inp(tree);
      auto old = read_reasons(pend, "a pending entry");
      std::string out =
          "# Default manifest entries that have no build target yet (DIST-002). One per line: ref<TAB>reason.\n"
          "# The list only shrinks: check_targets fails when an entry gains a target or stops being a default entry.\n\n";
      for (const std::string& l : world_matching(tree, kMta)) {
        auto it = old.find("world-member:" + l);
        out += "world-member:" + l + "\t" + (it != old.end() ? it->second : "local MTA built into //:world; must become optional") + "\n";
      }
      for (const auto& e : default_entries(mdir)) {
        RefState st = target_state(inp, e.first);
        if (st.has_target()) continue;
        auto it = old.find(e.first);
        out += e.first + "\t" +
               (it != old.end() ? it->second
                                : "no package in the tree yet (" + st.state + ")" +
                                      (starts_with(e.first, "port:") && is_kmod(e.first.substr(5)) ? "; belongs under //drivers" : "")) +
               "\n";
      }
      if (!write_file(pend, out)) throw std::runtime_error("cannot write " + pend);
      std::printf("wrote %s\n", pend.c_str());
      return 0;
    }
    TargetStates states;
    std::vector<std::string> problems = check_targets(tree, mdir, pend, ports_tree, "", &states);
    size_t total = 0, have = 0, pend_n = 0;
    for (const auto& s : states.states) {
      if (starts_with(s.first, "world-member:")) continue;
      ++total;
      if (std::get<0>(s.second) == kImported || std::get<0>(s.second) == kSrcWins) ++have;
      if (!std::get<2>(s.second).empty()) ++pend_n;
    }
    std::printf("%zu default entries: %zu with a target, %zu pending (listed), %zu problems\n", total, have, pend_n, problems.size());
    for (const std::string& p : problems) std::printf("  %s\n", p.c_str());
    return problems.empty() ? 0 : 1;
  } catch (const ManifestError& e) {
    for (const std::string& p : e.problems) std::cerr << "manifest: " << p << "\n";
    return 2;
  } catch (const std::exception& e) {
    std::cerr << "check_targets: " << e.what() << "\n";
    return 2;
  }
}

}  // namespace repo
