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
 * The Security Manager Protocol, Central side.  See btsm.h.  Section
 * numbers are those of Bluetooth Core v7.0, Vol 3, Part H.
 */

#include <sys/param.h>
#include <sys/endian.h>

#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "btsm.h"

enum btsm_state {
	BTSM_IDLE,		/* no pairing yet */
	BTSM_W4_RESPONSE,	/* sent Pairing Request */
	BTSM_LP_W4_CONFIRM,	/* legacy: sent our confirm */
	BTSM_LP_W4_RANDOM,	/* legacy: sent our random */
	BTSM_SC_W4_PUBLIC_KEY,	/* SC: sent our public key */
	BTSM_SC_W4_CONFIRM,	/* SC: waiting for Cb or Cbi */
	BTSM_SC_W4_RANDOM,	/* SC: sent Na or Nai */
	BTSM_SC_W4_DHKEY_CHECK,	/* SC: sent Ea */
	BTSM_W4_ENCRYPTION,	/* asked the controller to encrypt */
	BTSM_W4_KEYS,		/* key distribution (Section 3.6.1) */
	BTSM_DONE,		/* paired */
	BTSM_FAILED,		/* failed; see timed_out */
};

struct btsm_conn {
	const struct btsm_ops	*ops;
	void			*arg;
	enum btsm_state		 state;
	int			 timed_out;
	time_t			 deadline;	/* 0: timer stopped */

	uint8_t			 iat, rat;
	uint8_t			 ia[BTSM_ADDR_SIZE], ra[BTSM_ADDR_SIZE];
	uint8_t			 preq[BTSM_PAIRING_CMD_SIZE];
	uint8_t			 pres[BTSM_PAIRING_CMD_SIZE];

	int			 sc;		/* Secure Connections */
	int			 passkey_entry;	/* else Just Works */
	uint32_t		 passkey;
	uint8_t			 key_size;
	uint8_t			 r[BTSM_KEY_SIZE];	/* passkey, or 0 */

	/* LE legacy pairing (Section 2.3.5.5) */
	uint8_t			 tk[BTSM_KEY_SIZE];
	uint8_t			 mrand[BTSM_KEY_SIZE];
	uint8_t			 mconfirm[BTSM_KEY_SIZE];

	/* LE Secure Connections (Section 2.3.5.6) */
	struct btsm_p256		*p256;
	uint8_t			 pkax[BTSM_P256_SIZE], pkbx[BTSM_P256_SIZE];
	uint8_t			 dhkey[BTSM_P256_SIZE];
	uint8_t			 na[BTSM_KEY_SIZE], nb[BTSM_KEY_SIZE];
	int			 round;		/* passkey round, 0 to 19 */

	uint8_t			 sconfirm[BTSM_KEY_SIZE];	/* Cb, Cbi */
	uint8_t			 mackey[BTSM_KEY_SIZE];

	uint8_t			 dist;		/* keys still to come */
	uint8_t			 expect;	/* next key command */
	struct btsm_keys		 keys;

	/*
	 * Keys that arrived before the encryption change was reported:
	 * the SMP channel and the HCI events are read separately.
	 */
	int			 npending;
	uint8_t			 pending[4][1 + BTSM_KEY_SIZE];
	size_t			 pendlen[4];
};

/* The fields of our Pairing Request (Section 3.5.1) */
static const uint8_t btsm_preq[BTSM_PAIRING_CMD_SIZE] = {
	BTSM_PAIRING_REQUEST,
	BTSM_IO_DISPLAY_ONLY,
	0x00,				/* no OOB data */
	BTSM_AUTH_BONDING | BTSM_AUTH_MITM | BTSM_AUTH_SC | BTSM_AUTH_CT2,
	16,				/* maximum key size */
	0x00,				/* initiator distributes nothing */
	BTSM_DIST_ENC_KEY | BTSM_DIST_ID_KEY,
};

/*
 * The debug public key (Section 2.3.5.6.1), least significant octet
 * first.  A peer using it lets anyone listening derive the LTK.
 */
static const uint8_t btsm_debug_pkx[BTSM_P256_SIZE] = {
	0xe6, 0x9d, 0x35, 0x0e, 0x48, 0x01, 0x03, 0xcc,
	0xdb, 0xfd, 0xf4, 0xac, 0x11, 0x91, 0xf4, 0xef,
	0xb9, 0xa5, 0xf9, 0xe9, 0xa7, 0x83, 0x2c, 0x5e,
	0x2c, 0xbe, 0x97, 0xf2, 0xd2, 0x03, 0xb0, 0x20
};

