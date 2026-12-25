// Tests of nixtool (stage, index, port, abi, kbi, gen-components, check, apply-exports). The golden hashes were made by running the
// Python tools these replace (build/nix/stage.py at 0dd0720a8f, Python 3.14 with zlib 1.3.2) on the same fixtures.
#include <sys/types.h>
#include <sys/stat.h>

#include <algorithm>
#include <iostream>

#include "build/tools/elf.h"
#include "build/tools/gz.h"
#include "build/tools/nixtool.h"
#include "build/tools/tar.h"
#include "build/tools/testing.h"
#include "pkgs/sysutils/daemonarchy-pkg/dnix/json.h"

using namespace bt;
using dnix::Json;

namespace {

void le(std::string *s, uint64_t v, int n, bool little) {
  for (int i = 0; i < n; i++) s->push_back((char)((v >> (8 * (little ? i : n - 1 - i))) & 0xff));
}

// A minimal valid ELF64 file with PT_LOAD + PT_DYNAMIC (what the Python test built with struct).
std::string synthetic_elf64(bool little, const std::vector<std::string> &needed, const std::string &soname, const std::string &runpath) {
  std::string strtab(1, '\0');
  auto intern = [&](const std::string &t) { size_t off = strtab.size(); strtab += t; strtab.push_back('\0'); return (uint64_t)off; };
  std::vector<std::pair<int64_t, uint64_t>> dyn;
  for (const auto &n : needed) dyn.push_back({1, intern(n)});
  if (!soname.empty()) dyn.push_back({14, intern(soname)});
  if (!runpath.empty()) dyn.push_back({29, intern(runpath)});
  const uint64_t ehdr = 64, phdr = 56, phnum = 2, dyn_off = ehdr + phdr * phnum;
  uint64_t dyn_size = (dyn.size() + 3) * 16, strtab_off = dyn_off + dyn_size, total = strtab_off + strtab.size();
  dyn.push_back({5, 0x400000 + strtab_off});
  dyn.push_back({10, strtab.size()});
  dyn.push_back({0, 0});
  std::string o("\x7f" "ELF", 4);
  o += std::string({2, (char)(little ? 1 : 2), 1, 9});
  o += std::string(8, '\0');
  le(&o, 3, 2, little); le(&o, 62, 2, little); le(&o, 1, 4, little);
  le(&o, 0, 8, little); le(&o, ehdr, 8, little); le(&o, 0, 8, little); le(&o, 0, 4, little);
  le(&o, ehdr, 2, little); le(&o, phdr, 2, little); le(&o, phnum, 2, little); le(&o, 0, 2, little); le(&o, 0, 2, little); le(&o, 0, 2, little);
  le(&o, 1, 4, little); le(&o, 5, 4, little); le(&o, 0, 8, little); le(&o, 0x400000, 8, little); le(&o, 0x400000, 8, little);
  le(&o, total, 8, little); le(&o, total, 8, little); le(&o, 0x1000, 8, little);
  le(&o, 2, 4, little); le(&o, 6, 4, little); le(&o, dyn_off, 8, little); le(&o, 0x400000 + dyn_off, 8, little); le(&o, 0x400000 + dyn_off, 8, little);
  le(&o, dyn_size, 8, little); le(&o, dyn_size, 8, little); le(&o, 8, 8, little);
  for (auto &d : dyn) { le(&o, (uint64_t)d.first, 8, little); le(&o, d.second, 8, little); }
  return o + strtab;
}

struct Staged { std::string dir; };

// run `nixtool stage` on a spec / root; returns the output prefix
Args stage_args(const std::string &t, const std::string &name, const Args &extra) {
  Args a = {"--pname", name, "--version", "1.0", "--origin", "pkgs/core/" + name, "--owner", "package-engine",
            "--out-tree", t + "/" + name + "_tree", "--out-tar", t + "/" + name + ".tar", "--out-manifest", t + "/" + name + ".list",
            "--out-needs", t + "/" + name + ".needs", "--out-provides", t + "/" + name + ".prov", "--out-rdeps", t + "/" + name + ".rdeps",
            "--out-meta", t + "/" + name + ".meta.json"};
  a.insert(a.end(), extra.begin(), extra.end());
  return a;
}

}  // namespace

