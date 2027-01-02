#
#	Makefile for traffic statistics daemon.
#

PROG	= trafstatd
MAN	= $(PROG).8
SRC	= trafstatd.c
OBJ	= $(SRC:.c=.o)
LIB	= -L../lib -lbpft
CC	= gcc
FLAGS	= -g
DEFINE	=

INCLUDE	= -I../include
CFLAGS	= $(FLAGS) $(INCLUDE) $(DEFINE)
DEPFLAGS= $(INCLUDE) $(DEFINE)

$(PROG): $(OBJ) ../lib/libbpft.a
	$(CC) $(OBJ) $(LIB) -o $(PROG)

clean:
	rm -f $(OBJ) .depend

distclean: clean
	rm -f $(PROG) $(MAN).gz

depend:
	mkdep $(DEPFLAGS) $(SRC)

