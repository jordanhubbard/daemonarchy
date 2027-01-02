.include "../Makefile.inc"

CFLAGS		+=-DNSIG=32 -m32
#CFLAGS		+=-Wall		# too many warnings
LDFLAGS 	=

PROG		=bcc-cc1

SRCS		=assign.c declare.c gencode.c label.c preserve.c type.c \
		 bcc-cc1.c express.c genloads.c loadexp.c scan.c \
		 exptree.c glogcode.c longop.c softop.c codefrag.c \
		 floatop.c hardop.c output.c state.c debug.c function.c \
		 input.c preproc.c table.c


BINDIR		= ${LOCALPREFIX}/lib/bcc
MANDIR		= ${LOCALPREFIX}/share/man/man

beforeinstall:
	-mkdir -p ${DESTDIR}${LOCALPREFIX}/lib/bcc

.include <bsd.prog.mk>
