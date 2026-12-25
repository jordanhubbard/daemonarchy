// SPDX-License-Identifier: BSD-2-Clause
// Tests of the default-entry check (check_targets), the manifest reader and the ref evaluation, on small synthetic trees. Ported from
// build/tests/test_dist_targets.py and build/tests/test_closure.py (ref states); the shipped manifests are checked too.
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

#include "build/closure/check_targets.hpp"
#include "build/closure/closure.hpp"
#include "build/closure/fsutil.hpp"
#include "build/closure/manifest.hpp"

using namespace repo;
using farmd::Json;

static int failures = 0;
#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK failed: " #cond "\n"; \
      ++failures;                                                                \
    }                                                                            \
  } while (0)

static bool any_has(const std::vector<std::string>& v, const std::string& sub) {
  for (const std::string& s : v)
    if (s.find(sub) != std::string::npos) return true;
  return false;
}

static Json root(const std::string& ref, bool def) {
  Json r = Json::object();
  r["ref"] = ref;
  r["default"] = def;
  return r;
}

static std::string manifest(const std::string& name, const std::vector<std::string>& roots, const std::vector<std::string>& optional = {},
                            const std::vector<std::string>& includes = {}, Json components = Json::array()) {
  Json m = Json::object();
  m["format"] = "daemonarchy-manifest/1";
  m["name"] = name;
  m["version"] = "1.7.0";
  m["title"] = name;
  m["arches"] = Json(Json::Arr{Json("amd64"), Json("aarch64")});
  Json inc = Json::array(), ro = Json::array(), op = Json::array();
  for (const std::string& i : includes) inc.push(i);
  for (const std::string& r : roots) ro.push(root(r, true));
  for (const std::string& r : optional) op.push(root(r, false));
  m["includes"] = inc;
  m["roots"] = ro;
  m["optional"] = op;
  m["components"] = components;
  return m.dump();
}

struct Tree {
  std::string r;
  std::vector<std::string> base = {"world:members", "port:textproc/jq"};
  Tree() {
    char tmpl[] = "/tmp/check_targets_test.XXXXXX";
    r = mkdtemp(tmpl);
    put("pkgs/textproc/jq/BUILD.bazel", "# jq\n");
    put("build/ports/ports_index.json", "{\"textproc/jq\": {\"pkg\": \"pkgs/textproc/jq\"}, \"devel/later\": {\"pkg\": \"pkgs/devel/later\"}}");
    put("build/fetch/freebsd-path-map.json", "{\"exclude\": [], \"prefix_rules\": []}");
    put("docs/roadmap/monorepo-world-member-classification.tsv", "label\tlist\ttarget\tstratum\tdisposition\tport_or_note\tupstream_in_tree\tnote\n");
    put("build/fetch/provenance/daemonarchy-src/a.tsv", "# x\n");
    put("build/world_members.bzl", "WORLD_MEMBERS = [\n    \"//pkgs/core/cat:cat\",\n]\n");
    install(base, {}, Json::array(), {});
    pending({});
  }
  ~Tree() { std::string cmd = "rm -rf '" + r + "'"; if (system(cmd.c_str())) {} }
  void put(const std::string& rel, const std::string& text) { write_file(join(r, rel), text); }
  void install(const std::vector<std::string>& base_roots, const std::vector<std::string>& optional, Json components,
               const std::vector<std::string>& desktop_roots) {
    put("profiles/base.manifest.json", manifest("base", base_roots, optional, {}, components));
    put("profiles/desktop.manifest.json", manifest("desktop", desktop_roots, {}, {"base"}));
  }
  void with(const std::vector<std::string>& extra) {
    std::vector<std::string> b = base;
    b.insert(b.end(), extra.begin(), extra.end());
    install(b, {}, Json::array(), {});
  }
  void pending(const std::vector<std::string>& refs) {
    std::string t;
    for (const std::string& x : refs) t += x + "\tnot converted yet\n";
    put("build/closure/pending-targets.txt", t);
  }
  std::vector<std::string> run(TargetStates* st = nullptr) {
    return check_targets(r, join(r, "profiles"), join(r, "build/closure/pending-targets.txt"), "", "", st);
  }
};