static time_t
now(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (ts.tv_sec);
}

/* Start or restart the Security Manager Timer (Section 3.4). */
static void
timer_reset(struct btsm_conn *c)
{

	c->deadline = now() + BTSM_TIMEOUT;
}

/* Forget everything secret about the pairing in progress. */
static void
wipe(struct btsm_conn *c)
{

	btsm_p256_free(c->p256);
	c->p256 = NULL;
	explicit_bzero(c->tk, sizeof(c->tk));
	explicit_bzero(c->mrand, sizeof(c->mrand));
	explicit_bzero(c->dhkey, sizeof(c->dhkey));
	explicit_bzero(c->na, sizeof(c->na));
	explicit_bzero(c->nb, sizeof(c->nb));
	explicit_bzero(c->r, sizeof(c->r));
	explicit_bzero(c->mackey, sizeof(c->mackey));
	explicit_bzero(&c->keys, sizeof(c->keys));
	explicit_bzero(c->pending, sizeof(c->pending));
	c->npending = 0;
	c->passkey = 0;
}

static void
end(struct btsm_conn *c, enum btsm_state state)
{

	c->state = state;
	c->deadline = 0;
	wipe(c);
}

/* Send a PDU; the timer restarts whenever one is queued (Section 3.4). */
static int
send_pdu(struct btsm_conn *c, const uint8_t *pdu, size_t len)
{

	if (c->ops->send(c->arg, pdu, len) != 0) {
		end(c, BTSM_FAILED);
		c->ops->failed(c->arg, BTSM_FAIL_SEND, 0);
		return (-1);
	}
	if (c->deadline != 0)
		timer_reset(c);

	return (0);
}

static int
send_value(struct btsm_conn *c, uint8_t code, const uint8_t *v, size_t len)
{
	uint8_t pdu[BTSM_MAX_PDU];

	pdu[0] = code;
	memcpy(&pdu[1], v, len);

	return (send_pdu(c, pdu, 1 + len));
}

/* Abort with Pairing Failed (Section 3.5.5). */
static void
fail(struct btsm_conn *c, uint8_t reason)
{
	uint8_t pdu[2] = { BTSM_PAIRING_FAILED, reason };

	c->ops->send(c->arg, pdu, sizeof(pdu));
	end(c, BTSM_FAILED);
	c->ops->failed(c->arg, BTSM_FAIL_LOCAL, reason);
}

static void
random_bytes(uint8_t *p, size_t n)
{

	arc4random_buf(p, n);
}

/* Mask a key to the agreed size (Section 2.3.4). */
static void
mask_key(uint8_t key[BTSM_KEY_SIZE], uint8_t size)
{

	memset(&key[size], 0, BTSM_KEY_SIZE - size);
}

/* A 6-digit passkey as a 128-bit integer (Sections 2.3.5.3, 2.2.8). */
static void
passkey_value(uint8_t v[BTSM_KEY_SIZE], uint32_t passkey)
{

	memset(v, 0, BTSM_KEY_SIZE);
	le32enc(v, passkey);
}

struct btsm_conn *
btsm_conn_new(const struct btsm_ops *ops, void *arg, uint8_t iat,
    const uint8_t ia[BTSM_ADDR_SIZE], uint8_t rat,
    const uint8_t ra[BTSM_ADDR_SIZE])
{
	struct btsm_conn *c;

	if ((c = calloc(1, sizeof(*c))) == NULL)
		return (NULL);
	c->ops = ops;
	c->arg = arg;
	c->state = BTSM_IDLE;
	c->iat = iat & 1;
	c->rat = rat & 1;
	memcpy(c->ia, ia, BTSM_ADDR_SIZE);
	memcpy(c->ra, ra, BTSM_ADDR_SIZE);

	return (c);
}

void
btsm_conn_free(struct btsm_conn *c)
{

	if (c == NULL)
		return;
	wipe(c);
	explicit_bzero(c, sizeof(*c));
	free(c);
}

/* Is a pairing in progress? */
int
btsm_busy(const struct btsm_conn *c)
{

	return (c->state != BTSM_IDLE && c->state != BTSM_DONE &&
	    c->state != BTSM_FAILED);
}

