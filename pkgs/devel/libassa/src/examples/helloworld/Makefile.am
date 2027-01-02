##
## libassa/examples/helloworld/Makefile.am
##
## $Id: Makefile.am,v 1.4 2006/07/20 02:30:55 vlg Exp $
#

MAINTAINERCLEANFILES = Makefile.in

noinst_PROGRAMS = HelloWorld

ASSADIR = ${top_srcdir}/assa
INCLUDES = -I$(top_srcdir)

HelloWorld_SOURCES = \
	HelloWorld.h HelloWorld.cpp \
	HelloWorld-main.h HelloWorld-main.cpp

AM_LDFLAGS = -g  @LDFLAGS@

HelloWorld_LDADD= \
	$(top_builddir)/assa/libassa-@ASSA_RELEASE@.la @WIN32_EXTRA_LIBADD@ @LIBS@

clean-local:
	-rm -f log *.log *~ HelloWorld

# Disable autoheader.
AUTOHEADER=echo

