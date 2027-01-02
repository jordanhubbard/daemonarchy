# This file is part of GNU Mailutils.
# Copyright (C) 2019-2025 Free Software Foundation, Inc.
#
# GNU Mailutils is free software; you can redistribute it and/or
# modify it under the terms of the GNU General Public License as
# published by the Free Software Foundation; either version 3, or (at
# your option) any later version.
#
# GNU Mailutils is distributed in the hope that it will be useful, but
# WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
# General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with GNU Mailutils.  If not, see <http://www.gnu.org/licenses/>.

include $(top_srcdir)/testsuite/testsuite.am

noinst_PROGRAMS = sends sendm smtpsend mboxapnd
AM_CPPFLAGS = $(MU_LIB_COMMON_INCLUDES)
LDADD = \
 $(MU_LIB_MAILER)\
 $(MU_LIB_AUTH)\
 $(MU_AUTHLIBS)\
 $(MU_LIB_MAILUTILS)

TESTSUITE_AT += \
 mboxapnd.at\
 smtp-msg.at\
 smtp-str.at\
 smtp-url.at\
 seqsend.at