TEST(elf64_parser_both_endiannesses) {
  for (bool little : {true, false}) {
    Dyn64 d = parse_elf64_dynamic(synthetic_elf64(little, {"libutil.so.10", "libc.so.7"}, "libdemo.so.1", "/usr/lib"));
    CHECK_EQ(d.needed.size(), 2u);
    CHECK_EQ(d.needed[0], std::string("libutil.so.10"));
    CHECK_EQ(d.needed[1], std::string("libc.so.7"));
    CHECK_EQ(d.sonames.size(), 1u);
    CHECK_EQ(d.sonames[0], std::string("libdemo.so.1"));
    CHECK_EQ(d.runpaths.size(), 1u);
    CHECK_EQ(d.runpaths[0], std::string("/usr/lib"));
  }
  CHECK(parse_elf64_dynamic("not an elf file at all, but long enough to pass the size check....................").needed.empty());
}

TEST(elf_port_parser_reads_elf32_and_elf64) {
  DynPort d;
  CHECK(parse_elf_port(synthetic_elf64(true, {"libc.so.7"}, "libp.so.1", ""), &d));
  CHECK_EQ(d.needed.size(), 1u);
  CHECK(d.has_soname && d.soname == "libp.so.1");
  CHECK(!parse_elf_port("#!/bin/sh\n" + std::string(100, ' '), &d));
}

TEST(stage_rejects_traversal_and_runpath_of_the_build_tree) {
  std::string t = tt::tmpdir();
  tt::put(t + "/foo", synthetic_elf64(true, {"libc.so.7"}, "", ""));
  tt::put(t + "/bad.spec", "cp\t" + t + "/foo\t../escape/foo\t0555\n");
  CHECK(tt::throws([&] { stage_main(stage_args(t, "bad", {"--spec", t + "/bad.spec"})); }, "unsafe destination"));
  tt::put(t + "/abs.spec", "cp\t" + t + "/foo\t/abs/foo\t0555\n");
  CHECK(tt::throws([&] { stage_main(stage_args(t, "abs", {"--spec", t + "/abs.spec"})); }, "must be relative"));
  tt::put(t + "/rp", synthetic_elf64(true, {"libc.so.7"}, "", "/work/bazel-out/freebsd/bin"));
  tt::put(t + "/rp.spec", "cp\t" + t + "/rp\tusr/bin/rp\t0555\n");
  CHECK(tt::throws([&] { stage_main(stage_args(t, "rp", {"--spec", t + "/rp.spec"})); }, "forbidden build-tree RUNPATH"));
  tt::put(t + "/dup.spec", "cp\t" + t + "/foo\tusr/bin/x\t0555\ncp\t" + t + "/foo\tusr/bin/x\t0555\n");
  CHECK(tt::throws([&] { stage_main(stage_args(t, "dup", {"--spec", t + "/dup.spec"})); }, "duplicate destination"));
}

TEST(stage_is_deterministic_and_the_index_resolves_sonames) {
  std::string t = tt::tmpdir();
  tt::put(t + "/libfoo.so.1", synthetic_elf64(true, {}, "libfoo.so.1", ""));
  tt::put(t + "/foo", synthetic_elf64(true, {"libfoo.so.1"}, "", ""));
  tt::put(t + "/lib.spec", "cp\t" + t + "/libfoo.so.1\tusr/lib/libfoo.so.1\t0444\n");
  tt::put(t + "/app.spec", "cp\t" + t + "/foo\tusr/bin/foo\t0555\n");
  CHECK_EQ(stage_main(stage_args(t, "libfoo", {"--spec", t + "/lib.spec"})), 0);
  std::string tar1 = read_file(t + "/libfoo.tar");
  CHECK_EQ(stage_main(stage_args(t, "libfoo", {"--spec", t + "/lib.spec"})), 0);
  CHECK(tar1 == read_file(t + "/libfoo.tar"));
  CHECK_EQ(stage_main(stage_args(t, "foo", {"--spec", t + "/app.spec"})), 0);
  CHECK_EQ(read_file(t + "/libfoo.prov"), std::string("libfoo.so.1\n"));
  CHECK_EQ(read_file(t + "/foo.needs"), std::string("libfoo.so.1\n"));
  tt::put(t + "/idx.list", t + "/libfoo_tree\t" + t + "/libfoo.meta.json\n" + t + "/foo_tree\t" + t + "/foo.meta.json\n");
  CHECK_EQ(index_main({"--list", t + "/idx.list", "--out-nix", t + "/ok.nix", "--out-unresolved", t + "/ok.unres", "--out-report", t + "/ok.report.json",
                       "--out-names", t + "/ok.names.tsv"}), 0);
  Json rep = Json::parse(read_file(t + "/ok.report.json"));
  CHECK_EQ(rep.at("packages").at("foo").at("deps").a.size(), 1u);
  CHECK_EQ(rep.at("packages").at("foo").at("deps").a[0].s, std::string("libfoo"));
}

