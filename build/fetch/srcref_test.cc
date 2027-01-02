// Tests of srcref (build/fetch/srcref.cc) on fixtures: replaces build/tests/test_source_ref.py and build/fetch/test_lzip.py.
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

#include <cstdlib>
#include <iostream>

#include "srcref.h"
#include "srcref_test_fixtures.inc"

using namespace srcref;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK failed: " #c "\n"; failures++; } } while (0)
#define CHECK_THROWS(e) do { bool t_ = false; try { e; } catch (const Error &) { t_ = true; } if (!t_) { std::cerr << __FILE__ << ":" << __LINE__ << ": expected an error: " #e "\n"; failures++; } } while (0)

static std::string tmpdir() {
  const char *b = getenv("TEST_TMPDIR");
  std::string t = std::string(b ? b : "/tmp") + "/srcref_test_XXXXXX";
  std::vector<char> v(t.begin(), t.end());
  v.push_back(0);
  if (!mkdtemp(v.data())) { perror("mkdtemp"); exit(2); }
  return v.data();
}
static std::string str(const unsigned char *p, size_t n) { return std::string((const char *)p, n); }
#define BYTES(a) str(a, sizeof a)

static Json J(const std::string &t) { return Json::parse(t); }
static const std::string Z64(64, '0');

static void test_required_fields() {
  CHECK(!problems(J(R"({"kind":"git","url":"u","patches":[],"result_digest":")" + Z64 + R"("})")).empty());  // no commit
  CHECK(!problems(J(R"({"kind":"tarball","url":"u","patches":[],"result_digest":")" + Z64 + R"("})")).empty());  // no sha256
  CHECK(!problems(J(R"({"kind":"tarball","url":"u","sha256":")" + Z64 + R"(","patches":[]})")).empty());  // no result_digest
  CHECK(problems(J(R"({"kind":"git","url":"u","commit":")" + std::string(40, 'a') + R"(","patches":[],"result_digest":")" + Z64 + R"("})")).empty());
  CHECK(!problems(J(R"({"kind":"svn"})")).empty());
  CHECK(!problems(J(R"({"kind":"file","url":"u","sha256":")" + Z64 + R"(","patches":[],"result_digest":")" + Z64 + R"("})")).empty());  // no name
  CHECK(!problems(J(R"({"kind":"files","files":[{"name":"a","sha256":")" + Z64 + R"("}],"patches":[],"result_digest":")" + Z64 + R"("})")).empty());  // no urls
  CHECK(problems(J(R"({"kind":"files","files":[{"name":"a","urls":["u"],"sha256":")" + Z64 + R"("}],"patches":[],"result_digest":{"amd64":")" + Z64 + R"("}})")).empty());
  CHECK(!problems(J(R"({"kind":"command","patches":[],"result_digest":")" + Z64 + R"("})")).empty());
  CHECK(!problems(J("[]")).empty());
}