time_t
btsm_deadline(const struct btsm_conn *c)
{

	return (c->deadline);
}

/*
 * The timer expired: the procedure has failed, and no further SMP
 * command may be sent on this link (Section 3.4).
 */
void
btsm_timeout(struct btsm_conn *c)
{

	if (c->deadline == 0)
		return;
	end(c, BTSM_FAILED);
	c->timed_out = 1;
	c->ops->failed(c->arg, BTSM_FAIL_TIMEOUT, 0);
}

/* Start pairing: the Pairing Feature Exchange (Section 3.5.1). */
int
btsm_pair(struct btsm_conn *c)
{

	if (btsm_busy(c) || c->timed_out)
		return (-1);
	wipe(c);
	memcpy(c->preq, btsm_preq, sizeof(c->preq));
	c->state = BTSM_W4_RESPONSE;
	timer_reset(c);

	return (send_pdu(c, c->preq, sizeof(c->preq)));
}

/* Refuse pairing, e.g. answering a Security Request (Section 2.4.6). */
int
btsm_reject(struct btsm_conn *c, uint8_t reason)
{
	uint8_t pdu[2] = { BTSM_PAIRING_FAILED, reason };

	if (btsm_busy(c) || c->timed_out)
		return (-1);

	return (c->ops->send(c->arg, pdu, sizeof(pdu)));
}

/* LE legacy pairing phase 2: send our confirm (Section 2.3.5.5). */
static void
legacy_start(struct btsm_conn *c)
{

	memset(c->tk, 0, sizeof(c->tk));		/* Just Works */
	if (c->passkey_entry)
		memcpy(c->tk, c->r, sizeof(c->tk));	/* Section 2.3.5.3 */
	random_bytes(c->mrand, sizeof(c->mrand));
	if (btsm_c1(c->tk, c->mrand, c->preq, c->pres, c->iat, c->ia,
	    c->rat, c->ra, c->mconfirm) != 0) {
		fail(c, BTSM_ERR_UNSPECIFIED_REASON);
		return;
	}
	c->state = BTSM_LP_W4_CONFIRM;
	send_value(c, BTSM_PAIRING_CONFIRM, c->mconfirm, BTSM_KEY_SIZE);
}

/* LE Secure Connections: send our public key (Section 2.3.5.6.1). */
static void
sc_start(struct btsm_conn *c)
{
	uint8_t pdu[1 + 2 * BTSM_P256_SIZE];

	/* A new key pair for every pairing (Section 2.3.6). */
	if ((c->p256 = btsm_p256_generate()) == NULL ||
	    btsm_p256_public(c->p256, &pdu[1], &pdu[1 + BTSM_P256_SIZE]) != 0) {
		fail(c, BTSM_ERR_UNSPECIFIED_REASON);
		return;
	}
	memcpy(c->pkax, &pdu[1], BTSM_P256_SIZE);
	pdu[0] = BTSM_PAIRING_PUBLIC_KEY;
	c->state = BTSM_SC_W4_PUBLIC_KEY;
	send_pdu(c, pdu, sizeof(pdu));
}

/*
 * Authentication stage 1 (Sections 2.3.5.6.2 and 2.3.5.6.3).  Just Works:
 * the responder commits first, so we only pick Na and wait.  Passkey
 * Entry: in round i we commit to bit i of the passkey, least significant
 * first (PROVENANCE.md, K25), and send Cai.
 */
static void
sc_stage1_round(struct btsm_conn *c)
{
	uint8_t cai[BTSM_KEY_SIZE], z;

	random_bytes(c->na, sizeof(c->na));
	c->state = BTSM_SC_W4_CONFIRM;
	if (!c->passkey_entry)
		return;

	z = 0x80 | ((c->passkey >> c->round) & 1);
	if (btsm_f4(c->pkax, c->pkbx, c->na, z, cai) != 0) {
		fail(c, BTSM_ERR_UNSPECIFIED_REASON);
		return;
	}
	send_value(c, BTSM_PAIRING_CONFIRM, cai, sizeof(cai));
}

