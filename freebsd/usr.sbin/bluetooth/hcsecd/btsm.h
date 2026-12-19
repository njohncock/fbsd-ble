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
 * The Security Manager Protocol for the Central (Bluetooth Core v7.0,
 * Vol 3, Part H, Sections 2.3, 2.4 and 3).  One struct btsm_conn per LE
 * connection.  It has no I/O of its own: the caller passes in the PDUs
 * received on the SMP channel, the result of starting encryption and the
 * expiry of the 30 second timer, and it calls back to send PDUs, start
 * encryption, show a passkey and report the result.
 *
 * The host is always the initiator, declares the IO capability
 * DisplayOnly, requests bonding, MITM protection and Secure Connections,
 * and asks the Peripheral for its LTK and identity (design D8).  It
 * distributes no keys of its own.  Byte order as in btsm_crypto.h.
 */

#ifndef _BTSM_H_
#define _BTSM_H_

#include <stdint.h>
#include <time.h>

#include "btsm_crypto.h"

/* Command codes (Table 3.3) */
#define	BTSM_PAIRING_REQUEST		0x01
#define	BTSM_PAIRING_RESPONSE		0x02
#define	BTSM_PAIRING_CONFIRM		0x03
#define	BTSM_PAIRING_RANDOM		0x04
#define	BTSM_PAIRING_FAILED		0x05
#define	BTSM_ENCRYPTION_INFORMATION	0x06
#define	BTSM_CENTRAL_IDENTIFICATION	0x07
#define	BTSM_IDENTITY_INFORMATION	0x08
#define	BTSM_IDENTITY_ADDRESS_INFORMATION 0x09
#define	BTSM_SECURITY_REQUEST		0x0b
#define	BTSM_PAIRING_PUBLIC_KEY		0x0c
#define	BTSM_PAIRING_DHKEY_CHECK		0x0d
#define	BTSM_PAIRING_KEYPRESS		0x0e

/* IO capabilities (Table 3.4) */
#define	BTSM_IO_DISPLAY_ONLY		0x00
#define	BTSM_IO_DISPLAY_YES_NO		0x01
#define	BTSM_IO_KEYBOARD_ONLY		0x02
#define	BTSM_IO_NO_INPUT_NO_OUTPUT	0x03
#define	BTSM_IO_KEYBOARD_DISPLAY		0x04

/* AuthReq (Figure 3.3, Table 3.6) */
#define	BTSM_AUTH_BONDING		0x01
#define	BTSM_AUTH_MITM			0x04
#define	BTSM_AUTH_SC			0x08
#define	BTSM_AUTH_KEYPRESS		0x10
#define	BTSM_AUTH_CT2			0x20

/* Key distribution (Figure 3.11) */
#define	BTSM_DIST_ENC_KEY		0x01
#define	BTSM_DIST_ID_KEY			0x02
#define	BTSM_DIST_LINK_KEY		0x04

/* Pairing Failed reasons (Table 3.7) */
#define	BTSM_ERR_PASSKEY_ENTRY_FAILED	0x01
#define	BTSM_ERR_OOB_NOT_AVAILABLE	0x02
#define	BTSM_ERR_AUTH_REQUIREMENTS	0x03
#define	BTSM_ERR_CONFIRM_VALUE_FAILED	0x04
#define	BTSM_ERR_PAIRING_NOT_SUPPORTED	0x05
#define	BTSM_ERR_ENCRYPTION_KEY_SIZE	0x06
#define	BTSM_ERR_COMMAND_NOT_SUPPORTED	0x07
#define	BTSM_ERR_UNSPECIFIED_REASON	0x08
#define	BTSM_ERR_REPEATED_ATTEMPTS	0x09
#define	BTSM_ERR_INVALID_PARAMETERS	0x0a
#define	BTSM_ERR_DHKEY_CHECK_FAILED	0x0b

#define	BTSM_TIMEOUT			30	/* seconds (Section 3.4) */
#define	BTSM_MAX_PDU			65	/* Table 3.2 */

/*
 * The shortest encryption key accepted (Section 2.3.4).  The key size is
 * not covered by Secure Connections' DHKey check, so anything shorter
 * than 16 octets could be a downgrade (PROVENANCE.md, D14).
 */
#define	BTSM_MIN_KEY_SIZE		16

/* How a pairing ended, for btsm_ops.failed */
#define	BTSM_FAIL_LOCAL			0	/* we sent Pairing Failed */
#define	BTSM_FAIL_REMOTE			1	/* the peer sent it */
#define	BTSM_FAIL_TIMEOUT		2	/* Section 3.4 */
#define	BTSM_FAIL_ENCRYPTION		3	/* the controller failed */
#define	BTSM_FAIL_SEND			4	/* a PDU could not be sent */

/* What pairing produced, to be stored (Section 2.3.1) */
struct btsm_keys {
	uint8_t		ltk[BTSM_KEY_SIZE];	/* masked to key_size */
	uint8_t		rand[8];		/* zero for SC */
	uint16_t	ediv;			/* zero for SC */
	uint8_t		key_size;
	uint8_t		have_ltk;
	uint8_t		authenticated;		/* MITM protection */
	uint8_t		sc;			/* Secure Connections */
	uint8_t		have_irk;
	uint8_t		irk[BTSM_KEY_SIZE];
	uint8_t		have_id_addr;
	uint8_t		id_addr_type;		/* 0 public, 1 static */
	uint8_t		id_addr[BTSM_ADDR_SIZE];
};

struct btsm_ops {
	/* Send one PDU on the SMP channel.  Return 0 or -1. */
	int	(*send)(void *arg, const uint8_t *pdu, size_t len);
	/* Start (or refresh) encryption with this key.  Return 0 or -1. */
	int	(*encrypt)(void *arg, const uint8_t ltk[BTSM_KEY_SIZE],
		    uint16_t ediv, const uint8_t rand[8]);
	/* Show the user a passkey to type on the device. */
	void	(*passkey)(void *arg, uint32_t passkey);
	/* The peer sent a Security Request while no pairing was running. */
	void	(*security_request)(void *arg, uint8_t auth_req);
	/* Pairing finished; the link is encrypted with keys->ltk or STK. */
	void	(*paired)(void *arg, const struct btsm_keys *keys);
	/* Pairing failed. */
	void	(*failed)(void *arg, int how, uint8_t reason);
};

struct btsm_conn;

struct btsm_conn	*btsm_conn_new(const struct btsm_ops *ops, void *arg,
		    uint8_t iat, const uint8_t ia[BTSM_ADDR_SIZE],
		    uint8_t rat, const uint8_t ra[BTSM_ADDR_SIZE]);
void		 btsm_conn_free(struct btsm_conn *c);
int		 btsm_pair(struct btsm_conn *c);
int		 btsm_reject(struct btsm_conn *c, uint8_t reason);
void		 btsm_input(struct btsm_conn *c, const uint8_t *pdu,
		    size_t len);
void		 btsm_encrypted(struct btsm_conn *c, uint8_t status);
int		 btsm_busy(const struct btsm_conn *c);
time_t		 btsm_deadline(const struct btsm_conn *c);
void		 btsm_timeout(struct btsm_conn *c);

#endif /* !_BTSM_H_ */
