#
#	Makefile for traffic collector daemon.
#
# $Id: Makefile,v 1.6 2003/10/27 13:21:41 bartosh Exp $
#
#

PROG	= trafd
MAN	= trafd.8
SRC	= main.c traffic.c
OBJ	= $(SRC:.c=.o)
LDFLAGS	= -lpcap -ll
CC	= gcc
FLAGS	= -g
DEFINE	=

INCLUDE	= -I../include
CFLAGS	= $(FLAGS) $(INCLUDE) $(DEFINE)
DEPFLAGS= $(INCLUDE) $(DEFINE)

$(PROG): $(OBJ) ../lib/libbpft.a
	$(CC) $(OBJ) ../lib/libbpft.a -o $(PROG) $(LDFLAGS)

clean:
	rm -f $(OBJ) .depend

distclean: clean
	rm -f $(PROG) $(MAN).gz

depend:
	mkdep $(DEPFLAGS) $(SRC)