static void test_digest() {
  std::string t = tmpdir();
  make_dirs(t + "/.git");
  write_file(t + "/.git/x", "1");
  write_file(t + "/a", "1");
  std::string a = tree_digest(t);
  write_file(t + "/.git/x", "2");
  CHECK(tree_digest(t) == a);  // .git is not part of the digest
  write_file(t + "/a", "2");
  CHECK(tree_digest(t) != a);  // content is
  std::string b = tree_digest(t);
  chmod((t + "/a").c_str(), 0755);
  CHECK(tree_digest(t) != b);  // the executable bit is
  b = tree_digest(t);
  make_dirs(t + "/d");
  CHECK(symlink("d", (t + "/dl").c_str()) == 0);
  CHECK(tree_digest(t) == b);  // a symlink to a directory is a directory name for os.walk: not listed
  CHECK(symlink("nowhere", (t + "/broken").c_str()) == 0);
  CHECK(tree_digest(t) != b);  // a dangling link is
  CHECK(tree_digest(tmpdir()) == sha256_hex("\n"));  // an empty tree
  CHECK(sha256_hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  CHECK(sha256_hex(std::string(1000, 'a')) == "41edece42d63e8d9bf515a9ba6932e1c20cbc9f5a5d134645adb5db1b9737ea3");
}

static void test_ordering() {
  CHECK(py_less("a", "b"));
  CHECK(py_less("a", "a/b"));
  CHECK(py_less("caf\xc3\xa9", "caf\xc3\xaa"));
  CHECK(py_less("\xef", "\xee\x80\x80"));  // surrogate escape U+DCEF sorts before U+E000, unlike the raw bytes
  CHECK(!py_less("\xee\x80\x80", "\xef"));
}

static void test_finish() {
  std::string t = tmpdir(), pk = t + "/pkg";
  make_dirs(pk + "/patches");
  write_file(pk + "/patches/a.patch", "--- a/hello.txt\n+++ b/hello.txt\n@@ -1 +1 @@\n-hello\n+hello patched\n");
  write_file(pk + "/patches/b.patch", "--- a/hello.txt\n+++ b/hello.txt\n@@ -1 +1,2 @@\n hello patched\n+arch\n");
  auto make = [&](const std::string &d) { make_dirs(d); write_file(d + "/hello.txt", "hello\n"); write_file(d + "/keep.orig", "k"); write_file(d + "/gone.txt", "g"); };
  std::string meta = R"({"kind":"tarball","url":"u","sha256":")" + Z64 + R"(","patches":["patches/a.patch"],"delete":["gone.txt"],"arch_patches":{"amd64":["patches/b.patch"]},"result_digest":")" + Z64 + R"("})";
  setenv("SOURCE_REF_ARCH", "x86_64", 1);
  std::string o1 = t + "/o1";
  make(o1);
  CHECK_THROWS(finish_tree(J(meta), o1, pk));  // the wrong result_digest is a hard error
  CHECK(read_file(o1 + "/hello.txt") == "hello patched\narch\n");  // patches, then this architecture's
  CHECK(access((o1 + "/gone.txt").c_str(), F_OK) != 0);  // delete
  CHECK(access((o1 + "/keep.orig").c_str(), F_OK) == 0);  // an .orig that was there before is part of the tree
  CHECK(access((o1 + "/hello.txt.orig").c_str(), F_OK) != 0);  // the backup patch(1) made is not
  Json d = J(meta);
  d.set("result_digest", Json::str(tree_digest(o1)));
  std::string o2 = t + "/o2";
  make(o2);
  finish_tree(d, o2, pk);  // reproduces the same bytes
  CHECK(tree_digest(o2) == d.get_str("result_digest"));
  // result_digest per architecture
  Json m = J(meta);
  Json rd = Json::object();
  rd.set("amd64", Json::str(tree_digest(o1)));
  rd.set("aarch64", Json::str(Z64));
  m.set("result_digest", rd);
  std::string o3 = t + "/o3";
  make(o3);
  finish_tree(m, o3, pk);
  setenv("SOURCE_REF_ARCH", "arm64", 1);  // aarch64: no arch patch, and its own digest
  CHECK(host_arch() == "aarch64");
  std::string o4 = t + "/o4";
  make(o4);
  CHECK_THROWS(finish_tree(m, o4, pk));
  CHECK(read_file(o4 + "/hello.txt") == "hello patched\n");
  CHECK_THROWS(finish_tree(J(R"({"kind":"svn"})"), t + "/o5", pk));  // a malformed SOURCE.json never builds
  CHECK_THROWS(finish_tree(J(meta), t + "/o6", t + "/nonesuch"));
  unsetenv("SOURCE_REF_ARCH");
}

static void test_lzip() {
  std::string small = BYTES(kLzSmall), small2 = BYTES(kLzSmall2);
  std::string a;
  for (int i = 0; i < 50; i++) a += "abc";
  CHECK(lzip_decompress(small) == a);
  std::string b;
  for (int i = 0; i < 70; i++) b += "xyz";
  CHECK(lzip_decompress(small + small2) == a + b);  // two members
  std::string big = lzip_decompress(BYTES(kLzBig));
  CHECK(big.size() == kLzBigSize && crc32(big) == kLzBigCrc);  // literals, matches, rep matches, far distances
  std::string bad = small;
  bad[bad.size() - 12] ^= 1;
  CHECK_THROWS(lzip_decompress(bad));  // bad CRC
  CHECK_THROWS(lzip_decompress(small.substr(0, small.size() - 30)));  // truncated
  CHECK_THROWS(lzip_decompress("LZIX" + small.substr(4)));
  CHECK(sniff_archive(small) == "tar.lz");
  CHECK(sniff_archive("\x1f\x8b\x08") == "tar.gz");
  CHECK(sniff_archive("PK\3\4") == "zip");
  CHECK(sniff_archive(std::string("\xfd" "7zXZ\0", 6)) == "tar.xz");
  CHECK(sniff_archive("ustar") == "tar");
}

static void test_go() {
  auto es = read_zip(BYTES(kZip));
  CHECK(es.size() == 3);
  std::vector<std::pair<std::string, std::string>> files;
  for (auto &e : es) files.emplace_back(e.name, e.data);
  CHECK(go_h1(files) == kZipH1);
  CHECK(go_escape("github.com/BurntSushi/toml") == "github.com/!burnt!sushi/toml");
  std::string t = tmpdir();
  std::string base = t + "/m/@v/v1";
  make_dirs(t + "/m/@v");
  write_file(base + ".mod", "module x\n");
  write_file(base + ".zip", BYTES(kZip));
  std::string modh = go_h1({{"go.mod", "module x\n"}});
  write_file(t + "/go.sum", "m v1 " + std::string(kZipH1) + "\nm v1/go.mod " + modh + "\n");
  verify_go_modcache(t + "/go.sum", t);
  write_file(t + "/go.sum", "m v1 h1:AAAA\nm v1/go.mod " + modh + "\n");
  CHECK_THROWS(verify_go_modcache(t + "/go.sum", t));  // zip hash mismatch
  write_file(t + "/go.sum", "m v1/go.mod h1:AAAA\n");
  CHECK_THROWS(verify_go_modcache(t + "/go.sum", t));  // go.mod hash mismatch
  write_file(t + "/go.sum", "m v1 " + std::string(kZipH1) + "\n");
  CHECK_THROWS(verify_go_modcache(t + "/go.sum", t));  // no go.mod hash
}

static void test_json() {
  const std::string text = R"J({
 "kind": "tarball",
 "url": "https://x/y.tar.gz",
 "strip_prefix": "",
 "note": "caf\u00e9 \ud83d\ude00 \"q\" \\ \t",
 "patch_strip": 1,
 "patches": [
  "patches/a"
 ],
 "dropped_build_files": [],
 "o": {},
 "n": null,
 "t": true
}
)J";
  Json j = Json::parse(text);
  CHECK(j.dump(1) + "\n" == text);  // byte for byte what Python's json.dump(indent=1) wrote
  CHECK(j.get_str("note") == "caf\xc3\xa9 \xf0\x9f\x98\x80 \"q\" \\ \t");
  CHECK_THROWS(Json::parse("{\"a\": }"));
  CHECK_THROWS(Json::parse("{} x"));
}