namespace {
Json base_meta(const std::string &p, const std::map<std::string, Json> &kw) {
  Json m;
  m.type = Json::Object;
  auto str = [](const std::string &s) { Json j; j.type = Json::String; j.s = s; return j; };
  auto arr = [] { Json j; j.type = Json::Array; return j; };
  m.set("pname", str(p)); m.set("version", str("1")); m.set("origin", str("pkgs/" + p)); m.set("owner", str("package-engine"));
  m.set("stratum", str("system"));
  for (const char *k : {"aliases", "rdeps", "compiled_deps", "needs", "provides", "kbi_requires", "kbi_provides"}) m.set(k, arr());
  for (const auto &kv : kw) m.set(kv.first, kv.second);
  return m;
}
Json strs(const std::vector<std::string> &v) { Json a; a.type = Json::Array; for (const auto &s : v) { Json j; j.type = Json::String; j.s = s; a.a.push_back(j); } return a; }
Json str1(const std::string &s) { Json j; j.type = Json::String; j.s = s; return j; }

// run the index over (dir, meta) rows; returns the unresolved file and the exit status
std::string index_fail(const std::vector<std::pair<std::string, Json>> &metas, int *rc) {
  std::string t = tt::tmpdir(), list;
  for (const auto &dm : metas) {
    tt::put(t + "/neg_" + dm.first + ".json", dm.second.canonical());
    list += dm.first + "\t" + t + "/neg_" + dm.first + ".json\n";
  }
  tt::put(t + "/neg.list", list);
  std::streambuf *old = std::cerr.rdbuf(nullptr);
  *rc = index_main({"--list", t + "/neg.list", "--out-nix", t + "/neg.nix", "--out-unresolved", t + "/neg.unres", "--out-report", t + "/neg.report.json",
                    "--out-names", t + "/neg.names.tsv"});
  std::cerr.rdbuf(old);
  return read_file(t + "/neg.unres");
}
}  // namespace

TEST(index_fails_closed) {
  int rc = 0;
  std::string u = index_fail({{"app", base_meta("app", {{"needs", strs({"libmissing.so.9"})}})}}, &rc);
  CHECK(rc != 0 && u.find("missing-soname\tapp\tlibmissing.so.9") != std::string::npos);
  u = index_fail({{"p1", base_meta("p1", {{"provides", strs({"libdup.so.1"})}})}, {"p2", base_meta("p2", {{"provides", strs({"libdup.so.1"})}})}}, &rc);
  CHECK(rc != 0 && u.find("duplicate-soname\tlibdup.so.1") != std::string::npos);
  u = index_fail({{"kern", base_meta("kern", {{"stratum", str1("kernel")}, {"kbi_provides", strs({"linuxdrv:cafebabe"})}})},
                  {"drv", base_meta("drv", {{"stratum", str1("kernel")}, {"kbi_requires", strs({"linuxdrv:deadbeef"})}})}}, &rc);
  CHECK(rc != 0 && u.find("missing-kbi\tdrv\tlinuxdrv:deadbeef") != std::string::npos);
  u = index_fail({{"core-lib", base_meta("core-lib", {{"stratum", str1("core")}, {"rdeps", strs({"user-app"})}})}, {"user-app", base_meta("user-app", {{"stratum", str1("app")}})}}, &rc);
  CHECK(rc != 0 && u.find("stratum-violation\tcore-lib(core)\tuser-app(app)") != std::string::npos);
  u = index_fail({{"kern-drv", base_meta("kern-drv", {{"stratum", str1("kernel")}, {"compiled_deps", strs({"cargo:tokio@1.42.0:MIT"})}})}}, &rc);
  CHECK(rc != 0 && u.find("ecosystem-violation\tkern-drv(kernel)\tcargo:tokio@1.42.0") != std::string::npos);
  u = index_fail({{"libc", base_meta("libc", {{"stratum", str1("core")}, {"compiled_deps", strs({"pypi:requests@2.32.0:Apache-2.0"})}})}}, &rc);
  CHECK(rc != 0 && u.find("ecosystem-violation\tlibc(core)\tpypi:requests@2.32.0") != std::string::npos);
}

