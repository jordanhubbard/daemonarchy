## $NetBSD: Makefile.am,v 1.5 2023/09/23 04:47:47 lukem Exp $

noinst_LTLIBRARIES = libnetbsd.la

libnetbsd_la_SOURCES = libnetbsd.c

AM_CPPFLAGS = \
	-DHAVE_TNFTPD_H=1 \
	-I$(srcdir) \
	-I$(top_srcdir) \
	-I$(top_builddir)

libnetbsd_la_LIBADD = $(LTLIBOBJS)

noinst_HEADERS = \
	arpa_ftp.h \
	ftpfnmatch.h \
	ftpfts.h \
	ftpglob.h
