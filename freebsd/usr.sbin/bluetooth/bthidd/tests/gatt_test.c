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
 * Tests for gatt.c.  A simulated device, written here from the server's
 * side of Core v7.0, Vol 3, Part F (ATT), answers the client; its
 * database is shaped like the test mouse's (PROVENANCE.md, K11): GAP,
 * GATT, a 128-bit vendor service, HID with a long Report Map, a Report
 * with Client Characteristic Configuration and Report Reference
 * descriptors, and Battery.  Our own GAP Service is tested by sending it
 * requests directly.
 */

#include <sys/param.h>
#include <sys/endian.h>
#include <string.h>

#include <atf-c.h>

#include "gatt.h"

/* --- The simulated device --- */

struct sattr {
	uint16_t	handle;
	uint16_t	type;		/* 16-bit type, or 0: see type128 */
	uint8_t		type128[16];
	uint8_t		value[GATT_MAX_VALUE + 64];
	size_t		len;
	uint16_t	group_end;
	uint8_t		read_error;	/* answer reads with this error */
	int		writable;
};

typedef void corrupt_fn(uint8_t *pdu, size_t *len);

#define	MAXQ	64
#define	MAXA	40
#define	PDU	600

static struct {
	struct sattr	db[MAXA];
	int		n;
	uint16_t	mtu;		/* its Rx MTU; 0: not supported */
	uint16_t	att_mtu;
	int		silent;		/* never answers */
	int		send_fails;
	int		outstanding;	/* requests not yet answered */
	int		max_outstanding;
	int		requests;
	uint8_t		q[MAXQ][PDU];	/* client to device */
	size_t		qlen[MAXQ];
	int		qhead, qtail;
	int		ncfm;
	uint16_t	ntf_handle;
	size_t		ntf_len;
	int		nntf, nind;
	uint8_t		last[PDU];	/* the last PDU the client sent */
	size_t		last_len;
	int		nsent;
	corrupt_fn	*corrupt;
} S;

static const uint8_t vendor_service[16] = {
	0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08,
	0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f, 0x10
};
static const uint8_t vendor_char[16] = {
	0x99, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08,
	0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f, 0x10
};
static uint8_t report_map[100];
static uint16_t h_hid, h_hid_end, h_report_map, h_report, h_cccd, h_ref;
static uint16_t h_secret, h_battery, h_vendor;

static struct sattr *
add(uint16_t type, const void *value, size_t len)
{
	struct sattr *a;

	ATF_REQUIRE(S.n < MAXA);
	a = &S.db[S.n];
	memset(a, 0, sizeof(*a));
	a->handle = S.n + 1;
	a->type = type;
	memcpy(a->value, value, len);
	a->len = len;
	a->group_end = a->handle;
	S.n++;
	return (a);
}

static struct sattr *
service(const void *uuid, size_t len)
{

	return (add(GATT_UUID_PRIMARY_SERVICE, uuid, len));
}

/* A characteristic declaration and its value; returns the value. */
static struct sattr *
characteristic(uint8_t props, uint16_t uuid16, const uint8_t *uuid128,
    const void *value, size_t len)
{
	struct sattr *a;
	uint8_t v[19];

	v[0] = props;
	le16enc(&v[1], S.n + 2);
	if (uuid128 != NULL) {
		memcpy(&v[3], uuid128, 16);
		add(GATT_UUID_CHARACTERISTIC, v, 19);
		a = add(0, value, len);
		memcpy(a->type128, uuid128, 16);
	} else {
		le16enc(&v[3], uuid16);
		add(GATT_UUID_CHARACTERISTIC, v, 5);
		a = add(uuid16, value, len);
	}
	return (a);
}

static void
end_service(struct sattr *svc)
{

	svc->group_end = S.n;
}

static void
mouse_db(void)
{
	struct sattr *svc, *a;
	size_t i;

	memset(&S, 0, sizeof(S));
	S.mtu = 23;
	S.att_mtu = 23;

	svc = service("\x00\x18", 2);
	characteristic(GATT_PROP_READ, 0x2a00, NULL, "KM BT5.0", 8);
	characteristic(GATT_PROP_READ, 0x2a01, NULL, "\xc2\x03", 2);
	end_service(svc);

	svc = service("\x01\x18", 2);
	characteristic(GATT_PROP_INDICATE, 0x2a05, NULL, "\0\0\0\0", 4);
	add(GATT_UUID_CCC, "\0\0", 2)->writable = 1;
	end_service(svc);

	svc = service(vendor_service, 16);
	h_vendor = characteristic(GATT_PROP_READ | GATT_PROP_WRITE, 0,
	    vendor_char, "v", 1)->handle;
	S.db[h_vendor - 1].writable = 1;
	end_service(svc);

	svc = service("\x12\x18", 2);
	h_hid = svc->handle;
	for (i = 0; i < sizeof(report_map); i++)
		report_map[i] = i;
	h_report_map = characteristic(GATT_PROP_READ, 0x2a4b, NULL,
	    report_map, sizeof(report_map))->handle;
	h_report = characteristic(GATT_PROP_READ | GATT_PROP_NOTIFY, 0x2a4d,
	    NULL, "\0\0\0\0", 4)->handle;
	a = add(GATT_UUID_CCC, "\0\0", 2);
	a->writable = 1;
	h_cccd = a->handle;
	h_ref = add(0x2908, "\x01\x01", 2)->handle;	/* ID 1, Input */
	a = characteristic(GATT_PROP_READ, 0x2a4a, NULL, "\x01\x01\x00\x03",
	    4);
	a->read_error = 0x05;		/* Insufficient Authentication */
	h_secret = a->handle;
	end_service(svc);
	h_hid_end = svc->group_end;

	svc = service("\x0f\x18", 2);
	h_battery = characteristic(GATT_PROP_READ | GATT_PROP_NOTIFY, 0x2a19,
	    NULL, "\x55", 1)->handle;
	end_service(svc);
}