static void test_all_default_entries_have_targets() {
  Tree t;
  CHECK(t.run().empty());
}

static void test_default_entry_without_target_fails() {
  Tree t;
  t.with({"port:devel/later"});
  auto p = t.run();
  CHECK(p.size() == 1);
  CHECK(any_has(p, "port:devel/later") && any_has(p, "has no target"));
}

static void test_unknown_port_and_missing_bazel_target_fail() {
  Tree t;
  t.with({"port:devel/nowhere", "bazel://pkgs/textproc/jq:nope"});
  CHECK(t.run().size() == 2);
}

static void test_pending_list_covers_a_gap_and_must_shrink() {
  Tree t;
  t.with({"port:devel/later"});
  t.pending({"port:devel/later"});
  CHECK(t.run().empty());
  t.put("pkgs/devel/later/BUILD.bazel", "# now there\n");
  auto p = t.run();
  CHECK(p.size() == 1 && any_has(p, "now has a target"));
}

static void test_stale_pending_entry_fails() {
  Tree t;
  t.pending({"port:x11/gone"});
  auto p = t.run();
  CHECK(!p.empty() && any_has(p, "not a default entry"));
}

static void test_pending_entry_needs_a_reason() {
  Tree t;
  t.put("build/closure/pending-targets.txt", "port:x11/gone\n");
  bool threw = false;
  try { t.run(); } catch (const std::exception&) { threw = true; }
  CHECK(threw);
}

static void test_optional_entries_need_no_target() {
  Tree t;
  t.install(t.base, {"port:devel/nowhere"}, Json::array(), {});
  CHECK(t.run().empty());
}

static void test_default_component_is_checked_non_default_is_not() {
  Tree t;
  Json hw = Json::object(), lab = Json::object();
  hw["id"] = "hw"; hw["title"] = "hw"; hw["default"] = true; hw["when"] = "hardware:x";
  hw["roots"] = Json(Json::Arr{Json(Json::Obj{{"ref", Json("port:devel/nowhere")}})});
  lab["id"] = "lab"; lab["title"] = "lab"; lab["default"] = false;
  lab["roots"] = Json(Json::Arr{Json(Json::Obj{{"ref", Json("port:devel/nowhere2")}})});
  t.install(t.base, {}, Json(Json::Arr{hw, lab}), {});
  auto p = t.run();
  CHECK(p.size() == 1 && any_has(p, "port:devel/nowhere"));
}

static void test_world_members_needs_members() {
  Tree t;
  t.put("build/world_members.bzl", "WORLD_MEMBERS = []\n");
  auto p = t.run();
  CHECK(!p.empty() && any_has(p, "world:members"));
}

static void test_tcp_wrappers_in_manifest_fails() {
  for (const char* ref : {"port:security/tcp_wrappers", "port:net/libwrap", "bazel://pkgs/net/tcpd:tcpd"}) {
    Tree t;
    t.install(t.base, {ref}, Json::array(), {});
    CHECK(any_has(t.run(), "tcp_wrappers"));
  }
}

static void test_mta_and_share_mk_are_never_default() {
  for (const char* ref : {"port:mail/postfix", "bazel://pkgs/mail/dma/dmagent:dma", "bazel://pkgs/mail/mailwrapper:mailwrapper",
                          "bazel://pkgs/core/share/mk:mk"}) {
    Tree t;
    t.with({ref});
    CHECK(any_has(t.run(), "local MTA or share/mk"));
  }
  Tree t;
  t.install(t.base, {"bazel://pkgs/mail/dma/dmagent:dma"}, Json::array(), {});
  CHECK(t.run().empty());
}

static void test_mta_in_world_must_be_listed() {
  Tree t;
  t.put("build/world_members.bzl", "W = [\n    \"//pkgs/core/cat:cat\",\n    \"//pkgs/mail/dma/dmagent:dma\",\n]\n");
  auto p = t.run();
  CHECK(!p.empty() && any_has(p, "local MTA in the default set"));
  t.put("build/closure/pending-targets.txt", "world-member://pkgs/mail/dma/dmagent:dma\tbuilt into world\n");
  CHECK(t.run().empty());
  t.put("build/world_members.bzl", "W = [\n    \"//pkgs/core/cat:cat\",\n]\n");
  p = t.run();
  CHECK(!p.empty() && any_has(p, "not a default entry"));
}