// Golden: the files of the Python stage.py on this spec (a file, a long name, a man page, a non-ASCII name; links, a symlink and a mode with
// an owner). The tar needs pax extended headers for the long and the non-ASCII names; the gzip is level 9 with mtime 0 and no name.
TEST(stage_matches_the_python_stager_byte_for_byte) {
  std::string t = tt::tmpdir();
  tt::put(t + "/in/a", "hello\n");
  tt::put(t + "/in/b", std::string(600, 'x'));
  std::string man;
  for (int i = 0; i < 40; i++) man += "Daemonarchy manual page\n";
  tt::put(t + "/in/man", man);
  tt::put(t + "/in/u", "h\xc3\xa9llo\n");
  std::string long_name = "usr/share/" + std::string(60, 'd') + "/" + std::string(60, 'f') + "/long-name.txt";
  tt::put(t + "/spec", "cp\t" + t + "/in/a\tusr/bin/a\t0555\ncp\t" + t + "/in/b\t" + long_name + "\t0444\ngz\t" + t + "/in/man\tusr/share/man/man1/a.1.gz\t0444\n" +
                           "cp\t" + t + "/in/u\tusr/share/h\xc3\xa9llo.txt\t0644\n");
  Args a = stage_args(t, "golden", {"--stratum", "core", "--spec", t + "/spec", "--links", "usr/bin/a-link:usr/bin/a", "--symlinks", "usr/bin/a-sym:a", "--modes",
                                    "usr/bin/a:4755:root:wheel", "--rdeps", "z\na", "--aliases", "al1", "--license-perms", "no-pkg-sell"});
  a[5] = "pkgs/golden";   // --origin
  a[7] = "o";             // --owner
  CHECK_EQ(stage_main(a), 0);
  CHECK_EQ(tt::sha_file(t + "/golden.tar"), std::string("980af6e55e6cccd42f09abae5afb3f85625f2a13516ae225c9c4cd3a35565baf"));
  CHECK_EQ(tt::sha_file(t + "/golden.list"), std::string("d5a72433a8dd10c7d628a7272798dac48aacb3c69d0caba25bff174540a7b790"));
  CHECK_EQ(tt::sha_file(t + "/golden.rdeps"), std::string("179aa587d6add2af8fc379fb9f28e6660c102aca053670fade3dd878b37c3c3a"));
  CHECK_EQ(tt::sha_file(t + "/golden.meta.json"), std::string("7e808691880c3d768c8a92dfd06e11cda7c30da5a2852ab61285331e82b1ef6a"));
  CHECK_EQ(tt::sha_file(t + "/golden_tree/usr/share/man/man1/a.1.gz"), std::string("fa1fb23274672673eb128021f7b07a7f79c30fe3503a66957aa0da156b6dd63d"));
  CHECK_EQ(read_file(t + "/golden.needs"), std::string(""));
}

TEST(stage_from_a_root_lists_links_and_keeps_modes) {
  std::string t = tt::tmpdir();
  tt::put(t + "/root/usr/bin/tool", "#!/bin/sh\n", 0755);
  tt::put(t + "/root/usr/share/doc/README", "doc\n", 0644);
  symlink("tool", (t + "/root/usr/bin/tool-link").c_str());
  CHECK_EQ(stage_main(stage_args(t, "r", {"--root", t + "/root"})), 0);
  CHECK_EQ(read_file(t + "/r.list"), std::string("f 0555 0755 usr/bin/tool\ns usr/bin/tool-link tool\nf 0444 0644 usr/share/doc/README\n"));
}

