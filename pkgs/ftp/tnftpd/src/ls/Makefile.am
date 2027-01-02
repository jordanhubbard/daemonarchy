## $NetBSD: Makefile.am,v 1.5 2019/01/29 12:51:38 lukem Exp $

noinst_LTLIBRARIES = libls.la

libls_la_SOURCES =

if ENABLE_INTERNAL_LS
libls_la_SOURCES += \
	cmp.c \
	ls.c \
	print.c \
	util.c
endif

AM_CPPFLAGS = \
	-DHAVE_TNFTPD_H=1 \
	-I$(srcdir) \
	-I$(top_srcdir)/libnetbsd \
	-I$(top_srcdir) \
	-I$(top_builddir)

libls_la_LIBADD = \
	../libnetbsd/libnetbsd.la

noinst_HEADERS = \
	extern.h \
	ls.h
