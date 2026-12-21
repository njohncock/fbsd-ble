
.PATH:	${.CURDIR:H}

ATF_TESTS_C=	gatt_test
SRCS.gatt_test=	gatt_test.c simdev.c gatt.c
ATF_TESTS_C+=	hogp_test
SRCS.hogp_test=	hogp_test.c simdev.c gatt.c hogp.c
ATF_TESTS_C+=	config_test
SRCS.config_test=	config_test.c lexer.l parser.y
LIBADD.config_test=	bluetooth usbhid
CFLAGS+=	-I${.CURDIR:H}
# parser.y logs to stderr, as in bthidcontrol, not to the system log
CFLAGS+=	-DBTHIDCONTROL=1
WARNS?=		6
# yacc's own variables, as in ../Makefile
NO_WMISSING_VARIABLE_DECLARATIONS=

.include <bsd.test.mk>