TEST(tar_writer_pads_to_a_record_and_uses_pax_for_long_names) {
  std::string t = tt::tmpdir();
  {
    TarWriter tw(t + "/x.tar");
    tw.add_file("a", 0644, "hi");
    tw.close();
  }
  std::string x = read_file(t + "/x.tar");
  CHECK_EQ(x.size(), 10240u);
  CHECK_EQ(x.substr(0, 1), std::string("a"));
  CHECK_EQ(x.substr(257, 5), std::string("ustar"));
  {
    TarWriter tw(t + "/y.tar");
    tw.add_file(std::string(120, 'n'), 0644, "");
    tw.close();
  }
  std::string y = read_file(t + "/y.tar");
  CHECK_EQ(y.substr(0, 14), std::string("././@PaxHeader"));
  CHECK_EQ(y[156], 'x');
}

TEST(gzip_header_and_roundtrip_shape) {
  std::string g = gzip_deterministic("hello hello hello hello");
  CHECK_EQ(g.substr(0, 10), std::string("\x1f\x8b\x08\x00\x00\x00\x00\x00\x02\xff", 10));
  CHECK(g == gzip_deterministic("hello hello hello hello"));
}

// Golden: abi and kbi digests of the Python heredocs these replace.
TEST(abi_and_kbi_digests) {
  std::string t = tt::tmpdir();
  tt::put(t + "/k.digest", "abc123\n");
  tt::put(t + "/f.txt", "file body");
  CHECK_EQ(abi_main({t + "/out", "daemonarchy1.7", "amd64", "kbi:freebsd=" + t + "/k.digest", "file:f.txt=" + t + "/f.txt"}), 0);
  std::string abi = read_file(t + "/out");
  CHECK_EQ(abi.size(), 34u);
  CHECK(abi.rfind("daemonarchy1.7-amd64-", 0) == 0);
  // item order does not matter (sorted as strings)
  CHECK_EQ(abi_main({t + "/out2", "daemonarchy1.7", "amd64", "file:f.txt=" + t + "/f.txt", "kbi:freebsd=" + t + "/k.digest"}), 0);
  CHECK(read_file(t + "/out2") == abi);
  tt::put(t + "/sym", "sym\n");
  tt::put(t + "/inc/b.h", "b\n");
  tt::put(t + "/inc/sub/a.h", "a\n");
  CHECK_EQ(kbi_main({"freebsd", t + "/kbi1", t + "/sym", "include=" + t + "/inc", "x.h=" + t + "/f.txt"}), 0);
  std::string k1 = read_file(t + "/kbi1");
  CHECK_EQ(k1.size(), 65u);
  CHECK_EQ(kbi_main({"freebsd", t + "/kbi2", t + "/sym", "x.h=" + t + "/f.txt", "include=" + t + "/inc"}), 0);
  CHECK(read_file(t + "/kbi2") == k1);
  CHECK_EQ(kbi_main({"linuxdrv", t + "/kbi3", t + "/sym", "include=" + t + "/inc", "x.h=" + t + "/f.txt"}), 0);
  CHECK(read_file(t + "/kbi3") != k1);
}

TEST(port_stage_modes_from_content_and_the_index_of_ports) {
  std::string t = tt::tmpdir();
  tt::put(t + "/root/usr/local/bin/prog", synthetic_elf64(true, {"libz.so.6"}, "", ""), 0755);
  tt::put(t + "/root/usr/local/lib/libz.so.6", synthetic_elf64(true, {}, "libz.so.6", ""), 0644);
  tt::put(t + "/root/usr/local/share/data", "data");
  tt::put(t + "/root/usr/local/bin/script", "#!/bin/sh\n");
  tt::put(t + "/plist", "bin/prog\nlib/libz.so.6\nshare/data\nbin/script\n");
  CHECK_EQ(port_main({t + "/root", t + "/plist", t + "/p.tar", t + "/p.list", t + "/p.needs", t + "/p.prov", t + "/p.plist"}), 0);
  CHECK_EQ(read_file(t + "/p.list"), std::string("f 0555 0555 usr/local/bin/prog\nf 0555 0555 usr/local/lib/libz.so.6\nf 0444 0444 usr/local/share/data\nf 0555 0555 usr/local/bin/script\n"));
  CHECK_EQ(read_file(t + "/p.needs"), std::string("libz.so.6\n"));
  CHECK_EQ(read_file(t + "/p.prov"), std::string("libz.so.6\n"));
  CHECK_EQ(read_file(t + "/p.plist"), read_file(t + "/plist"));
  CHECK_EQ(read_file(t + "/p.tar").size() % 10240, 0u);
  CHECK(tt::throws([&] {
    tt::put(t + "/plist2", "bin/missing\n");
    port_main({t + "/root", t + "/plist2", t + "/q.tar", t + "/q.list", t + "/q.needs", t + "/q.prov", t + "/q.plist"});
  }, "is in the plist but not in the package tree"));
  // the index: app needs libz (provided by zlib), a declared rdep, and a cycle edge that is dropped
  tt::put(t + "/zlib.prov", "libz.so.6\n"); tt::put(t + "/zlib.need", ""); tt::put(t + "/zlib.rd", "app\n");
  tt::put(t + "/app.prov", ""); tt::put(t + "/app.need", "libz.so.6\nlibnotthere.so.1\n"); tt::put(t + "/app.rd", "");
  tt::put(t + "/ports.list", "app\tapp\t" + t + "/app.prov\t" + t + "/app.need\t" + t + "/app.rd\nzlib\tzlib\t" + t + "/zlib.prov\t" + t + "/zlib.need\t" + t + "/zlib.rd\n");
  CHECK_EQ(port_index_main({t + "/ports.list", t + "/ports.nix", t + "/ports.unres", t + "/ports.report"}), 0);
  CHECK(read_file(t + "/ports.nix").find("\"app\" = import ./app { inherit rescue; deps = [ self.\"zlib\" ]; };") != std::string::npos);
  CHECK(read_file(t + "/ports.report").find("cycle edge dropped zlib -> app") != std::string::npos);
  CHECK_EQ(read_file(t + "/ports.unres"), std::string("app\tlibnotthere.so.1\n"));
}

