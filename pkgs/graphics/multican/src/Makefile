VERSION=0.0.5
WARNINGS=-Wall -Wshadow -Wcast-align -Winline -Wextra -Wmissing-noreturn
#CFLAGS+=-O3 -march=pentium4 -mtune=pentium4 -msse -mmmx -fomit-frame-pointer -ffast-math -funroll-loops -fvariable-expansion-in-unroller
CFLAGS+=`getconf LFS_CFLAGS` -D_FORTIFY_SOURCE=2 -I.
#CFLAGS+=-ggdb3 $(WARNINGS)
#CFLAGS+=-O2 $(WARNINGS)
LIBS+=-lusb
NAME=multican
HEADERS=usbio.h canonio.h
LIBFILES=usbio.c canonio.c
CFILES=$(NAME).c $(LIBFILES)
DOCFILES=TODO README ChangeLog COPYING
OTHERFILES=Makefile $(DOCFILES)
SOURCES= $(HEADERS) $(CFILES) $(OTHERFILES)
EXECUTE=./$(NAME)
LIBOBJECTS=usbio.o canonio.o
OBJECTS=$(NAME).o $(LIBOBJECTS)
BINDIR?=/usr/local/bin

all: $(NAME)

$(NAME): $(SOURCES) $(OBJECTS)
	$(CC) $(CFLAGS) $(LDFLAGS) $(OBJECTS) $(LIBS) -o $(NAME)
	$(CC) -shared -Wl,-soname,lib$(NAME).so.0,-hash-style=both -o lib$(NAME).so.0 $(LIBOBJECTS) -lc

clean:
	rm -f *.o *.so.* $(NAME)

distclean: clean
	rm -f *~ $(NAME)-$(VERSION).tar.gz

dist:
	LANG=C
	rm -rf $(NAME)-$(VERSION)
	mkdir $(NAME)-$(VERSION)
	cp $(SOURCES) $(NAME)-$(VERSION)
	tar fcz $(NAME)-$(VERSION).tar.gz $(NAME)-$(VERSION)
	rm -rf $(NAME)-$(VERSION)

ddd: $(NAME)
	ddd --args $(EXECUTE)

gdb: $(NAME)
	gdb --args $(EXECUTE)

time: $(NAME)
	time $(EXECUTE)

valgrind: $(NAME)
	valgrind -v --tool=memcheck --leak-check=yes $(EXECUTE)

install: $(NAME)
	install -d $(DESTDIR)$(BINDIR)
	install -m 755 ./$(NAME) $(DESTDIR)$(BINDIR)/
