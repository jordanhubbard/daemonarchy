## Copyright (C) 2020 David Miguel Susano Pinto <carandraug@octave.org>
##
## Copying and distribution of this file, with or without modification,
## are permitted in any medium without royalty provided the copyright
## notice and this notice are preserved.  This file is offered as-is,
## without any warranty.

AC_PREREQ([2.67])
AC_INIT([Octave-Forge image package], [2.20.1])

AC_PATH_PROG([MKOCTFILE], [mkoctfile])
if test -z "$MKOCTFILE"; then
  AC_MSG_ERROR([*** 'mkoctfile' not found.])
fi

AC_LANG(C++)

image_save_CXX="$CXX"
image_save_CXXFLAGS="$CXXFLAGS"
image_save_CPPFLAGS="$CPPFLAGS"

CXX=`${MKOCTFILE} -p CXX`
CXXFLAGS=`${MKOCTFILE} -p CXXFLAGS`
CPPFLAGS="`${MKOCTFILE} -p CPPFLAGS` `${MKOCTFILE} -p INCFLAGS`"

## Octave 11 renamed lo-mappers.h to mappers.h so check what we have.
## Drop this once we are dependent on Octave 11.  See bug #68028.
AC_CHECK_HEADERS([octave/mappers.h],
  [],
  [AC_CHECK_HEADERS(
    [octave/lo-mappers.h],
    [],
    AC_MSG_ERROR([Failed to find octave's mappers header file]))])

## Test for gcc bug #65843 https://gcc.gnu.org/bugzilla/show_bug.cgi?id=65843
## which shows up as Octave bug #45096 https://savannah.gnu.org/bugs/?45096
AC_CACHE_CHECK([whether templated lambda functions accept '&const int'],
  [_cv_template_lambda_accepts_ref_const_inst],
  [AC_COMPILE_IFELSE(
    [AC_LANG_PROGRAM([[
      template<class T>
      void test (T b)
      {
        const int a = b;
        [&] () { return a, a; }();
      }
      ]], [[ test (1); ]])],
    [_cv_template_lambda_accepts_ref_const_inst=yes],
    [_cv_template_lambda_accepts_ref_const_inst=no])
])
if test $_cv_template_lambda_accepts_ref_const_inst = no; then
  AC_MSG_WARN([
    Your C++ compiler (are you using GCC 5.0 or 5.1?) has a bug that
    prevents it from building the Octave Forge image package.  But you
    can fix it very easily.  See https://savannah.gnu.org/bugs/?45096
    for details on working around it.
  ])
fi

CXX="$image_save_CXX"
CXXFLAGS="$image_save_CXXFLAGS"
CPPFLAGS="$image_save_CPPFLAGS"

AC_CONFIG_HEADERS([config.h:config.h.in])
AC_CONFIG_FILES([Makefile])

AC_OUTPUT
