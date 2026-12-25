// SPDX-License-Identifier: BSD-2-Clause
// portgen reads ports without make, classifies them, derives flags from option defaults, and keeps what Bazel cannot take out of the tree.
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>

#include "tools/portgen/portgen.h"

namespace fs = std::filesystem;
using namespace portgen;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK failed: " #c "\n"; failures++; } } while (0)
#define CHECK_EQ(a, b) do { auto _a = (a); auto _b = (b); if (!(_a == _b)) { std::cerr << __FILE__ << ":" << __LINE__ << ": " #a " != " #b "\n"; failures++; } } while (0)

static const char* MK =
    "PORTNAME=\tlame\nDISTVERSION=\t4.0\nCATEGORIES=\taudio\n"
    "MASTER_SITES=\tSF/${PORTNAME:tl}/${PORTNAME:tl}/${DISTVERSION}\n"
    "USES=\t\tcpe gmake libtool pkgconfig\nGNU_CONFIGURE=\tyes\n"
    "CONFIGURE_ARGS=\t--enable-nasm \\\n\t\t--disable-gtktest\n"
    "LIB_DEPENDS=\tlibmpg123.so:audio/mpg123\n"
    "OPTIONS_DEFINE=\tDOCS FOO BAR\nOPTIONS_DEFAULT=DOCS FOO\n"
    "FOO_CONFIGURE_ENABLE=\tfoo\nBAR_CONFIGURE_ENABLE=\tbar\nFOO_CMAKE_BOOL=\tWITH_FOO\nBAR_CMAKE_BOOL=\tWITH_BAR\n"
    ".if ${ARCH} == i386\nBUILD_DEPENDS=\tnasm:devel/nasm\n.endif\n"
    "post-patch:\n\t@${REINPLACE_CMD} -e 's,a,b,' ${WRKSRC}/x\n.include <bsd.port.mk>\n";

static std::string tmpdir() {
  std::string t = (fs::temp_directory_path() / "portgen-test.XXXXXX").string();
  if (!mkdtemp(t.data())) abort();
  return t;
}
static void put(const std::string& p, const std::string& c) { fs::create_directories(fs::path(p).parent_path()); std::ofstream(p) << c; }

static Port make_port(const std::string& text, const std::vector<std::pair<std::string, std::string>>& files = {}) {
  std::string d = tmpdir();
  put(d + "/cat/name/Makefile", text);
  fs::create_directories(d + "/cat/name/files");
  for (auto& f : files) put(d + "/cat/name/" + f.first, f.second);
  return Port("cat/name", d);
}

