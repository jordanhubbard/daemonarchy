## $Id: Makefile.am,v 1.18 2012/05/25 02:40:47 vlg Exp $

SUBDIRS = . assa utils doc tests examples

DIST_SUBDIRS = assa utils doc tests examples 

ACLOCAL_AMFLAGS = -I macros

EXTRA_DIST = \
	autogen.sh \
	bootstrap \
	bootstrap-dev \
	libassa.spec.in \
	macros/BB_ENABLE_DOXYGEN.m4

pkgconfigdir = $(libdir)/pkgconfig
pkgconfig_DATA = assa-@ASSA_RELEASE@.pc

dist-hook: libassa.spec
	cp libassa.spec $(distdir)
	if test -d debian; then \
		mkdir $(distdir)/debian; \
		for file in debian/*; do \
			if test -f $$file; then \
				cp -p $$file $(distdir)/debian; \
			fi \
		done \
	fi

docs:
	${MAKE} -C doc

doc-dist: docs
	tar -zcf ${PACKAGE}-docs-${VERSION}.tar.gz  \
		-C $(top_srcdir)/doc/html --exclude CVS .

clean-local:
	-rm -f *~

distclean-local:
	rm -rf autom4te.cache

MAINTAINERCLEANFILES = \
	*.log core FILE *~ Makefile.in configure config.h.in \
	config.status aclocal.m4 config.guess config.sub \
	depcomp install-sh mkinstalldirs missing

