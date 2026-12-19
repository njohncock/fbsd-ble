# $Id: Makefile,v 1.8 2003/08/14 20:06:20 max Exp $

.include <src.opts.mk>

PACKAGE=	bluetooth
CONFS=		hcsecd.conf
CONFSDIR=	/etc/bluetooth
CONFSMODE_hcsecd.conf=	600
PROG=		hcsecd
MAN=		hcsecd.8 hcsecd.conf.5
SRCS=		hcsecd.c lexer.l parser.y
WARNS?=		2
CFLAGS+=	-I${.CURDIR}

LIBADD=		bluetooth

# LE pairing needs the SMP cryptography from libcrypto (design D7).
.if ${MK_OPENSSL} != "no"
SRCS+=		le.c le_keys.c le_accept.c btsm.c btsm_crypto.c
CFLAGS+=	-DHCSECD_LE -DOPENSSL_API_COMPAT=0x30000000L
LIBADD+=	crypto
.endif

HAS_TESTS=
SUBDIR.${MK_TESTS}+=	tests

.include <bsd.prog.mk>
