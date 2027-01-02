// Tests of the builder side of the distribution format and the manifest-to-set tool (ports of build/tests/test_dist_format.py,
// test_mkindex.py and the mkdist half of test_manifest.py). The golden values come from build/dist/dist.py at 0dd0720a8f (Python 3.14).
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/stat.h>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <unistd.h>

#include <cstring>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <algorithm>
#include <set>

#include "build/tools/distindex.h"
#include "build/tools/distlib.h"
#include "build/tools/manifest.h"
#include "build/tools/mkdist.h"
#include "build/tools/peers.h"
#include "build/tools/testing.h"
#include "pkgs/sysutils/daemonarchy-pkg/dnix/dist.h"
#include "pkgs/sysutils/daemonarchy-pkg/dnix/hash.h"

namespace fs = std::filesystem;
using namespace bt;
using dnix::Json;

namespace {

const ChunkParams kStore{8192, 32768, 131072};   // fewer chunks: the zstd encoder costs time per chunk
const ChunkParams kSmall{1024, 4096, 16384};

std::string lcg(size_t n, uint32_t s = 12345) {   // the generator of the golden fixtures
  std::string out;
  for (size_t i = 0; i < n; i++) {
    s = (uint32_t)(((uint64_t)s * 1103515245 + 12345) & 0x7fffffff);
    out.push_back((char)((s >> 16) & 0xff));
  }
  return out;
}

std::string collect_nar(const std::string &path) {
  std::string all;
  nar_stream(path, [&](const std::string &b) { all += b; });
  return all;
}

std::string nar_str(const std::string &d) {
  std::string s(8, '\0');
  for (int i = 0; i < 8; i++) s[(size_t)i] = (char)((d.size() >> (8 * i)) & 0xff);
  return s + d + std::string((8 - d.size() % 8) % 8, '\0');
}

std::vector<std::string> chunks_of(const std::string &data, const ChunkParams &p, size_t block = 3000) {
  std::vector<std::string> out;
  Chunker c(p, [&](const std::string &x) { out.push_back(x); });
  for (size_t i = 0; i < data.size(); i += block) c.feed(data.substr(i, block));
  c.finish();
  return out;
}

std::string make_tree(const std::string &root) {   // the tree of the golden fixture
  tt::put(root + "/bin/tool", "#!/bin/sh\necho hi\n", 0755);
  tt::put(root + "/lib/data.bin", lcg(300000));
  tt::put(root + "/lib/zero", "");
  fs::create_directories(root + "/lib/empty");
  tt::put(root + "/README", "h\xc3\xa9llo\n");
  symlink("bin/tool", (root + "/tool-link").c_str());
  symlink("/nonexistent/abs", (root + "/dangling").c_str());
  return root;
}

// every file of a tree as "path kind mode-class content", the way Nix canonicalises: exec bit and content only
std::string snapshot(const std::string &root) {
  std::string out;
  std::vector<fs::path> all;
  for (auto it = fs::recursive_directory_iterator(root, fs::directory_options::none); it != fs::recursive_directory_iterator(); ++it) all.push_back(it->path());
  std::sort(all.begin(), all.end());
  for (const auto &p : all) {
    std::string rel = fs::relative(p, root).string();
    if (fs::is_symlink(p)) out += rel + " l " + fs::read_symlink(p).string() + "\n";
    else if (fs::is_directory(p)) out += rel + " d\n";
    else { struct stat st; stat(p.c_str(), &st); out += rel + " f " + ((st.st_mode & 0100) ? "x" : "-") + " " + tt::sha_file(p.string()) + "\n"; }
  }
  return out;
}

const char *H0 = "00000000000000000000000000000000", *H1 = "11111111111111111111111111111111";

}  // namespace

TEST(nar_known_vectors_and_sorting) {
  std::string t = tt::tmpdir();
  tt::put(t + "/f", "hello");
  std::string want = nar_str("nix-archive-1") + nar_str("(") + nar_str("type") + nar_str("regular") + nar_str("contents") + nar_str("hello") + nar_str(")");
  CHECK(collect_nar(t + "/f") == want);
  CHECK_EQ(want.size() % 8, 0u);
  chmod((t + "/f").c_str(), 0755);
  CHECK(collect_nar(t + "/f").find("executable") != std::string::npos);
  // the hash of the empty string in Nix base32
  auto e = dnix::sha256("", 0);
  CHECK_EQ(dnix::nix32(e.data(), e.size()), std::string("0mdqa9w1p6cmli6976v4wi0sw9r4p5prkj7lzfd1877wk11c9c73"));
  symlink("x", (t + "/l").c_str());
  CHECK(collect_nar(t + "/l") == nar_str("nix-archive-1") + nar_str("(") + nar_str("type") + nar_str("symlink") + nar_str("target") + nar_str("x") + nar_str(")"));
  fs::create_directories(t + "/d");
  for (const char *n : {"b", "B", "a", "_"}) tt::put(t + "/d/" + n, n);
  std::string nar = collect_nar(t + "/d");
  size_t last = 0;
  for (const char *n : {"B", "_", "a", "b"}) {   // byte order
    std::string key = nar_str("name") + nar_str(n);
    size_t at = nar.find(key);
    CHECK(at != std::string::npos && at > last);
    last = at;
  }
}

TEST(nar_restore_roundtrip_and_hostile_nars) {
  std::string t = tt::tmpdir();
  make_tree(t + "/t");
  std::string nar = collect_nar(t + "/t");
  auto run = [&](const std::string &bytes, const std::string &dest) {
    bool done = false;
    dnix::Stream s([&](dnix::Bytes *b) { if (done) return false; b->assign(bytes.begin(), bytes.end()); done = true; return true; });
    dnix::restore_nar(s, dest);
  };
  run(nar, t + "/r");
  CHECK_EQ(snapshot(t + "/t"), snapshot(t + "/r"));
  struct stat st;
  stat((t + "/r").c_str(), &st);
  CHECK_EQ(st.st_mode & 0777, 0555u);
  stat((t + "/r/lib/data.bin").c_str(), &st);
  CHECK_EQ(st.st_mode & 0777, 0444u);
  std::string evil;
  for (const char *x : {"nix-archive-1", "(", "type", "directory", "entry", "(", "name", "..", "node", "(", "type", "regular", "contents", "x"}) evil += nar_str(x);
  CHECK(tt::throws([&] { run(evil, ""); }));
  CHECK(tt::throws([&] { run(nar.substr(0, nar.size() - 9), ""); }));
  dnix::force_remove(t + "/r");
}

