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
 * The GATT client and the GAP Service server of gatt.h.  Section numbers
 * are those of Bluetooth Core v7.0, Vol 3, Part F (ATT) or Part G (GATT)
 * as named.
 */

#include <sys/param.h>
#include <sys/endian.h>
#include <sys/queue.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "gatt.h"

/* ATT opcodes (Part F 3.4.8) */
#define	ATT_ERROR_RSP			0x01
#define	ATT_EXCHANGE_MTU_REQ		0x02
#define	ATT_EXCHANGE_MTU_RSP		0x03
#define	ATT_FIND_INFORMATION_REQ	0x04
#define	ATT_FIND_INFORMATION_RSP	0x05
#define	ATT_FIND_BY_TYPE_VALUE_REQ	0x06
#define	ATT_FIND_BY_TYPE_VALUE_RSP	0x07
#define	ATT_READ_BY_TYPE_REQ		0x08
#define	ATT_READ_BY_TYPE_RSP		0x09
#define	ATT_READ_REQ			0x0a
#define	ATT_READ_RSP			0x0b
#define	ATT_READ_BLOB_REQ		0x0c
#define	ATT_READ_BLOB_RSP		0x0d
#define	ATT_READ_MULTIPLE_RSP		0x0f
#define	ATT_READ_BY_GROUP_TYPE_REQ	0x10
#define	ATT_READ_BY_GROUP_TYPE_RSP	0x11
#define	ATT_WRITE_REQ			0x12
#define	ATT_WRITE_RSP			0x13
#define	ATT_PREPARE_WRITE_RSP		0x17
#define	ATT_EXECUTE_WRITE_RSP		0x19
#define	ATT_HANDLE_VALUE_NTF		0x1b
#define	ATT_HANDLE_VALUE_IND		0x1d
#define	ATT_HANDLE_VALUE_CFM		0x1e
#define	ATT_READ_MULTIPLE_VARIABLE_RSP	0x21
#define	ATT_MULTIPLE_HANDLE_VALUE_NTF	0x23
#define	ATT_WRITE_CMD			0x52
#define	ATT_COMMAND_FLAG		0x40

/* ATT error codes (Part F, Table 3.4) */
#define	ATT_ERR_INVALID_HANDLE		0x01
#define	ATT_ERR_INVALID_PDU		0x04
#define	ATT_ERR_REQUEST_NOT_SUPPORTED	0x06
#define	ATT_ERR_INVALID_OFFSET		0x07
#define	ATT_ERR_ATTRIBUTE_NOT_FOUND	0x0a
#define	ATT_ERR_ATTRIBUTE_NOT_LONG	0x0b
#define	ATT_ERR_UNSUPPORTED_GROUP_TYPE	0x10

#define	GAP_DEVICE_NAME_MAX		248	/* Part C 12.1 */

/*
 * What the response handlers return: 0, an ATT error code (1-255) or a
 * GATT_ERR_* value finishes the procedure; MORE sends its next request.
 * MORE must not be a value an ATT error code can take.
 */
#define	MORE				0x100
#define	GATT_MAX_PDU			517	/* 512-octet value + header */

enum op_type {
	OP_MTU,
	OP_SERVICES,
	OP_CHARACTERISTICS,
	OP_DESCRIPTORS,
	OP_READ,
	OP_WRITE,
};

struct gatt_op {
	enum op_type		 type;
	uint16_t		 start;		/* next handle to ask for */
	uint16_t		 end;
	uint16_t		 handle;	/* read, write */
	union {
		gatt_service_cb	*service;
		gatt_char_cb	*characteristic;
		gatt_desc_cb	*descriptor;
	}			 found;
	gatt_done_cb		*done;
	gatt_read_cb		*read_done;
	void			*cbarg;
	uint8_t			*buf;		/* read value, write value */
	size_t			 len;
	STAILQ_ENTRY(gatt_op)	 next;
};

/* One attribute of the GAP Service we serve */
struct attr {
	uint16_t		 handle;
	uint16_t		 type;
	uint16_t		 group_end;	/* services: last handle */
	const uint8_t		*value;
	size_t			 len;
};

#define	NATTRS	5