TEST(gen_components_layouts_by_kind) {
  std::vector<std::string> labels = {"//pkgs/drivers-storage/aac:aac", "//pkgs/core/foo:foo", "//pkgs/libs/libbar:libbar.so.1", "//pkgs/x/weird:w"};
  std::map<std::string, std::string> kinds = {{labels[0], "kmod_rule"}, {labels[1], "cc_binary"}, {labels[2], "cc_binary"}, {labels[3], "other_rule"}};
  std::vector<std::string> skipped;
  std::string text = render_components(labels, kinds, {}, &skipped);
  CHECK(text.find("\"//pkgs/drivers-storage/aac:aac\": \"boot/modules:555\"") != std::string::npos);
  CHECK(text.find("\"//pkgs/core/foo:foo\": \"usr/bin:555\"") != std::string::npos);
  CHECK(text.find("\"//pkgs/libs/libbar:libbar.so.1\": \"usr/lib:444\"") != std::string::npos);
  CHECK_EQ(skipped.size(), 1u);
  CHECK_EQ(skipped[0], std::string("//pkgs/x/weird:w"));
  CHECK(text.find("weird") == std::string::npos);
  // data_install: one component per target; kernel_link: a tree into boot/kernel; a hand entry wins
  std::vector<std::string> dl = {"//pkgs/core/data:share_zoneinfo", "//pkgs/core/data:share_doc"};
  text = render_components(dl, {{dl[0], "data_install"}, {dl[1], "data_install"}}, {"pkgs/core/data"}, &skipped);
  CHECK(text.find("\"dir\": \"pkgs/core/data/share_zoneinfo\"") != std::string::npos);
  CHECK(text.find("\"tests_tree\": \"//pkgs/core/data:share_doc\"") != std::string::npos);
  text = render_components({"//pkgs/kernel/core:kernel"}, {{"//pkgs/kernel/core:kernel", "kernel_link"}}, {}, &skipped);
  CHECK(text.find("\"dir\": \"pkgs/kernel/core/kernel\"") != std::string::npos);
  CHECK(text.find("\"tests_dir\": \"boot/kernel\"") != std::string::npos);
  text = render_components({"//pkgs/core/foo:foo"}, {{"//pkgs/core/foo:foo", "cc_binary"}}, {"pkgs/core/foo"}, &skipped);
  CHECK(text.substr(text.find("COMPONENTS = [")).find("foo") == std::string::npos);
}

