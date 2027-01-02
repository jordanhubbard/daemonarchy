# Makefile of LUNAR

CFLAGS+= -DBITMAPFILE=\"$(BITMAPFILE)\"

BITMAPFILE= $(PREFIX)/share/chinese/lunar.bitmap

lunar:	lunar.o
	cc -o lunar lunar.o

clean:
	rm *.o core