int main() {
  {  // assignments, continuations and modifiers
    Makefile m(MK);
    CHECK_EQ(m.get("MASTER_SITES"), "SF/lame/lame/4.0");
    CHECK_EQ(m.words("CONFIGURE_ARGS"), (Strs{"--enable-nasm", "--disable-gtktest"}));
    CHECK_EQ(split_deps(m, "LIB_DEPENDS"), (std::vector<std::pair<std::string, std::string>>{{"libmpg123.so", "audio/mpg123"}}));
  }
  {  // conditional blocks are skipped and counted, hooks are listed
    Makefile m(MK);
    CHECK(m.vars.find("BUILD_DEPENDS") == m.vars.end());
    CHECK_EQ(m.skipped, 1);
    CHECK_EQ(m.hooks, (Strs{"post-patch"}));
  }
  {  // unresolved variables are reported, not guessed
    Makefile m("A=\t${NOPE}/x\n");
    CHECK_EQ(m.get("A"), "${NOPE}/x");
    CHECK(m.unresolved.count("NOPE"));
  }
  {  // option flags follow the default state
    Makefile m(MK);
    CHECK_EQ(option_flags(m, "configure"), (Strs{"--enable-foo", "--disable-bar"}));
    CHECK_EQ(option_flags(m, "cmake"), (Strs{"-DWITH_FOO=ON", "-DWITH_BAR=OFF"}));
  }
  {  // build system choice
    CHECK_EQ(make_port("PORTNAME=a\nUSES=cmake\n").build_system().first, "cmake");
    CHECK_EQ(make_port("PORTNAME=a\nUSES=meson pkgconfig\n").build_system().first, "meson");
    CHECK_EQ(make_port("PORTNAME=a\nGNU_CONFIGURE=yes\n").build_system().first, "gnu_configure");
    CHECK_EQ(make_port("PORTNAME=a\nUSES=gmake\n").build_system().first, "make");
    CHECK_EQ(make_port("PORTNAME=a\nUSES=cmake python:build\n").build_system().first, "manual");
    CHECK_EQ(make_port("PORTNAME=a\nUSES=cargo\n").build_system().first, "manual");
  }
  {  // GitHub distfile and default-on option patches
    Port p = make_port("PORTNAME=alac\nDISTVERSION=0.0.7\nUSE_GITHUB=yes\nGH_ACCOUNT=mikebrady\nOPTIONS_DEFINE=C\nOPTIONS_DEFAULT=C\nC_EXTRA_PATCHES=${FILESDIR}/extrapatch-x\n",
                       {{"distinfo", "SHA256 (mikebrady-alac-0.0.7_GH0.tar.gz) = " + std::string(64, 'a') + "\n"}, {"files/extrapatch-x", "x"}, {"files/patch-a", "a"}});
    auto d = p.distfile();
    CHECK(d.has_value());
    CHECK_EQ(d->name, "mikebrady-alac-0.0.7_GH0.tar.gz");
    CHECK_EQ(d->url, "https://codeload.github.com/mikebrady/alac/tar.gz/0.0.7");
    CHECK_EQ(p.patches.size(), (size_t)2);
    CHECK(fs::path(p.patches[0]).filename() == "patch-a" && fs::path(p.patches[1]).filename() == "extrapatch-x");
  }
  {  // the recipe uses /usr and never /usr/local
    Port p = make_port("PORTNAME=a\nDISTVERSION=1\nUSES=cmake\nCMAKE_ARGS=-DX=${LOCALBASE}/y\n", {{"distinfo", ""}});
    std::string r = p.recipe("cmake", "pkgs/cat/name");
    CHECK(r.find("-DCMAKE_INSTALL_PREFIX=/usr") != std::string::npos);
    CHECK(r.find("-DX=/usr/y") != std::string::npos);
    CHECK(r.find("/usr/local/y") == std::string::npos);
  }
  {  // tree cleaning keeps Bazel and git from choking
    std::string d = tmpdir();
    for (const char* n : {".gitignore", "sub/.gitattributes", "sub/\xC3\x85 \xC3\x89xample.txt", "ok.txt"}) put(d + "/" + n, "x");
    fs::create_symlink(".", d + "/loop");
    fs::create_symlink("ok.txt", d + "/fine");
    CHECK_EQ(drop_git_metadata(d), (Strs{".gitignore", "sub/.gitattributes"}));
    CHECK_EQ(drop_odd_names(d), (Strs{"sub/\xC3\x85 \xC3\x89xample.txt"}));
    CHECK_EQ(drop_symlinks(d), (std::vector<std::pair<std::string, std::string>>{{"loop", "."}}));  // a link to a file stays
    CHECK(fs::is_symlink(d + "/fine"));
  }
  {  // label_for names native packages with the right target and wrappers as :pkg
    std::string t = tmpdir();
    put(t + "/pkgs/a/native/BUILD.bazel", "upstream_build(\n    name = \"native\",\n");
    put(t + "/pkgs/a/renamed/BUILD.bazel", "upstream_build(\n    name = \"other\",\n");
    put(t + "/pkgs/a/wrapper/BUILD.bazel", "port(\n    name = \"pkg\",\n");
    CHECK_EQ(*label_for(t, {}, "a/native"), "//pkgs/a/native");
    CHECK_EQ(*label_for(t, {}, "a/renamed"), "//pkgs/a/renamed:other");
    CHECK_EQ(*label_for(t, {}, "a/wrapper"), "//pkgs/a/wrapper:pkg");  // a native package may depend on a wrapper, not the reverse
    CHECK(!label_for(t, {}, "a/missing").has_value());
  }
  {  // shlex and quoting, as the Python tool did them
    bool ok;
    CHECK_EQ(shlex_split("-DA=\"b c\" 'd e' f\\ g ''", &ok), (Strs{"-DA=b c", "d e", "f g", ""}));
    CHECK(ok);
    shlex_split("'open", &ok);
    CHECK(!ok);
    CHECK_EQ(shq("a b"), "'a b'");
    CHECK_EQ(shq("a=b/c"), "a=b/c");
  }
  {  // modifiers: :tu :E :T :S with a non-slash delimiter, and the S/// form that never splits (kept as it was)
    Makefile m("V=a.b.c\nW=${V:tu}\nX=${V:E}\nY=${V:S,b,X,}\nZ=${V:S/b/X/}\n");
    CHECK_EQ(m.get("W"), "A.B.C");
    CHECK_EQ(m.get("X"), "c");
    CHECK_EQ(m.get("Y"), "a.X.c");
    CHECK_EQ(m.get("Z"), "a.b.c");
    CHECK(m.unresolved.count("V::S/b/X/"));
  }
  {  // json and sha256
    J o = J::obj();
    o.set("a", J::str("\xC3\xA9\"")); o.set("b", J::num(2));
    CHECK_EQ(dumps(o), "{\"a\": \"\\u00e9\\\"\", \"b\": 2}");
    CHECK_EQ(dumps(parse_json("{\"k\": [1, \"x\", []]}"), 1), "{\n \"k\": [\n  1,\n  \"x\",\n  []\n ]\n}");
    CHECK_EQ(sha256_hex("abc"), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  }
  if (failures) { std::cerr << failures << " check(s) failed\n"; return 1; }
  std::cout << "portgen_test: ok\n";
  return 0;
}
