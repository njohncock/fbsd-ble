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
 * The simulated device of simdev.h.
 */

#include <sys/param.h>
#include <sys/endian.h>
#include <string.h>

#include <atf-c.h>

#include "simdev.h"

struct simdev	S;

void
sim_reset(void)
{

	memset(&S, 0, sizeof(S));
	S.mtu = 23;
	S.att_mtu = 23;
}

struct sattr *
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

struct sattr *
service(const void *uuid, size_t len)
{

	return (add(GATT_UUID_PRIMARY_SERVICE, uuid, len));
}

/* A characteristic declaration and its value; returns the value. */
struct sattr *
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

void
end_service(struct sattr *svc)
{

	svc->group_end = S.n;
}

struct sattr *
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
size_t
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

int
is_request(uint8_t op)
{

	switch (op) {
	case 0x02: case 0x04: case 0x06: case 0x08: case 0x0a: case 0x0c:
	case 0x0e: case 0x10: case 0x12: case 0x16: case 0x18: case 0x20:
		return (1);
	}
	return (0);
}

int
sim_send(void *arg __unused, const uint8_t *pdu, size_t len)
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

void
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

