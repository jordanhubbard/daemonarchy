SHELL = /bin/sh
DESTDIR = 
MANUAL = ${PREFIX}/share/man/man1/kbanner.1
OBJ = kbanner.o font1.o font2.o font3.o

.SUFFIXES: .c .o

.c.o:
	${CC} -c $(CFLAGS) $<

kbanner: $(OBJ)
	${CC} $(OBJ) -o kbanner
	strip kbanner

clean:
	rm -f *.o core

install: kbanner
	${BSD_INSTALL_PROGRAM} kbanner $(DESTDIR)/$(PREFIX)/bin
	${BSD_INSTALL_MAN} kbanner.1 $(DESTDIR)$(MANUAL)
