ACLOCAL_AMFLAGS = -I m4
SUBDIRS = doc src

# The @docdir@ variable will be replaced by the ./configure script.
docdir = @docdir@
dist_doc_DATA = README.md

# Don't rebuild any of the autotools files that we ship to
# end-users during a distcheck -- that defeats the purpose
# of a distcheck.
AM_DISTCHECK_CONFIGURE_FLAGS ?= --disable-maintainer-mode
