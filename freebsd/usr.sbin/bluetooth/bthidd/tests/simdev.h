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
 * A simulated LE device for the tests: an ATT server written from the
 * server's side of Core v7.0, Vol 3, Part F, with a database the tests
 * build, and a queue that carries the client's PDUs to it.
 */

#ifndef _SIMDEV_H_
#define _SIMDEV_H_

#include <stddef.h>
#include <stdint.h>

#include "gatt.h"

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
#define	MAXA	80
#define	PDU	600

struct simdev {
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
};

extern struct simdev S;


void		 sim_reset(void);
struct sattr	*add(uint16_t type, const void *value, size_t len);
struct sattr	*service(const void *uuid, size_t len);
struct sattr	*characteristic(uint8_t props, uint16_t uuid16,
		    const uint8_t *uuid128, const void *value, size_t len);
void		 end_service(struct sattr *svc);
struct sattr	*sfind(uint16_t h);
size_t		 answer(const uint8_t *q, size_t n, uint8_t *r);
int		 is_request(uint8_t op);
int		 sim_send(void *arg, const uint8_t *pdu, size_t len);
void		 run(struct gatt_client *c);

#endif /* !_SIMDEV_H_ */