static void test_import() {
  std::string t = tmpdir();
  make_dirs(t + "/up/pkg-1.0/sub");
  write_file(t + "/up/pkg-1.0/hello.txt", "hello\n");
  write_file(t + "/up/pkg-1.0/sub/BUILD.bazel", "upstream bazel\n");
  write_file(t + "/up/pkg-1.0/MODULE.bazel", "m\n");
  std::string out;
  CHECK(run_command({"tar", "-czf", t + "/pkg.tar.gz", "-C", t + "/up", "pkg-1.0"}, "", &out) == 0);
  write_file(t + "/a.patch", "--- hello.txt\n+++ hello.txt\n@@ -1 +1 @@\n-hello\n+hello patched\n");
  std::string sha = sha256_file(t + "/pkg.tar.gz");
  std::vector<std::string> args = {"srcref", "import", "--dest", t + "/pkgs/x/y", "--url", "https://example/pkg-1.0.tar.gz", "--sha256", sha, "--from-file", t + "/pkg.tar.gz",
                                   "--patch", t + "/a.patch", "--patch-strip", "0", "--version", "1.0", "--license", "MIT", "--origin", "x/y", "--provenance-dir", t + "/prov"};
  std::vector<char *> av;
  for (auto &a : args) av.push_back(const_cast<char *>(a.c_str()));
  CHECK(cli_main((int)av.size(), av.data()) == 0);
  std::string d = t + "/pkgs/x/y";
  CHECK(read_file(d + "/src/hello.txt") == "hello patched\n");
  CHECK(access((d + "/src/sub/BUILD.bazel").c_str(), F_OK) != 0);  // upstream's Bazel files are dropped
  CHECK(access((d + "/src/hello.txt.orig").c_str(), F_OK) != 0);
  CHECK(read_file(d + "/patches/a.patch").size() > 0);
  Json meta = read_json_file(d + "/SOURCE.json");
  CHECK(meta.get_str("kind") == "tarball" && meta.get_str("strip_prefix") == "pkg-1.0" && meta.get_str("vendored") == "src");
  CHECK(meta.get_str("result_digest") == tree_digest(d + "/src"));
  CHECK(meta.get("dropped_build_files")->a.size() == 2);
  CHECK(problems(meta).empty());
  Json prov = read_json_file(t + "/prov/" + [&] { std::string n = d; for (auto &c : n) if (c == '/') c = '_'; return n; }() + ".json");
  CHECK(prov.get_str("tarball_sha256") == sha && prov.get_str("package") == "//" + d);
  CHECK(run_command({"true"}, "", nullptr) == 0);
  CHECK(cli_main((int)av.size(), av.data()) == 1);  // src exists
  // --normalize: an upstream Bazel file that appeared later is dropped and the digest refreshed
  write_file(d + "/src/WORKSPACE", "w\n");
  std::vector<std::string> nargs = {"srcref", "import", "--normalize", d, "--provenance-dir", t + "/prov"};
  std::vector<char *> nv;
  for (auto &a : nargs) nv.push_back(const_cast<char *>(a.c_str()));
  CHECK(cli_main((int)nv.size(), nv.data()) == 0);
  meta = read_json_file(d + "/SOURCE.json");
  CHECK(meta.get("dropped_build_files")->a.size() == 3 && meta.get_str("result_digest") == tree_digest(d + "/src"));
}