static void test_hosts_allow_in_default_config_fails() {
  Tree t;
  t.put("overlay-1.7/etc/hosts.allow", "ALL : ALL\n");
  CHECK(any_has(t.run(), "tcp_wrappers"));
}

static void test_default_config_must_not_start_an_mta_or_use_libwrap() {
  Tree t;
  t.put("pkgs/sysutils/rc/rc.conf", "sendmail_enable=\"NONE\"\nsendmail_submit_enable=\"NO\"\ninetd_flags=\"-C 60\"\n");
  t.put("pkgs/sysutils/periodic/periodic.conf", "daily_output=\"/var/log/daily.log\"\ndaily_queuerun_enable=\"NO\"\n");
  CHECK(t.run().empty());
  t.put("pkgs/sysutils/rc/rc.conf", "sendmail_msp_queue_enable=\"YES\"\ninetd_flags=\"-wW -C 60\"\n");
  t.put("pkgs/sysutils/periodic/periodic.conf", "daily_output=\"root\"\ndaily_status_mailq_enable=\"YES\"\n");
  CHECK(t.run().size() == 4);
}

static void test_kerberos_and_python_are_never_default() {
  Tree t;
  t.put("build/world_members.bzl", "W = [\n    \"//pkgs/core/cat:cat\",\n    \"//pkgs/security/krb5/lib/krb5:libkrb5.so.122\",\n]\n");
  CHECK(any_has(t.run(), "Kerberos"));
  t.put("build/world_members.bzl", "W = [\n    \"//pkgs/core/cat:cat\",\n]\n");
  t.put("pkgs/sysutils/rc/rc.conf", "kdc_enable=\"YES\"\n");
  CHECK(any_has(t.run(), "Kerberos"));
  t.put("pkgs/sysutils/rc/rc.conf", "kdc_enable=\"NO\"\n");
  t.with({"port:lang/python3"});
  CHECK(any_has(t.run(), "Python"));
}

static void test_default_accounts_and_mtree_have_no_mta() {
  Tree t;
  t.put("pkgs/core/etc/master.passwd", "root:*:0:0::0:0:Charlie &:/root:/bin/sh\n");
  t.put("pkgs/core/etc/mtree/BSD.root.dist", "    etc\n        dma             tags=package=dma\n");
  CHECK(t.run().size() == 1);
  t.put("pkgs/core/etc/mtree/BSD.root.dist", "    etc\n");
  t.put("pkgs/core/etc/group", "smmsp:*:25:\n");
  CHECK(t.run().size() == 1);
}

static void test_pam_krb5_is_not_default() {
  Tree t;
  t.put("pkgs/devel/libpam/pam.d/sshd", "auth sufficient pam_krb5.so\n");
  CHECK(any_has(t.run(), "pam_krb5"));
}

static void test_desktop_python_needs_an_allowlist() {
  Tree t;
  t.install(t.base, {}, Json::array(), {"port:lang/python3"});
  CHECK(any_has(t.run(), "allowlist is empty"));
  t.put("build/closure/python-allowlist.txt", "port:textproc/jq\tneeds it\n");
  CHECK(any_has(t.run(), "base set"));  // jq is a base entry
  t.put("build/closure/python-allowlist.txt", "port:devel/later\tdesktop only\n");
  t.pending({});
  t.put("pkgs/devel/later/BUILD.bazel", "# there\n");
  t.install(t.base, {}, Json::array(), {"port:lang/python3", "port:devel/later"});
  CHECK(!any_has(t.run(), "Python"));
}