TEST(chunker_is_deterministic_bounded_and_independent_of_the_block_size) {
  std::string data = lcg(600000, 7);
  auto a = chunks_of(data, kSmall), b = chunks_of(data, kSmall);
  CHECK(a == b);
  std::string joined;
  for (const auto &c : a) joined += c;
  CHECK(joined == data);
  for (size_t i = 0; i + 1 < a.size(); i++) CHECK(a[i].size() >= 1024 && a[i].size() <= 16384);
  CHECK(a.back().size() <= 16384);
  CHECK(chunks_of(data, kSmall, data.size()) == a);
  // golden: the cut points of the Python reference chunker
  std::vector<size_t> sizes;
  for (const auto &c : a) sizes.push_back(c.size());
  CHECK_EQ(sizes.size(), 133u);
  std::vector<size_t> head = {4985, 4176, 5634, 2964, 1124, 4794, 4489, 4266};
  CHECK(std::vector<size_t>(sizes.begin(), sizes.begin() + 8) == head);
  std::string js = "[";
  for (size_t i = 0; i < sizes.size(); i++) js += (i ? ", " : "") + std::to_string(sizes[i]);
  CHECK_EQ(tt::sha(js + "]"), std::string("da8f77b114228b84af50572307ae1ae1e46ccabc0ee0602277d74ce2addfa470"));
}

TEST(chunker_forces_max_on_constant_data_and_handles_empty_and_tiny_input) {
  auto c = chunks_of(std::string(40000, '\0'), kSmall);
  CHECK_EQ(c.size(), 3u);
  CHECK_EQ(c[0].size(), 16384u);
  CHECK_EQ(c[1].size(), 16384u);
  CHECK_EQ(c[2].size(), 7232u);
  CHECK(chunks_of("", kSmall).empty());
  CHECK_EQ(chunks_of("abc", kSmall).size(), 1u);
  CHECK(tt::throws([] { chunks_of("x", ChunkParams{10, 100, 1000}); }));
}

TEST(chunk_boundaries_survive_an_insertion) {
  std::string data = lcg(800000, 11);
  std::string edited = data.substr(0, 400000);
  for (int i = 0; i < 7; i++) edited += "INSERTED BYTES";
  edited += data.substr(400000);
  auto before = chunks_of(data, kSmall), after = chunks_of(edited, kSmall);
  std::set<std::string> b(before.begin(), before.end()), a(after.begin(), after.end());
  size_t shared = 0;
  for (const auto &x : b) shared += a.count(x);
  CHECK(shared + 4 >= before.size());
}

TEST(pack_matches_the_python_packer_and_writes_the_documented_manifests) {
  std::string t = tt::tmpdir();
  make_tree(t + "/tree/" + H0 + "-demo");
  tt::put(t + "/tree/" + H1 + "-other/ref", std::string("/nix/store/") + H0 + "-demo/bin/tool\n");
  tt::put(t + "/tree/" + H1 + "-other/data", lcg(70000, 99));
  CHECK_EQ(tt::sha(collect_nar(t + "/tree/" + H0 + "-demo")), std::string("a3c67e3f035202eb01daf73d79c5da26c53230c9a2d3731fb39967788e003186"));
  ChunkStore store(t + "/cache", 3);
  Json meta;
  meta.type = Json::Object;
  Json mm;
  mm.type = Json::Object;
  for (const char *k : {"name", "version", "digest"}) { Json v; v.type = Json::String; v.s = std::string(k) == "name" ? "n" : std::string(k) == "version" ? "1" : "d"; mm.set(k, v); }
  meta.set("manifest", mm);
  std::string digest = pack(store, {t + "/tree/" + H0 + "-demo", t + "/tree/" + H1 + "-other"}, "demo", "1.0", "/nix/store", "amd64-1.7", "core", kStore, nullptr, &meta);
  CHECK_EQ(digest, std::string("a3016afd275de11a144b04146df56eb7588e30dc4f6754e045ac45b355d8f636"));
  dnix::Sources src({t + "/cache"});
  Json sm = src.manifest("sets", digest);
  CHECK_EQ(sm.at("name").s, std::string("demo"));
  CHECK_EQ(sm.at("signatures").a.size(), 0u);
  CHECK_EQ(sm.at("paths").a[0].s, std::string("b000dc7ee9092509a505cdc1e48fcb88b75430b5598d05d6aca0acf464b46680"));
  Json pa = src.manifest("paths", sm.at("paths").a[0].s), pb = src.manifest("paths", sm.at("paths").a[1].s);
  CHECK_EQ(pa.at("narHash").s, std::string("sha256:11ii0277hrwrncgp7lx2r4q35i96vb2pjggpv80yn0jj0czpxim3"));
  CHECK_EQ(pa.at("chunks").a.size(), 9u);
  CHECK_EQ(pa.at("chunks").a[0].a[1].i, 46731);
  CHECK_EQ(pb.at("narHash").s, std::string("sha256:0jlbjz5mr73hn588ir6h3r75xvd4m6majpwn51w44p8q0y0mj4jr"));
  CHECK_EQ(pb.at("references").a.size(), 1u);
  CHECK_EQ(pb.at("references").a[0].s, std::string("/nix/store/") + H0 + "-demo");
  CHECK_EQ(pb.at("abi").s, std::string("amd64-1.7"));
  CHECK_EQ(pb.at("stratum").s, std::string("core"));
  CHECK_EQ(pb.at("codec").s, std::string("zstd"));
  // a reserved field may not be replaced by meta
  Json bad;
  bad.type = Json::Object;
  Json empty;
  empty.type = Json::Array;
  bad.set("paths", empty);
  CHECK(tt::throws([&] { pack(store, {t + "/tree/" + H0 + "-demo"}, "n", "1", "/nix/store", "x", "app", kStore, nullptr, &bad); }, "reserved"));
}

