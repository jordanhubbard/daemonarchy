#
#	Makefile for building BPFT library
#
# BPFT $Id: Makefile,v 1.6 2004/04/18 19:22:56 stas_degteff Exp $
#
#

LIB	= libbpft.a
SRC	= addrtoname.c bpf_dump.c interfaces.c \
	util.c savestr.c setsignal.c \
	version.c globalvar.c crc.c
OBJ	= addrtoname.o bpf_dump.o interfaces.o \
	util.o savestr.o setsignal.o \
	version.o globalvar.o crc.o

CC	= gcc
FLAGS	= -g
DEFINE	= -DRETSIGTYPE=void -DRETSIGVAL=

INCLUDE	= -I../include
CFLAGS	= $(FLAGS) $(INCLUDE) $(DEFINE)
DEPFLAGS= $(INCLUDE) $(DEFINE)
ARFLAGS	= rc

$(LIB): $(OBJ)
	rm -f $(LIB)
	ar $(ARFLAGS) $(LIB) $(OBJ)
	ranlib $(LIB)

all: $(LIB)

clean:
	rm -f $(OBJ) .depend

distclean: clean
	rm -f $(LIB)

depend:
	mkdep $(DEPFLAGS) $(SRC)

