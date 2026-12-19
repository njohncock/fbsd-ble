
.PATH:	${.CURDIR:H}

ATF_TESTS_C=	gatt_test
SRCS.gatt_test=	gatt_test.c simdev.c gatt.c
ATF_TESTS_C+=	hogp_test
SRCS.hogp_test=	hogp_test.c simdev.c gatt.c hogp.c
CFLAGS+=	-I${.CURDIR:H}
WARNS?=		6

.include <bsd.test.mk>
