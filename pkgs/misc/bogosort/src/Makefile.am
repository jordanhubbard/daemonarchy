# $Id: Makefile.am,v 1.5 2002/05/04 21:06:14 qha Exp $
CFLAGS=-Wall -Wshadow @CFLAGS@ -O0
CTAGS_ARGS=--c-types=+x
ETAGS_ARGS:=$(CTAGS_ARGS)

bin_PROGRAMS=bogosort
noinst_PROGRAMS=zbogotest
bogosort_SOURCES=bogosort.c xmalloc.c system.h\
		getlines.c getlines.h\
		sortedp.c sortedp.h
bogosort_LDADD=@LIBOBJS@
bogosort_DEPENDENCIES=@LIBOBJS@

zbogotest_SOURCES=zbogotest.c xmalloc.c system.h\
		getlines.c getlines.h\
		sortedp.c sortedp.h
zbogotest_LDADD=@LIBOBJS@
zbogotest_DEPENDENCIES=@LIBOBJS@

EXTRA_DIST=bogosort.lsm.in bogosort.spec.in\
		aclocal.m4 bogosort.1\
		stamp-h.in zbogotest.sh\
		getopt.h getopt.c getopt1.c\
		error.h error.c\
		config.h.in acconfig.h\
		index.html\
		testfile

#  if you write a self-test script named `chk', uncomment the
#  following and add `chk' to the EXTRA_DIST list
#TESTS=chk

#  build and install the .info pages
info_TEXINFOS = bogosort.texinfo
bogosort_TEXINFOS = gpl.texinfo

#  install the man pages
man_MANS=bogosort.1


# Stuff that should just be copied to the makefile

#tags:	$(wildcard *.c)
#	ctags-exuberant -o $@ $^

tags:	$(HEADERS) $(SOURCES)  $(TAGS_DEPENDENCIES) $(LISP)
	tags=; \
	here=`pwd`; \
	list='$(SOURCES) $(HEADERS)'; \
	unique=`for i in $$list; do echo $$i; done | \
	  awk '    { files[$$0] = 1; } \
	       END { for (i in files) print i; }'`; \
	test -z "$(CTAGS_ARGS)$$unique$(LISP)$$tags" \
	  || (cd $(srcdir) && ctags $(CTAGS_ARGS) -o $$here/tags $$tags  $$unique $(LISP))

TAGS:  $(HEADERS) $(SOURCES) config.h.in $(TAGS_DEPENDENCIES) $(LISP)
	tags=; \
	here=`pwd`; \
	list='$(SOURCES) $(HEADERS)'; \
	unique=`for i in $$list; do echo $$i; done | \
	  awk '    { files[$$0] = 1; } \
	       END { for (i in files) print i; }'`; \
	test -z "$(ETAGS_ARGS)config.h.in$$unique$(LISP)$$tags" \
	  || (cd $(srcdir) && etags $(ETAGS_ARGS) -o $$here/TAGS $$tags config.h.in $$unique $(LISP))

vvv/index.html:	$(srcdir)/index.html
		-mkdir vvv
		sed -e 's/@-VERSION-@/$(VERSION)/g'\
			-e 's/@-CHANGETIME-@/$(ISODATE)/g' $^ >$@

abssrcdir:=$(shell (cd $(srcdir); pwd))

.PHONY:	vvv
vvv:	vvv/index.html
	mkdir -p vvv/dist
	for file in AUTHORS ChangeLog INSTALL NEWS README TODO; do\
		echo "<html><head><title>$$file</title></head><body><pre>"\
			> vvv/dist/$${file}.html;\
		perl -npe 's/&/&amp;/;s/</&lt;/;s/>/&gt;/;' \
			$(srcdir)/$$file >> vvv/dist/$${file}.html;\
		echo '</pre></body></html>' >> vvv/dist/$$file.html;\
	done
	(cd vvv; man -Thtml -l $(abssrcdir)/bogosort.1>bogosort.1.html)
	(cd vvv; texi2html -split_chapter $(abssrcdir)/bogosort.texinfo)

include maintainer-targets
