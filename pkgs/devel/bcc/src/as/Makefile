.include "../Makefile.inc"
.PATH:	../ld

CFLAGS		+=-Wall -m32
LDFLAGS		=

SRCS		=as.c assemble.c error.c express.c \
		 genbin.c genlist.c genobj.c gensym.c \
		 macro.c mops.c pops.c readsrc.c \
		 scan.c table.c typeconv.c

PROG		=as86

BINDIR		= ${LOCALPREFIX}/bin
MANDIR		= ${LOCALPREFIX}/share/man/man


.include <bsd.prog.mk>