static void test_python_run_dependency_through_a_ports_tree() {
  Tree t;
  t.put("ports/textproc/jq/Makefile", "RUN_DEPENDS=\tpy-foo>0:devel/py-foo\n");
  t.put("ports/devel/py-foo/Makefile", "");
  auto p = check_targets(t.r, join(t.r, "profiles"), join(t.r, "build/closure/pending-targets.txt"), join(t.r, "ports"), "", nullptr);
  CHECK(any_has(p, "needs Python at run time through devel/py-foo") && any_has(p, "base has no Python"));
  t.put("ports/textproc/jq/Makefile", "BUILD_DEPENDS=\tpy-foo>0:devel/py-foo\nUSES=\tpython:build\n");
  p = check_targets(t.r, join(t.r, "profiles"), join(t.r, "build/closure/pending-targets.txt"), join(t.r, "ports"), "", nullptr);
  CHECK(p.empty());
  t.put("ports/textproc/jq/Makefile", "USES=\tpython\n");
  p = check_targets(t.r, join(t.r, "profiles"), join(t.r, "build/closure/pending-targets.txt"), join(t.r, "ports"), "", nullptr);
  CHECK(any_has(p, "USES=python"));
}

// The states of a ref (the part of the former closure.py the check uses).
static void test_ref_states() {
  Tree t;
  t.put("pkgs/core/cat/BUILD.bazel", "cc_binary(name = \"cat\")\n");
  t.put("build/fetch/provenance/daemonarchy-src/a.tsv",
        "# source\n# new\told\n"
        "pkgs/core/cat/BUILD.bazel\tbin/cat/BUILD.bazel\tb\ts\t100644\n"
        "pkgs/core/gone/BUILD.bazel\tbin/gone/BUILD.bazel\tb\ts\t100644\n");
  t.put("build/fetch/freebsd-path-map.json",
        "{\"exclude\": [{\"from_repo\": \"daemonarchy-src\", \"prefix\": \"stand\", \"reason\": \"replaced by BOOT-001\"}],"
        " \"prefix_rules\": [{\"from_repo\": \"daemonarchy-src\", \"from_prefix\": \"bin/\", \"to_prefix\": \"pkgs/core/\"}]}");
  t.put("docs/roadmap/monorepo-world-member-classification.tsv",
        "label\tlist\ttarget\tstratum\tdisposition\tport_or_note\tupstream_in_tree\tnote\n"
        "//bin/csh:csh\tWORLD_MEMBERS\tpkgs/core\tcore\tdedupe-with-port\tshells/tcsh\t\t\n");
  t.put("pkgs/x11-wm/hypr/BUILD.bazel", "");
  t.put("pkgs/net/moved/BUILD.bazel", "");
  t.put("pkgs/a/dup/BUILD.bazel", "");
  t.put("pkgs/b/dup/BUILD.bazel", "");
  t.put("pkgs/lang/lua/BUILD.bazel", "");
  t.put("pkgs/drivers/brcm/BUILD.bazel", "");
  t.put("pkgs/drivers/foo/BUILD.bazel", "");
  t.put("pkgs/x11-wm/nobuild/README", "");
  Inputs inp(t.r);
  auto st = [&](const char* ref) { return inp.eval_ref(ref).state; };
  CHECK(st("port:textproc/jq") == "imported");
  CHECK(st("port:devel/later") == "slice-not-landed");
  CHECK(st("port:shells/tcsh") == "src-wins");
  CHECK(st("port:devel/nowhere") == "unresolved");
  CHECK(st("bazel://pkgs/core/cat:cat") == "imported");
  CHECK(st("bazel://pkgs/core/cat:nope") == "missing");
  CHECK(st("bazel://bin/cat:cat") == "imported");           // old-layout label, provenance says imported
  CHECK(st("bazel://bin/gone:gone") == "missing");          // provenance says imported, file absent
  CHECK(st("bazel://bin/later:later") == "slice-not-landed");
  CHECK(st("bazel://stand/x:x") == "left-behind");
  CHECK(st("bazel://lib/zz:zz") == "missing");  // no slice rule covers it either
  CHECK(st("port:ports-mgmt/octopkg") == "replaced-by-shim");
  CHECK(st("weird:thing") == "unresolved");
  // a port origin in no index with a native pkgs/<origin> directory (with a BUILD file) is imported; so is a moved-category port
  // found by a unique name, a version alias, and a kernel module under drivers; ambiguity is not guessed
  CHECK(st("port:x11-wm/hypr") == "imported");
  CHECK(st("port:www/moved") == "imported");
  CHECK(inp.eval_ref("port:www/moved").detail.find("pkgs/net/moved") != std::string::npos);
  CHECK(st("port:lang/lua54") == "imported");
  CHECK(st("port:net/brcm-kmod") == "imported");
  CHECK(st("port:net/foo-kmod") == "imported");
  CHECK(st("port:misc/dup") == "unresolved");
  CHECK(st("port:x11-wm/nobuild") == "unresolved");
  CHECK(inp.eval_ref("port:x11/nvidia-kmod").detail.find("//pkgs/drivers") != std::string::npos);
  Tree u;
  u.put("ports/devel/nowhere/Makefile", "");
  Inputs with_ports(u.r, join(u.r, "ports"));
  CHECK(with_ports.eval_ref("port:devel/nowhere").state == "unconverted");
  CHECK(with_ports.eval_ref("port:x11/foo").state == "unresolved");
}

