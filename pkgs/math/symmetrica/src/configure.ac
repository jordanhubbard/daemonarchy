AC_INIT(
  [SYMMETRICA],
  [3.1.0],
  [https://gitlab.com/sagemath/symmetrica/issues],
  [symmetrica],
  [https://gitlab.com/sagemath/symmetrica])

dnl Store build artifacts in this directory to keep the house clean.
AC_CONFIG_AUX_DIR([build-aux])
AM_INIT_AUTOMAKE([-Wall foreign no-dist-gzip dist-xz tar-ustar])
AM_MAINTAINER_MODE([enable])
AC_CONFIG_MACRO_DIR([m4])

dnl Any old source file suffices here; it's a canary.
AC_CONFIG_SRCDIR([src/galois.c])

# Adds --with-pkgconfigdir to the ./configure script and defines
# the @pkgconfigdir@ variable to be used elsewhere.
PKG_INSTALLDIR

dnl This custom macro will check if the linker supports version scripts
dnl (like our src/symmetrica.map), and define HAVE_LD_VERSION_SCRIPT
dnl accordingly.
gl_LD_VERSION_SCRIPT

dnl Check for a C compiler and archiver, and set the C compiler
dnl to some modern-ish version of the standard (we need at least
dnl c99).
AC_PROG_CC
AM_PROG_AR

dnl Since we now presumably have a C compiler, let's see if it
dnl supports the -Wno-unused-result flag. The library consistently
dnl ignores the result of things like scanf, and GCC (at least)
dnl complains about it. So we'd like to disable those warnings,
dnl but we don't want to pass an unknown flag to a non-GCC compiler!
AX_CHECK_COMPILE_FLAG([-Wno-unused-result],[have_wno_unused_result=true])
AM_CONDITIONAL([HAVE_WNO_UNUSED_RESULT],
               [test x$have_wno_unused_result = xtrue])

dnl When targeting Windows, clang goes into MSVC-compatibility mode
dnl automatically. This winds up breaking symmetrica, so we'd like
dnl to know if it's possible to turn compatibility-mode off.
AX_CHECK_COMPILE_FLAG([-fno-ms-compatibility],[have_fno_ms_compatibility=true])
AM_CONDITIONAL([HAVE_FNO_MS_COMPATIBILITY],
               [test x$have_fno_ms_compatibility = xtrue])

dnl Ensure that "libm" refers to the math library on this machine when
dnl we go to link against it.
LT_LIB_M

dnl Check for all of the standard headers that we use.
AC_CHECK_HEADERS([ ctype.h inttypes.h malloc.h stdlib.h ])
AC_CHECK_HEADERS([ string.h sys/param.h unistd.h ])

dnl Define int32_t, uint32_t, and size_t to be suitable types if they're
dnl not defined already and if a suitable type exists on the system. See
dnl the autoconf documentation if you're actually worried about this.
AC_TYPE_INT32_T
AC_TYPE_UINT32_T
AC_TYPE_SIZE_T

dnl Check for some specific library functions that we call.
AC_CHECK_FUNCS([memset])

AC_ARG_ENABLE([doc],
  AS_HELP_STRING([--enable-doc], [install the API documentation]),
  [enabledoc=$enableval],
  [enabledoc=no]
)
AM_CONDITIONAL([ENABLEDOC], [test x$enabledoc = xyes])

AC_CONFIG_FILES([ Makefile doc/Makefile src/Makefile src/symmetrica.pc ])

LT_INIT([disable-static])
AC_OUTPUT