TEST(store_reassembles_dedupes_and_refuses_corruption) {
  std::string t = tt::tmpdir();
  std::string tree = make_tree(t + "/" + H0 + "-demo");
  ChunkStore store(t + "/cache", 3);
  std::string digest = pack(store, {tree}, "demo", "1.0", "/nix/store", "unspecified", "app", kStore, nullptr, nullptr);
  // reassembly equals the original and a second unpack skips what is present
  dnix::Sources s1({t + "/cache"});
  auto r1 = dnix::unpack(digest, s1, t + "/store", nullptr, nullptr);
  CHECK_EQ(r1.paths, 1);
  CHECK_EQ(snapshot(tree), snapshot(t + "/store/" + H0 + "-demo"));
  auto r2 = dnix::unpack(digest, s1, t + "/store", nullptr, nullptr);
  CHECK_EQ(r2.skipped, 1);
  CHECK_EQ(r2.chunks, 0);
  // packing again changes nothing (same digest, no new files)
  PackStats st;
  CHECK_EQ(pack(store, {tree}, "demo", "1.0", "/nix/store", "unspecified", "app", kStore, &st, nullptr), digest);
  CHECK_EQ(st.new_chunks, 0);
  // a second path holding the same big file adds only the small differing chunks
  make_tree(t + "/" + H1 + "-other");
  PackStats st2;
  pack(store, {t + "/" + H1 + "-other"}, "demo", "1.0", "/nix/store", "unspecified", "app", kStore, &st2, nullptr);
  CHECK(st2.reused > st2.new_chunks);
  // a corrupted chunk is refused and nothing is installed
  std::string victim;
  uintmax_t best = 0;
  for (auto &e : fs::recursive_directory_iterator(t + "/cache/chunks")) if (e.is_regular_file() && e.file_size() > best) { best = e.file_size(); victim = e.path().string(); }
  std::string good = read_file(victim), broken = good.substr(0, good.size() - 5) + "XXXXX";
  tt::put(victim, broken);
  dnix::Sources s2({t + "/cache"});
  CHECK(tt::throws([&] { dnix::unpack(digest, s2, t + "/store2", nullptr, nullptr); }));
  CHECK(!fs::exists(t + "/store2") || fs::is_empty(t + "/store2"));
  CHECK(tt::throws([&] { dnix::unpack(digest, s2, "", nullptr, nullptr); }));   // verify only
  // a second source supplies what the first lacks or has damaged
  dnix::Sources s3({t + "/cache", t + "/cache2"});
  fs::copy(t + "/cache", t + "/cache2", fs::copy_options::recursive);
  tt::put(victim, good);
  fs::remove(victim);
  tt::put(t + "/cache2/" + fs::relative(victim, t + "/cache").string(), good);
  auto r3 = dnix::unpack(digest, s3, t + "/store3", nullptr, nullptr);
  CHECK_EQ(r3.paths, 1);
  CHECK(!s3.failures.empty());
}

TEST(canonical_json_and_the_digest_rules) {
  Json a = Json::parse("{\"b\": 1, \"a\": [1, 2], \"kind\": \"x\", \"signatures\": []}"), b = Json::parse("{\"signatures\": [\"k:abc\"], \"kind\": \"x\", \"a\": [1, 2], \"b\": 1}");
  CHECK_EQ(Json::parse("{\"b\": 1, \"a\": 2}").canonical(), std::string("{\"a\":2,\"b\":1}"));
  CHECK_EQ(dnix::manifest_digest(a), dnix::manifest_digest(b));   // signing keeps the identity
  Json c = a;
  Json two;
  two.type = Json::Int;
  two.i = 2;
  c.set("b", two);
  CHECK(dnix::manifest_digest(a) != dnix::manifest_digest(c));
  CHECK_EQ(dnix::fingerprint("/nix/store/p", "sha256:h", 5, {"/nix/store/z", "/nix/store/a"}), std::string("1;/nix/store/p;sha256:h;5;/nix/store/a,/nix/store/z"));
  // pretty(indent, ascii): Python's json.dumps(indent=N, sort_keys=True) with ensure_ascii
  Json u = Json::parse("{\"k\": [\"h\\u00e9\", {}, []], \"a\": 1}");
  CHECK_EQ(u.pretty(1, true), std::string("{\n \"a\": 1,\n \"k\": [\n  \"h\\u00e9\",\n  {},\n  []\n ]\n}"));
}

// ---- mkindex

namespace {
struct IdxFixture {
  std::string d, store;
  std::vector<IndexRow> rows;
  IdxFixture() {
    d = tt::tmpdir();
    tt::put(d + "/lib/usr/lib/libfoo.so.1", "lib", 0555);
    symlink("libfoo.so.1", (d + "/lib/usr/lib/libfoo.so").c_str());
    tt::put(d + "/app/usr/bin/foo", "app", 0555);
    tt::put(d + "/lib.list", "f 0555 555 usr/lib/libfoo.so.1\ns usr/lib/libfoo.so libfoo.so.1\n");
    tt::put(d + "/app.list", "f 0555 4755 usr/bin/foo\n");
    tt::put(d + "/lib.needs", "libc.so.7\n");
    tt::put(d + "/lib.provides", "libfoo.so.1\n");
    tt::put(d + "/app.needs", "libc.so.7\nlibfoo.so.1\n");
    tt::put(d + "/app.provides", "");
    rows = {{"bazel://p:lib", "lib", "1", d + "/lib", d + "/lib.list", d + "/lib.needs", d + "/lib.provides"},
            {"bazel://p:app", "app", "2", d + "/app", d + "/app.list", d + "/app.needs", d + "/app.provides"}};
    store = d + "/store";
  }
  Json build(std::vector<IndexRow> r, const std::string &st, const std::vector<std::string> *world = nullptr, bool conflicts = false) {
    std::string log;
    return build_index(r, st, world, conflicts, &log);
  }
};
std::vector<std::string> keys(const Json &o) { std::vector<std::string> k; for (const auto &kv : o.o) k.push_back(kv.first); return k; }
}  // namespace

TEST(mkindex_store_and_index) {
  IdxFixture f;
  Json idx = f.build(f.rows, f.store);
  CHECK_EQ(idx.at("format").s, std::string("daemonarchy-index/1"));
  CHECK_EQ(idx.at("world").a.size(), 2u);
  CHECK_EQ(idx.at("world").a[0].s, std::string("bazel://p:app"));
  const Json &app = idx.at("packages").at("bazel://p:app");
  CHECK_EQ(app.at("requires").a.size(), 1u);   // libc.so.7 is not provided: no edge
  CHECK_EQ(app.at("requires").a[0].s, std::string("bazel://p:lib"));
  CHECK_EQ(idx.at("packages").at("bazel://p:lib").at("requires").a.size(), 0u);
  std::string lib = idx.at("packages").at("bazel://p:lib").at("store").s;
  std::string base = base_name(lib);
  CHECK_EQ(base.size(), 32u + 6u);
  CHECK(dnix::is_store_name(base) && base.substr(32) == "-lib-1");
  CHECK_EQ(readlink_str(lib + "/usr/lib/libfoo.so"), std::string("libfoo.so.1"));
  struct stat st;
  stat((lib + "/usr/lib/libfoo.so.1").c_str(), &st);
  CHECK_EQ(st.st_mode & 07777, 0555u);
  CHECK_EQ(read_file(app.at("store").s + "/nix-support/install-manifest"), std::string("f 0555 4755 usr/bin/foo\n"));   // the real mode stays in the manifest
}

