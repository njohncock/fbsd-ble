PROG=		gattprobe
SRCS=		gattprobe.c gatt.c
MAN=
WARNS?=		6

BTHIDD=		${.CURDIR}/../../freebsd/usr.sbin/bluetooth/bthidd
.PATH:		${BTHIDD}
CFLAGS+=	-I${BTHIDD}

LIBADD=		bluetooth

.include <bsd.prog.mk>