/* Authentication stage 2 (Section 2.3.5.6.5): f5, then send Ea. */
static void
sc_stage2(struct btsm_conn *c)
{
	uint8_t ea[BTSM_KEY_SIZE];

	if (btsm_f5(c->dhkey, c->na, c->nb, c->iat, c->ia, c->rat, c->ra,
	    c->mackey, c->keys.ltk) != 0 ||
	    btsm_f6(c->mackey, c->na, c->nb, c->r, &c->preq[1], c->iat, c->ia,
	    c->rat, c->ra, ea) != 0) {
		fail(c, BTSM_ERR_UNSPECIFIED_REASON);
		return;
	}
	c->state = BTSM_SC_W4_DHKEY_CHECK;
	send_value(c, BTSM_PAIRING_DHKEY_CHECK, ea, sizeof(ea));
}

/* Encrypt the link with the STK or LTK (Sections 2.4.4.1, 3.5.4). */
static void
start_encryption(struct btsm_conn *c, const uint8_t key[BTSM_KEY_SIZE])
{
	static const uint8_t zero[8];

	c->state = BTSM_W4_ENCRYPTION;
	if (c->ops->encrypt(c->arg, key, 0, zero) != 0) {
		end(c, BTSM_FAILED);
		c->ops->failed(c->arg, BTSM_FAIL_ENCRYPTION, 0);
	}
}

static void
finish(struct btsm_conn *c)
{
	struct btsm_keys keys;

	keys = c->keys;
	end(c, BTSM_DONE);
	c->ops->paired(c->arg, &keys);
	explicit_bzero(&keys, sizeof(keys));
}

/*
 * The next key the Peripheral distributes, in the order of Section
 * 3.6.1, or 0 when it has sent them all.  We distribute none.
 */
static uint8_t
next_key(struct btsm_conn *c)
{

	switch (c->expect) {
	case 0:
		if (c->dist & BTSM_DIST_ENC_KEY)
			return (BTSM_ENCRYPTION_INFORMATION);
		/* FALLTHROUGH */
	case BTSM_CENTRAL_IDENTIFICATION:
		if (c->dist & BTSM_DIST_ID_KEY)
			return (BTSM_IDENTITY_INFORMATION);
		return (0);
	case BTSM_ENCRYPTION_INFORMATION:
		return (BTSM_CENTRAL_IDENTIFICATION);
	case BTSM_IDENTITY_INFORMATION:
		return (BTSM_IDENTITY_ADDRESS_INFORMATION);
	default:
		return (0);
	}
}

/* Pairing Response (Section 3.5.2): check it and choose the method. */
static void
got_response(struct btsm_conn *c, const uint8_t *pdu)
{
	uint8_t io, oob, auth, max, idist, rdist;

	io = pdu[1];
	oob = pdu[2];
	auth = pdu[3];
	max = pdu[4];
	idist = pdu[5];
	rdist = pdu[6];

	if (io > BTSM_IO_KEYBOARD_DISPLAY || oob > 1 || max < 7 || max > 16) {
		fail(c, BTSM_ERR_INVALID_PARAMETERS);
		return;
	}
	/* The Peripheral may not add keys we did not ask for (3.6.1). */
	if ((idist & ~c->preq[5] & (BTSM_DIST_ENC_KEY | BTSM_DIST_ID_KEY)) ||
	    (rdist & ~c->preq[6] & (BTSM_DIST_ENC_KEY | BTSM_DIST_ID_KEY))) {
		fail(c, BTSM_ERR_INVALID_PARAMETERS);
		return;
	}
	c->key_size = max < c->preq[4] ? max : c->preq[4];	/* 2.3.4 */
	if (c->key_size < BTSM_MIN_KEY_SIZE) {
		fail(c, BTSM_ERR_ENCRYPTION_KEY_SIZE);
		return;
	}
	memcpy(c->pres, pdu, BTSM_PAIRING_CMD_SIZE);
	c->sc = (auth & BTSM_AUTH_SC) != 0;

	/*
	 * Tables 2.6 and 2.7.  We have no OOB data.  In Secure Connections
	 * the Peripheral having ours would select OOB, which we cannot do.
	 * Otherwise our MITM flag makes the IO capabilities decide, and
	 * Table 2.8 for a DisplayOnly initiator gives Passkey Entry (we
	 * display) for a keyboard and Just Works for everything else.
	 */
	if (c->sc && oob) {
		fail(c, BTSM_ERR_OOB_NOT_AVAILABLE);
		return;
	}
	c->passkey_entry = io == BTSM_IO_KEYBOARD_ONLY ||
	    io == BTSM_IO_KEYBOARD_DISPLAY;
	memset(c->r, 0, sizeof(c->r));
	if (c->passkey_entry) {
		/* Random, new for each pairing (Section 2.3.5.3) */
		c->passkey = arc4random_uniform(1000000);
		passkey_value(c->r, c->passkey);
		c->ops->passkey(c->arg, c->passkey);
	}

	/* Secure Connections only if both support it (Section 3.5.1). */
	c->dist = rdist & (BTSM_DIST_ENC_KEY | BTSM_DIST_ID_KEY);
	if (c->sc) {
		c->dist &= ~BTSM_DIST_ENC_KEY;	/* ignored in SC (3.6.1) */
		sc_start(c);
	} else
		legacy_start(c);
}

