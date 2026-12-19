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
 * A small GATT client for bthidd (design D10), with the GATT server every
 * LE Central must have: a read-only GAP Service with Device Name and
 * Appearance (Core v7.0, Vol 3, Part C, Section 12).
 *
 * Like hcsecd's btsm.c, it does no I/O: ATT PDUs come in through
 * gatt_input(), go out through the send callback, and results come back
 * through callbacks.  One request is outstanding at a time (Vol 3, Part F,
 * Section 3.3.2); further procedures queue behind it.  A completion
 * callback may start new procedures.  It may be called before the
 * function that started the procedure returns.
 *
 * UUIDs are kept as 128-bit values, least significant octet first, as ATT
 * sends them; 16-bit UUIDs are expanded with the Bluetooth Base UUID
 * (Vol 3, Part B, Section 2.5.1).
 */

#ifndef _GATT_H_
#define _GATT_H_

#include <stddef.h>
#include <stdint.h>
#include <time.h>

#define	GATT_DEFAULT_MTU	23	/* LE default ATT_MTU, Part G 5.2.1 */
#define	GATT_MAX_VALUE		512	/* Part F 3.2.9 */
#define	GATT_TIMEOUT		30	/* seconds, Part F 3.3.3 */

/* Attribute types (Assigned Numbers) used here */
#define	GATT_UUID_PRIMARY_SERVICE	0x2800
#define	GATT_UUID_SECONDARY_SERVICE	0x2801
#define	GATT_UUID_INCLUDE		0x2802
#define	GATT_UUID_CHARACTERISTIC	0x2803
#define	GATT_UUID_CCC			0x2902	/* Client Char. Configuration */
#define	GATT_UUID_GAP_SERVICE		0x1800
#define	GATT_UUID_DEVICE_NAME		0x2a00
#define	GATT_UUID_APPEARANCE		0x2a01

/* Characteristic properties (Part G 3.3.1.1) */
#define	GATT_PROP_READ			0x02
#define	GATT_PROP_WRITE_NO_RSP		0x04
#define	GATT_PROP_WRITE			0x08
#define	GATT_PROP_NOTIFY		0x10
#define	GATT_PROP_INDICATE		0x20

/* Client Characteristic Configuration bits (Part G 3.3.3.3) */
#define	GATT_CCC_NOTIFY			0x0001
#define	GATT_CCC_INDICATE		0x0002

/*
 * Errors given to completion callbacks: 0 for success, an ATT error code
 * (Part F, Table 3.4) from the server, or one of these.
 */
#define	GATT_ERR_TIMEOUT	(-1)	/* no response in 30 s: bearer dead */
#define	GATT_ERR_PROTOCOL	(-2)	/* malformed or inconsistent response */
#define	GATT_ERR_CLOSED		(-3)	/* bearer dead (timeout, send error) */

struct gatt_uuid {
	uint8_t		b[16];		/* least significant octet first */
};

struct gatt_client;

struct gatt_ops {
	/* Send one ATT PDU.  Return 0, or -1 if the bearer is unusable. */
	int	(*send)(void *arg, const uint8_t *pdu, size_t len);
	/*
	 * A notification or indication (Part F 3.4.7.1-2).  Indications
	 * are confirmed by the client after this returns.
	 */
	void	(*value)(void *arg, uint16_t handle, const uint8_t *value,
		    size_t len, int indication);
};

typedef void	gatt_done_cb(void *arg, int error);
typedef void	gatt_service_cb(void *arg, uint16_t start, uint16_t end,
		    const struct gatt_uuid *uuid);
typedef void	gatt_char_cb(void *arg, uint16_t decl_handle, uint8_t props,
		    uint16_t value_handle, const struct gatt_uuid *uuid);
typedef void	gatt_desc_cb(void *arg, uint16_t handle,
		    const struct gatt_uuid *uuid);
typedef void	gatt_read_cb(void *arg, int error, const uint8_t *value,
		    size_t len);

void		 gatt_uuid16(struct gatt_uuid *uuid, uint16_t v);
int		 gatt_uuid_is16(const struct gatt_uuid *uuid, uint16_t v);
int		 gatt_uuid_get16(const struct gatt_uuid *uuid, uint16_t *v);

/*
 * rx_mtu is the largest ATT PDU this side can receive; name and
 * appearance are served in the GAP Service.
 */
struct gatt_client *gatt_new(const struct gatt_ops *ops, void *arg,
		    uint16_t rx_mtu, const char *name, uint16_t appearance);
void		 gatt_free(struct gatt_client *c);
uint16_t	 gatt_mtu(const struct gatt_client *c);
int		 gatt_dead(const struct gatt_client *c);

/* Procedures (Part G, Section 4).  They return 0, or -1 if not started. */
int		 gatt_exchange_mtu(struct gatt_client *c, gatt_done_cb *done,
		    void *cbarg);
int		 gatt_discover_services(struct gatt_client *c,
		    gatt_service_cb *found, gatt_done_cb *done, void *cbarg);
int		 gatt_discover_characteristics(struct gatt_client *c,
		    uint16_t start, uint16_t end, gatt_char_cb *found,
		    gatt_done_cb *done, void *cbarg);
int		 gatt_discover_descriptors(struct gatt_client *c,
		    uint16_t start, uint16_t end, gatt_desc_cb *found,
		    gatt_done_cb *done, void *cbarg);
int		 gatt_read(struct gatt_client *c, uint16_t handle,
		    gatt_read_cb *done, void *cbarg);
int		 gatt_write(struct gatt_client *c, uint16_t handle,
		    const uint8_t *value, size_t len, gatt_done_cb *done,
		    void *cbarg);
int		 gatt_write_cmd(struct gatt_client *c, uint16_t handle,
		    const uint8_t *value, size_t len);

/* Input, and the transaction timer (monotonic seconds, 0 = stopped) */
void		 gatt_input(struct gatt_client *c, const uint8_t *pdu,
		    size_t len);
time_t		 gatt_deadline(const struct gatt_client *c);
void		 gatt_timeout(struct gatt_client *c);

#endif /* !_GATT_H_ */
