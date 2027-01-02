#
# Makefile for sted v.0.2.1, Simple (or Stupid) Text Editor 
# by Linus Åkerlund.
#


#Compiler, change if you're using some other compiler
CC = gcc

#Compiler and linker options
C_OPTS = -Wall -O2 
L_OPTS = -lncurses  

#Install directory
INSTDIR = /usr/local

all:	sted

clean:
	rm -f *.o
	rm -f sted

sted:	sted.o
	$(CC) $(C_OPTS) -o sted sted.o $(L_OPTS)
	strip sted

sted.o:	sted.c 
	$(CC) $(C_OPTS) -c sted.c

install: 
	cp -f sted $(INSTDIR)/bin/sted
	cp -f sted.1 $(INSTDIR)/man/man1/sted.1
