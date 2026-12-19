.include <src.opts.mk>

.PATH:	${.CURDIR:H}

.if ${MK_OPENSSL} != "no"
ATF_TESTS_C=	smp_crypto_test
SRCS.smp_crypto_test=	smp_crypto_test.c smp_crypto.c
CFLAGS+=	-I${.CURDIR:H} -DOPENSSL_API_COMPAT=0x30000000L
LIBADD+=	crypto
.endif

WARNS?=		6

.include <bsd.test.mk>
