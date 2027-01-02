#	@(#)Makefile	8.1 (Berkeley) 6/5/93
# $FreeBSD: src/sbin/dumpfs/Makefile,v 1.6 2002/07/11 21:44:03 jmallett Exp $

PROG=	ufs_copy
SRCS=	ufs_copy.c cloop.c
WARNS=	0
MAN=
NO_SHARED?=      YES
LDADD=	-lufs -lz
CFLAGS+= -Wall -Wformat
BINDIR?=        /sbin
#BINDIR?=        /usr/local/sbin

.include <bsd.prog.mk>