/* The Peripheral's public key (Section 2.3.5.6.1). */
static void
got_public_key(struct btsm_conn *c, const uint8_t *pdu)
{
	const uint8_t *x, *y;

	x = &pdu[1];
	y = &pdu[1 + BTSM_P256_SIZE];
	if (memcmp(x, btsm_debug_pkx, BTSM_P256_SIZE) == 0) {
		fail(c, BTSM_ERR_INVALID_PARAMETERS);
		return;
	}
	/* Same X as ours, or not on the curve: DHKey Check Failed. */
	if (memcmp(x, c->pkax, BTSM_P256_SIZE) == 0 ||
	    btsm_p256_dhkey(c->p256, x, y, c->dhkey) != 0) {
		fail(c, BTSM_ERR_DHKEY_CHECK_FAILED);
		return;
	}
	memcpy(c->pkbx, x, BTSM_P256_SIZE);
	btsm_p256_free(c->p256);
	c->p256 = NULL;
	c->round = 0;
	sc_stage1_round(c);
}

static void
got_confirm(struct btsm_conn *c, const uint8_t *pdu)
{

	memcpy(c->sconfirm, &pdu[1], BTSM_KEY_SIZE);
	if (c->state == BTSM_LP_W4_CONFIRM) {
		c->state = BTSM_LP_W4_RANDOM;
		send_value(c, BTSM_PAIRING_RANDOM, c->mrand, BTSM_KEY_SIZE);
	} else {
		c->state = BTSM_SC_W4_RANDOM;
		send_value(c, BTSM_PAIRING_RANDOM, c->na, BTSM_KEY_SIZE);
	}
}

/* Legacy: check the Peripheral's confirm, make the STK (2.3.5.5). */
static void
legacy_got_random(struct btsm_conn *c, const uint8_t *pdu)
{
	uint8_t srand[BTSM_KEY_SIZE], confirm[BTSM_KEY_SIZE];
	uint8_t stk[BTSM_KEY_SIZE];

	memcpy(srand, &pdu[1], BTSM_KEY_SIZE);
	if (btsm_c1(c->tk, srand, c->preq, c->pres, c->iat, c->ia, c->rat,
	    c->ra, confirm) != 0 ||
	    btsm_s1(c->tk, srand, c->mrand, stk) != 0) {
		fail(c, BTSM_ERR_UNSPECIFIED_REASON);
		return;
	}
	if (timingsafe_bcmp(confirm, c->sconfirm, BTSM_KEY_SIZE) != 0 ||
	    memcmp(c->sconfirm, c->mconfirm, BTSM_KEY_SIZE) == 0) {
		explicit_bzero(stk, sizeof(stk));
		fail(c, BTSM_ERR_CONFIRM_VALUE_FAILED);
		return;
	}
	mask_key(stk, c->key_size);
	start_encryption(c, stk);
	explicit_bzero(stk, sizeof(stk));
}

/* SC: check Cb or Cbi (Figures 2.3 and 2.4, steps 6a and 8a). */
static void
sc_got_random(struct btsm_conn *c, const uint8_t *pdu)
{
	uint8_t confirm[BTSM_KEY_SIZE], z;

	memcpy(c->nb, &pdu[1], BTSM_KEY_SIZE);
	z = c->passkey_entry ? 0x80 | ((c->passkey >> c->round) & 1) : 0;
	if (btsm_f4(c->pkbx, c->pkax, c->nb, z, confirm) != 0) {
		fail(c, BTSM_ERR_UNSPECIFIED_REASON);
		return;
	}
	if (timingsafe_bcmp(confirm, c->sconfirm, BTSM_KEY_SIZE) != 0) {
		fail(c, BTSM_ERR_CONFIRM_VALUE_FAILED);
		return;
	}
	if (c->passkey_entry && ++c->round < 20) {
		sc_stage1_round(c);
		return;
	}
	sc_stage2(c);			/* Na = Na20, Nb = Nb20 */
}