TEST(mkindex_license_perms_column_and_world_subset_and_determinism) {
  IdxFixture f;
  auto rows = f.rows;
  rows[0].has_perms = true; rows[0].perms = "no-pkg-sell,dist-mirror";
  rows[1].has_perms = true; rows[1].perms = "";
  Json idx = f.build(rows, f.store);
  const Json &lp = idx.at("packages").at("bazel://p:lib").at("license_perms");
  CHECK_EQ(lp.a.size(), 2u);
  CHECK_EQ(lp.a[0].s, std::string("dist-mirror"));
  CHECK(!idx.at("packages").at("bazel://p:app").find("license_perms"));
  std::vector<std::string> w = {"bazel://p:app"};
  CHECK_EQ(f.build(f.rows, f.store + "-w", &w).at("world").a.size(), 1u);
  Json a = f.build(f.rows, f.store + "-a"), b = f.build(f.rows, f.store + "-b");
  CHECK_EQ(base_name(a.at("packages").at("bazel://p:app").at("store").s), base_name(b.at("packages").at("bazel://p:app").at("store").s));
}

TEST(mkindex_a_path_installed_twice_has_one_owner_and_different_bytes_conflict) {
  IdxFixture f;
  std::vector<IndexRow> rows;
  for (const char *n : {"dupb", "dupa"}) {
    std::string s = n;
    tt::put(f.d + "/" + s + "/usr/share/x", "same", 0644);
    tt::put(f.d + "/" + s + ".list", "f 0444 444 usr/share/x\n");
    tt::put(f.d + "/" + s + ".needs", "");
    tt::put(f.d + "/" + s + ".provides", "");
    rows.push_back({"bazel://p:" + s, s, "1", f.d + "/" + s, f.d + "/" + s + ".list", f.d + "/" + s + ".needs", f.d + "/" + s + ".provides"});
  }
  Json idx = f.build(rows, f.d + "/store2");
  CHECK(keys(idx.at("packages")) == std::vector<std::string>{"bazel://p:dupa"});   // dupb has nothing of its own left: no package
  CHECK_EQ(idx.at("world").a.size(), 1u);
  tt::put(f.d + "/dupb/usr/share/x", "other", 0644);
  CHECK(tt::throws([&] { f.build(rows, f.d + "/store3"); }, "usr/share/x"));
  Json c = f.build(rows, f.d + "/store4", nullptr, true);   // the first keeps it, and the index lists the conflict
  CHECK(keys(c.at("packages")) == std::vector<std::string>{"bazel://p:dupa"});
  CHECK_EQ(c.at("conflicts").at("usr/share/x").a.size(), 2u);
  CHECK_EQ(c.at("conflicts").at("usr/share/x").a[1].s, std::string("bazel://p:dupb"));
}

TEST(mkindex_follows_artifact_links_and_refuses_a_duplicate_soname) {
  IdxFixture f;
  tt::put(f.d + "/real", "payload", 0555);
  symlink((f.d + "/real").c_str(), (f.d + "/app/usr/bin/linked").c_str());
  tt::put(f.d + "/app.list", "f 0555 4755 usr/bin/foo\nf 0555 555 usr/bin/linked\n");
  Json idx = f.build(f.rows, f.store);
  std::string p = idx.at("packages").at("bazel://p:app").at("store").s + "/usr/bin/linked";
  CHECK(!is_symlink(p));
  CHECK_EQ(read_file(p), std::string("payload"));
  auto r = f.rows;
  r[1].provides = r[0].provides;   // app also "provides" libfoo.so.1
  CHECK(tt::throws([&] { f.build(r, f.store + "-dup"); }, "is provided by both"));
}

// ---- manifests and mkdist

namespace {
std::string make_store(const std::string &tmp, const std::string &name, const std::string &content) {
  std::string hx;
  for (unsigned char c : name) { char b[4]; snprintf(b, sizeof b, "%02x", c); hx += b; }
  std::string h = (hx + std::string(32, '0')).substr(0, 32);
  for (char &c : h) { if (c == 'e') c = 'a'; else if (c == 'o') c = 'b'; else if (c == 't') c = 'c'; else if (c == 'u') c = 'd'; }
  std::string p = tmp + "/" + h + "-" + name;
  tt::put(p + "/bin/" + name, content);
  return p;
}

std::string manifest_text(const std::string &name, const std::string &extra) {
  return "{\"format\": \"daemonarchy-manifest/1\", \"name\": \"" + name + "\", \"version\": \"1.0.0\", \"title\": \"T\", \"arches\": [\"amd64\", \"aarch64\"]" +
         (extra.empty() ? "" : ", " + extra) + "}";
}

struct MkFixture {
  std::string tmp, stores, a, b, c;
  Finder finder;
  Json index;
  MkFixture() {
    tmp = tt::tmpdir();
    stores = tt::tmpdir();
    a = make_store(stores, "alpha", [] { std::string s; for (int i = 0; i < 50; i++) s += "alpha\n"; return s; }());
    b = make_store(stores, "beta", "beta\n");
    c = make_store(stores, "gamma", "gamma\n");
    finder.dirs = {tmp};
    set_index();
    put("base", "\"roots\": [{\"ref\": \"world:members\"}], \"default\": true");
    put("desk", "\"includes\": [\"base\"], \"roots\": [{\"ref\": \"port:x/c\"}]");
  }
  void put(const std::string &name, const std::string &extra) { tt::put(tmp + "/" + name + ".manifest.json", manifest_text(name, extra)); }
  void set_index() {
    index = Json::parse("{\"format\": \"daemonarchy-index/1\", \"world\": [\"bazel://w/a\"], \"packages\": {"
                        "\"bazel://w/a\": {\"store\": \"" + a + "\", \"requires\": [\"port:x/b\"]},"
                        "\"port:x/b\": {\"store\": \"" + b + "\", \"requires\": []},"
                        "\"port:x/c\": {\"store\": \"" + c + "\", \"requires\": [\"port:x/missing\"]}}}");
  }
  Json &pkg(const std::string &ref) { for (auto &kv : index.o.empty() ? index.o : const_cast<std::vector<std::pair<std::string, Json>> &>(index.o)) if (kv.first == "packages") for (auto &p : kv.second.o) if (p.first == ref) return p.second; throw Fail("no " + ref); }
  Json read_json(const std::string &p) { return Json::parse(read_file(p)); }
};
}  // namespace

