##
## libassa/examples/logserver/server/Makefile.am
##
## $Id: Makefile.am,v 1.5 2006/07/20 02:30:55 vlg Exp $
#

MAINTAINERCLEANFILES = Makefile.in

noinst_PROGRAMS = assa-logd

ASSADIR = ${top_srcdir}/assa
INCLUDES = -I$(top_srcdir)

assa_logd_SOURCES = \
	MonitorConn.h MonitorConn.cpp \
	Conn.h Conn.cpp \
	LogServer.h LogServer.cpp \
	LogServer-main.h LogServer-main.cpp

assa_logd_LDADD = \
	$(top_builddir)/assa/libassa-@ASSA_RELEASE@.la @WIN32_EXTRA_LIBADD@

clean-local:
	-rm -f log *.log *~ assa-logd

# Disable autoheader.
AUTOHEADER=echo