static void test_missing_input_is_an_error() {
  Tree t;
  std::remove(join(t.r, "build/ports/ports_index.json").c_str());
  bool threw = false;
  try { t.run(); } catch (const std::exception&) { threw = true; }
  CHECK(threw);
  CHECK(check_targets_main({"--tree", t.r}) == 2);
}

static void test_main_exit_status() {
  Tree t;
  CHECK(check_targets_main({"--tree", t.r}) == 0);
  t.with({"port:devel/later"});
  CHECK(check_targets_main({"--tree", t.r}) == 1);
  CHECK(check_targets_main({"--write-pending", "--tree", t.r}) == 0);
  CHECK(check_targets_main({"--tree", t.r}) == 0);
}

// Manifest schema and resolution.
static void test_schema_default_flag_must_match_the_list() {
  Json m;
  std::string err;
  Json::parse(manifest("x", {"port:a/b"}, {"port:c/d"}), &m, &err);
  CHECK(manifest_problems(m).empty());
  m["roots"].arr()[0]["default"] = false;
  CHECK(any_has(manifest_problems(m), "holds default entries"));
  m["roots"].arr()[0]["default"] = true;
  m["optional"].arr()[0]["default"] = true;
  CHECK(any_has(manifest_problems(m), "holds optional entries"));
}

static void test_schema_ref_in_both_lists_is_an_error() {
  Json m;
  std::string err;
  Json::parse(manifest("x", {"port:a/b"}, {"port:a/b"}), &m, &err);
  CHECK(any_has(manifest_problems(m), "both a default root and optional"));
}

static void test_schema_rejects_bad_input() {
  Json m;
  std::string err;
  Json::parse(manifest("x", {"port:a/b"}), &m, &err);
  m["format"] = "other";
  m["bogus"] = 1;
  m["roots"].push(root("gopher:x", true));
  m["version"] = "v1";
  m["arches"] = Json(Json::Arr{Json("sparc")});
  auto p = manifest_problems(m);
  CHECK(any_has(p, "format must be") && any_has(p, "unknown key 'bogus'") && any_has(p, "bad ref") && any_has(p, "version must match") &&
        any_has(p, "arches must be"));
  m = Json(3);
  CHECK(manifest_problems(m).size() == 1);
}

static void test_resolve_keeps_optional_apart_from_roots() {
  Tree t;
  t.put("m/base.manifest.json", manifest("base", {"port:a/b"}, {"port:c/d"}));
  t.put("m/desk.manifest.json", manifest("desk", {"port:e/f"}, {}, {"base"}));
  auto roots = resolve_roots(Finder({join(t.r, "m")}), "desk", "amd64");
  CHECK(roots.size() == 2 && roots[0].ref == "port:a/b" && roots[0].from == "base" && roots[1].ref == "port:e/f" && roots[1].from == "desk");
}

