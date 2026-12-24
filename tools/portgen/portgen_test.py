#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""portgen reads ports without make, classifies them, derives flags from option defaults, and keeps what Bazel cannot take out of the tree."""
import importlib.util, os, tempfile, unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("portgen", HERE / "portgen.py")
pg = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pg)

MK = """PORTNAME=	lame
DISTVERSION=	4.0
CATEGORIES=	audio
MASTER_SITES=	SF/${PORTNAME:tl}/${PORTNAME:tl}/${DISTVERSION}
USES=		cpe gmake libtool pkgconfig
GNU_CONFIGURE=	yes
CONFIGURE_ARGS=	--enable-nasm \\
		--disable-gtktest
LIB_DEPENDS=	libmpg123.so:audio/mpg123
OPTIONS_DEFINE=	DOCS FOO BAR
OPTIONS_DEFAULT=DOCS FOO
FOO_CONFIGURE_ENABLE=	foo
BAR_CONFIGURE_ENABLE=	bar
FOO_CMAKE_BOOL=	WITH_FOO
BAR_CMAKE_BOOL=	WITH_BAR
.if ${ARCH} == i386
BUILD_DEPENDS=	nasm:devel/nasm
.endif
post-patch:
	@${REINPLACE_CMD} -e 's,a,b,' ${WRKSRC}/x
.include <bsd.port.mk>
"""


class Tests(unittest.TestCase):
    def test_assignments_continuations_and_modifiers(self):
        m = pg.Makefile(MK)
        self.assertEqual(m.get("MASTER_SITES"), "SF/lame/lame/4.0")
        self.assertEqual(m.words("CONFIGURE_ARGS"), ["--enable-nasm", "--disable-gtktest"])
        self.assertEqual(pg.split_deps(m, "LIB_DEPENDS"), [("libmpg123.so", "audio/mpg123")])

    def test_conditional_blocks_are_skipped_and_counted_and_hooks_are_listed(self):
        m = pg.Makefile(MK)
        self.assertEqual(m.vars.get("BUILD_DEPENDS"), None)
        self.assertEqual(m.skipped, 1)
        self.assertEqual(m.hooks, ["post-patch"])

    def test_unresolved_variables_are_reported_not_guessed(self):
        m = pg.Makefile("A=\t${NOPE}/x\n")
        self.assertEqual(m.get("A"), "${NOPE}/x")
        self.assertIn("NOPE", m.unresolved)

    def test_option_flags_follow_the_default_state(self):
        m = pg.Makefile(MK)
        self.assertEqual(pg.option_flags(m, "configure"), ["--enable-foo", "--disable-bar"])
        self.assertEqual(pg.option_flags(m, "cmake"), ["-DWITH_FOO=ON", "-DWITH_BAR=OFF"])

    def _port(self, text, **files):
        d = tempfile.mkdtemp()
        o = os.path.join(d, "cat", "name")
        os.makedirs(os.path.join(o, "files"))
        open(os.path.join(o, "Makefile"), "w").write(text)
        for n, c in files.items():
            open(os.path.join(o, n.replace("__", "/")), "w").write(c)
        return pg.Port("cat/name", d)

    def test_build_system_choice(self):
        self.assertEqual(self._port("PORTNAME=a\nUSES=cmake\n").build_system()[0], "cmake")
        self.assertEqual(self._port("PORTNAME=a\nUSES=meson pkgconfig\n").build_system()[0], "meson")
        self.assertEqual(self._port("PORTNAME=a\nGNU_CONFIGURE=yes\n").build_system()[0], "gnu_configure")
        self.assertEqual(self._port("PORTNAME=a\nUSES=gmake\n").build_system()[0], "make")
        self.assertEqual(self._port("PORTNAME=a\nUSES=cmake python:build\n").build_system()[0], "manual")
        self.assertEqual(self._port("PORTNAME=a\nUSES=cargo\n").build_system()[0], "manual")

    def test_github_distfile_and_default_option_extra_patches(self):
        p = self._port("PORTNAME=alac\nDISTVERSION=0.0.7\nUSE_GITHUB=yes\nGH_ACCOUNT=mikebrady\nOPTIONS_DEFINE=C\nOPTIONS_DEFAULT=C\n"
                       "C_EXTRA_PATCHES=${FILESDIR}/extrapatch-x\n",
                       **{"distinfo": "SHA256 (mikebrady-alac-0.0.7_GH0.tar.gz) = " + "ab" * 32 + "\n", "files__extrapatch-x": "x", "files__patch-a": "a"})
        name, sha, url = p.distfile()
        self.assertEqual((name, url), ("mikebrady-alac-0.0.7_GH0.tar.gz", "https://codeload.github.com/mikebrady/alac/tar.gz/0.0.7"))
        self.assertEqual([os.path.basename(x) for x in p.patches], ["patch-a", "extrapatch-x"])

    def test_recipe_uses_usr_and_never_usr_local(self):
        p = self._port("PORTNAME=a\nDISTVERSION=1\nUSES=cmake\nCMAKE_ARGS=-DX=${LOCALBASE}/y\n", distinfo="")
        r = p.recipe("cmake", "pkgs/cat/name")
        self.assertIn("-DCMAKE_INSTALL_PREFIX=/usr", r)
        self.assertIn("-DX=/usr/y", r)
        self.assertNotIn("/usr/local/y", r)

    def test_tree_cleaning_keeps_bazel_and_git_from_choking(self):
        d = tempfile.mkdtemp()
        for n in (".gitignore", "sub/.gitattributes", "sub/Å Éxample.txt", "ok.txt"):
            os.makedirs(os.path.dirname(os.path.join(d, n)), exist_ok=True)
            open(os.path.join(d, n), "w").write("x")
        os.symlink(".", os.path.join(d, "loop"))
        os.symlink("ok.txt", os.path.join(d, "fine"))
        self.assertEqual(pg.drop_git_metadata(d), [".gitignore", "sub/.gitattributes"])
        self.assertEqual(pg.drop_odd_names(d), ["sub/Å Éxample.txt"])
        self.assertEqual(pg.drop_symlinks(d), [("loop", ".")])   # a link to a file stays
        self.assertTrue(os.path.islink(os.path.join(d, "fine")))

    def test_label_for_names_native_packages_with_the_right_target_and_wrappers_as_pkg(self):
        t = tempfile.mkdtemp()
        for pkg, body in (("pkgs/a/native", 'upstream_build(\n    name = "native",\n'), ("pkgs/a/renamed", 'upstream_build(\n    name = "other",\n'),
                          ("pkgs/a/wrapper", 'port(\n    name = "pkg",\n')):
            os.makedirs(os.path.join(t, pkg))
            open(os.path.join(t, pkg, "BUILD.bazel"), "w").write(body)
        self.assertEqual(pg.label_for(t, {}, "a/native"), "//pkgs/a/native")
        self.assertEqual(pg.label_for(t, {}, "a/renamed"), "//pkgs/a/renamed:other")
        self.assertEqual(pg.label_for(t, {}, "a/wrapper"), "//pkgs/a/wrapper:pkg")   # a native package may depend on a wrapper, not the reverse
        self.assertIsNone(pg.label_for(t, {}, "a/missing"))


if __name__ == "__main__":
    unittest.main()
