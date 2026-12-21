/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The fbsd-ble authors
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * Tests for re-reading the configuration file (parser.y), as bthidd does
 * on SIGHUP: the entries in use are kept if the new file is bad, and the
 * previous ones can be compared with the new until they are freed.
 */

#include <sys/param.h>
#include <sys/queue.h>
#define L2CAP_SOCKET_CHECKED
#include <bluetooth.h>
#include <stdio.h>
#include <string.h>
#include <usbhid.h>

#include <atf-c.h>

#include "bthid_config.h"

#define	KEYBOARD_MAP \
	"0x05 0x01 0x09 0x06 0xa1 0x01 0x05 0x07 0x19 0xe0 0x29 0xe7 " \
	"0x15 0x00 0x25 0x01 0x75 0x01 0x95 0x08 0x81 0x02 0xc0"

#define	ENTRY(addr, vendor) \
	"device {\n" \
	"	bdaddr " addr ";\n" \
	"	name \"Test\";\n" \
	"	vendor_id " vendor ";\n" \
	"	product_id 0x0001;\n" \
	"	version 0x0001;\n" \
	"	transport le;\n" \
	"	address_type random;\n" \
	"	reconnect_initiate false;\n" \
	"	battery_power true;\n" \
	"	normally_connectable true;\n" \
	"	hid_descriptor { " KEYBOARD_MAP " };\n" \
	"}\n"

#define	A	"aa:00:00:00:00:01"
#define	B	"aa:00:00:00:00:02"
#define	C	"aa:00:00:00:00:03"

static void
write_config(const char *text)
{
	FILE	*f;

	ATF_REQUIRE((f = fopen("bthidd.conf", "w")) != NULL);
	ATF_REQUIRE(fputs(text, f) >= 0);
	ATF_REQUIRE(fclose(f) == 0);
}

static void
setup(const char *text)
{

	config_file = "bthidd.conf";
	hids_file = "bthidd.hids";	/* missing: every device is new */
	write_config(text);
	ATF_REQUIRE(read_config_file() == 0);
}

static hid_device_p
device(const char *addr)
{
	bdaddr_t	ba;

	ATF_REQUIRE(bt_aton(addr, &ba));
	return (get_hid_device(&ba));
}

static hid_device_p
old_device(const char *addr)
{
	bdaddr_t	ba;

	ATF_REQUIRE(bt_aton(addr, &ba));
	return (get_old_hid_device(&ba));
}

ATF_TC_WITHOUT_HEAD(reread_added_removed);
ATF_TC_BODY(reread_added_removed, tc)
{

	setup(ENTRY(A, "0x046d") ENTRY(B, "0x046d"));
	ATF_REQUIRE(device(A) != NULL && device(B) != NULL);

	write_config(ENTRY(A, "0x046d") ENTRY(C, "0x046d"));
	ATF_REQUIRE(reread_config_file() == 0);

	ATF_CHECK(device(A) != NULL);
	ATF_CHECK(device(B) == NULL);
	ATF_CHECK(device(C) != NULL);
	ATF_CHECK(old_device(B) != NULL);
	ATF_CHECK(old_device(C) == NULL);
	ATF_CHECK(same_hid_device(device(A), old_device(A)));

	free_old_config();
	ATF_CHECK(old_device(A) == NULL && old_device(B) == NULL);
	clean_config();
}

ATF_TC_WITHOUT_HEAD(reread_changed);
ATF_TC_BODY(reread_changed, tc)
{

	setup(ENTRY(A, "0x046d"));
	write_config(ENTRY(A, "0x1235"));
	ATF_REQUIRE(reread_config_file() == 0);

	ATF_CHECK(device(A) != NULL && old_device(A) != NULL);
	ATF_CHECK(!same_hid_device(device(A), old_device(A)));
	ATF_CHECK(!same_hid_device(device(A), NULL));

	free_old_config();
	clean_config();
}

ATF_TC_WITHOUT_HEAD(reread_error_keeps);
ATF_TC_BODY(reread_error_keeps, tc)
{

	setup(ENTRY(A, "0x046d") ENTRY(B, "0x046d"));

	/* C is read before the error: it must not be kept either */
	write_config(ENTRY(C, "0x046d") "device { bdaddr " A "; nonsense; }\n");
	ATF_REQUIRE(reread_config_file() < 0);

	ATF_CHECK(device(A) != NULL && device(B) != NULL);
	ATF_CHECK(device(C) == NULL);
	ATF_CHECK(old_device(A) == NULL);

	/* And again, after the scanner stopped in the middle of a file */
	write_config(ENTRY(A, "0x046d") ENTRY(C, "0x046d"));
	ATF_REQUIRE(reread_config_file() == 0);
	ATF_CHECK(device(B) == NULL && device(C) != NULL);

	free_old_config();
	clean_config();
}

ATF_TC_WITHOUT_HEAD(read_error_fails);
ATF_TC_BODY(read_error_fails, tc)
{

	config_file = "bthidd.conf";
	hids_file = "bthidd.hids";
	write_config(ENTRY(A, "0x046d") "device { bdaddr " B "; nonsense; }\n");
	ATF_CHECK(read_config_file() < 0);

	/* The next read starts afresh */
	write_config(ENTRY(B, "0x046d"));
	ATF_REQUIRE(read_config_file() == 0);
	ATF_CHECK(device(B) != NULL);

	clean_config();
}

ATF_TC_WITHOUT_HEAD(reread_missing_keeps);
ATF_TC_BODY(reread_missing_keeps, tc)
{

	setup(ENTRY(A, "0x046d"));
	ATF_REQUIRE(unlink("bthidd.conf") == 0);
	ATF_REQUIRE(reread_config_file() < 0);
	ATF_CHECK(device(A) != NULL);

	clean_config();
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, reread_added_removed);
	ATF_TP_ADD_TC(tp, reread_changed);
	ATF_TP_ADD_TC(tp, reread_error_keeps);
	ATF_TP_ADD_TC(tp, read_error_fails);
	ATF_TP_ADD_TC(tp, reread_missing_keeps);

	return (atf_no_error());
}