struct gatt_client {
	const struct gatt_ops	*ops;
	void			*arg;
	uint16_t		 rx_mtu;
	uint16_t		 mtu;		/* ATT_MTU */
	int			 mtu_requested;
	int			 dead;
	uint8_t			 pending;	/* request opcode, or 0 */
	time_t			 deadline;
	STAILQ_HEAD(, gatt_op)	 queue;

	/* The GAP Service (Part C 12): handles 1-5 */
	struct attr		 attrs[NATTRS];
	uint8_t			 gap_uuid[2];
	uint8_t			 name_decl[5];
	uint8_t			 appearance_decl[5];
	uint8_t			 name[GAP_DEVICE_NAME_MAX];
	uint8_t			 appearance[2];
};

static const uint8_t base_uuid[16] = {	/* Part B 2.5.1, LSO first */
	0xfb, 0x34, 0x9b, 0x5f, 0x80, 0x00, 0x00, 0x80,
	0x00, 0x10, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

static void	kick(struct gatt_client *c);

static time_t
mono_now(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (ts.tv_sec);
}

void
gatt_uuid16(struct gatt_uuid *uuid, uint16_t v)
{

	memcpy(uuid->b, base_uuid, sizeof(uuid->b));
	le16enc(&uuid->b[12], v);
}

int
gatt_uuid_get16(const struct gatt_uuid *uuid, uint16_t *v)
{

	if (memcmp(uuid->b, base_uuid, 12) != 0 ||
	    uuid->b[14] != 0 || uuid->b[15] != 0)
		return (0);
	*v = le16dec(&uuid->b[12]);
	return (1);
}

int
gatt_uuid_is16(const struct gatt_uuid *uuid, uint16_t v)
{
	uint16_t u;

	return (gatt_uuid_get16(uuid, &u) && u == v);
}

/* A UUID of 2 or 16 octets from a PDU */
static void
get_uuid(struct gatt_uuid *uuid, const uint8_t *p, size_t len)
{

	if (len == 2)
		gatt_uuid16(uuid, le16dec(p));
	else
		memcpy(uuid->b, p, sizeof(uuid->b));
}

struct gatt_client *
gatt_new(const struct gatt_ops *ops, void *arg, uint16_t rx_mtu,
    const char *name, uint16_t appearance)
{
	struct gatt_client *c;
	size_t n;

	if ((c = calloc(1, sizeof(*c))) == NULL)
		return (NULL);
	c->ops = ops;
	c->arg = arg;
	c->rx_mtu = MAX(MIN(rx_mtu, GATT_MAX_PDU), GATT_DEFAULT_MTU);
	c->mtu = GATT_DEFAULT_MTU;
	STAILQ_INIT(&c->queue);

	le16enc(c->gap_uuid, GATT_UUID_GAP_SERVICE);
	c->name_decl[0] = GATT_PROP_READ;
	le16enc(&c->name_decl[1], 3);
	le16enc(&c->name_decl[3], GATT_UUID_DEVICE_NAME);
	c->appearance_decl[0] = GATT_PROP_READ;
	le16enc(&c->appearance_decl[1], 5);
	le16enc(&c->appearance_decl[3], GATT_UUID_APPEARANCE);
	n = MIN(strlen(name), sizeof(c->name));
	memcpy(c->name, name, n);
	le16enc(c->appearance, appearance);

	c->attrs[0] = (struct attr){ 1, GATT_UUID_PRIMARY_SERVICE, 5,
	    c->gap_uuid, sizeof(c->gap_uuid) };
	c->attrs[1] = (struct attr){ 2, GATT_UUID_CHARACTERISTIC, 2,
	    c->name_decl, sizeof(c->name_decl) };
	c->attrs[2] = (struct attr){ 3, GATT_UUID_DEVICE_NAME, 3,
	    c->name, n };
	c->attrs[3] = (struct attr){ 4, GATT_UUID_CHARACTERISTIC, 4,
	    c->appearance_decl, sizeof(c->appearance_decl) };
	c->attrs[4] = (struct attr){ 5, GATT_UUID_APPEARANCE, 5,
	    c->appearance, sizeof(c->appearance) };

	return (c);
}

static void
op_free(struct gatt_op *op)
{

	free(op->buf);
	free(op);
}

/* Must not be called from one of this client's callbacks. */
void
gatt_free(struct gatt_client *c)
{
	struct gatt_op *op;

	if (c == NULL)
		return;
	while ((op = STAILQ_FIRST(&c->queue)) != NULL) {
		STAILQ_REMOVE_HEAD(&c->queue, next);
		op_free(op);
	}
	free(c);
}

uint16_t
gatt_mtu(const struct gatt_client *c)
{

	return (c->mtu);
}

int
gatt_dead(const struct gatt_client *c)
{

	return (c->dead);
}

time_t
gatt_deadline(const struct gatt_client *c)
{

	return (c->pending != 0 ? c->deadline : 0);
}

/* Remove the first procedure and report its result. */
static void
finish(struct gatt_client *c, int error)
{
	struct gatt_op *op;

	if ((op = STAILQ_FIRST(&c->queue)) == NULL)
		return;
	STAILQ_REMOVE_HEAD(&c->queue, next);
	if (op->type == OP_READ) {
		if (error == 0)
			op->read_done(op->cbarg, 0, op->buf, op->len);
		else
			op->read_done(op->cbarg, error, NULL, 0);
	} else if (op->done != NULL)
		op->done(op->cbarg, error);
	op_free(op);
}

/* The bearer can no longer be used: fail every procedure. */
static void
kill_bearer(struct gatt_client *c, int error)
{

	c->dead = 1;
	c->pending = 0;
	while (!STAILQ_EMPTY(&c->queue))
		finish(c, error);
}

static int
send_pdu(struct gatt_client *c, const uint8_t *pdu, size_t len)
{

	if (c->dead)
		return (-1);
	if (c->ops->send(c->arg, pdu, len) != 0) {
		kill_bearer(c, GATT_ERR_CLOSED);
		return (-1);
	}
	return (0);
}

static void
send_request(struct gatt_client *c, const uint8_t *pdu, size_t len)
{

	c->pending = pdu[0];
	c->deadline = mono_now() + GATT_TIMEOUT;
	if (send_pdu(c, pdu, len) != 0)
		c->pending = 0;
}

/* Send the next request of the first procedure, or finish it. */
static int
step(struct gatt_client *c, struct gatt_op *op)
{
	uint8_t pdu[GATT_MAX_PDU];

	switch (op->type) {
	case OP_MTU:
		pdu[0] = ATT_EXCHANGE_MTU_REQ;
		le16enc(&pdu[1], c->rx_mtu);
		send_request(c, pdu, 3);
		break;
	case OP_SERVICES:
	case OP_CHARACTERISTICS:
		pdu[0] = op->type == OP_SERVICES ?
		    ATT_READ_BY_GROUP_TYPE_REQ : ATT_READ_BY_TYPE_REQ;
		le16enc(&pdu[1], op->start);
		le16enc(&pdu[3], op->end);
		le16enc(&pdu[5], op->type == OP_SERVICES ?
		    GATT_UUID_PRIMARY_SERVICE : GATT_UUID_CHARACTERISTIC);
		send_request(c, pdu, 7);
		break;
	case OP_DESCRIPTORS:
		/* A characteristic may have no descriptors (Part G 4.7.1). */
		if (op->start == 0 || op->start > op->end)
			return (0);
		pdu[0] = ATT_FIND_INFORMATION_REQ;
		le16enc(&pdu[1], op->start);
		le16enc(&pdu[3], op->end);
		send_request(c, pdu, 5);
		break;
	case OP_READ:
		if (op->len == 0) {
			pdu[0] = ATT_READ_REQ;
			le16enc(&pdu[1], op->handle);
			send_request(c, pdu, 3);
		} else {
			pdu[0] = ATT_READ_BLOB_REQ;
			le16enc(&pdu[1], op->handle);
			le16enc(&pdu[3], op->len);
			send_request(c, pdu, 5);
		}
		break;
	case OP_WRITE:
		pdu[0] = ATT_WRITE_REQ;
		le16enc(&pdu[1], op->handle);
		memcpy(&pdu[3], op->buf, op->len);
		send_request(c, pdu, 3 + op->len);
		break;
	}

	return (1);
}

/* Start the first queued procedure if no request is outstanding. */
static void
kick(struct gatt_client *c)
{
	struct gatt_op *op;

	while (!c->dead && c->pending == 0 &&
	    (op = STAILQ_FIRST(&c->queue)) != NULL) {
		if (step(c, op))
			return;
		finish(c, 0);
	}
}

static struct gatt_op *
enqueue(struct gatt_client *c, enum op_type type, void *cbarg)
{
	struct gatt_op *op;

	if (c->dead) {
		errno = EPIPE;
		return (NULL);
	}
	if ((op = calloc(1, sizeof(*op))) == NULL)
		return (NULL);
	op->type = type;
	op->cbarg = cbarg;
	STAILQ_INSERT_TAIL(&c->queue, op, next);
	return (op);
}

int
gatt_exchange_mtu(struct gatt_client *c, gatt_done_cb *done, void *cbarg)
{
	struct gatt_op *op;

	/* Only once per connection (Part G 4.3.1) */
	if (c->mtu_requested) {
		errno = EALREADY;
		return (-1);
	}
	if ((op = enqueue(c, OP_MTU, cbarg)) == NULL)
		return (-1);
	c->mtu_requested = 1;
	op->done = done;
	kick(c);
	return (0);
}

int
gatt_discover_services(struct gatt_client *c, gatt_service_cb *found,
    gatt_done_cb *done, void *cbarg)
{
	struct gatt_op *op;

	if ((op = enqueue(c, OP_SERVICES, cbarg)) == NULL)
		return (-1);
	op->start = 0x0001;
	op->end = 0xffff;
	op->found.service = found;
	op->done = done;
	kick(c);
	return (0);
}

int
gatt_discover_characteristics(struct gatt_client *c, uint16_t start,
    uint16_t end, gatt_char_cb *found, gatt_done_cb *done, void *cbarg)
{
	struct gatt_op *op;

	if (start == 0 || start > end) {
		errno = EINVAL;
		return (-1);
	}
	if ((op = enqueue(c, OP_CHARACTERISTICS, cbarg)) == NULL)
		return (-1);
	op->start = start;
	op->end = end;
	op->found.characteristic = found;
	op->done = done;
	kick(c);
	return (0);
}

int
gatt_discover_descriptors(struct gatt_client *c, uint16_t start,
    uint16_t end, gatt_desc_cb *found, gatt_done_cb *done, void *cbarg)
{
	struct gatt_op *op;

	if ((op = enqueue(c, OP_DESCRIPTORS, cbarg)) == NULL)
		return (-1);
	op->start = start;
	op->end = end;
	op->found.descriptor = found;
	op->done = done;
	kick(c);
	return (0);
}

int
gatt_read(struct gatt_client *c, uint16_t handle, gatt_read_cb *done,
    void *cbarg)
{
	struct gatt_op *op;

	if (handle == 0) {
		errno = EINVAL;
		return (-1);
	}
	if ((op = enqueue(c, OP_READ, cbarg)) == NULL)
		return (-1);
	if ((op->buf = malloc(GATT_MAX_VALUE)) == NULL) {
		STAILQ_REMOVE(&c->queue, op, gatt_op, next);
		op_free(op);
		return (-1);
	}
	op->handle = handle;
	op->read_done = done;
	kick(c);
	return (0);
}

int
gatt_write(struct gatt_client *c, uint16_t handle, const uint8_t *value,
    size_t len, gatt_done_cb *done, void *cbarg)
{
	struct gatt_op *op;

	/* Part F 3.4.5.1: the value is 0 to (ATT_MTU-3) octets */
	/* ATT_MTU only grows, so this still holds when the write is sent */
	if (handle == 0 || len > (size_t)c->mtu - 3) {
		errno = handle == 0 ? EINVAL : EMSGSIZE;
		return (-1);
	}
	if ((op = enqueue(c, OP_WRITE, cbarg)) == NULL)
		return (-1);
	if (len > 0 && (op->buf = malloc(len)) == NULL) {
		STAILQ_REMOVE(&c->queue, op, gatt_op, next);
		op_free(op);
		return (-1);
	}
	if (len > 0)
		memcpy(op->buf, value, len);
	op->len = len;
	op->handle = handle;
	op->done = done;
	kick(c);
	return (0);
}

/* Write Without Response (Part G 4.9.1): a command, sent at once. */
int
gatt_write_cmd(struct gatt_client *c, uint16_t handle, const uint8_t *value,
    size_t len)
{
	uint8_t pdu[GATT_MAX_PDU];

	if (handle == 0 || len > (size_t)c->mtu - 3) {
		errno = handle == 0 ? EINVAL : EMSGSIZE;
		return (-1);
	}
	if (c->dead) {
		errno = EPIPE;
		return (-1);
	}
	pdu[0] = ATT_WRITE_CMD;
	le16enc(&pdu[1], handle);
	memcpy(&pdu[3], value, len);
	return (send_pdu(c, pdu, 3 + len));
}

void
gatt_timeout(struct gatt_client *c)
{

	/* Part F 3.3.3: the transaction failed; no more PDUs on the bearer */
	if (c->pending != 0)
		kill_bearer(c, GATT_ERR_TIMEOUT);
}

/* --- Responses to our requests --- */

/* Read By Group Type, Primary Service (Part G 4.4.1) */
static int
got_services(struct gatt_op *op, const uint8_t *p, size_t n)
{
	struct gatt_uuid uuid;
	uint16_t h, e, last = 0;
	size_t len, i;

	if (n < 2)
		return (GATT_ERR_PROTOCOL);
	len = p[1];
	if ((len != 4 + 2 && len != 4 + 16) || n < 2 + len ||
	    (n - 2) % len != 0)
		return (GATT_ERR_PROTOCOL);
	for (i = 2; i < n; i += len) {
		h = le16dec(&p[i]);
		e = le16dec(&p[i + 2]);
		if (h < op->start || e < h || (last != 0 && h <= last))
			return (GATT_ERR_PROTOCOL);
		get_uuid(&uuid, &p[i + 4], len - 4);
		op->found.service(op->cbarg, h, e, &uuid);
		last = e;
	}
	if (last == 0xffff)
		return (0);
	op->start = last + 1;
	return (MORE);
}

/* Read By Type, Characteristic (Part G 4.6.1) */
static int
got_characteristics(struct gatt_op *op, const uint8_t *p, size_t n)
{
	struct gatt_uuid uuid;
	uint16_t h, vh, last = 0;
	size_t len, i;

	if (n < 2)
		return (GATT_ERR_PROTOCOL);
	len = p[1];
	if ((len != 2 + 5 && len != 2 + 19) || n < 2 + len ||
	    (n - 2) % len != 0)
		return (GATT_ERR_PROTOCOL);
	for (i = 2; i < n; i += len) {
		h = le16dec(&p[i]);
		vh = le16dec(&p[i + 3]);
		if (h < op->start || h > op->end || (last != 0 && h <= last) ||
		    vh <= h)
			return (GATT_ERR_PROTOCOL);
		get_uuid(&uuid, &p[i + 5], len - 5);
		op->found.characteristic(op->cbarg, h, p[i + 2], vh, &uuid);
		last = h;
	}
	if (last >= op->end)
		return (0);
	op->start = last + 1;
	return (MORE);
}

/* Find Information (Part G 4.7.1) */
static int
got_descriptors(struct gatt_op *op, const uint8_t *p, size_t n)
{
	struct gatt_uuid uuid;
	uint16_t h, last = 0;
	size_t len, i;

	if (n < 2)
		return (GATT_ERR_PROTOCOL);
	if (p[1] == 0x01)
		len = 2 + 2;
	else if (p[1] == 0x02)
		len = 2 + 16;
	else
		return (GATT_ERR_PROTOCOL);
	if (n < 2 + len || (n - 2) % len != 0)
		return (GATT_ERR_PROTOCOL);
	for (i = 2; i < n; i += len) {
		h = le16dec(&p[i]);
		if (h < op->start || h > op->end || (last != 0 && h <= last))
			return (GATT_ERR_PROTOCOL);
		get_uuid(&uuid, &p[i + 2], len - 2);
		op->found.descriptor(op->cbarg, h, &uuid);
		last = h;
	}
	if (last >= op->end)
		return (0);
	op->start = last + 1;
	return (MORE);
}

/* Read and Read Long (Part G 4.8.1, 4.8.3) */
static int
got_value(struct gatt_client *c, struct gatt_op *op, const uint8_t *p,
    size_t n)
{
	size_t part = n - 1;

	if (op->len + part > GATT_MAX_VALUE)
		return (GATT_ERR_PROTOCOL);
	memcpy(op->buf + op->len, &p[1], part);
	op->len += part;
	/* A full part means there may be more (Part F 3.4.4.5) */
	if (part == (size_t)c->mtu - 1 && op->len < GATT_MAX_VALUE)
		return (MORE);
	return (0);
}

/*
 * Handle a response.  Returns nothing; the first procedure goes on with
 * its next request or is finished.
 */
static void
got_response(struct gatt_client *c, const uint8_t *p, size_t n)
{
	struct gatt_op *op = STAILQ_FIRST(&c->queue);
	int r;

	if (c->pending == 0 || op == NULL)
		return;			/* nothing asked: ignore */

	if (p[0] == ATT_ERROR_RSP) {
		if (n != 5 || p[1] != c->pending)
			r = GATT_ERR_PROTOCOL;
		else if (p[4] == ATT_ERR_ATTRIBUTE_NOT_FOUND &&
		    (op->type == OP_SERVICES ||
		    op->type == OP_CHARACTERISTICS ||
		    op->type == OP_DESCRIPTORS))
			r = 0;		/* the end of a discovery */
		else if (op->type == OP_READ && op->len > 0 &&
		    (p[4] == ATT_ERR_ATTRIBUTE_NOT_LONG ||
		    p[4] == ATT_ERR_INVALID_OFFSET))
			r = 0;		/* the end of a long value */
		else if (op->type == OP_MTU &&
		    p[4] == ATT_ERR_REQUEST_NOT_SUPPORTED)
			r = 0;		/* default MTU stays (Part G 4.3.1) */
		else
			r = p[4];
	} else if (p[0] != c->pending + 1) {
		r = GATT_ERR_PROTOCOL;
	} else {
		switch (op->type) {
		case OP_MTU:
			if (n != 3) {
				r = GATT_ERR_PROTOCOL;
				break;
			}
			/* Part F 3.4.2.2 */
			if (le16dec(&p[1]) >= GATT_DEFAULT_MTU)
				c->mtu = MIN(c->rx_mtu, le16dec(&p[1]));
			r = 0;
			break;
		case OP_SERVICES:
			r = got_services(op, p, n);
			break;
		case OP_CHARACTERISTICS:
			r = got_characteristics(op, p, n);
			break;
		case OP_DESCRIPTORS:
			r = got_descriptors(op, p, n);
			break;
		case OP_READ:
			r = got_value(c, op, p, n);
			break;
		case OP_WRITE:
			r = n == 1 ? 0 : GATT_ERR_PROTOCOL;
			break;
		default:
			r = GATT_ERR_PROTOCOL;
			break;
		}
	}

	c->pending = 0;
	if (r == MORE) {
		step(c, op);
		return;
	}
	finish(c, r);
	kick(c);
}

/* --- Our GAP Service, for the peer's requests (Part F 3.4) --- */

static void
send_error(struct gatt_client *c, uint8_t req, uint16_t handle,
    uint8_t code)
{
	uint8_t pdu[5];

	pdu[0] = ATT_ERROR_RSP;
	pdu[1] = req;
	le16enc(&pdu[2], handle);
	pdu[4] = code;
	send_pdu(c, pdu, sizeof(pdu));
}

static const struct attr *
attr_get(const struct gatt_client *c, uint16_t handle)
{

	if (handle == 0 || handle > NATTRS)
		return (NULL);
	return (&c->attrs[handle - 1]);
}

/* A 2- or 16-octet attribute type from a request, as a 16-bit UUID */
static int
req_type(const uint8_t *p, size_t len, uint16_t *type)
{
	struct gatt_uuid uuid;

	get_uuid(&uuid, p, len);
	return (gatt_uuid_get16(&uuid, type));
}

static void
serve(struct gatt_client *c, const uint8_t *p, size_t n)
{
	uint8_t rsp[GATT_MAX_PDU];
	const struct attr *a;
	size_t pos, vl, tl, l, i;
	uint16_t start = 0, end = 0, type = 0, off, mtu;
	int known;

	/* Handle range checks shared by the range requests */
	switch (p[0]) {
	case ATT_FIND_INFORMATION_REQ:
	case ATT_FIND_BY_TYPE_VALUE_REQ:
	case ATT_READ_BY_TYPE_REQ:
	case ATT_READ_BY_GROUP_TYPE_REQ:
		if (n < 5)
			goto invalid_pdu;
		start = le16dec(&p[1]);
		end = le16dec(&p[3]);
		break;
	}

	mtu = c->mtu;
	pos = 0;
	switch (p[0]) {
	case ATT_EXCHANGE_MTU_REQ:
		if (n != 3)
			goto invalid_pdu;
		rsp[0] = ATT_EXCHANGE_MTU_RSP;
		le16enc(&rsp[1], c->rx_mtu);
		if (send_pdu(c, rsp, 3) == 0 &&
		    le16dec(&p[1]) >= GATT_DEFAULT_MTU)
			c->mtu = MIN(c->rx_mtu, le16dec(&p[1]));
		return;

	case ATT_FIND_INFORMATION_REQ:
		if (n != 5)
			goto invalid_pdu;
		if (start == 0 || start > end)
			goto invalid_handle;
		rsp[0] = ATT_FIND_INFORMATION_RSP;
		rsp[1] = 0x01;		/* 16-bit UUIDs */
		pos = 2;
		for (i = 0; i < NATTRS; i++) {
			a = &c->attrs[i];
			if (a->handle < start || a->handle > end)
				continue;
			if (pos + 4 > mtu)
				break;
			le16enc(&rsp[pos], a->handle);
			le16enc(&rsp[pos + 2], a->type);
			pos += 4;
		}
		if (pos == 2)
			goto not_found;
		break;

	case ATT_FIND_BY_TYPE_VALUE_REQ:
		if (n < 7)
			goto invalid_pdu;
		if (start == 0 || start > end)
			goto invalid_handle;
		type = le16dec(&p[5]);
		rsp[0] = ATT_FIND_BY_TYPE_VALUE_RSP;
		pos = 1;
		for (i = 0; i < NATTRS; i++) {
			a = &c->attrs[i];
			if (a->handle < start || a->handle > end ||
			    a->type != type || a->len != n - 7 ||
			    memcmp(a->value, &p[7], a->len) != 0)
				continue;
			if (pos + 4 > mtu)
				break;
			le16enc(&rsp[pos], a->handle);
			le16enc(&rsp[pos + 2], a->group_end);
			pos += 4;
		}
		if (pos == 1)
			goto not_found;
		break;

	case ATT_READ_BY_TYPE_REQ:
	case ATT_READ_BY_GROUP_TYPE_REQ:
		if (n != 7 && n != 21)
			goto invalid_pdu;
		if (start == 0 || start > end)
			goto invalid_handle;
		known = req_type(&p[5], n - 5, &type);
		if (p[0] == ATT_READ_BY_GROUP_TYPE_REQ && (!known ||
		    (type != GATT_UUID_PRIMARY_SERVICE &&
		    type != GATT_UUID_SECONDARY_SERVICE))) {
			send_error(c, p[0], start,
			    ATT_ERR_UNSUPPORTED_GROUP_TYPE);
			return;
		}
		if (!known)
			goto not_found;
		l = p[0] == ATT_READ_BY_TYPE_REQ ? 2 : 4; /* before value */
		rsp[0] = p[0] + 1;
		pos = 2;
		vl = 0;
		for (i = 0; i < NATTRS; i++) {
			a = &c->attrs[i];
			if (a->handle < start || a->handle > end ||
			    a->type != type)
				continue;
			/* Part F 3.4.4.2, 3.4.4.10: values cut to fit */
			tl = MIN(a->len, MIN((size_t)mtu - 2 - l, 255 - l));
			if (pos != 2 && tl != vl)
				break;	/* all pairs have one length */
			vl = tl;
			if (pos + l + vl > mtu)
				break;
			le16enc(&rsp[pos], a->handle);
			if (l == 4)
				le16enc(&rsp[pos + 2], a->group_end);
			memcpy(&rsp[pos + l], a->value, vl);
			pos += l + vl;
		}
		if (pos == 2)
			goto not_found;
		rsp[1] = l + vl;
		break;

	case ATT_READ_REQ:
		if (n != 3)
			goto invalid_pdu;
		start = le16dec(&p[1]);
		if ((a = attr_get(c, start)) == NULL)
			goto invalid_handle;
		rsp[0] = ATT_READ_RSP;
		vl = MIN(a->len, (size_t)mtu - 1);
		memcpy(&rsp[1], a->value, vl);
		pos = 1 + vl;
		break;

	case ATT_READ_BLOB_REQ:
		if (n != 5)
			goto invalid_pdu;
		start = le16dec(&p[1]);
		off = le16dec(&p[3]);
		if ((a = attr_get(c, start)) == NULL)
			goto invalid_handle;
		if (off > a->len) {
			send_error(c, p[0], start, ATT_ERR_INVALID_OFFSET);
			return;
		}
		rsp[0] = ATT_READ_BLOB_RSP;
		vl = MIN(a->len - off, (size_t)mtu - 1);
		memcpy(&rsp[1], a->value + off, vl);
		pos = 1 + vl;
		break;

	default:
		/* Part F 3.4: other requests are not supported */
		send_error(c, p[0], 0, ATT_ERR_REQUEST_NOT_SUPPORTED);
		return;
	}

	send_pdu(c, rsp, pos);
	return;

invalid_pdu:
	send_error(c, p[0], 0, ATT_ERR_INVALID_PDU);
	return;
invalid_handle:
	send_error(c, p[0], start, ATT_ERR_INVALID_HANDLE);
	return;
not_found:
	send_error(c, p[0], start, ATT_ERR_ATTRIBUTE_NOT_FOUND);
}

/* --- Input --- */

static int
is_response(uint8_t opcode)
{

	switch (opcode) {
	case ATT_ERROR_RSP:
	case ATT_EXCHANGE_MTU_RSP:
	case ATT_FIND_INFORMATION_RSP:
	case ATT_FIND_BY_TYPE_VALUE_RSP:
	case ATT_READ_BY_TYPE_RSP:
	case ATT_READ_RSP:
	case ATT_READ_BLOB_RSP:
	case ATT_READ_MULTIPLE_RSP:
	case ATT_READ_BY_GROUP_TYPE_RSP:
	case ATT_WRITE_RSP:
	case ATT_PREPARE_WRITE_RSP:
	case ATT_EXECUTE_WRITE_RSP:
	case ATT_READ_MULTIPLE_VARIABLE_RSP:
		return (1);
	}
	return (0);
}

void
gatt_input(struct gatt_client *c, const uint8_t *p, size_t n)
{
	uint8_t cfm;

	if (n < 1 || n > GATT_MAX_PDU || c->dead)
		return;

	if (is_response(p[0])) {
		got_response(c, p, n);
		return;
	}
	switch (p[0]) {
	case ATT_HANDLE_VALUE_NTF:
		/* Part F 3.4.7.1: an invalid handle is ignored */
		if (n >= 3 && le16dec(&p[1]) != 0)
			c->ops->value(c->arg, le16dec(&p[1]), &p[3], n - 3, 0);
		return;
	case ATT_HANDLE_VALUE_IND:
		/* Part F 3.4.7.2: confirmed even when invalid */
		if (n >= 3 && le16dec(&p[1]) != 0)
			c->ops->value(c->arg, le16dec(&p[1]), &p[3], n - 3, 1);
		cfm = ATT_HANDLE_VALUE_CFM;
		send_pdu(c, &cfm, 1);
		return;
	case ATT_HANDLE_VALUE_CFM:
	case ATT_MULTIPLE_HANDLE_VALUE_NTF:
		return;		/* we send no indications, enabled no MHVN */
	}
	if (p[0] & ATT_COMMAND_FLAG)
		return;		/* Part F 3.4: unsupported commands ignored */
	serve(c, p, n);
}
