# $Id: Makefile,v 1.6 2006/09/07 21:36:55 max Exp $

.include <src.opts.mk>

PACKAGE=	bluetooth
PROG=		bthidd
MAN=		bthidd.8
#		bthidd.conf.5
SRCS=		bthidd.c btuinput.c client.c hid.c kbd.c lexer.l parser.y \
		server.c session.c gatt.c hogp.c le_session.c

CFLAGS+=	-I${.CURDIR}

LIBADD+=	bluetooth usbhid util

NO_WMISSING_VARIABLE_DECLARATIONS=

HAS_TESTS=
SUBDIR.${MK_TESTS}+=	tests

.include <bsd.prog.mk>