TEST(check_and_apply_exports) {
  std::string t = tt::tmpdir();
  tt::put(t + "/build/world_members.bzl", "MEMBERS = [\n    \"//pkgs/a/one:one\",\n    \"//pkgs/a/two:two\",\n]\n");
  tt::put(t + "/build/nix/world/comp_bin.bzl", "COMPONENTS = [\n    {\n        \"dir\": \"pkgs/a/one\",\n    },\n]\n");
  CHECK_EQ(check_main({t}), 1);   // pkgs/a/two has no component
  tt::put(t + "/build/nix/world/comp_hand.bzl", "COMPONENTS = [\n    {\n        \"dir\": \"pkgs/a/two\",\n    },\n]\n");
  CHECK_EQ(check_main({t}), 0);
  tt::put(t + "/tree/pkgs/a/BUILD.bazel", "cc_binary(name = \"x\")\n\nexports_files([\"have.txt\"])\n");
  tt::put(t + "/exports.json", "{\"pkgs/a\": [\"have.txt\", \"new.1\", \"a.sh\"]}");
  CHECK_EQ(apply_exports_main({t + "/tree", t + "/exports.json"}), 0);
  std::string b = read_file(t + "/tree/pkgs/a/BUILD.bazel");
  CHECK(b.find("# nix: source files installed by the Makefile (nix/gen-components.py)\nexports_files([\n    \"a.sh\",\n    \"new.1\",\n])\n") != std::string::npos);
  CHECK(b.find("\"have.txt\",") == std::string::npos);
  std::string once = b;
  CHECK_EQ(apply_exports_main({t + "/tree", t + "/exports.json"}), 0);   // a second run replaces the block, it does not repeat it
  CHECK(read_file(t + "/tree/pkgs/a/BUILD.bazel") == once);
}

// build/tests/nix-stage-modes (was tests/nix-stage-modes.py): --modes puts the real mode and owner in install.list, the store keeps neither.
namespace {
Args stage_root_args(const std::string &t, const std::string &name, const std::string &root, const Args &extra) {
  return stage_args(t, name, [&] { Args a = {"--root", root}; a.insert(a.end(), extra.begin(), extra.end()); return a; }());
}
}  // namespace

TEST(stage_modes_setuid_and_owner_reach_the_manifest_but_not_the_store) {
  std::string t = tt::tmpdir();
  tt::put(t + "/root/usr/bin/sudo", "x", 0755);
  CHECK_EQ(stage_main(stage_root_args(t, "m", t + "/root", {"--modes", "usr/bin/sudo:4111:root:wheel"})), 0);
  auto rows = splitlines(read_file(t + "/m.list"));
  CHECK(std::find(rows.begin(), rows.end(), "f 0555 4111 usr/bin/sudo") != rows.end());
  CHECK(std::find(rows.begin(), rows.end(), "o root wheel usr/bin/sudo") != rows.end());
  struct stat st;
  stat((t + "/m_tree/usr/bin/sudo").c_str(), &st);
  CHECK_EQ(st.st_mode & 07777, 0555u);   // the store keeps neither
}

TEST(stage_sandbox_input_links_are_files_and_a_package_symlink_stays_one) {
  std::string t = tt::tmpdir();
  tt::put(t + "/real/usr/bin/tool", "x", 0755);
  mkdir_p(t + "/root/usr/bin");
  symlink((t + "/real/usr/bin/tool").c_str(), (t + "/root/usr/bin/tool").c_str());   // what a sandbox makes of a tree artifact's file
  symlink("tool", (t + "/root/usr/bin/alias").c_str());                              // a package's own symlink stays one
  CHECK_EQ(stage_main(stage_root_args(t, "s", t + "/root", {})), 0);
  auto rows = splitlines(read_file(t + "/s.list"));
  CHECK(std::find(rows.begin(), rows.end(), "f 0555 0755 usr/bin/tool") != rows.end());
  CHECK(std::find(rows.begin(), rows.end(), "s usr/bin/alias tool") != rows.end());
}

TEST(stage_modes_refusals) {
  for (const char *bad : {"usr/bin/none:4111", "usr/bin/sudo:9999", "usr/bin/sudo:4111:ro;ot:wheel", "usr/bin/sudo"}) {
    std::string t = tt::tmpdir();
    tt::put(t + "/root/usr/bin/sudo", "x", 0755);
    CHECK(tt::throws([&] { stage_main(stage_root_args(t, "r", t + "/root", {"--modes", bad})); }));
  }
}