static struct sattr *
sfind(uint16_t h)
{

	if (h == 0 || h > S.n)
		return (NULL);
	return (&S.db[h - 1]);
}

static size_t
serr(uint8_t *r, uint8_t req, uint16_t h, uint8_t code)
{

	r[0] = 0x01;
	r[1] = req;
	le16enc(&r[2], h);
	r[4] = code;
	return (5);
}

/* The device's answer to one PDU from the client; 0 if none. */
static size_t
answer(const uint8_t *q, size_t n, uint8_t *r)
{
	struct sattr *a;
	uint16_t s, e, t, h, off;
	size_t pos, vl, l, cut;
	int i;

	switch (q[0]) {
	case 0x02:		/* Exchange MTU */
		if (S.mtu == 0)
			return (serr(r, q[0], 0, 0x06));
		r[0] = 0x03;
		le16enc(&r[1], S.mtu);
		if (le16dec(&q[1]) >= 23 && S.mtu >= 23)
			S.att_mtu = MIN(le16dec(&q[1]), S.mtu);
		return (3);
	case 0x08:		/* Read By Type */
	case 0x10:		/* Read By Group Type */
		ATF_REQUIRE_EQ(7, n);
		s = le16dec(&q[1]);
		e = le16dec(&q[3]);
		t = le16dec(&q[5]);
		if (s == 0 || s > e)
			return (serr(r, q[0], s, 0x01));
		l = q[0] == 0x10 ? 4 : 2;
		r[0] = q[0] + 1;
		pos = 2;
		vl = 0;
		for (i = 0; i < S.n; i++) {
			a = &S.db[i];
			if (a->handle < s || a->handle > e || a->type != t)
				continue;
			cut = MIN(a->len, (size_t)S.att_mtu - 2 - l);
			if (pos != 2 && cut != vl)
				break;
			vl = cut;
			if (pos + l + vl > S.att_mtu)
				break;
			le16enc(&r[pos], a->handle);
			if (l == 4)
				le16enc(&r[pos + 2], a->group_end);
			memcpy(&r[pos + l], a->value, vl);
			pos += l + vl;
		}
		if (pos == 2)
			return (serr(r, q[0], s, 0x0a));
		r[1] = l + vl;
		return (pos);
	case 0x04:		/* Find Information */
		s = le16dec(&q[1]);
		e = le16dec(&q[3]);
		if (s == 0 || s > e)
			return (serr(r, q[0], s, 0x01));
		r[0] = 0x05;
		r[1] = 0;
		pos = 2;
		for (i = 0; i < S.n; i++) {
			a = &S.db[i];
			if (a->handle < s || a->handle > e)
				continue;
			if (r[1] == 0)
				r[1] = a->type != 0 ? 1 : 2;
			if ((r[1] == 1) != (a->type != 0))
				break;
			l = r[1] == 1 ? 4 : 18;
			if (pos + l > S.att_mtu)
				break;
			le16enc(&r[pos], a->handle);
			if (r[1] == 1)
				le16enc(&r[pos + 2], a->type);
			else
				memcpy(&r[pos + 2], a->type128, 16);
			pos += l;
		}
		if (pos == 2)
			return (serr(r, q[0], s, 0x0a));
		return (pos);
	case 0x0a:		/* Read */
	case 0x0c:		/* Read Blob */
		h = le16dec(&q[1]);
		off = q[0] == 0x0c ? le16dec(&q[3]) : 0;
		if ((a = sfind(h)) == NULL)
			return (serr(r, q[0], h, 0x01));
		if (a->read_error)
			return (serr(r, q[0], h, a->read_error));
		if (off > a->len)
			return (serr(r, q[0], h, 0x07));
		r[0] = q[0] + 1;
		vl = MIN(a->len - off, (size_t)S.att_mtu - 1);
		memcpy(&r[1], a->value + off, vl);
		return (1 + vl);
	case 0x12:		/* Write */
		h = le16dec(&q[1]);
		if ((a = sfind(h)) == NULL)
			return (serr(r, q[0], h, 0x01));
		if (!a->writable)
			return (serr(r, q[0], h, 0x03));
		memcpy(a->value, &q[3], n - 3);
		a->len = n - 3;
		r[0] = 0x13;
		return (1);
	case 0x52:		/* Write Command */
		h = le16dec(&q[1]);
		if ((a = sfind(h)) != NULL && a->writable) {
			memcpy(a->value, &q[3], n - 3);
			a->len = n - 3;
		}
		return (0);
	case 0x1e:		/* Confirmation */
		S.ncfm++;
		return (0);
	default:
		return (0);
	}
}

