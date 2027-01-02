## $NetBSD: Makefile.am,v 1.6 2023/10/01 03:10:51 lukem Exp $

libexec_PROGRAMS = tnftpd

tnftpd_SOURCES = \
	cmds.c \
	conf.c \
	ftpd.c \
	pfilter.c \
	popen.c \
	logutmp.c \
	logwtmp.c

noinst_HEADERS = \
	extern.h \
	pathnames.h \
	pfilter.h \
	version.h

AM_CPPFLAGS = \
	-DHAVE_TNFTPD_H=1 \
	-D_DEFAULT_CONFDIR=\"${sysconfdir}\" \
	-I$(srcdir) \
	-I$(top_srcdir)/libnetbsd \
	-I$(top_srcdir) \
	-I$(top_builddir)

tnftpd_LDADD = \
	../libnetbsd/libnetbsd.la \
	../ls/libls.la

man5_MANS = \
	ftpd.conf.man \
	ftpusers.man

man8_MANS = \
	tnftpd.man

CLEANFILES = \
	ftpd.conf.man \
	ftpusers.man \
	tnftpd.man

seddotin = \
	sed -e 's|@datadir[@]|${datadir}|g' \
	    -e 's|@sysconfdir[@]|${sysconfdir}|g'

.manin.man:
	$(seddotin) $< > $@

EXTRA_DIST = \
	ftpd.conf.manin \
	ftpusers.manin \
	tnftpd.manin


# Custom yacc rules to always yacc ftpcmd.y,
# even without --enable-maintainer-mode.

nodist_tnftpd_SOURCES = \
	ftpcmd.c

BUILT_SOURCES = \
	ftpcmd.c

CLEANFILES += \
	ftpcmd.c

EXTRA_DIST += \
	ftpcmd.y

AUTOMAKE_OPTIONS = -Wno-portability-recursive

TNFTPD_V_YACC = $(TNFTPD__V_YACC_$(V))
TNFTPD__V_YACC_ = $(TNFTPD__V_YACC_$(AM_DEFAULT_VERBOSITY))
TNFTPD__V_YACC_0 = @echo "  YACC    " $@;
TNFTPD__V_YACC_1 =

ftpcmd.c: $(srcdir)/ftpcmd.y
	$(TNFTPD_V_YACC)$(YACC) $(YFLAGS) -o $@ $?