// plist (was build/ports/driver/plist.py)
TEST(plist_checks_the_stage_against_the_plist_and_writes_the_package_tree) {
  std::string t = tt::tmpdir();
  tt::put(t + "/stage/usr/local/bin/tool", "#!/bin/sh\n", 0755);
  tt::put(t + "/stage/usr/local/share/doc/p/README", "doc");
  tt::put(t + "/stage/usr/local/share/info/p.info.gz", "info");
  tt::put(t + "/stage/usr/local/etc/p.conf.sample", "conf");
  symlink("tool", (t + "/stage/usr/local/bin/alias").c_str());
  tt::put(t + "/plist", "@comment skipped\n@mode 0755\nbin/tool\nbin/%%ALIAS%%\n@sample etc/p.conf.sample\n@dir share/empty\n@dir /var/log/p\n");
  Args a = {"--stage", t + "/stage", "--out", t + "/out", "--list", t + "/list", "--plist", t + "/plist", "--sub", "ALIAS=alias", "--docsdir", "share/doc/p", "--docs", "*",
            "--info", "p", "--auto-file", "share/doc/p/README"};
  std::streambuf *old = std::cout.rdbuf(nullptr);
  CHECK_EQ(plist_main(a), 0);
  std::cout.rdbuf(old);
  CHECK_EQ(read_file(t + "/list"), std::string("bin/alias\nbin/tool\netc/p.conf.sample\nshare/doc/p/README\nshare/info/p.info.gz\n"));
  CHECK_EQ(readlink_str(t + "/out/usr/local/bin/alias"), std::string("tool"));
  CHECK(is_dir(t + "/out/usr/local/share/empty") && is_dir(t + "/out/var/log/p"));
  struct stat st;
  stat((t + "/out/usr/local/bin/tool").c_str(), &st);
  CHECK_EQ(st.st_mode & 0777, 0755u);
  // a staged file the plist does not list, and a listed file that is not staged, are errors; --autoplist lists what is staged
  tt::put(t + "/stage/usr/local/bin/extra", "x");
  old = std::cerr.rdbuf(nullptr);
  CHECK_EQ(plist_main(a), 1);
  Args b = {"--stage", t + "/stage", "--out", t + "/out2", "--list", t + "/list2", "--autoplist"};
  std::streambuf *oc = std::cout.rdbuf(nullptr);
  CHECK_EQ(plist_main(b), 0);
  std::cout.rdbuf(oc);
  tt::put(t + "/plist2", "@frobnicate x\n");
  CHECK_EQ(plist_main({"--stage", t + "/stage", "--out", t + "/out3", "--list", t + "/list3", "--plist", t + "/plist2"}), 3);
  std::cerr.rdbuf(old);
}

TEST(gomodtxt_writes_vendor_modules_txt_like_go_mod_vendor) {
  std::string t = tt::tmpdir();
  tt::put(t + "/go.mod", "module example.com/m\n\ngo 1.21\n\nrequire (\n\texample.com/a v1.2.0\n\texample.com/a/b v0.1.0 // indirect\n)\nrequire example.com/c v2.0.0\nreplace example.com/c => ./c\n");
  tt::put(t + "/vendor/example.com/a/a.go", "package a");
  tt::put(t + "/vendor/example.com/a/go.mod", "module example.com/a\ngo 1.19\n");
  tt::put(t + "/vendor/example.com/a/sub/s.go", "package sub");
  tt::put(t + "/vendor/example.com/a/b/b.go", "package b");
  tt::put(t + "/vendor/example.com/a/testdata/x.go", "package x");
  tt::put(t + "/vendor/example.com/a/_skip/x.go", "package x");
  tt::put(t + "/vendor/example.com/a/only_test.go", "package a");
  tt::put(t + "/vendor/example.com/c/c.go", "package c");
  CHECK_EQ(gomodtxt_main({t}), 0);
  CHECK_EQ(read_file(t + "/vendor/modules.txt"),
           std::string("# example.com/a v1.2.0\n## explicit; go 1.19\nexample.com/a\nexample.com/a/sub\n# example.com/a/b v0.1.0\n## explicit\nexample.com/a/b\n"
                       "# example.com/c v2.0.0 => ./c\n## explicit\nexample.com/c\n"));
  tt::put(t + "/vendor/modules.txt", "kept");
  CHECK_EQ(gomodtxt_main({t}), 0);   // nothing happens when the file is there
  CHECK_EQ(read_file(t + "/vendor/modules.txt"), std::string("kept"));
}

TEST_MAIN()