static int
is_request(uint8_t op)
{

	switch (op) {
	case 0x02: case 0x04: case 0x06: case 0x08: case 0x0a: case 0x0c:
	case 0x0e: case 0x10: case 0x12: case 0x16: case 0x18: case 0x20:
		return (1);
	}
	return (0);
}

/* --- The client's callbacks --- */

static int
cb_send(void *arg __unused, const uint8_t *pdu, size_t len)
{

	if (S.send_fails)
		return (-1);
	ATF_REQUIRE(len <= PDU);
	ATF_REQUIRE((S.qtail + 1) % MAXQ != S.qhead);
	memcpy(S.q[S.qtail], pdu, len);
	S.qlen[S.qtail] = len;
	S.qtail = (S.qtail + 1) % MAXQ;
	if (is_request(pdu[0])) {
		S.requests++;
		if (++S.outstanding > S.max_outstanding)
			S.max_outstanding = S.outstanding;
	}
	memcpy(S.last, pdu, len);
	S.last_len = len;
	S.nsent++;
	return (0);
}

static void
cb_value(void *arg __unused, uint16_t handle, const uint8_t *v __unused,
    size_t len, int indication)
{

	if (indication) {
		S.nind++;
		return;
	}
	S.nntf++;
	S.ntf_handle = handle;
	S.ntf_len = len;
}

static const struct gatt_ops ops = { cb_send, cb_value };

/* Deliver everything in flight until quiet. */
static void
run(struct gatt_client *c)
{
	uint8_t r[PDU];
	size_t n, len;
	const uint8_t *q;

	while (S.qhead != S.qtail) {
		q = S.q[S.qhead];
		len = S.qlen[S.qhead];
		S.qhead = (S.qhead + 1) % MAXQ;
		if (S.silent)
			continue;
		n = answer(q, len, r);
		if (is_request(q[0]))
			S.outstanding--;
		if (n == 0)
			continue;
		if (S.corrupt != NULL)
			S.corrupt(r, &n);
		gatt_input(c, r, n);
	}
}

static struct gatt_client *
client(uint16_t rx_mtu)
{
	struct gatt_client *c;

	ATF_REQUIRE((c = gatt_new(&ops, NULL, rx_mtu, "host", 0x0080))
	    != NULL);
	return (c);
}

/* --- Results gathered by the procedure callbacks --- */

static struct {
	int		done, error;
	uint16_t	svc_start[16], svc_end[16];
	struct gatt_uuid svc_uuid[16];
	int		nsvc;
	uint16_t	chr_decl[16], chr_vh[16];
	uint8_t		chr_props[16];
	struct gatt_uuid chr_uuid[16];
	int		nchr;
	uint16_t	desc_h[16];
	struct gatt_uuid desc_uuid[16];
	int		ndesc;
	uint8_t		value[GATT_MAX_VALUE];
	size_t		len;
} R;

static void
on_done(void *arg __unused, int error)
{

	R.done++;
	R.error = error;
}

static void
on_service(void *arg __unused, uint16_t s, uint16_t e,
    const struct gatt_uuid *u)
{

	ATF_REQUIRE(R.nsvc < 16);
	R.svc_start[R.nsvc] = s;
	R.svc_end[R.nsvc] = e;
	R.svc_uuid[R.nsvc] = *u;
	R.nsvc++;
}

static void
on_char(void *arg __unused, uint16_t decl, uint8_t props, uint16_t vh,
    const struct gatt_uuid *u)
{

	ATF_REQUIRE(R.nchr < 16);
	R.chr_decl[R.nchr] = decl;
	R.chr_props[R.nchr] = props;
	R.chr_vh[R.nchr] = vh;
	R.chr_uuid[R.nchr] = *u;
	R.nchr++;
}

static void
on_desc(void *arg __unused, uint16_t h, const struct gatt_uuid *u)
{

	ATF_REQUIRE(R.ndesc < 16);
	R.desc_h[R.ndesc] = h;
	R.desc_uuid[R.ndesc] = *u;
	R.ndesc++;
}

static void
on_read(void *arg __unused, int error, const uint8_t *v, size_t len)
{

	R.done++;
	R.error = error;
	R.len = len;
	if (v != NULL)
		memcpy(R.value, v, len);
}

static void
reset_results(void)
{

	memset(&R, 0, sizeof(R));
}

/* --- Client tests --- */

ATF_TC_WITHOUT_HEAD(uuid);
ATF_TC_BODY(uuid, tc)
{
	struct gatt_uuid u;
	uint16_t v;

	gatt_uuid16(&u, 0x1812);
	/* 00001812-0000-1000-8000-00805F9B34FB, least significant first */
	ATF_CHECK(memcmp(u.b, "\xfb\x34\x9b\x5f\x80\x00\x00\x80"
	    "\x00\x10\x00\x00\x12\x18\x00\x00", 16) == 0);
	ATF_CHECK(gatt_uuid_is16(&u, 0x1812));
	ATF_CHECK(!gatt_uuid_is16(&u, 0x1813));
	memcpy(u.b, vendor_service, 16);
	ATF_CHECK(!gatt_uuid_get16(&u, &v));
}