TEST(mkdist_closure_follows_requires_and_world_and_missing_is_an_error_unless_partial) {
  MkFixture f;
  Json res = resolve_manifest(f.finder, "base", "amd64", nullptr, nullptr);
  std::vector<ClosurePkg> pkgs;
  std::vector<std::string> missing;
  closure_of(res, f.index, false, &pkgs, &missing);
  CHECK_EQ(pkgs.size(), 2u);
  CHECK_EQ(pkgs[0].ref, std::string("bazel://w/a"));
  CHECK_EQ(pkgs[1].ref, std::string("port:x/b"));
  CHECK(missing.empty() && pkgs[0].root && !pkgs[1].root);
  Json desk = resolve_manifest(f.finder, "desk", "amd64", nullptr, nullptr);
  CHECK(tt::throws([&] { closure_of(desk, f.index, false, &pkgs, &missing); }, "port:x/missing"));
  closure_of(desk, f.index, true, &pkgs, &missing);
  CHECK_EQ(missing.size(), 1u);
  CHECK_EQ(missing[0], std::string("port:x/missing"));
  CHECK_EQ(pkgs.size(), 3u);
}

TEST(mkdist_a_port_root_is_met_by_the_package_converted_from_it) {
  MkFixture f;
  Json res = Json::parse(R"({"roots":[{"ref":"port:x11-wm/hyprland"},{"ref":"port:x11/none"}]})");
  Json index = Json::parse(R"({"packages":{"bazel://pkgs/x11-wm/hyprland:hyprland":{"store":"/s/h","requires":[]}}})");
  std::vector<ClosurePkg> pkgs;
  std::vector<std::string> missing;
  closure_of(res, index, true, &pkgs, &missing);
  CHECK_EQ(pkgs.size(), 1u);
  CHECK_EQ(pkgs[0].ref, std::string("bazel://pkgs/x11-wm/hyprland:hyprland"));
  CHECK(pkgs[0].root);
  CHECK(missing == std::vector<std::string>{"port:x11/none"});
}

TEST(mkdist_set_records_the_manifest_unpacks_and_is_reproducible) {
  MkFixture f;
  std::string out = f.tmp + "/store";
  SetResult r = make_set(f.finder, "base", "amd64", f.index, out, "freebsd16.0-amd64-test", nullptr, false, 3, "/nix/store", false);
  CHECK_EQ(r.packages, 2);
  Json sm = f.read_json(out + "/sets/" + r.set + ".json");
  CHECK_EQ(sm.at("manifest").at("name").s, std::string("base"));
  CHECK_EQ(sm.at("manifest").at("digest").s, dnix::manifest_digest(f.finder.get("base")));
  CHECK_EQ(sm.at("name").s, std::string("base"));
  CHECK_EQ(sm.at("signatures").a.size(), 0u);
  CHECK_EQ(dnix::manifest_digest(f.read_json(out + "/manifests/" + r.manifest + ".json")), r.manifest);
  dnix::Sources src({out});
  auto u = dnix::unpack(r.set, src, f.tmp + "/target", nullptr, nullptr);
  CHECK_EQ(u.paths, 2);
  CHECK(read_file(f.tmp + "/target/" + base_name(f.a) + "/bin/alpha").rfind("alpha\n", 0) == 0);
  // the same manifest gives the same set; a partial set is named so
  SetResult r2 = make_set(f.finder, "base", "amd64", f.index, f.tmp + "/s2", "freebsd16.0-amd64-test", nullptr, false, 3, "/nix/store", false);
  CHECK_EQ(r.set, r2.set);
  SetResult p = make_set(f.finder, "desk", "amd64", f.index, f.tmp + "/s3", "abi", nullptr, true, 3, "/nix/store", false);
  CHECK_EQ(f.read_json(f.tmp + "/s3/sets/" + p.set + ".json").at("name").s, std::string("desk-partial"));
  CHECK_EQ(p.missing.size(), 1u);
}

TEST(mkdist_restricted_packages_stay_off_a_release_set) {
  MkFixture f;
  auto set_perms = [&](const std::string &ref, const std::string &perms) {
    Json &p = f.pkg(ref);
    p.set("license_perms", Json::parse(perms));
  };
  set_perms("port:x/b", "[\"no-pkg-mirror\", \"dist-sell\"]");
  set_perms("bazel://w/a", "[\"dist-mirror\", \"no-dist-sell\", \"auto-accept\"]");
  SetResult r = make_set(f.finder, "base", "amd64", f.index, f.tmp + "/store", "abi", nullptr, false, 3, "/nix/store", false);
  CHECK_EQ(r.packages, 1);
  CHECK_EQ(r.paths, 1);
  CHECK(r.withheld == std::vector<std::string>{"port:x/b"});
  CHECK(r.no_sell == std::vector<std::string>{"bazel://w/a"});
  Json sm = f.read_json(f.tmp + "/store/sets/" + r.set + ".json");
  CHECK_EQ(sm.at("license").canonical(), std::string("{\"no_sell\":[\"bazel://w/a\"],\"withheld\":[{\"name\":\"") + base_name(f.b) + "\",\"ref\":\"port:x/b\"}]}");
  // kept on request: a private set, named so that nobody publishes it
  SetResult r2 = make_set(f.finder, "base", "amd64", f.index, f.tmp + "/private", "abi", nullptr, false, 3, "/nix/store", true);
  Json sm2 = f.read_json(f.tmp + "/private/sets/" + r2.set + ".json");
  CHECK_EQ(r2.paths, 2);
  CHECK_EQ(sm2.at("name").s, std::string("base-private"));
  CHECK_EQ(sm2.at("license").at("private").a[0].s, std::string("port:x/b"));
  CHECK(!sm2.at("license").find("withheld"));
  // an index may state the lists itself
  f.set_index();
  f.index.set("no_redistribute", Json::parse("[\"port:x/b\"]"));
  CHECK(make_set(f.finder, "base", "amd64", f.index, f.tmp + "/s3", "abi", nullptr, false, 3, "/nix/store", false).withheld == std::vector<std::string>{"port:x/b"});
  // a set with nothing it may carry is an error, not an empty set
  f.pkg("bazel://w/a").set("license_perms", Json::parse("[\"no-pkg-mirror\"]"));
  CHECK(tt::throws([&] { make_set(f.finder, "base", "amd64", f.index, f.tmp + "/s4", "abi", nullptr, false, 3, "/nix/store", false); }, "restricted by its licence"));
}

TEST(mkdist_restricted_verb_lists_what_a_publisher_must_not_copy) {
  MkFixture f;
  f.pkg("port:x/b").set("license_perms", Json::parse("[\"no-pkg-mirror\"]"));
  f.pkg("port:x/c").set("license_perms", Json::parse("[\"no-dist-sell\"]"));
  tt::put(f.tmp + "/index.json", f.index.canonical());
  for (auto want : {std::make_pair(std::vector<std::string>{"restricted", "--index", f.tmp + "/index.json"}, base_name(f.b)),
                    std::make_pair(std::vector<std::string>{"restricted", "--index", f.tmp + "/index.json", "--no-sell"}, base_name(f.c))}) {
    std::ostringstream cap;
    std::streambuf *old = std::cout.rdbuf(cap.rdbuf());
    int rc = disttool_mkdist_verb("restricted", std::vector<std::string>(want.first.begin() + 1, want.first.end()));
    std::cout.rdbuf(old);
    CHECK_EQ(rc, 0);
    CHECK_EQ(cap.str(), want.second + "\n");
  }
}

TEST(mkdist_apps_catalog_and_catalog) {
  MkFixture f;
  f.put("withopt", "\"includes\": [\"base\"], \"roots\": [{\"ref\": \"port:x/b\"}], \"optional\": [{\"ref\": \"port:x/c\", \"default\": false, \"note\": \"not default; goes with gamma\"},"
                   "{\"ref\": \"port:x/b2\", \"default\": false, \"note\": \"later\"}], \"components\": [{\"id\": \"extras\", \"title\": \"Extras\", \"description\": \"more\","
                   "\"default\": false, \"when\": \"user\", \"roots\": [{\"ref\": \"bazel://w/a\"}]}]");
  f.pkg("port:x/c").set("requires", Json::parse("[]"));   // gamma is complete in this index
  std::string out = f.tmp + "/apps", cat_file = f.tmp + "/apps.json";
  tt::put(cat_file, "");
  int rc = disttool_mkdist_verb("apps", {"withopt", "--arch", "amd64", "--index", (tt::put(f.tmp + "/ix.json", f.index.canonical()), f.tmp + "/ix.json"), "--out", out, "--abi", "abi",
                                        "--catalog", cat_file, "--dir", f.tmp});
  CHECK_EQ(rc, 0);
  Json cat = Json::parse(read_file(cat_file));
  CHECK_EQ(cat.at("format").s, std::string("daemonarchy-apps/1"));
  CHECK_EQ(cat.at("arch").s, std::string("amd64"));
  CHECK_EQ(cat.at("apps").a.size(), 2u);
  const Json &c = cat.at("apps").a[0], &x = cat.at("apps").a[1];
  CHECK_EQ(c.at("name").s, std::string("c"));
  CHECK_EQ(c.at("kind").s, std::string("optional"));
  CHECK_EQ(c.at("category").s, std::string("x"));
  CHECK_EQ(c.at("comment").s, std::string("not default"));
  CHECK_EQ(x.at("name").s, std::string("extras"));
  CHECK_EQ(x.at("kind").s, std::string("component"));
  Json sm = f.read_json(out + "/sets/" + c.at("set").s + ".json");
  CHECK_EQ(sm.at("name").s, std::string("c"));
  CHECK_EQ(sm.at("app").canonical(), std::string("{\"kind\":\"optional\",\"name\":\"c\"}"));
  CHECK_EQ(f.read_json(out + "/sets/" + x.at("set").s + ".json").at("paths").a.size(), 2u);   // alpha and its requirement beta
  // the same inputs give the same catalog
  std::string cat2_file = f.tmp + "/apps2.json";
  tt::put(cat2_file, "");
  CHECK_EQ(disttool_mkdist_verb("apps", {"withopt", "--arch", "amd64", "--index", f.tmp + "/ix.json", "--out", f.tmp + "/apps2", "--abi", "abi", "--catalog", cat2_file, "--dir", f.tmp}), 0);
  CHECK_EQ(read_file(cat2_file), read_file(cat_file));
  // two entries of one name are refused
  f.put("dup", "\"optional\": [{\"ref\": \"port:x/c\", \"default\": false, \"note\": \"a\"}, {\"ref\": \"port:y/c\", \"default\": false, \"note\": \"b\"}]");
  std::streambuf *old = std::cerr.rdbuf(nullptr);
  CHECK_EQ(disttool_mkdist_verb("apps", {"dup", "--arch", "amd64", "--index", f.tmp + "/ix.json", "--out", out, "--abi", "abi", "--catalog", cat_file, "--dir", f.tmp}), 1);
  // the installer's catalog
  std::string a = dnix::manifest_digest(f.finder.get("base")), d = dnix::manifest_digest(f.finder.get("desk"));
  std::string cf = f.tmp + "/catalog.json";
  CHECK_EQ(disttool_mkdist_verb("catalog", {"--out", cf, "--dir", f.tmp, "base:amd64:" + std::string(64, '1') + ":" + a, "desk:aarch64:" + std::string(64, '2') + ":" + d}), 0);
  Json cat3 = Json::parse(read_file(cf));
  CHECK_EQ(cat3.at("format").s, std::string("daemonarchy-profiles/1"));
  CHECK_EQ(cat3.at("profiles").a[0].at("id").s, std::string("base-amd64"));
  CHECK(cat3.at("profiles").a[0].at("default").b);
  CHECK_EQ(cat3.at("profiles").a[0].at("manifest").s, a);
  CHECK_EQ(cat3.at("profiles").a[1].at("id").s, std::string("desk-aarch64"));
  CHECK_EQ(disttool_mkdist_verb("catalog", {"--out", cf, "--dir", f.tmp, "base:amd64:" + std::string(64, '1') + ":" + std::string(64, '0')}), 1);   // wrong manifest digest
  f.put("other", "\"default\": true");
  std::string o = dnix::manifest_digest(f.finder.get("other"));
  CHECK_EQ(disttool_mkdist_verb("catalog", {"--out", cf, "--dir", f.tmp, "base:amd64:" + std::string(64, '1') + ":" + a, "other:amd64:" + std::string(64, '3') + ":" + o}), 1);   // two defaults
  std::cerr.rdbuf(old);
}

TEST(manifest_validation_and_composition) {
  MkFixture f;
  CHECK(manifest_problems(Json::parse(manifest_text("m", ""))).empty());
  auto bad = manifest_problems(Json::parse("{\"format\": \"nope\", \"name\": \"A b\", \"unknown\": 1}"));
  CHECK(bad.size() >= 5);   // every problem is reported, not just the first
  CHECK(!manifest_problems(Json::parse(manifest_text("m", "\"roots\": [{\"ref\": \"nonsense\"}]"))).empty());
  CHECK(manifest_problems(Json::parse(manifest_text("m", "\"roots\": [{\"ref\": \"bazel://pkgs/a:b\"}, {\"ref\": \"bazel://pkgs/a:b\", \"arch\": [\"amd64\"]}, {\"ref\": \"port:a/b\", \"arch\": [\"amd64\"]}, {\"ref\": \"port:a/b\", \"arch\": [\"aarch64\"]}]"))).empty());   // same ref for disjoint arches is allowed? (the first two overlap)
  CHECK(!manifest_problems(Json::parse(manifest_text("m", "\"includes\": [\"m\"]"))).empty());
  // includes: depth first, each once; a cycle is an error; the arch filter; exclude
  f.put("a", "\"roots\": [{\"ref\": \"port:x/a\"}, {\"ref\": \"port:x/only-arm\", \"arch\": [\"aarch64\"]}]");
  f.put("b", "\"includes\": [\"a\"], \"roots\": [{\"ref\": \"port:x/b\"}], \"exclude\": [\"port:x/a\"]");
  Json r = resolve_manifest(f.finder, "b", "amd64", nullptr, nullptr);
  CHECK_EQ(r.at("roots").a.size(), 1u);
  CHECK_EQ(r.at("roots").a[0].at("ref").s, std::string("port:x/b"));
  CHECK_EQ(resolve_manifest(f.finder, "a", "aarch64", nullptr, nullptr).at("roots").a.size(), 2u);
  f.put("c1", "\"includes\": [\"c2\"]");
  f.put("c2", "\"includes\": [\"c1\"]");
  CHECK(tt::throws([&] { resolve_manifest(f.finder, "c1", "amd64", nullptr, nullptr); }, "include cycle: c1 -> c2 -> c1"));
  CHECK(tt::throws([&] { resolve_manifest(Finder{{f.tmp + "/nowhere"}}, "zz", "amd64", nullptr, nullptr); }, "not found in"));
}

// ---- peers (was tests/peer-serve.py, tests/peer-discover.py, tests/peer-fetch.py: the server and the discovery are C++; the verified fetcher is dnix)

namespace {

// one raw HTTP/1.1 request against a loopback server; returns "<status>\n<body>"
std::string http(int port, const std::string &request_line) {
  int fd = socket(AF_INET, SOCK_STREAM, 0);
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_port = htons((uint16_t)port);
  inet_pton(AF_INET, "127.0.0.1", &a.sin_addr);
  if (connect(fd, (sockaddr *)&a, sizeof a) != 0) { close(fd); return "connect failed"; }
  std::string req = request_line + "\r\nHost: x\r\n\r\n";
  send(fd, req.data(), req.size(), 0);
  std::string resp;
  char buf[4096];
  for (ssize_t n; (n = recv(fd, buf, sizeof buf, 0)) > 0;) resp.append(buf, (size_t)n);
  close(fd);
  size_t sp = resp.find(' '), eol = resp.find("\r\n"), body = resp.find("\r\n\r\n");
  return resp.substr(sp + 1, 3) + "\n" + (body == std::string::npos ? "" : resp.substr(body + 4)) + (eol == std::string::npos ? "" : "");
}
std::string status_of(const std::string &r) { return r.substr(0, 3); }

}  // namespace

TEST(peer_server_serves_only_catalogued_verified_files) {
  std::string t = tt::tmpdir();
  std::string good = "package bytes", digest = sha256_hex_of(good), other = sha256_hex_of("not served"), bad = sha256_hex_of("damaged");
  tt::put(t + "/store/feeds/" + digest, good);
  tt::put(t + "/store/feeds/" + other, "not served");
  tt::put(t + "/store/feeds/" + bad, "something else");   // the file no longer hashes to its name
  symlink((t + "/store/feeds/" + digest).c_str(), (t + "/store/feeds/" + std::string(64, 'a')).c_str());
  ServeOptions o;
  o.store = t + "/store";
  o.catalogue["feeds"] = {digest, bad, std::string(64, 'a')};
  PeerServer s(o);
  s.start();
  int port = s.port();
  CHECK_EQ(http(port, "GET /feeds/" + digest + " HTTP/1.1"), "200\n" + good);
  CHECK_EQ(status_of(http(port, "GET /feeds/" + other + " HTTP/1.1")), std::string("404"));          // on disk, not in the catalogue
  CHECK_EQ(status_of(http(port, "GET /feeds/" + bad + " HTTP/1.1")), std::string("404"));            // damaged: never passed on
  CHECK_EQ(status_of(http(port, "GET /feeds/" + std::string(64, 'a') + " HTTP/1.1")), std::string("404"));   // a symlink
  CHECK_EQ(status_of(http(port, "GET /other/" + digest + " HTTP/1.1")), std::string("404"));         // a family with no catalogue
  CHECK_EQ(status_of(http(port, "GET /feeds/../" + digest + " HTTP/1.1")), std::string("404"));
  CHECK_EQ(status_of(http(port, "GET /feeds/ HTTP/1.1")), std::string("404"));                       // no listing
  CHECK_EQ(status_of(http(port, "POST /feeds/" + digest + " HTTP/1.1")), std::string("405"));
  s.stop();
}

TEST(peer_server_serves_dist_objects_that_dnix_reads_and_checks) {
  std::string t = tt::tmpdir();
  std::string tree = make_tree(t + "/" + H0 + "-demo");
  ChunkStore store(t + "/cache", 3);
  std::string digest = pack(store, {tree}, "demo", "1.0", "/nix/store", "unspecified", "app", kStore, nullptr, nullptr);
  // a chunk of another set is in the store but not reachable from the served set
  make_tree(t + "/" + H1 + "-hidden");
  tt::put(t + "/" + H1 + "-hidden/only-here", lcg(90000, 5));
  pack(store, {t + "/" + H1 + "-hidden"}, "hidden", "1.0", "/nix/store", "unspecified", "app", kStore, nullptr, nullptr);
  ServeOptions o;
  o.store = t + "/empty-store";
  o.dist_store = t + "/cache";
  o.dist_sets = {digest};
  fs::create_directories(o.store);
  PeerServer s(o);
  s.start();
  std::string base = "http://127.0.0.1:" + std::to_string(s.port());
  dnix::Sources src({base});   // dnix asks for the store names; the routes work too
  auto r = dnix::unpack(digest, src, t + "/target", nullptr, nullptr);
  CHECK_EQ(r.paths, 1);
  CHECK_EQ(snapshot(tree), snapshot(t + "/target/" + H0 + "-demo"));
  dnix::Json sm = dnix::Json::parse(read_file(t + "/cache/sets/" + digest + ".json"));
  dnix::Json pm = dnix::Json::parse(read_file(t + "/cache/paths/" + sm.at("paths").a[0].s + ".json"));
  std::string chunk = pm.at("chunks").a[0].a[0].s;
  CHECK_EQ(status_of(http(s.port(), "GET /chunks/" + chunk + " HTTP/1.1")), std::string("200"));
  CHECK_EQ(status_of(http(s.port(), "GET /sets/" + digest + " HTTP/1.1")), std::string("200"));
  CHECK_EQ(status_of(http(s.port(), "GET /sets/" + std::string(64, '0') + " HTTP/1.1")), std::string("404"));
  // an object of the other set is not served, and a chunk damaged on disk is not passed on
  dnix::Json hm = dnix::Json::parse(read_file(t + "/cache/sets/" + [&] { for (auto &e : fs::directory_iterator(t + "/cache/sets")) if (e.path().stem().string() != digest) return e.path().stem().string(); return std::string(); }() + ".json"));
  dnix::Json hp = dnix::Json::parse(read_file(t + "/cache/paths/" + hm.at("paths").a[0].s + ".json"));
  std::string hidden;
  for (const auto &c : hp.at("chunks").a) { bool in = false; for (const auto &d : pm.at("chunks").a) if (d.a[0].s == c.a[0].s) in = true; if (!in) hidden = c.a[0].s; }
  CHECK(!hidden.empty());
  CHECK_EQ(status_of(http(s.port(), "GET /chunks/" + hidden + " HTTP/1.1")), std::string("404"));
  std::string cf = t + "/cache/chunks/" + chunk.substr(0, 2) + "/" + chunk + ".zst", good = read_file(cf);
  tt::put(cf, "garbage" + good.substr(7));
  CHECK_EQ(status_of(http(s.port(), "GET /chunks/" + chunk + " HTTP/1.1")), std::string("404"));
  tt::put(cf, good);
  s.stop();
  // a tampered manifest stops the server at start
  tt::put(t + "/cache/sets/" + digest + ".json", sm.pretty());
  CHECK(tt::throws([&] { PeerServer again(o); }));
}

namespace {
std::string avahi_line(const std::string &addr, const std::string &port, const std::string &txt, const std::string &proto = "IPv4", const std::string &kind = "=",
                       const std::string &stype = "_daemonarchy-cache._tcp", const std::string &name = "cache") {
  return kind + ";eth0;" + proto + ";" + name + ";" + stype + ";local;host.local;" + addr + ";" + port + ";" + txt;
}
std::string txt_of(const std::string &v = "1", const std::string &families = "packages-16-amd64-1.7") { return "\"v=" + v + "\" \"families=" + families + "\""; }
std::vector<std::string> urls(const std::vector<std::string> &lines, const std::string &family = "packages-16-amd64-1.7") {
  std::string text;
  for (const auto &l : lines) text += l + "\n";
  return select_peers(parse_browse(text), family);
}
}  // namespace

TEST(peer_discovery_parses_avahi_and_selects_peers) {
  const std::string FAM = "packages-16-amd64-1.7", OTHER = "packages-16-aarch64-1.7";
  CHECK(urls({avahi_line("192.168.1.20", "8731", txt_of())}) == std::vector<std::string>{"http://192.168.1.20:8731"});
  CHECK(urls({avahi_line("10.0.0.2", "1", txt_of("1", OTHER)), avahi_line("10.0.0.3", "1", txt_of("2")), avahi_line("10.0.0.4", "1", txt_of("1", OTHER + "," + FAM))}) ==
        std::vector<std::string>{"http://10.0.0.4:1"});
  CHECK(urls({avahi_line("10.0.0.2", "9", txt_of("1", FAM + "-extra"))}).empty());   // a family is matched whole
  CHECK(urls({avahi_line("10.0.0.2", "9", txt_of(), "IPv4", "+"), avahi_line("10.0.0.3", "9", txt_of(), "IPv4", "=", "_http._tcp"), "", "garbage", "=;x",
              "=;eth0;IPv4;n;_daemonarchy-cache._tcp;local;h;not-an-ip;9;" + txt_of(), "=;eth0;IPv4;n;_daemonarchy-cache._tcp;local;h;10.0.0.5;nan;" + txt_of()}).empty());
  CHECK(urls({avahi_line("10.0.0.2", "0", txt_of()), avahi_line("10.0.0.3", "70000", txt_of()), avahi_line("0.0.0.0", "80", txt_of()), avahi_line("224.0.0.251", "80", txt_of()),
              avahi_line("169.254.1.1", "80", txt_of()), avahi_line("fe80::1", "80", txt_of(), "IPv6")}).empty());
  CHECK(urls({avahi_line("2001:db8::5", "8000", txt_of(), "IPv6"), avahi_line("10.1.1.1", "8000", txt_of())}) ==
        (std::vector<std::string>{"http://10.1.1.1:8000", "http://[2001:db8::5]:8000"}));   // IPv6 is bracketed and sorted after IPv4
  CHECK(urls({avahi_line("10.1.1.1", "8000", txt_of()), avahi_line("10.1.1.1", "8000", txt_of(), "IPv4", "=", "_daemonarchy-cache._tcp", "again")}).size() == 1);   // once
  std::vector<std::string> many;
  for (int i = 0; i < 40; i++) many.push_back(avahi_line("10.0." + std::to_string(i) + ".1", "8000", txt_of()));
  CHECK_EQ(urls(many).size(), 16u);
  auto peers = parse_browse(avahi_line("10.1.1.1", "8000", "\"v=1\" \"families=" + FAM + "\" \"note=a\\032b\" \"v=9\" \"bare\""));
  CHECK_EQ(peers.size(), 1u);
  CHECK_EQ(peers[0].txt.size(), 3u);   // the first of a repeated key wins, a bare word is no key, \032 is a space
  CHECK_EQ(peers[0].txt.at("v"), std::string("1"));
  CHECK_EQ(peers[0].txt.at("note"), std::string("a b"));
  CHECK(tt::throws([&] { select_peers({}, "../x"); }, "bad family"));
  CHECK(advertise_command(8731, {"f1", "f2"}) == (std::vector<std::string>{"avahi-publish", "-s", "daemonarchy-cache", "_daemonarchy-cache._tcp", "8731", "v=1", "families=f1,f2"}));
  CHECK(tt::throws([] { advertise_command(0, {"f"}); }));
  CHECK(tt::throws([] { advertise_command(80, {}); }));
}

TEST_MAIN()
