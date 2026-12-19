.include <src.opts.mk>

.PATH:	${.CURDIR:H}

.if ${MK_OPENSSL} != "no"
ATF_TESTS_C=	btsm_crypto_test
SRCS.btsm_crypto_test=	btsm_crypto_test.c btsm_crypto.c
ATF_TESTS_C+=	btsm_test
SRCS.btsm_test=	btsm_test.c btsm.c btsm_crypto.c
CFLAGS+=	-I${.CURDIR:H} -DOPENSSL_API_COMPAT=0x30000000L
LIBADD+=	crypto
.endif

WARNS?=		6

.include <bsd.test.mk>