ATF_TC_WITHOUT_HEAD(discover_services);
ATF_TC_BODY(discover_services, tc)
{
	struct gatt_client *c;

	mouse_db();
	reset_results();
	c = client(23);
	ATF_REQUIRE(gatt_discover_services(c, on_service, on_done, NULL) == 0);
	run(c);
	ATF_REQUIRE_EQ(1, R.done);
	ATF_CHECK_EQ(0, R.error);
	ATF_REQUIRE_EQ(5, R.nsvc);
	ATF_CHECK(gatt_uuid_is16(&R.svc_uuid[0], 0x1800));
	ATF_CHECK(gatt_uuid_is16(&R.svc_uuid[1], 0x1801));
	ATF_CHECK(memcmp(R.svc_uuid[2].b, vendor_service, 16) == 0);
	ATF_CHECK(gatt_uuid_is16(&R.svc_uuid[3], 0x1812));
	ATF_CHECK_EQ(h_hid, R.svc_start[3]);
	ATF_CHECK_EQ(h_hid_end, R.svc_end[3]);
	ATF_CHECK(gatt_uuid_is16(&R.svc_uuid[4], 0x180f));
	ATF_CHECK_EQ(1, S.max_outstanding);
	gatt_free(c);
}

/* The last service may end at 0xFFFF: no further request (Part G 4.4.1) */
ATF_TC_WITHOUT_HEAD(discover_services_last_ffff);
ATF_TC_BODY(discover_services_last_ffff, tc)
{
	struct gatt_client *c;

	mouse_db();
	reset_results();
	S.db[h_battery - 2 - 1].group_end = 0xffff;	/* Battery service */
	c = client(23);
	ATF_REQUIRE(gatt_discover_services(c, on_service, on_done, NULL) == 0);
	run(c);
	ATF_CHECK_EQ(0, R.error);
	ATF_CHECK_EQ(5, R.nsvc);
	ATF_CHECK_EQ(0xffff, R.svc_end[4]);
	/*
	 * GAP and GATT; the 128-bit vendor service alone; HID and Battery,
	 * which ends at 0xFFFF: three requests, and no fourth.
	 */
	ATF_CHECK_EQ(3, S.requests);
	gatt_free(c);
}

ATF_TC_WITHOUT_HEAD(discover_characteristics);
ATF_TC_BODY(discover_characteristics, tc)
{
	struct gatt_client *c;

	mouse_db();
	reset_results();
	c = client(23);
	ATF_REQUIRE(gatt_discover_characteristics(c, h_hid, h_hid_end,
	    on_char, on_done, NULL) == 0);
	run(c);
	ATF_REQUIRE_EQ(1, R.done);
	ATF_CHECK_EQ(0, R.error);
	ATF_REQUIRE_EQ(3, R.nchr);
	ATF_CHECK(gatt_uuid_is16(&R.chr_uuid[0], 0x2a4b));
	ATF_CHECK_EQ(h_report_map, R.chr_vh[0]);
	ATF_CHECK(gatt_uuid_is16(&R.chr_uuid[1], 0x2a4d));
	ATF_CHECK_EQ(GATT_PROP_READ | GATT_PROP_NOTIFY, R.chr_props[1]);
	ATF_CHECK_EQ(h_report, R.chr_vh[1]);
	ATF_CHECK_EQ(h_secret, R.chr_vh[2]);

	/* A 128-bit characteristic UUID */
	reset_results();
	ATF_REQUIRE(gatt_discover_characteristics(c, h_vendor - 2,
	    h_vendor, on_char, on_done, NULL) == 0);
	run(c);
	ATF_REQUIRE_EQ(1, R.nchr);
	ATF_CHECK(memcmp(R.chr_uuid[0].b, vendor_char, 16) == 0);
	ATF_CHECK_EQ(h_vendor, R.chr_vh[0]);
	gatt_free(c);
}

ATF_TC_WITHOUT_HEAD(discover_descriptors);
ATF_TC_BODY(discover_descriptors, tc)
{
	struct gatt_client *c;
	int sent;

	mouse_db();
	reset_results();
	c = client(23);
	/* The Report's descriptors: value handle + 1 to the next decl - 1 */
	ATF_REQUIRE(gatt_discover_descriptors(c, h_report + 1, h_ref,
	    on_desc, on_done, NULL) == 0);
	run(c);
	ATF_REQUIRE_EQ(1, R.done);
	ATF_CHECK_EQ(0, R.error);
	ATF_REQUIRE_EQ(2, R.ndesc);
	ATF_CHECK_EQ(h_cccd, R.desc_h[0]);
	ATF_CHECK(gatt_uuid_is16(&R.desc_uuid[0], GATT_UUID_CCC));
	ATF_CHECK_EQ(h_ref, R.desc_h[1]);
	ATF_CHECK(gatt_uuid_is16(&R.desc_uuid[1], 0x2908));

	/* No descriptors: done without a request (Part G 4.7.1) */
	reset_results();
	sent = S.nsent;
	ATF_REQUIRE(gatt_discover_descriptors(c, h_report_map + 1,
	    h_report_map, on_desc, on_done, NULL) == 0);
	ATF_CHECK_EQ(1, R.done);
	ATF_CHECK_EQ(0, R.error);
	ATF_CHECK_EQ(sent, S.nsent);
	gatt_free(c);
}

