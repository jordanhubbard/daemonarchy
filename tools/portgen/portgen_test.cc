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
    CHECK(r.find("*bazel-out/*|*-build.*)") != std::string::npos);  // RUNPATH entries into the build tree (bazel-out, or the recipe's temporary directory) are removed
  }
  {  // the base OpenSSL has fixed places (USES=ssl)
    Makefile m("A=\t-I${OPENSSLINC} -L${OPENSSLLIB}\n");
    CHECK_EQ(m.get("A"), "-I/usr/include -L/usr/lib");
  }
  {  // a modifier may hold ${VAR}, applies to every word of a list, and has two slashes after its colon
    Makefile m("PORTDOCS=A B\nX=a-b\n");
    CHECK_EQ(m.expand("${PORTDOCS:S|^|${WRKSRC}/|}"), "${WRKSRC}/A ${WRKSRC}/B");
    CHECK_EQ(m.expand("${X:S/a/c/}"), "c-b");
  }
  {  // MAKE_ARGS of an option: a quoted value is one word, and a variable that extends itself reads the environment
    Port p = make_port("PORTNAME=a\nDISTVERSION=1\nGNU_CONFIGURE=yes\nOPTIONS_DEFINE=RL\nRL_MAKE_ARGS_OFF=\tCFLAGS=\"${CFLAGS} -static\"\n", {{"distinfo", ""}});
    CHECK_EQ(option_flags(p.mk, "make"), (Strs{"CFLAGS=${CFLAGS} -static"}));
    std::string r = p.recipe("gnu_configure", "pkgs/cat/name");
    CHECK(r.find("CFLAGS=\"${CFLAGS:-} -static\"") != std::string::npos);
  }
  {  // a TEST option that needs a build dependency is left off; autoreconf touches the GNU files the tree lacks
    Port p = make_port("PORTNAME=a\nDISTVERSION=1\nUSES=meson\nOPTIONS_DEFINE=TEST\nOPTIONS_DEFAULT=TEST\nTEST_BUILD_DEPENDS=x:devel/googletest\nTEST_MESON_TRUE=tests\n", {{"distinfo", ""}});
    CHECK(p.recipe("meson", "pkgs/cat/name").find("-Dtests=false") != std::string::npos);
    Port q = make_port("PORTNAME=a\nDISTVERSION=1\nGNU_CONFIGURE=yes\nUSES=autoreconf\n", {{"distinfo", ""}});
    std::string d = tmpdir();
    put(d + "/NEWS", "x");
    q.src_dir = d;
    std::string r = q.recipe("gnu_configure", "pkgs/cat/name");
    CHECK(r.find("touch ChangeLog README AUTHORS; autoreconf") != std::string::npos);
  }
  {  // hooks: conditionals on options and platform, $$, ${RLN}, ${PORTVERSION}, ${PATCH_WRKSRC}, post-extract and ${FILESDIR}
    Port p = make_port("PORTNAME=a\nDISTVERSION=1.2\nUSES=gmake\nOPTIONS_DEFINE=DOCS X\nOPTIONS_DEFAULT=X\n"
                       "post-extract:\n\t${CHMOD} +x ${WRKSRC}/configure\n"
                       "post-patch:\n\t${REINPLACE_CMD} -e 's|x$$|y|' ${PATCH_WRKSRC}/f\n"
                       ".if ${OPSYS} == FreeBSD\n\t${ECHO_CMD} freebsd\n.else\n\t${ECHO_CMD} other\n.endif\n"
                       ".if ${PORT_OPTIONS:MDOCS}\n\t${ECHO_CMD} docs\n.elif ${PORT_OPTIONS:MX} && !defined(NOPE)\n\t${ECHO_CMD} x\n.endif\n"
                       "post-install:\n\t${RLN} ${STAGEDIR}${PREFIX}/lib/liba.so.${PORTVERSION} ${STAGEDIR}${PREFIX}/lib/liba.so\n"
                       "\t${CP} ${FILESDIR}/a.pc ${STAGEDIR}${PREFIX}/libdata/pkgconfig\n", {{"distinfo", ""}});
    const auto& h = p.hook_shell("make");
    CHECK(h.problems.empty());
    std::string r = p.recipe("make", "pkgs/cat/name");
    CHECK(r.find("sed -i '' -e 's|x$|y|' ./f") != std::string::npos);
    CHECK(r.find("echo freebsd") != std::string::npos && r.find("echo other") == std::string::npos);
    CHECK(r.find("echo docs") == std::string::npos && r.find("echo x") != std::string::npos);
    CHECK(r.find("rln() {") != std::string::npos && r.find("rln $OUT/usr/lib/liba.so.1.2 $OUT/usr/lib/liba.so") != std::string::npos);
    CHECK(r.find("cp \"$W/files\"/a.pc") != std::string::npos && p.files_used);
    CHECK(r.find("chmod +x ./configure") != std::string::npos);
    // a condition that differs between the ABIs, or that we cannot evaluate, keeps the port manual
    Port q = make_port("PORTNAME=a\nDISTVERSION=1\nUSES=gmake\npost-patch:\n.if ${ARCH} == amd64\n\t${ECHO_CMD} x\n.endif\n", {{"distinfo", ""}});
    CHECK_EQ(q.hook_shell("make").problems, (Strs{"post-patch: control flow in a hook"}));
    Port r2 = make_port("PORTNAME=a\nDISTVERSION=1\nUSES=gmake\npost-install:\n\t${INSTALL_DATA} ${PORTDOCS:S|^|${WRKSRC}/|} ${STAGEDIR}${DOCSDIR}\n", {{"distinfo", ""}});
    CHECK_EQ(r2.hook_shell("make").problems.size(), (size_t)1);  // PORTDOCS is not known: not left for the shell
  }
  {  // a hand-written ./configure (HAS_CONFIGURE) is run, and MAKE_ENV reaches the make; a DESTDIR in it replaces ours
    Port p = make_port("PORTNAME=a\nDISTVERSION=1\nUSES=gmake\nHAS_CONFIGURE=yes\nCONFIGURE_ARGS=--prefix=${PREFIX} --x\n"
                       "MAKE_ENV=DESTDIR=${STAGEDIR}${PREFIX} LIBDIR=${LOCALBASE}/lib\n", {{"distinfo", ""}});
    std::string r = p.recipe("make", "pkgs/cat/name");
    CHECK(r.find("./configure --prefix=/usr --x") != std::string::npos);
    Port q = make_port("PORTNAME=a\nDISTVERSION=1\nUSES=gmake\nHAS_CONFIGURE=yes\nCONFIGURE_ARGS=--with-y\n", {{"distinfo", ""}});
    CHECK(q.recipe("make", "pkgs/cat/name").find("./configure --prefix=/usr --with-y") != std::string::npos);
    CHECK(r.find("export DESTDIR=\"$OUT/usr\"") != std::string::npos && r.find("export LIBDIR=\"/usr/lib\"") != std::string::npos);
    CHECK(r.find("install PREFIX=/usr ") != std::string::npos && r.find(" PREFIX=/usr CXX=c++ ") != std::string::npos);
    CHECK(r.find("CC=\"cc -std=gnu17 ") != std::string::npos && r.find("unset SRCS") != std::string::npos);  // the compiler is named as the ports framework does, with the language standard in CC
  }
  {  // post-stage runs after post-install; files/ is copied before the cd into the tree
    Port p = make_port("PORTNAME=a\nDISTVERSION=1\nUSES=gmake\npost-stage:\n\t${ECHO_CMD} x >> ${STAGEDIR}${PREFIX}/include/t.h\n"
                       "post-patch:\n\t${CP} ${FILESDIR}/f ${WRKSRC}\n", {{"distinfo", ""}});
    std::string r = p.recipe("make", "pkgs/cat/name");
    CHECK(r.find("echo x >> $OUT/usr/include/t.h") != std::string::npos);
    CHECK(r.find("cp -RL pkgs/cat/name/files \"$W/files\"\ncd \"$W/src\"") != std::string::npos);
  }
  {  // WRKSRC_SUBDIR is a directory to enter, a signature is not a second distfile
    Port p = make_port("PORTNAME=a\nDISTVERSION=1\nUSES=gmake\nWRKSRC_SUBDIR=src\n", {{"distinfo", ""}});
    CHECK(p.recipe("make", "pkgs/cat/name").find("cd src\n") != std::string::npos);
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
  {  // modifiers: :tu :E :T :S with a non-slash delimiter, and the S/// form (its colon is not a separator)
    Makefile m("V=a.b.c\nW=${V:tu}\nX=${V:E}\nY=${V:S,b,X,}\nZ=${V:S/b/X/}\n");
    CHECK_EQ(m.get("W"), "A.B.C");
    CHECK_EQ(m.get("X"), "c");
    CHECK_EQ(m.get("Y"), "a.X.c");
    CHECK_EQ(m.get("Z"), "a.X.c");
    CHECK(m.unresolved.empty());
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
