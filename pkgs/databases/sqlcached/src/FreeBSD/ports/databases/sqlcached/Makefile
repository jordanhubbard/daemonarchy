# New ports collection makefile for:  sqlcached
# Date created:        3 January 2007
# Whom:                ivoras
#
# $FreeBSD$
#

PORTNAME=		sqlcached
PORTVERSION=		r5
CATEGORIES=		databases net
MASTER_SITES=		${MASTER_SITE_SOURCEFORGE}
MASTER_SITE_SUBDIR=	${PORTNAME}
EXTRACT_SUFX=		.tgz

MAINTAINER=		ivoras@FreeBSD.org
COMMENT=		A cache daemon using SQL for data manipulation

LIB_DEPENDS=		sqlite.2:${PORTSDIR}/databases/sqlite2

WRKSRC=			work/sqlcached

MAN1=          		sqlcached.1

.include <bsd.port.mk>
