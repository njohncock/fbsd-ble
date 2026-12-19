.include <src.opts.mk>

.PATH:	${.CURDIR:H}

.if ${MK_OPENSSL} != "no"
ATF_TESTS_C=	lesm_crypto_test
SRCS.lesm_crypto_test=	lesm_crypto_test.c lesm_crypto.c
CFLAGS+=	-I${.CURDIR:H} -DOPENSSL_API_COMPAT=0x30000000L
LIBADD+=	crypto
.endif

WARNS?=		6

.include <bsd.test.mk>
