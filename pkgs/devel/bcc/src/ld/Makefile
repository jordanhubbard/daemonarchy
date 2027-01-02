.include "../Makefile.inc"

CFLAGS		+=-DBSD_A_OUT -DSTANDARD_GNU_A_OUT
CFLAGS		+=-Wall -m32
LDFLAGS		=

SRCS		=dumps.c io.c ld.c readobj.c table.c typeconv.c writebin.c

PROG		=ld86

BINDIR		=${LOCALPREFIX}/bin
MANDIR		=${LOCALPREFIX}/share/man/man

beforeinstall:
	-mkdir -p ${DESTDIR}${BINDIR}
	-mkdir -p ${DESTDIR}${MANDIR}1

.include <bsd.prog.mk>
