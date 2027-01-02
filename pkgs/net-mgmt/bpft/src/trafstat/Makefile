#
#	Makefile for simple traffic statistics programm.
#

PROG	= trafstat
MAN	= $(PROG).1
SRC	= main.c trafstat.c
OBJ	= $(SRC:.c=.o)
LIB	= -L../lib -lbpft -lpcap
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

