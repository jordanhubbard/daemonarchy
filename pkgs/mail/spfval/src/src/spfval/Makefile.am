#                               .o88o.                       oooo
#                               888 `"                       `888
#           .oooo.o oo.ooooo.  o888oo  oooo    ooo  .oooo.    888
#          d88(  "8  888' `88b  888     `88.  .8'  `P  )88b   888
#          `"Y88b.   888   888  888      `88..8'    .oP"888   888
#          o.  )88b  888   888  888       `888'    d8(  888   888
#          8""888P'  888bod8P' o888o       `8'     `Y888""8o o888o
#                    888
#                   o888o
#
# ------------------------------------------------------------------------------
#            An ANSI C Sender Policy Framework record validator
# ------------------------------------------------------------------------------
#
# File:   Makefile.am 
# Author: James Couzens <jcouzens@codeshare.ca>
# Date:   June 15, 2004  
# Info:   Makefile base for Autotools for the SPF Validatior (spfvalval)
# ------------------------------------------------------------------------------

AUTOMAKE_OPTIONS = foreign

if  GCC
AM_CFLAGS = -Wall -ggdb3 -D_GNU_SOURCE -D_BSD_SOURCE
else
AM_CFLAGS = -D_GNU_SOURCE -D_BSD_SOURCE
endif
AM_CPPFLAGS =

# ------------------------------------------------------------------------------
# Directories
# ------------------------------------------------------------------------------

spfvaltopdir = ../spfval
#spfvallibdir = ../spfval/.libs


# ------------------------------------------------------------------------------
# Includes
# ------------------------------------------------------------------------------

#INCLUDES    = -I$(spfvallibdir) -I$(spfvaltopdir)
INCLUDES    = -I$(spfvaltopdir)
EXTRA_DIST  = \
	spfval.h \
	util.h


# ------------------------------------------------------------------------------
# Programs to make
# ------------------------------------------------------------------------------

bin_PROGRAMS  = spfval spfval_static


# ------------------------------------------------------------------------------
# Dynamically linked build
# ------------------------------------------------------------------------------

spfval_SOURCES = main.c util.c spfval.c
spfval_LDADD  =


# ------------------------------------------------------------------------------
# STATIC build
# ------------------------------------------------------------------------------

spfval_static_SOURCES = main.c util.c spfval.c
spfval_static_LDADD =
spfval_static_LDFLAGS = -static


# ------------------------------------------------------------------------------
# all-local (make everything)
# ------------------------------------------------------------------------------

all-local:
	@[ -d ../../bin ] || mkdir ../../bin
	$(MAKE) DESTDIR= bindir=`pwd`/../../bin install-exec


# ------------------------------------------------------------------------------
# clean-local (clean everything)
# ------------------------------------------------------------------------------

clean-local:
	@[ -d ../../bin ] || rm -rf ../../bin


# ------------------------------------------------------------------------------
# test 
# ------------------------------------------------------------------------------

#test:
#	perl test.pl

#.PHONY : test

# end of Makefile.am
