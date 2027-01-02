##
## libassa/examples/logserver/server/Makefile.am
##
## $Id: Makefile.am,v 1.5 2006/07/20 02:30:55 vlg Exp $
#

MAINTAINERCLEANFILES = Makefile.in

noinst_PROGRAMS = assa-logmon

ASSADIR = ${top_srcdir}/assa
INCLUDES = -I$(top_srcdir)

assa_logmon_SOURCES = \
	LogConn.h LogConn.cpp \
	LogMon.h LogMon.cpp \
	LogMon-main.h LogMon-main.cpp

assa_logmon_LDADD = \
	$(top_builddir)/assa/libassa-@ASSA_RELEASE@.la @WIN32_EXTRA_LIBADD@

clean-local:
	-rm -f log *.log *~ assa-logmon

# Disable autoheader.
AUTOHEADER=echo