ATF_TC_WITHOUT_HEAD(read_long);
ATF_TC_BODY(read_long, tc)
{
	struct gatt_client *c;

	mouse_db();
	reset_results();
	c = client(23);
	ATF_REQUIRE(gatt_read(c, h_report_map, on_read, NULL) == 0);
	run(c);
	ATF_REQUIRE_EQ(1, R.done);
	ATF_CHECK_EQ(0, R.error);
	ATF_REQUIRE_EQ(sizeof(report_map), R.len);
	ATF_CHECK(memcmp(R.value, report_map, R.len) == 0);
	/* 100 octets at 22 per part: a Read and four Read Blobs */
	ATF_CHECK_EQ(5, S.requests);

	/* Exactly 22 octets: one empty Read Blob response ends it */
	reset_results();
	S.db[h_report_map - 1].len = 22;
	S.requests = 0;
	ATF_REQUIRE(gatt_read(c, h_report_map, on_read, NULL) == 0);
	run(c);
	ATF_CHECK_EQ(0, R.error);
	ATF_CHECK_EQ(22, R.len);
	ATF_CHECK_EQ(2, S.requests);

	/* The longest value, 512 octets (Part F 3.2.9) */
	reset_results();
	S.db[h_report_map - 1].len = GATT_MAX_VALUE;
	ATF_REQUIRE(gatt_read(c, h_report_map, on_read, NULL) == 0);
	run(c);
	ATF_CHECK_EQ(0, R.error);
	ATF_CHECK_EQ(GATT_MAX_VALUE, R.len);

	/* A server that claims more than 512 */
	reset_results();
	S.db[h_report_map - 1].len = GATT_MAX_VALUE + 40;
	ATF_REQUIRE(gatt_read(c, h_report_map, on_read, NULL) == 0);
	run(c);
	ATF_CHECK_EQ(GATT_ERR_PROTOCOL, R.error);
	gatt_free(c);
}

ATF_TC_WITHOUT_HEAD(read_errors);
ATF_TC_BODY(read_errors, tc)
{
	struct gatt_client *c;

	mouse_db();
	reset_results();
	c = client(23);
	ATF_REQUIRE(gatt_read(c, h_secret, on_read, NULL) == 0);
	run(c);
	ATF_CHECK_EQ(1, R.done);
	ATF_CHECK_EQ(0x05, R.error);	/* Insufficient Authentication */
	ATF_CHECK_EQ(0, R.len);

	reset_results();
	ATF_REQUIRE(gatt_read(c, 0x0fff, on_read, NULL) == 0);
	run(c);
	ATF_CHECK_EQ(0x01, R.error);	/* Invalid Handle */

	/* The bearer is still usable after errors (Part F 3.4.1.1) */
	reset_results();
	ATF_REQUIRE(gatt_read(c, h_battery, on_read, NULL) == 0);
	run(c);
	ATF_CHECK_EQ(0, R.error);
	ATF_CHECK_EQ(1, R.len);
	ATF_CHECK_EQ(0x55, R.value[0]);
	gatt_free(c);
}

ATF_TC_WITHOUT_HEAD(mtu_exchange);
ATF_TC_BODY(mtu_exchange, tc)
{
	struct gatt_client *c;

	/* The smaller of the two Rx MTUs */
	mouse_db();
	reset_results();
	S.mtu = 100;
	c = client(64);
	ATF_REQUIRE(gatt_exchange_mtu(c, on_done, NULL) == 0);
	run(c);
	ATF_CHECK_EQ(0, R.error);
	ATF_CHECK_EQ(64, gatt_mtu(c));
	ATF_CHECK_EQ(64, S.att_mtu);
	/* Only once per connection */
	ATF_CHECK(gatt_exchange_mtu(c, on_done, NULL) == -1);

	/* Long reads now use 63-octet parts */
	reset_results();
	S.requests = 0;
	ATF_REQUIRE(gatt_read(c, h_report_map, on_read, NULL) == 0);
	run(c);
	ATF_CHECK_EQ(sizeof(report_map), R.len);
	ATF_CHECK(memcmp(R.value, report_map, R.len) == 0);
	ATF_CHECK_EQ(2, S.requests);
	gatt_free(c);

	/* A server that does not support it: the default stays */
	mouse_db();
	reset_results();
	S.mtu = 0;
	c = client(64);
	ATF_REQUIRE(gatt_exchange_mtu(c, on_done, NULL) == 0);
	run(c);
	ATF_CHECK_EQ(1, R.done);
	ATF_CHECK_EQ(0, R.error);
	ATF_CHECK_EQ(GATT_DEFAULT_MTU, gatt_mtu(c));
	gatt_free(c);

	/* An invalid server MTU below the default changes nothing */
	mouse_db();
	reset_results();
	S.mtu = 20;
	c = client(64);
	ATF_REQUIRE(gatt_exchange_mtu(c, on_done, NULL) == 0);
	run(c);
	ATF_CHECK_EQ(GATT_DEFAULT_MTU, gatt_mtu(c));
	gatt_free(c);
}

