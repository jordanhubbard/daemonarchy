AC_PREREQ([2.61])
AC_INIT([ised], [2.7.1], [info.ised@gmail.com],[ised],[http://ised.sourceforge.net])
AM_INIT_AUTOMAKE([ised], [2.7.1])
AC_CONFIG_SRCDIR([config.h.in])
AC_CONFIG_HEADERS([config.h])

AC_ARG_VAR([FLOAT_TYPE], [Sets the floating point data type ised uses for computation: DOUBLE, FLOAT or LONG])
AS_IF([test -z "$FLOAT_TYPE"],[FLOAT_TYPE=DOUBLE],
      [test "$FLOAT_TYPE" = "DOUBLE" -o  "$FLOAT_TYPE" = "FLOAT" -o  "$FLOAT_TYPE" = "LONG"],[],
      [AC_MSG_ERROR([Unsupported floating point data type choice '$FLOAT_TYPE'.])])
AC_SUBST([FLOAT_TYPE])

AC_ARG_VAR([INT_TYPE], [Sets the integer data type ised uses for computation: INT or LONG])
AS_IF([test -z "$INT_TYPE"],[INT_TYPE=LONG],
      [test "$INT_TYPE" = "INT" -o  "$INT_TYPE" = "LONG"],[],
      [AC_MSG_ERROR([Unsupported integer data type choice '$INT_TYPE'.])])
AC_SUBST([INT_TYPE])

CXXFLAGS="$CXXFLAGS"
AC_PROG_CXX
AS_IF([test -z "$CXX"],[AC_MSG_ERROR([No C++ compiler found.])],[])

AC_LANG(C++)

AC_ARG_WITH([readline],
  [AS_HELP_STRING([--without-readline],[disable gnu readline support])],
  [],[with_readline=on])

AS_IF([test "x$with_readline" != xno],[VL_LIB_READLINE],[])

AC_ARG_WITH([overflows],
  [AS_HELP_STRING([--without-overflows],[disable integer overflow trapping (only relevant on x86-64)])],
  [],[with_overflows=on])

AS_IF([test "x$with_overflows" != xno],[TRAPOVERFLOWS=1],[TRAPOVERFLOWS=0])
AC_SUBST([TRAPOVERFLOWS])

AC_ARG_WITH([syscall],
  [AS_HELP_STRING([--without-syscall],[disable operator interface to internal state of ised])],
  [],[with_syscall=on])

AS_IF([test "x$with_syscall" != xno],[TOGGLESYSCALL=1],[TOGGLESYSCALL=0])
AC_SUBST([TOGGLESYSCALL])

AC_ARG_WITH([unicode],
  [AS_HELP_STRING([--without-unicode],[disable extended utf-8 operators])],
  [],[with_unicode=on])

AS_IF([test "x$with_unicode" != xno],[USE_UTF8=1],[USE_UTF8=0])
AC_SUBST([USE_UTF8])


AS_CASE([$FLOAT_TYPE],
  [FLOAT], [funtest_exp10=exp10f],
  [DOUBLE],[funtest_exp10=exp10],
  [LONG],  [funtest_exp10=exp10l],[])
AC_CHECK_FUNC([$funtest_exp10],AC_DEFINE([HAVE_EXP10_SET],[1],[exp10 gnu extension is available.]))

AC_CHECK_FUNC([strtold],AC_DEFINE([HAVE_STRTOLD_SET],[1],[strtold is available.]))

AC_CONFIG_FILES([Makefile src/Makefile man/Makefile])
AC_OUTPUT
AS_IF([test "x$vl_cv_lib_readline" = xno],[AC_MSG_NOTICE([notice: readline is either missing or has been disabled.])],[])

