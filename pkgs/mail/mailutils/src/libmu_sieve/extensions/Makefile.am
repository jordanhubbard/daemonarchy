## This file is part of GNU Mailutils.
## Copyright (C) 2004-2025 Free Software Foundation, Inc.
##
## GNU Mailutils is free software; you can redistribute it and/or
## modify it under the terms of the GNU General Public License as
## published by the Free Software Foundation; either version 3, or (at
## your option) any later version.
##
## GNU Mailutils is distributed in the hope that it will be useful, but
## WITHOUT ANY WARRANTY; without even the implied warranty of
## MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
## General Public License for more details.
##
## You should have received a copy of the GNU General Public License
## along with GNU Mailutils.  If not, see <http://www.gnu.org/licenses/>.

moddir=$(MU_SIEVE_MODDIR)
mod_LTLIBRARIES = \
 editheader.la\
 list.la\
 moderator.la\
 pipe.la\
 spamd.la\
 timestamp.la\
 vacation.la
AM_CPPFLAGS = $(MU_APP_COMMON_INCLUDES)
AM_LDFLAGS = -module -avoid-version -no-undefined -rpath '$(moddir)'
LIBS = ../libmu_sieve.la

if MU_COND_DBM
  mod_LTLIBRARIES += uidnew.la
  uidnew_la_LIBADD = ${top_builddir}/libmu_dbm/libmu_dbm.la
endif
