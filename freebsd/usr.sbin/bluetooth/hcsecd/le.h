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
 * LE security in hcsecd: LE connections, pairing with btsm.c, starting
 * encryption with stored keys, and the LE key file (design D5, D8, D9).
 */

#ifndef _LE_H_
#define _LE_H_

#include <poll.h>
#include <time.h>

#include "btsm.h"

#define	HCSECD_LEKEYSFILE	"/var/db/" HCSECD_IDENT ".le.keys"

/* A bonded LE device (le_keys.c) */
struct le_key {
	bdaddr_t		bdaddr;		/* address it paired from */
	uint8_t			addr_type;	/* 0 public, 1 random */
	struct btsm_keys	keys;
	LIST_ENTRY(le_key)	next;
};

extern const char	*le_keys_file;

struct le_key	*le_key_get(const bdaddr_t *bdaddr, uint8_t addr_type);
int		 le_key_set(const bdaddr_t *bdaddr, uint8_t addr_type,
		    const struct btsm_keys *keys);
int		 le_read_keys(void);
int		 le_dump_keys(void);
void		 le_clean_keys(void);

/* Waiting after failed pairings (Vol 3, Part H, Section 2.3.6) */
time_t		 le_backoff_wait(const bdaddr_t *bdaddr, uint8_t addr_type,
		    time_t now);
void		 le_backoff_failed(const bdaddr_t *bdaddr, uint8_t addr_type,
		    time_t now);
void		 le_backoff_clear(const bdaddr_t *bdaddr, uint8_t addr_type);
void		 le_key_foreach(void (*cb)(const struct le_key *, void *),
		    void *arg);

/* LE auto-connect: the Filter Accept List (le_accept.c, design D11) */
#define	LE_ACCEPT_EVERY		30	/* seconds between checks */
void		 le_accept_sync(void);
void		 le_accept_off(void);
int		 le_accept_due(void);

/* LE connections (le.c) */
void		 le_init(int hci_sock);
void		 le_open_links(void);
void		 le_hci_event(struct sockaddr_hci *addr, const uint8_t *pkt,
		    size_t len);
int		 le_nfds(void);
int		 le_fill_pollfds(struct pollfd *fds, int nfds);
void		 le_pollfds(const struct pollfd *fds, int nfds);
int		 le_poll_timeout(void);
void		 le_timers(void);
void		 le_shutdown(void);

#endif /* !_LE_H_ */