/* SC: check Eb, then encrypt with the LTK (Section 2.3.5.6.5). */
static void
got_dhkey_check(struct btsm_conn *c, const uint8_t *pdu)
{
	uint8_t eb[BTSM_KEY_SIZE];

	if (btsm_f6(c->mackey, c->nb, c->na, c->r, &c->pres[1], c->rat, c->ra,
	    c->iat, c->ia, eb) != 0) {
		fail(c, BTSM_ERR_UNSPECIFIED_REASON);
		return;
	}
	if (timingsafe_bcmp(eb, &pdu[1], BTSM_KEY_SIZE) != 0) {
		fail(c, BTSM_ERR_DHKEY_CHECK_FAILED);
		return;
	}
	mask_key(c->keys.ltk, c->key_size);
	c->keys.have_ltk = 1;
	start_encryption(c, c->keys.ltk);
}

/* Key distribution (Sections 3.6.2 to 3.6.5). */
static void
got_key(struct btsm_conn *c, const uint8_t *pdu)
{
	static const uint8_t zero[BTSM_KEY_SIZE];

	switch (pdu[0]) {
	case BTSM_ENCRYPTION_INFORMATION:
		memcpy(c->keys.ltk, &pdu[1], BTSM_KEY_SIZE);
		mask_key(c->keys.ltk, c->key_size);
		break;
	case BTSM_CENTRAL_IDENTIFICATION:
		c->keys.ediv = le16dec(&pdu[1]);
		memcpy(c->keys.rand, &pdu[3], sizeof(c->keys.rand));
		c->keys.have_ltk = 1;
		break;
	case BTSM_IDENTITY_INFORMATION:
		/* All zeros: no resolvable private address (3.6.4). */
		memcpy(c->keys.irk, &pdu[1], BTSM_KEY_SIZE);
		c->keys.have_irk = memcmp(c->keys.irk, zero,
		    BTSM_KEY_SIZE) != 0;
		break;
	case BTSM_IDENTITY_ADDRESS_INFORMATION:
		if (pdu[1] > 1) {
			fail(c, BTSM_ERR_INVALID_PARAMETERS);
			return;
		}
		c->keys.id_addr_type = pdu[1];
		memcpy(c->keys.id_addr, &pdu[2], BTSM_ADDR_SIZE);
		c->keys.have_id_addr = 1;
		break;
	}
	c->expect = pdu[0];
	if ((c->expect = next_key(c)) == 0)
		finish(c);
}

/* Feed in the key PDUs that arrived early. */
static void
replay(struct btsm_conn *c)
{
	uint8_t pdu[1 + BTSM_KEY_SIZE];
	size_t len;
	int i, n;

	n = c->npending;
	c->npending = 0;
	for (i = 0; i < n && c->state == BTSM_W4_KEYS; i++) {
		len = c->pendlen[i];
		memcpy(pdu, c->pending[i], len);
		btsm_input(c, pdu, len);
	}
	explicit_bzero(pdu, sizeof(pdu));
	explicit_bzero(c->pending, sizeof(c->pending));
}

/* The encryption the engine asked for finished; status 0 is success. */
void
btsm_encrypted(struct btsm_conn *c, uint8_t status)
{

	if (c->state != BTSM_W4_ENCRYPTION)
		return;
	if (status != 0) {
		end(c, BTSM_FAILED);
		c->ops->failed(c->arg, BTSM_FAIL_ENCRYPTION, status);
		return;
	}
	c->keys.key_size = c->key_size;
	c->keys.sc = c->sc;
	/* Table 2.8: only Secure Connections Passkey Entry is MITM. */
	c->keys.authenticated = c->sc && c->passkey_entry;

	c->expect = 0;
	if ((c->expect = next_key(c)) == 0) {
		finish(c);
		return;
	}
	c->state = BTSM_W4_KEYS;
	replay(c);
}