static void test_archive() {
  std::string t = tmpdir();
  std::string longname(120, 'n');
  for (const char *n : {"one", "two"}) {
    std::string r = t + "/" + n;
    make_dirs(r + "/tree/d");
    make_dirs(r + "/tree/skip");
    write_file(r + "/tree/d/" + longname, "x");
    write_file(r + "/tree/run", "#!/bin/sh\n");
    write_file(r + "/tree/skip/big", "y");
    CHECK(chmod((r + "/tree/run").c_str(), std::string(n) == "one" ? 0755 : 0700) == 0);  // the fetch umask does not show
    CHECK(symlink("run", (r + "/tree/l").c_str()) == 0);
    CHECK(link((r + "/tree/run").c_str(), (r + "/tree/hard").c_str()) == 0);
  }
  struct timeval old[2] = {{1000, 0}, {1000, 0}};
  CHECK(utimes((t + "/two/tree/run").c_str(), old) == 0);
  write_archive(t + "/one.tar", t + "/one", {"tree"}, {"tree/skip"});
  write_archive(t + "/two.tar", t + "/two", {"tree"}, {"tree/skip"});
  std::string a = read_file(t + "/one.tar");
  CHECK(a == read_file(t + "/two.tar"));
  make_dirs(t + "/x");
  CHECK(run_command({"tar", "-xf", t + "/one.tar", "-C", t + "/x"}, "", nullptr) == 0);
  CHECK(read_file(t + "/x/tree/d/" + longname) == "x");
  CHECK(read_file(t + "/x/tree/hard") == "#!/bin/sh\n");
  CHECK(access((t + "/x/tree/run").c_str(), X_OK) == 0);
  CHECK(access((t + "/x/tree/skip").c_str(), F_OK) != 0);
  CHECK_THROWS(write_archive(t + "/no.tar", t + "/one", {"absent"}, {}));
}

int main() {
  test_archive();
  test_required_fields();
  test_digest();
  test_ordering();
  test_finish();
  test_lzip();
  test_go();
  test_json();
  test_import();
  if (failures) { std::cerr << failures << " check(s) failed\n"; return 1; }
  std::cout << "srcref_test: ok\n";
  return 0;
}
