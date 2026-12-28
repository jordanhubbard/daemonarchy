
VERSION=1.4
BINPREFIX=/usr/local/bin
CC=g++ -O3
#CC=cc -O3

mbox2mdir: mbox2mdir.cpp
	$(CC) mbox2mdir.cpp -o mbox2mdir 
	#-save-temps

install: mbox2mdir
	#cp mbox2mdir /usr/local/bin
	install -s --mode=775 mbox2mdir $(BINPREFIX)/mbox2mdir

uninstall:
	rm $(BINPREFIX)/mbox2mdir

clean:
	rm mbox2mdir



sg: mbox2mdir
	cp mbox2mdir /ser/bin/mbox2mdir
	/ser/bin-ln

all: build sg

test: mbox2mdir
	rm -f ./maildir/mbox2mdir*
	./mbox2mdir Mailbox maildir
	


sourcedistr:
	mkdir -p mbox2mdir-$(VERSION)
	cp --reply=yes mbox2mdir.cpp COPYING Makefile mbox2mdir-$(VERSION).spec    mbox2mdir-$(VERSION)
	tar -cvjf mbox2mdir-$(VERSION).tar.bz2 mbox2mdir-$(VERSION)

sgrpm: sourcedistr
	cp --reply=yes mbox2mdir-$(VERSION).tar.bz2 $(HOME)/rpm/SOURCES/
	rpmbuild --ba mbox2mdir-$(VERSION).spec

zipwin: mbox2mdir.exe
	zip -9 mbox2mdir-win32-$(VERSION).zip mbox2mdir.exe
	

sgwin: mbox2mdir.cpp
	mingw g++ mbox2mdir.cpp -o mbox2mdir.exe -O3 -D USE_MINGW
	mingw strip -s mbox2mdir.exe
	
	
	

