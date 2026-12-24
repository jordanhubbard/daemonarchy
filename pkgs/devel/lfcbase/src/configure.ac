#                                               -*- Autoconf -*-
# Process this file with autoconf to produce a configure script.

AC_PREREQ([2.71])
AC_INIT([lfcbase],[1.23.7],[lemke@lemke-it.com])
AC_CONFIG_AUX_DIR([build-aux])
AC_REQUIRE_AUX_FILE([tap-driver.sh])

AM_INIT_AUTOMAKE([-Wall -Werror foreign])
AC_CONFIG_SRCDIR([config.h.in])
AC_CONFIG_HEADERS([config.h])

AC_CONFIG_MACRO_DIR([m4])

AC_CONFIG_FILES([
  Makefile
  src/Makefile
  basecheck/Makefile
])

# Checks for programs.
AC_PROG_CXX
AC_PROG_CC
AM_PROG_AR
AC_PROG_AWK

AC_CANONICAL_HOST

case $host_os in
  darwin*) 
     DARWIN=yes
     ;;
  * ) 
     DARWIN=no
     ;;
esac

if [[ "$DARWIN" = "yes" ]]
then
   AC_SUBST(DARWINDEF, "-DHAVE_DARWIN")
fi


# Checks for header files.
AC_FUNC_ALLOCA
AC_CHECK_HEADERS([arpa/inet.h fcntl.h netdb.h netinet/in.h stddef.h stdlib.h string.h strings.h sys/socket.h sys/time.h unistd.h poll.h])

AU_ALIAS([ETR_STRUCT_SEMUN], [AX_STRUCT_SEMUN])
AC_DEFUN([AX_STRUCT_SEMUN],
[
AC_CACHE_CHECK([for struct semun], ac_cv_struct_semun, [
        AC_COMPILE_IFELSE([AC_LANG_PROGRAM([[
                        #include <sys/types.h>
                        #include <sys/ipc.h>
                        #include <sys/sem.h>
                ]], [[ union semun s; ]])],[ac_cv_struct_semun=yes],[ac_cv_struct_semun=no])
])

        if test x"$ac_cv_struct_semun" = "xyes"
        then
                AC_DEFINE(HAVE_STRUCT_SEMUN, 1,
                        [ Define if your system's sys/sem.h file defines struct semun ])
        fi
]) dnl AX_STRUCT_SEMUN

AX_STRUCT_SEMUN

# Checks for typedefs, structures, and compiler characteristics.
AC_CHECK_HEADER_STDBOOL
AC_TYPE_SIZE_T

# Checks for library functions.
AC_FUNC_FORK
AC_FUNC_MALLOC
AC_FUNC_MKTIME
AC_FUNC_REALLOC
AC_CHECK_FUNCS([alarm bzero clock_gettime mach_timebase_info ftruncate gethostname gethrtime gettimeofday memset select socket strerror strncasecmp strptime tzset])

AC_CHECK_LIB([systre], [main])
AC_CHECK_LIB([crypt], [main])
AC_CHECK_LIB([rt], [main])
AC_CHECK_LIB([pthread], [main])
AC_CHECK_LIB([nsl], [main])
AC_CHECK_LIB([socket], [main])
AC_CHECK_LIB([curses], [main])
AC_CHECK_LIB([ncurses], [main])
AC_CHECK_LIB([ncursesw], [main])

# libsystre is used for regcom / regexec
AC_CHECK_LIB([systre], [main])

LT_INIT
AC_SUBST([LIBTOOL_DEPS])

AC_OUTPUT