ATF_TC_WITHOUT_HEAD(write_cccd);
ATF_TC_BODY(write_cccd, tc)
{
	struct gatt_client *c;
	uint8_t v[2];

	mouse_db();
	reset_results();
	c = client(23);
	le16enc(v, GATT_CCC_NOTIFY);
	ATF_REQUIRE(gatt_write(c, h_cccd, v, 2, on_done, NULL) == 0);
	run(c);
	ATF_CHECK_EQ(1, R.done);
	ATF_CHECK_EQ(0, R.error);
	ATF_CHECK_EQ(2, S.db[h_cccd - 1].len);
	ATF_CHECK_EQ(GATT_CCC_NOTIFY, le16dec(S.db[h_cccd - 1].value));

	/* A read-only attribute */
	reset_results();
	ATF_REQUIRE(gatt_write(c, h_battery, v, 2, on_done, NULL) == 0);
	run(c);
	ATF_CHECK_EQ(0x03, R.error);	/* Write Not Permitted */

	/* Too long for the MTU */
	ATF_CHECK(gatt_write(c, h_cccd, report_map, 21, on_done, NULL)
	    == -1);

	/* Write Without Response */
	ATF_REQUIRE(gatt_write_cmd(c, h_vendor, (const uint8_t *)"abc", 3)
	    == 0);
	run(c);
	ATF_CHECK_EQ(3, S.db[h_vendor - 1].len);
	ATF_CHECK(memcmp(S.db[h_vendor - 1].value, "abc", 3) == 0);
	gatt_free(c);
}

ATF_TC_WITHOUT_HEAD(notifications);
ATF_TC_BODY(notifications, tc)
{
	struct gatt_client *c;
	uint8_t p[8];

	mouse_db();
	c = client(23);
	p[0] = 0x1b;
	le16enc(&p[1], h_report);
	memcpy(&p[3], "\x01\x02\x03\x04\x05", 5);
	gatt_input(c, p, 8);
	ATF_CHECK_EQ(1, S.nntf);
	ATF_CHECK_EQ(h_report, S.ntf_handle);
	ATF_CHECK_EQ(5, S.ntf_len);
	ATF_CHECK_EQ(0, S.nsent);	/* nothing answers a notification */

	/* Handle 0 is invalid: ignored (Part F 3.4.7.1) */
	le16enc(&p[1], 0);
	gatt_input(c, p, 8);
	ATF_CHECK_EQ(1, S.nntf);

	/* Indications are confirmed, valid or not (Part F 3.4.7.2) */
	p[0] = 0x1d;
	le16enc(&p[1], 7);
	gatt_input(c, p, 7);
	ATF_CHECK_EQ(1, S.nind);
	ATF_CHECK_EQ(1, S.last_len);
	ATF_CHECK_EQ(0x1e, S.last[0]);
	le16enc(&p[1], 0);
	gatt_input(c, p, 3);
	ATF_CHECK_EQ(1, S.nind);
	ATF_CHECK_EQ(2, S.nsent);
	gatt_free(c);
}

/* Several procedures at once go one request at a time. */
static int chained;

static void
on_done_chain(void *arg, int error)
{
	struct gatt_client *c = arg;

	ATF_CHECK_EQ(0, error);
	chained++;
	/* start another procedure from a callback */
	if (chained == 1)
		ATF_CHECK(gatt_read(c, h_battery, on_read, NULL) == 0);
}

ATF_TC_WITHOUT_HEAD(queueing);
ATF_TC_BODY(queueing, tc)
{
	struct gatt_client *c;

	mouse_db();
	reset_results();
	chained = 0;
	c = client(23);
	ATF_REQUIRE(gatt_discover_services(c, on_service, on_done_chain, c)
	    == 0);
	ATF_REQUIRE(gatt_discover_characteristics(c, 1, 0xffff, on_char,
	    on_done_chain, c) == 0);
	ATF_REQUIRE(gatt_read(c, h_report_map, on_read, NULL) == 0);
	ATF_CHECK_EQ(1, S.outstanding);
	run(c);
	ATF_CHECK_EQ(2, chained);
	ATF_CHECK_EQ(5, R.nsvc);
	ATF_CHECK(R.nchr >= 8);
	ATF_CHECK_EQ(2, R.done);	/* the Report Map and the battery */
	ATF_CHECK_EQ(1, R.len);		/* the battery came last */
	ATF_CHECK_EQ(1, S.max_outstanding);
	gatt_free(c);
}

ATF_TC_WITHOUT_HEAD(timeout);
ATF_TC_BODY(timeout, tc)
{
	struct gatt_client *c;
	time_t d;
	int sent;

	mouse_db();
	reset_results();
	S.silent = 1;
	c = client(23);
	ATF_CHECK_EQ(0, gatt_deadline(c));
	ATF_REQUIRE(gatt_read(c, h_battery, on_read, NULL) == 0);
	ATF_REQUIRE(gatt_discover_services(c, on_service, on_done, NULL) == 0);
	run(c);
	d = gatt_deadline(c);
	ATF_CHECK(d != 0);
	ATF_CHECK_EQ(0, R.done);
	gatt_timeout(c);
	/* Both procedures fail; the bearer is dead (Part F 3.3.3) */
	ATF_CHECK_EQ(2, R.done);
	ATF_CHECK_EQ(GATT_ERR_TIMEOUT, R.error);
	ATF_CHECK(gatt_dead(c));
	ATF_CHECK_EQ(0, gatt_deadline(c));
	sent = S.nsent;
	ATF_CHECK(gatt_read(c, h_battery, on_read, NULL) == -1);
	ATF_CHECK(gatt_write_cmd(c, h_vendor, (const uint8_t *)"a", 1) == -1);
	/* Not even indications are confirmed now */
	gatt_input(c, (const uint8_t *)"\x1d\x07\x00", 3);
	ATF_CHECK_EQ(sent, S.nsent);
	gatt_free(c);
}

