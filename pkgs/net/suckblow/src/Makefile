# $Id: Makefile,v 1.2 2000/06/29 00:12:06 archie Exp $

PROG=		suck
PREFIX?=	/usr/local
BINDIR=		${PREFIX}/bin
MANDIR=		${PREFIX}/man/man
SRCS=		main.c
COPTS+=		-Wall -Wstrict-prototypes

LINKS=		${BINDIR}/suck ${BINDIR}/blow
MAN1=		suck.1
MLINKS+=	suck.1 blow.1

# Debug
#COPTS+=		-g
#STRIP=

.include <bsd.prog.mk>