static void test_resolve_exclude_arch_and_cycles() {
  Tree t;
  Json r1 = root("port:a/b", true), r2 = root("port:g/h", true);
  r2["arch"] = Json(Json::Arr{Json("aarch64")});
  Json m = Json::object();
  std::string err;
  Json::parse(manifest("base", {"port:a/b"}), &m, &err);
  m["roots"].push(r2);
  t.put("m/base.manifest.json", m.dump());
  Json d;
  Json::parse(manifest("desk", {"port:e/f"}, {}, {"base"}), &d, &err);
  d["exclude"] = Json(Json::Arr{Json("port:a/b")});
  t.put("m/desk.manifest.json", d.dump());
  Finder f({join(t.r, "m")});
  auto roots = resolve_roots(f, "desk", "amd64");
  CHECK(roots.size() == 1 && roots[0].ref == "port:e/f");
  roots = resolve_roots(f, "desk", "aarch64");
  CHECK(roots.size() == 2 && roots[0].ref == "port:g/h");
  t.put("m/a.manifest.json", manifest("a", {"port:a/b"}, {}, {"b"}));
  t.put("m/b.manifest.json", manifest("b", {"port:a/b"}, {}, {"a"}));
  bool threw = false;
  try { resolve_roots(f, "a", "amd64"); } catch (const ManifestError& e) { threw = any_has(e.problems, "include cycle"); }
  CHECK(threw);
  threw = false;
  try { resolve_roots(f, "nonesuch", "amd64"); } catch (const ManifestError&) { threw = true; }
  CHECK(threw);
  threw = false;
  try { resolve_roots(f, "base", "sparc"); } catch (const ManifestError&) { threw = true; }
  CHECK(threw);
}

// The shipped base and desktop manifests mark every entry, and (on a full checkout) every default entry has a target.
static void test_shipped_manifests() {
  for (const char* name : {"base", "desktop"}) {
    Json m = load_manifest(std::string("profiles/") + name + ".manifest.json");
    for (const Json& r : m.get("roots").arr()) CHECK(r.get("default").is_bool() && r.get("default").as_bool());
    for (const Json& r : m.get("optional").arr()) CHECK(r.get("default").is_bool() && !r.get("default").as_bool());
  }
  CHECK(!resolve_roots(Finder({"profiles"}), "desktop", "amd64").empty());
  // the checkout-wide part needs the whole tree, which the Bazel sandbox does not hold: `bazel run //build/closure:check_targets -- --tree .`
  const char* ws = getenv("BUILD_WORKSPACE_DIRECTORY");
  if (ws && exists(join(ws, "build/ports/ports_index.json")) && exists(join(ws, "pkgs/core"))) {
    auto p = check_targets(ws, join(ws, "profiles"), join(ws, "build/closure/pending-targets.txt"), "", "", nullptr);
    CHECK(p.empty());
  }
}

int main() {
  test_all_default_entries_have_targets();
  test_default_entry_without_target_fails();
  test_unknown_port_and_missing_bazel_target_fail();
  test_pending_list_covers_a_gap_and_must_shrink();
  test_stale_pending_entry_fails();
  test_pending_entry_needs_a_reason();
  test_optional_entries_need_no_target();
  test_default_component_is_checked_non_default_is_not();
  test_world_members_needs_members();
  test_tcp_wrappers_in_manifest_fails();
  test_mta_and_share_mk_are_never_default();
  test_mta_in_world_must_be_listed();
  test_hosts_allow_in_default_config_fails();
  test_default_config_must_not_start_an_mta_or_use_libwrap();
  test_kerberos_and_python_are_never_default();
  test_default_accounts_and_mtree_have_no_mta();
  test_pam_krb5_is_not_default();
  test_desktop_python_needs_an_allowlist();
  test_python_run_dependency_through_a_ports_tree();
  test_ref_states();
  test_missing_input_is_an_error();
  test_main_exit_status();
  test_schema_default_flag_must_match_the_list();
  test_schema_ref_in_both_lists_is_an_error();
  test_schema_rejects_bad_input();
  test_resolve_keeps_optional_apart_from_roots();
  test_resolve_exclude_arch_and_cycles();
  test_shipped_manifests();
  if (failures) {
    std::cerr << failures << " check(s) failed\n";
    return 1;
  }
  std::cout << "ok\n";
  return 0;
}
