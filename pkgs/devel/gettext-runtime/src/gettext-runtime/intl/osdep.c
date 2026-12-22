/* OS dependent parts of libintl.
   Copyright (C) 2001-2026 Free Software Foundation, Inc.

   This program is free software: you can redistribute it and/or modify
   it under the terms of the GNU Lesser General Public License as published by
   the Free Software Foundation; either version 2.1 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU Lesser General Public License for more details.

   You should have received a copy of the GNU Lesser General Public License
   along with this program.  If not, see <https://www.gnu.org/licenses/>.  */

/* Written by Bruno Haible.  */

#if defined __CYGWIN__ || defined __MINGW32__
# include "intl-exports.c"
#elif defined __EMX__ && !defined __KLIBC__
# include "os2compat.c"
#elif defined __FreeBSD__
#include <config.h>
#include <osreldate.h>
#include <dlfcn.h>
#include <pthread.h>
static __attribute__((constructor)) void
libintl_init (void)
{
#if __FreeBSD_version >= 1400094
  /* This dlopen call initialises libpthread if it is present.  Normally
     this is handled by linking to libpthread but libintl does not link
     with libpthread to avoid the overhead for non-threaded programs.  */
  (void) dlopen ("libpthread.so", RTLD_LAZY | RTLD_GLOBAL | RTLD_NOLOAD);
#else
  /* The dlopen call above does not work correctly on older versions of
     FreeBSD.  Call pthread_mutex_timedlock instead.  It initialises
     libpthread and there's no libc stub that can preempt it.  */
#pragma weak pthread_mutex_timedlock
  if (pthread_mutex_timedlock != NULL)
    {
      pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
      pthread_mutex_timedlock (&lock, NULL);
      pthread_mutex_unlock (&lock);
      pthread_mutex_destroy (&lock);
    }
#endif
}
#else
/* Avoid AIX compiler warning.  */
typedef int dummy;
#endif
