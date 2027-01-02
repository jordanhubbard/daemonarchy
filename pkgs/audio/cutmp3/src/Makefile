NAME=cutmp3
VERSION=4.0
PREFIX?=/usr/local
BINDIR=$(PREFIX)/bin
DATADIR=$(PREFIX)/share
MANDIR=$(PREFIX)/share/man/man1
DOCDIR=$(DATADIR)/doc/$(NAME)
CC?=cc
CFLAGS?=-Wall -Wformat-security -Wunused-result -O2
LDFLAGS?=-lm -lreadline
DESTDIR?=
DBGFLAGS=-DDEBUG -g
OBJECTS=main.o mpglib.o

.PHONY: clean debug install uninstall

all: $(NAME)
	@echo ""
	@echo "*** You need readline-devel or similar to compile $(NAME) ***"
	@echo "*** Maybe you want to try the binary on compile failures? ***"
	@echo ""

debug:
	$(CC) $(CFLAGS) $(DBGFLAGS) -DVERSION=\"$(VERSION)\" main.c mpglib.c -o $(NAME) $(LDFLAGS)

main.o: cutmp3.h Makefile mpglib.h
	$(CC) $(CFLAGS) -DVERSION=\"$(VERSION)\" -c main.c

mpglib.o: Makefile mpglib.h
	$(CC) $(CFLAGS) -c mpglib.c

$(NAME): $(OBJECTS)
	$(CC) -o $(NAME) $(OBJECTS) $(LDFLAGS)
	@echo ""

clean:
	@rm -vf *.o linenoise/*.o $(NAME)

install: $(NAME)
	@install -vd $(DESTDIR)$(BINDIR)
	@install -vd $(DESTDIR)$(MANDIR)
	@install -vd $(DESTDIR)$(DOCDIR)
	@install -m 755 $(NAME) $(DESTDIR)$(BINDIR)/$(NAME)
	@gzip -vc9 $(NAME).1 2>&1 1> $(DESTDIR)$(MANDIR)/$(NAME).1.gz | sed 's|stdout|$(DESTDIR)$(MANDIR)/$(NAME).1.gz|'
	@install -vm 644 README* USAGE $(DESTDIR)$(DOCDIR)
	@if [ ! -z "$(KDEDIR)" ]; then install -vm 644 $(NAME).desktop $(KDEDIR)/share/apps/konqueror/servicemenus; elif [ -d /usr/share/apps/konqueror/servicemenus ]; then install -vm 644 $(NAME).desktop /usr/share/apps/konqueror/servicemenus; elif [ -d /opt/kde/share/apps/konqueror/servicemenus ]; then install -vm 644 $(NAME).desktop /opt/kde/share/apps/konqueror/servicemenus; elif [ -d /opt/kde3/share/apps/konqueror/servicemenus ]; then install -vm 644 $(NAME).desktop /opt/kde3/share/apps/konqueror/servicemenus; fi

uninstall:
	@rm -rvf $(BINDIR)/$(NAME) $(MANDIR)/$(NAME).1.gz $(DOCDIR) $(KDEDIR)/share/apps/konqueror/servicemenus/$(NAME).desktop /usr/share/apps/konqueror/servicemenus/$(NAME).desktop /opt/kde3/share/apps/konqueror/servicemenus/$(NAME).desktop

prof:
	if [ ! -e "$(NAME)" ]; then gcc $(CFLAGS) $(DBGFLAGS) -pg -DVERSION=\"$(VERSION)\" main.c mpglib.c $(LDFLAGS) -o $(NAME); elif [ -e "gmon.out" ]; then gprof -c --inline-file-names $(NAME) gmon.out > gmon.txt; fi
