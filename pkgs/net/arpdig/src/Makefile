# $Id: Makefile,v 1.6 2006/05/06 08:42:42 marck Exp $

PROG=	arpdig
SRCS=	arpdig.c doarp.c
LDADD=	-lpcap

WARNS?=	3

# is it correct?
PREFIX?=	/usr/local
BINDIR?=	${PREFIX}/bin
MANDIR?=	$(PREFIX)/man/man


.include <bsd.prog.mk>
