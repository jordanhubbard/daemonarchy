#
# XML Catalog Manager (xmlcatmgr)
# Copyright (c) 2004 Julio M. Merino Vidal.  All rights reserved.
#

# -------------------------------------------------------------------------
# Top directory
# -------------------------------------------------------------------------

if INSTALL_DOCS
docdir=		$(DIR_DOC)
doc_DATA=	AUTHORS COPYING NEWS README TODO
endif # INSTALL_DOCS

DISTCHECK_CONFIGURE_FLAGS=	--enable-developer

dist-hook:
		@echo "-------------------------------------------------"
		@echo " REMEMBER THAT README HAS TO BE UPDATED WITH THE"
		@echo "     RIGHT VERSIONS OF THE GNU BUILD SYSTEM!"
		@echo "-------------------------------------------------"

# -------------------------------------------------------------------------
# `man' directory
# -------------------------------------------------------------------------

man1_MANS=	xmlcatmgr.1
EXTRA_DIST=	man/xmlcatmgr.1.in
CLEANFILES=	xmlcatmgr.1

edit =		sed \
		-e 's,@DEFAULT_CATALOG_SGML\@,$(DEFAULT_CATALOG_SGML),g' \
		-e 's,@DEFAULT_CATALOG_XML\@,$(DEFAULT_CATALOG_XML),g' \
		-e 's,@DIR_DOC\@,$(DIR_DOC),g' \
		-e 's,@PACKAGE_VERSION\@,$(PACKAGE_VERSION),g'
if INSTALL_DOCS
edit +=		-e 's,@DOC_COND@,,g'
else # INSTALL_DOCS
edit +=		-e 's,@DOC_COND@,.\\" ,g'
endif # INSTALL_DOCS

xmlcatmgr.1:	Makefile $(srcdir)/man/xmlcatmgr.1.in
		rm -f xmlcatmgr.1
		$(edit) $(srcdir)/man/xmlcatmgr.1.in >xmlcatmgr.1

# -------------------------------------------------------------------------
# `src' directory
# -------------------------------------------------------------------------

bin_PROGRAMS=		xmlcatmgr

xmlcatmgr_CPPFLAGS=	-DDEFAULT_CATALOG_SGML=\"$(DEFAULT_CATALOG_SGML)\" \
			-DDEFAULT_CATALOG_XML=\"$(DEFAULT_CATALOG_XML)\" \
			-DDIR_DOC=\"$(DIR_DOC)\"
xmlcatmgr_SOURCES=	src/compat.c \
			src/generic.c \
			src/generic.h \
			src/grstr.c \
			src/grstr.h \
			src/linklist.h \
			src/main.c \
			src/mem.c \
			src/mem.h \
			src/sgml.c \
			src/sgml.h \
			src/system.h \
			src/xml.c \
			src/xml.h \
			src/xmldoc.c \
			src/xmldoc.h \
			src/xmlnode.c \
			src/xmlnode.h