/* Expected length of each command (Section 3.5 and 3.6), or 0. */
static size_t
pdu_length(uint8_t code)
{

	switch (code) {
	case BTSM_PAIRING_REQUEST:
	case BTSM_PAIRING_RESPONSE:
		return (BTSM_PAIRING_CMD_SIZE);
	case BTSM_PAIRING_CONFIRM:
	case BTSM_PAIRING_RANDOM:
	case BTSM_ENCRYPTION_INFORMATION:
	case BTSM_IDENTITY_INFORMATION:
	case BTSM_PAIRING_DHKEY_CHECK:
		return (1 + BTSM_KEY_SIZE);
	case BTSM_PAIRING_FAILED:
	case BTSM_SECURITY_REQUEST:
	case BTSM_PAIRING_KEYPRESS:
		return (2);
	case BTSM_CENTRAL_IDENTIFICATION:
		return (1 + 2 + 8);
	case BTSM_IDENTITY_ADDRESS_INFORMATION:
		return (1 + 1 + BTSM_ADDR_SIZE);
	case BTSM_PAIRING_PUBLIC_KEY:
		return (1 + 2 * BTSM_P256_SIZE);
	default:
		return (0);
	}
}

/* A PDU arrived on the SMP channel. */
void
btsm_input(struct btsm_conn *c, const uint8_t *pdu, size_t len)
{
	size_t want;

	if (len < 1 || c->timed_out)
		return;
	if ((want = pdu_length(pdu[0])) == 0)
		return;			/* reserved code: ignore (3.3) */
	if (len != want) {
		if (btsm_busy(c))
			fail(c, BTSM_ERR_INVALID_PARAMETERS);
		return;
	}

	switch (pdu[0]) {
	case BTSM_PAIRING_FAILED:
		if (btsm_busy(c)) {
			end(c, BTSM_FAILED);
			c->ops->failed(c->arg, BTSM_FAIL_REMOTE, pdu[1]);
		}
		return;
	case BTSM_SECURITY_REQUEST:
		/* Ignored while pairing (Section 2.4.6). */
		if (!btsm_busy(c))
			c->ops->security_request(c->arg, pdu[1]);
		return;
	case BTSM_PAIRING_KEYPRESS:
		if (btsm_busy(c))
			timer_reset(c);
		return;
	case BTSM_PAIRING_REQUEST:
		/* Only a Central initiates (Section 2.4). */
		if (!btsm_busy(c)) {
			uint8_t f[2] = { BTSM_PAIRING_FAILED,
			    BTSM_ERR_PAIRING_NOT_SUPPORTED };

			c->ops->send(c->arg, f, sizeof(f));
		} else
			fail(c, BTSM_ERR_UNSPECIFIED_REASON);
		return;
	}

	switch (c->state) {
	case BTSM_W4_RESPONSE:
		if (pdu[0] == BTSM_PAIRING_RESPONSE) {
			got_response(c, pdu);
			return;
		}
		break;
	case BTSM_LP_W4_CONFIRM:
	case BTSM_SC_W4_CONFIRM:
		if (pdu[0] == BTSM_PAIRING_CONFIRM) {
			got_confirm(c, pdu);
			return;
		}
		break;
	case BTSM_LP_W4_RANDOM:
		if (pdu[0] == BTSM_PAIRING_RANDOM) {
			legacy_got_random(c, pdu);
			return;
		}
		break;
	case BTSM_SC_W4_RANDOM:
		if (pdu[0] == BTSM_PAIRING_RANDOM) {
			sc_got_random(c, pdu);
			return;
		}
		break;
	case BTSM_SC_W4_PUBLIC_KEY:
		if (pdu[0] == BTSM_PAIRING_PUBLIC_KEY) {
			got_public_key(c, pdu);
			return;
		}
		break;
	case BTSM_SC_W4_DHKEY_CHECK:
		if (pdu[0] == BTSM_PAIRING_DHKEY_CHECK) {
			got_dhkey_check(c, pdu);
			return;
		}
		break;
	case BTSM_W4_KEYS:
		if (pdu[0] == c->expect) {
			got_key(c, pdu);
			return;
		}
		break;
	case BTSM_IDLE:
	case BTSM_DONE:
	case BTSM_FAILED:
		return;			/* nothing in progress: ignore */
	case BTSM_W4_ENCRYPTION:
		if (pdu[0] >= BTSM_ENCRYPTION_INFORMATION &&
		    pdu[0] <= BTSM_IDENTITY_ADDRESS_INFORMATION &&
		    c->npending < (int)nitems(c->pending)) {
			memcpy(c->pending[c->npending], pdu, len);
			c->pendlen[c->npending++] = len;
			return;
		}
		break;
	}
	fail(c, BTSM_ERR_UNSPECIFIED_REASON);
}