ATF_TC_WITHOUT_HEAD(send_failure);
ATF_TC_BODY(send_failure, tc)
{
	struct gatt_client *c;

	mouse_db();
	reset_results();
	S.send_fails = 1;
	c = client(23);
	ATF_REQUIRE(gatt_read(c, h_battery, on_read, NULL) == 0);
	ATF_CHECK_EQ(1, R.done);
	ATF_CHECK_EQ(GATT_ERR_CLOSED, R.error);
	ATF_CHECK(gatt_dead(c));
	gatt_free(c);
}

/* Corrupted responses */
static void
bad_length_field(uint8_t *p, size_t *n __unused)
{

	if (p[0] == 0x11)
		p[1] = 5;		/* not 6 or 20 */
}

static void
backwards_handles(uint8_t *p, size_t *n)
{

	if (p[0] == 0x11 && *n >= 14)
		le16enc(&p[8], 1);	/* second service before the first */
}

static void
wrong_opcode(uint8_t *p, size_t *n __unused)
{

	if (p[0] == 0x0b)
		p[0] = 0x0d;
}

static void
out_of_range(uint8_t *p, size_t *n __unused)
{

	if (p[0] == 0x09)
		le16enc(&p[2], 0x0fff);	/* beyond the requested range */
}

static void
check_protocol_error(corrupt_fn *fn, int what)
{
	struct gatt_client *c;

	mouse_db();
	reset_results();
	S.corrupt = fn;
	c = client(23);
	if (what == 0)
		ATF_REQUIRE(gatt_discover_services(c, on_service, on_done,
		    NULL) == 0);
	else if (what == 1)
		ATF_REQUIRE(gatt_read(c, h_battery, on_read, NULL) == 0);
	else
		ATF_REQUIRE(gatt_discover_characteristics(c, h_hid,
		    h_hid_end, on_char, on_done, NULL) == 0);
	run(c);
	ATF_CHECK_EQ(1, R.done);
	ATF_CHECK_EQ(GATT_ERR_PROTOCOL, R.error);
	ATF_CHECK(!gatt_dead(c));
	gatt_free(c);
}

ATF_TC_WITHOUT_HEAD(bad_responses);
ATF_TC_BODY(bad_responses, tc)
{

	check_protocol_error(bad_length_field, 0);
	check_protocol_error(backwards_handles, 0);
	check_protocol_error(wrong_opcode, 1);
	check_protocol_error(out_of_range, 2);
}

ATF_TC_WITHOUT_HEAD(unexpected_response);
ATF_TC_BODY(unexpected_response, tc)
{
	struct gatt_client *c;

	mouse_db();
	reset_results();
	c = client(23);
	/* A response with nothing asked is ignored */
	gatt_input(c, (const uint8_t *)"\x0b\x55", 2);
	ATF_CHECK_EQ(0, S.nsent);
	ATF_CHECK(!gatt_dead(c));
	gatt_free(c);
}

/* --- Our GAP Service (Vol 3, Part C, Section 12) --- */

static struct gatt_client *
server(const char *name)
{
	struct gatt_client *c;

	memset(&S, 0, sizeof(S));
	ATF_REQUIRE((c = gatt_new(&ops, NULL, 64, name, 0x0080)) != NULL);
	return (c);
}

static void
request(struct gatt_client *c, const char *pdu, size_t n)
{

	S.nsent = 0;
	S.last_len = 0;
	gatt_input(c, (const uint8_t *)pdu, n);
}

static void
check_error(uint8_t req, uint16_t handle, uint8_t code)
{

	ATF_REQUIRE_EQ(1, S.nsent);
	ATF_REQUIRE_EQ(5, S.last_len);
	ATF_CHECK_EQ(0x01, S.last[0]);
	ATF_CHECK_EQ(req, S.last[1]);
	ATF_CHECK_EQ(handle, le16dec(&S.last[2]));
	ATF_CHECK_EQ(code, S.last[4]);
}

ATF_TC_WITHOUT_HEAD(gap_server);
ATF_TC_BODY(gap_server, tc)
{
	struct gatt_client *c;

	c = server("FreeBSD host");

	/* Find Information over everything: five 16-bit types */
	request(c, "\x04\x01\x00\xff\xff", 5);
	ATF_REQUIRE_EQ(2 + 5 * 4, S.last_len);
	ATF_CHECK(memcmp(S.last, "\x05\x01"
	    "\x01\x00\x00\x28" "\x02\x00\x03\x28" "\x03\x00\x00\x2a"
	    "\x04\x00\x03\x28" "\x05\x00\x01\x2a", 22) == 0);

	/* Primary services: GAP, handles 1-5 */
	request(c, "\x10\x01\x00\xff\xff\x00\x28", 7);
	ATF_REQUIRE_EQ(8, S.last_len);
	ATF_CHECK(memcmp(S.last, "\x11\x06\x01\x00\x05\x00\x00\x18", 8)
	    == 0);
	request(c, "\x10\x06\x00\xff\xff\x00\x28", 7);
	check_error(0x10, 6, 0x0a);	/* Attribute Not Found */

	/* Characteristics, as Read By Type: two declarations */
	request(c, "\x08\x01\x00\x05\x00\x03\x28", 7);
	ATF_REQUIRE_EQ(2 + 2 * 7, S.last_len);
	ATF_CHECK(memcmp(S.last, "\x09\x07"
	    "\x02\x00\x02\x03\x00\x00\x2a"
	    "\x04\x00\x02\x05\x00\x01\x2a", 16) == 0);

	/* The same type given as a 128-bit UUID */
	request(c, "\x08\x01\x00\x05\x00"
	    "\xfb\x34\x9b\x5f\x80\x00\x00\x80\x00\x10\x00\x00\x03\x28\x00\x00",
	    21);
	ATF_CHECK_EQ(16, S.last_len);

	/* Device Name, then Appearance */
	request(c, "\x0a\x03\x00", 3);
	ATF_REQUIRE_EQ(1 + 12, S.last_len);
	ATF_CHECK(memcmp(S.last, "\x0b" "FreeBSD host", 13) == 0);
	request(c, "\x0a\x05\x00", 3);
	ATF_CHECK(S.last_len == 3 && memcmp(S.last, "\x0b\x80\x00", 3) == 0);

	/* Find By Type Value: where is the GAP Service? */
	request(c, "\x06\x01\x00\xff\xff\x00\x28\x00\x18", 9);
	ATF_CHECK(S.last_len == 5 &&
	    memcmp(S.last, "\x07\x01\x00\x05\x00", 5) == 0);

	/* Errors (Part F 3.4) */
	request(c, "\x0a\x09\x00", 3);
	check_error(0x0a, 9, 0x01);	/* Invalid Handle */
	request(c, "\x04\x05\x00\x01\x00", 5);
	check_error(0x04, 5, 0x01);	/* start > end */
	request(c, "\x0a\x03", 2);
	check_error(0x0a, 0, 0x04);	/* Invalid PDU */
	request(c, "\x10\x01\x00\xff\xff\x03\x28", 7);
	check_error(0x10, 1, 0x10);	/* Unsupported Group Type */
	request(c, "\x12\x03\x00\x41", 4);
	check_error(0x12, 0, 0x06);	/* Write: Request Not Supported */
	request(c, "\x0c\x03\x00\x20\x00", 5);
	check_error(0x0c, 3, 0x07);	/* Invalid Offset */

	/* Commands we do not support are ignored */
	request(c, "\x52\x03\x00\x41", 4);
	ATF_CHECK_EQ(0, S.nsent);
	gatt_free(c);
}

ATF_TC_WITHOUT_HEAD(gap_server_long_name);
ATF_TC_BODY(gap_server_long_name, tc)
{
	struct gatt_client *c;
	char name[300];

	memset(name, 'n', sizeof(name) - 1);
	name[sizeof(name) - 1] = '\0';
	c = server(name);
	/* At most 248 octets (Part C 12.1); 22 per part at the default */
	request(c, "\x0a\x03\x00", 3);
	ATF_CHECK_EQ(23, S.last_len);
	request(c, "\x0c\x03\x00\xf0\x00", 5);	/* offset 240 */
	ATF_CHECK_EQ(1 + 8, S.last_len);
	request(c, "\x0c\x03\x00\xf8\x00", 5);	/* offset 248: empty */
	ATF_CHECK_EQ(1, S.last_len);
	gatt_free(c);
}

ATF_TC_WITHOUT_HEAD(gap_server_mtu);
ATF_TC_BODY(gap_server_mtu, tc)
{
	struct gatt_client *c;

	c = server("h");
	/* The device asks: we answer with our Rx MTU, then use the minimum */
	request(c, "\x02\x30\x00", 3);
	ATF_CHECK(S.last_len == 3 && memcmp(S.last, "\x03\x40\x00", 3) == 0);
	ATF_CHECK_EQ(0x30, gatt_mtu(c));
	gatt_free(c);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, uuid);
	ATF_TP_ADD_TC(tp, discover_services);
	ATF_TP_ADD_TC(tp, discover_services_last_ffff);
	ATF_TP_ADD_TC(tp, discover_characteristics);
	ATF_TP_ADD_TC(tp, discover_descriptors);
	ATF_TP_ADD_TC(tp, read_long);
	ATF_TP_ADD_TC(tp, read_errors);
	ATF_TP_ADD_TC(tp, mtu_exchange);
	ATF_TP_ADD_TC(tp, write_cccd);
	ATF_TP_ADD_TC(tp, notifications);
	ATF_TP_ADD_TC(tp, queueing);
	ATF_TP_ADD_TC(tp, timeout);
	ATF_TP_ADD_TC(tp, send_failure);
	ATF_TP_ADD_TC(tp, bad_responses);
	ATF_TP_ADD_TC(tp, unexpected_response);
	ATF_TP_ADD_TC(tp, gap_server);
	ATF_TP_ADD_TC(tp, gap_server_long_name);
	ATF_TP_ADD_TC(tp, gap_server_mtu);

	return (atf_no_error());
}
