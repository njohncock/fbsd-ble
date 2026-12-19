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
 * Tests for btsm.c, the Central side of the Security Manager Protocol.
 * A simulated Peripheral runs the responder side of each method from the
 * specification (Bluetooth Core v7.0, Vol 3, Part H, Sections 2.3.5 and
 * 3.6) on btsm_crypto.c, and a simulated controller checks that both
 * sides arrive at the same key before reporting the link encrypted.
 */

#include <sys/param.h>
#include <sys/endian.h>

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <atf-c.h>

#include "btsm.h"

#define	QLEN	64

struct pdu {
	uint8_t		b[BTSM_MAX_PDU];
	size_t		len;
};

struct queue {
	struct pdu	q[QLEN];
	int		head, tail;
};

/* What the Peripheral is and how it misbehaves. */
struct periph_cfg {
	uint8_t		io;
	int		sc;
	uint8_t		max_key;
	uint8_t		rdist;		/* keys it distributes */
	uint8_t		idist;
	int		wrong_passkey;	/* "user" types another number */
	int		bad_confirm;	/* send a wrong Cb / Sconfirm */
	int		bad_check;	/* send a wrong Eb */
	int		invalid_pk;	/* public key not on the curve */
	int		debug_pk;	/* use the debug key pair */
	int		short_pdu;	/* send a truncated Pairing Response */
	int		early_keys;	/* keys before the encryption event */
	int		silent;		/* never answer */
	uint8_t		enc_status;	/* controller result */
};

static struct {
	struct periph_cfg	cfg;
	struct queue		to_periph, to_central;

	/* Peripheral state */
	uint8_t		preq[7], pres[7];
	uint8_t		tk[16], srand[16], mconfirm[16];
	struct btsm_p256 *key;
	uint8_t		pkax[32], pkay[32], pkbx[32], pkby[32], dhkey[32];
	uint8_t		na[16], nb[16], cai[16];
	int		round;
	uint8_t		r[16];
	uint8_t		expect_key[16];	/* what the link should use */
	uint8_t		ltk[16], rand[8], irk[16], id[6];
	uint16_t	ediv;

	/* Central's side as seen by the test */
	int		encrypt_req;
	uint8_t		enc_key[16];
	uint32_t	shown_passkey;
	int		npasskey;
	int		paired, failed, how, nsecreq;
	int		sent_failed;	/* Pairing Failed sent, + reason */
	uint8_t		reason, secreq_auth;
	struct btsm_keys keys;
} S;

static const uint8_t IA[6] = { 0x11, 0x22, 0x33, 0x44, 0x55, 0x66 };
static const uint8_t RA[6] = { 0xa1, 0xa2, 0xa3, 0xa4, 0xa5, 0xc6 };
#define	IAT	0	/* public */
#define	RAT	1	/* random */

static void
push(struct queue *q, const uint8_t *b, size_t len)
{

	ATF_REQUIRE(len <= BTSM_MAX_PDU);
	ATF_REQUIRE(q->tail - q->head < QLEN);
	memcpy(q->q[q->tail % QLEN].b, b, len);
	q->q[q->tail % QLEN].len = len;
	q->tail++;
}

static int
pop(struct queue *q, struct pdu *p)
{

	if (q->head == q->tail)
		return (0);
	*p = q->q[q->head++ % QLEN];
	return (1);
}

static void
psend(uint8_t code, const uint8_t *v, size_t len)
{
	uint8_t b[BTSM_MAX_PDU];

	b[0] = code;
	memcpy(&b[1], v, len);
	push(&S.to_central, b, len + 1);
}

static void
pfail(uint8_t reason)
{

	psend(BTSM_PAIRING_FAILED, &reason, 1);
}

/* --- The Central's callbacks --- */

static int
cb_send(void *arg __unused, const uint8_t *pdu, size_t len)
{

	if (pdu[0] == BTSM_PAIRING_FAILED && len == 2)
		S.sent_failed = 0x100 | pdu[1];
	push(&S.to_periph, pdu, len);
	return (0);
}

static int
cb_encrypt(void *arg __unused, const uint8_t ltk[16], uint16_t ediv,
    const uint8_t rand[8])
{
	static const uint8_t zero[8];

	ATF_CHECK_EQ(0, ediv);
	ATF_CHECK(memcmp(rand, zero, 8) == 0);
	memcpy(S.enc_key, ltk, 16);
	S.encrypt_req = 1;
	return (0);
}

static void
cb_passkey(void *arg __unused, uint32_t passkey)
{

	ATF_CHECK(passkey <= 999999);
	S.shown_passkey = passkey;
	S.npasskey++;
}

static void
cb_security_request(void *arg __unused, uint8_t auth)
{

	S.nsecreq++;
	S.secreq_auth = auth;
}

static void
cb_paired(void *arg __unused, const struct btsm_keys *keys)
{

	S.paired++;
	S.keys = *keys;
}

static void
cb_failed(void *arg __unused, int how, uint8_t reason)
{

	S.failed++;
	S.how = how;
	S.reason = reason;
}

static const struct btsm_ops ops = {
	.send = cb_send,
	.encrypt = cb_encrypt,
	.passkey = cb_passkey,
	.security_request = cb_security_request,
	.paired = cb_paired,
	.failed = cb_failed,
};

/* --- The Peripheral --- */

static uint32_t
typed_passkey(void)
{

	return (S.cfg.wrong_passkey ? (S.shown_passkey + 1) % 1000000 :
	    S.shown_passkey);
}

static void
passkey_r(uint8_t r[16], uint32_t passkey)
{

	memset(r, 0, 16);
	le32enc(r, passkey);
}

static void
p_request(const struct pdu *p)
{
	uint8_t auth;

	memcpy(S.preq, p->b, 7);
	auth = BTSM_AUTH_BONDING | (S.cfg.sc ? BTSM_AUTH_SC : 0);
	S.pres[0] = BTSM_PAIRING_RESPONSE;
	S.pres[1] = S.cfg.io;
	S.pres[2] = 0;
	S.pres[3] = auth;
	S.pres[4] = S.cfg.max_key;
	S.pres[5] = S.cfg.idist;
	S.pres[6] = S.cfg.rdist;
	push(&S.to_central, S.pres, S.cfg.short_pdu ? 6 : 7);
}

/* Legacy (Section 2.3.5.5), responder side. */
static void
p_legacy_confirm(const struct pdu *p)
{
	uint8_t sconfirm[16];

	memcpy(S.mconfirm, &p->b[1], 16);
	memset(S.tk, 0, 16);
	if (S.cfg.io == BTSM_IO_KEYBOARD_ONLY ||
	    S.cfg.io == BTSM_IO_KEYBOARD_DISPLAY)
		passkey_r(S.tk, typed_passkey());
	arc4random_buf(S.srand, 16);
	ATF_REQUIRE(btsm_c1(S.tk, S.srand, S.preq, S.pres, IAT, IA, RAT, RA,
	    sconfirm) == 0);
	if (S.cfg.bad_confirm)
		sconfirm[0] ^= 1;
	psend(BTSM_PAIRING_CONFIRM, sconfirm, 16);
}

static void
p_legacy_random(const struct pdu *p)
{
	uint8_t c[16];

	ATF_REQUIRE(btsm_c1(S.tk, &p->b[1], S.preq, S.pres, IAT, IA, RAT, RA,
	    c) == 0);
	if (memcmp(c, S.mconfirm, 16) != 0) {
		pfail(BTSM_ERR_CONFIRM_VALUE_FAILED);
		return;
	}
	psend(BTSM_PAIRING_RANDOM, S.srand, 16);
	ATF_REQUIRE(btsm_s1(S.tk, S.srand, &p->b[1], S.expect_key) == 0);
}

/* Secure Connections (Section 2.3.5.6), responder side. */
static int
p_passkey_method(void)
{

	return (S.cfg.io == BTSM_IO_KEYBOARD_ONLY ||
	    S.cfg.io == BTSM_IO_KEYBOARD_DISPLAY);
}

static void
p_sc_round(void)
{
	uint8_t cb[16], z;

	arc4random_buf(S.nb, 16);
	z = p_passkey_method() ? 0x80 | ((typed_passkey() >> S.round) & 1) : 0;
	ATF_REQUIRE(btsm_f4(S.pkbx, S.pkax, S.nb, z, cb) == 0);
	if (S.cfg.bad_confirm)
		cb[0] ^= 1;
	psend(BTSM_PAIRING_CONFIRM, cb, 16);
}

static void
p_public_key(const struct pdu *p)
{
	/* Vol 2, Part G, 7.1.2, data set 1: A is the debug key pair. */
	static const uint8_t dpriv[32] = {
		0xbd, 0x1a, 0x3c, 0xcd, 0xa6, 0xb8, 0x99, 0x58,
		0x99, 0xb7, 0x40, 0xeb, 0x7b, 0x60, 0xff, 0x4a,
		0x50, 0x3f, 0x10, 0xd2, 0xe3, 0xb3, 0xc9, 0x74,
		0x38, 0x5f, 0xc5, 0xa3, 0xd4, 0xf6, 0x49, 0x3f };
	static const uint8_t dx[32] = {
		0xe6, 0x9d, 0x35, 0x0e, 0x48, 0x01, 0x03, 0xcc,
		0xdb, 0xfd, 0xf4, 0xac, 0x11, 0x91, 0xf4, 0xef,
		0xb9, 0xa5, 0xf9, 0xe9, 0xa7, 0x83, 0x2c, 0x5e,
		0x2c, 0xbe, 0x97, 0xf2, 0xd2, 0x03, 0xb0, 0x20 };
	static const uint8_t dy[32] = {
		0x8b, 0xd2, 0x89, 0x15, 0xd0, 0x8e, 0x1c, 0x74,
		0x24, 0x30, 0xed, 0x8f, 0xc2, 0x45, 0x63, 0x76,
		0x5c, 0x15, 0x52, 0x5a, 0xbf, 0x9a, 0x32, 0x63,
		0x6d, 0xeb, 0x2a, 0x65, 0x49, 0x9c, 0x80, 0xdc };
	uint8_t b[64];

	memcpy(S.pkax, &p->b[1], 32);
	memcpy(S.pkay, &p->b[33], 32);
	if (S.cfg.debug_pk)
		S.key = btsm_p256_import(dpriv, dx, dy);
	else
		S.key = btsm_p256_generate();
	ATF_REQUIRE(S.key != NULL);
	ATF_REQUIRE(btsm_p256_public(S.key, S.pkbx, S.pkby) == 0);
	ATF_REQUIRE(btsm_p256_dhkey(S.key, S.pkax, S.pkay, S.dhkey) == 0);
	memcpy(b, S.pkbx, 32);
	memcpy(&b[32], S.pkby, 32);
	if (S.cfg.invalid_pk)
		b[32] ^= 1;
	psend(BTSM_PAIRING_PUBLIC_KEY, b, 64);

	S.round = 0;
	if (!p_passkey_method())
		p_sc_round();		/* Just Works: Cb first (Figure 2.3) */
}

static void
p_sc_confirm(const struct pdu *p)
{

	/* Passkey Entry: Cai arrives, we answer with Cbi (Figure 2.4). */
	memcpy(S.cai, &p->b[1], 16);
	p_sc_round();
}

static void
p_sc_random(const struct pdu *p)
{
	uint8_t c[16], z;

	memcpy(S.na, &p->b[1], 16);
	if (p_passkey_method()) {
		z = 0x80 | ((typed_passkey() >> S.round) & 1);
		ATF_REQUIRE(btsm_f4(S.pkax, S.pkbx, S.na, z, c) == 0);
		if (memcmp(c, S.cai, 16) != 0) {
			pfail(BTSM_ERR_CONFIRM_VALUE_FAILED);
			return;
		}
		S.round++;
	}
	psend(BTSM_PAIRING_RANDOM, S.nb, 16);
}

static void
p_dhkey_check(const struct pdu *p)
{
	uint8_t mackey[16], ltk[16], ea[16], eb[16];

	memset(S.r, 0, 16);
	if (p_passkey_method())
		passkey_r(S.r, typed_passkey());
	ATF_REQUIRE(btsm_f5(S.dhkey, S.na, S.nb, IAT, IA, RAT, RA, mackey,
	    ltk) == 0);
	ATF_REQUIRE(btsm_f6(mackey, S.na, S.nb, S.r, &S.preq[1], IAT, IA, RAT,
	    RA, ea) == 0);
	if (memcmp(ea, &p->b[1], 16) != 0) {
		pfail(BTSM_ERR_DHKEY_CHECK_FAILED);
		return;
	}
	ATF_REQUIRE(btsm_f6(mackey, S.nb, S.na, S.r, &S.pres[1], RAT, RA, IAT,
	    IA, eb) == 0);
	if (S.cfg.bad_check)
		eb[0] ^= 1;
	psend(BTSM_PAIRING_DHKEY_CHECK, eb, 16);
	memcpy(S.expect_key, ltk, 16);
}

/* Key distribution (Section 3.6.1), after encryption. */
static void
p_distribute(void)
{
	uint8_t b[10], a[7];

	if (!S.cfg.sc && (S.cfg.rdist & BTSM_DIST_ENC_KEY)) {
		arc4random_buf(S.ltk, 16);
		arc4random_buf(S.rand, 8);
		S.ediv = 0xbeef;
		psend(BTSM_ENCRYPTION_INFORMATION, S.ltk, 16);
		le16enc(b, S.ediv);
		memcpy(&b[2], S.rand, 8);
		psend(BTSM_CENTRAL_IDENTIFICATION, b, 10);
	}
	if (S.cfg.rdist & BTSM_DIST_ID_KEY) {
		arc4random_buf(S.irk, 16);
		memcpy(S.id, RA, 6);
		S.id[5] |= 0xc0;		/* static random */
		psend(BTSM_IDENTITY_INFORMATION, S.irk, 16);
		a[0] = 1;
		memcpy(&a[1], S.id, 6);
		psend(BTSM_IDENTITY_ADDRESS_INFORMATION, a, 7);
	}
}

static void
periph_input(const struct pdu *p)
{

	if (S.cfg.silent)
		return;
	switch (p->b[0]) {
	case BTSM_PAIRING_REQUEST:
		p_request(p);
		break;
	case BTSM_PAIRING_CONFIRM:
		if (S.cfg.sc)
			p_sc_confirm(p);
		else
			p_legacy_confirm(p);
		break;
	case BTSM_PAIRING_RANDOM:
		if (S.cfg.sc)
			p_sc_random(p);
		else
			p_legacy_random(p);
		break;
	case BTSM_PAIRING_PUBLIC_KEY:
		p_public_key(p);
		break;
	case BTSM_PAIRING_DHKEY_CHECK:
		p_dhkey_check(p);
		break;
	case BTSM_PAIRING_FAILED:
		break;
	default:
		atf_tc_fail("peripheral got unexpected code %#x", p->b[0]);
	}
}

/* Pass PDUs both ways, and play the controller, until nothing moves. */
static void
run(struct btsm_conn *c)
{
	struct pdu p;
	int moved;

	do {
		moved = 0;
		while (pop(&S.to_periph, &p)) {
			periph_input(&p);
			moved = 1;
		}
		while (pop(&S.to_central, &p)) {
			btsm_input(c, p.b, p.len);
			moved = 1;
		}
		if (S.encrypt_req) {
			S.encrypt_req = 0;
			moved = 1;
			if (S.cfg.enc_status == 0)
				ATF_CHECK_MSG(memcmp(S.enc_key, S.expect_key,
				    16) == 0, "both sides must use one key");
			if (S.cfg.early_keys) {
				p_distribute();
				while (pop(&S.to_central, &p))
					btsm_input(c, p.b, p.len);
			}
			btsm_encrypted(c, S.cfg.enc_status);
			if (!S.cfg.early_keys && S.cfg.enc_status == 0)
				p_distribute();
		}
	} while (moved);
}

static struct btsm_conn *
setup(uint8_t io, int sc)
{
	struct btsm_conn *c;

	memset(&S, 0, sizeof(S));
	S.cfg.io = io;
	S.cfg.sc = sc;
	S.cfg.max_key = 16;
	S.cfg.rdist = BTSM_DIST_ENC_KEY | BTSM_DIST_ID_KEY;
	ATF_REQUIRE((c = btsm_conn_new(&ops, NULL, IAT, IA, RAT, RA)) != NULL);
	return (c);
}

static void
teardown(struct btsm_conn *c)
{

	btsm_conn_free(c);
	btsm_p256_free(S.key);
}

static void
check_paired(int sc, int auth)
{

	ATF_REQUIRE_EQ_MSG(0, S.failed, "failed: how %d reason %#x", S.how,
	    S.reason);
	ATF_REQUIRE_EQ(1, S.paired);
	ATF_CHECK_EQ(sc, S.keys.sc);
	ATF_CHECK_EQ(auth, S.keys.authenticated);
	ATF_CHECK_EQ(16, S.keys.key_size);
	ATF_CHECK_EQ(1, S.keys.have_ltk);
	if (sc)
		ATF_CHECK(memcmp(S.keys.ltk, S.expect_key, 16) == 0);
	else {
		ATF_CHECK(memcmp(S.keys.ltk, S.ltk, 16) == 0);
		ATF_CHECK_EQ(S.ediv, S.keys.ediv);
		ATF_CHECK(memcmp(S.keys.rand, S.rand, 8) == 0);
	}
	ATF_CHECK_EQ(1, S.keys.have_irk);
	ATF_CHECK(memcmp(S.keys.irk, S.irk, 16) == 0);
	ATF_CHECK_EQ(1, S.keys.have_id_addr);
	ATF_CHECK_EQ(1, S.keys.id_addr_type);
	ATF_CHECK(memcmp(S.keys.id_addr, S.id, 6) == 0);
}

static void
check_failed(int how, uint8_t reason)
{

	ATF_CHECK_EQ(0, S.paired);
	ATF_REQUIRE_EQ(1, S.failed);
	ATF_CHECK_EQ_MSG(how, S.how, "how %d, wanted %d", S.how, how);
	ATF_CHECK_EQ_MSG(reason, S.reason, "reason %#x, wanted %#x",
	    S.reason, reason);
	/* A local failure is told to the peer (Section 3.5.5). */
	if (how == BTSM_FAIL_LOCAL)
		ATF_CHECK_EQ(0x100 | reason, S.sent_failed);
	else
		ATF_CHECK_EQ(0, S.sent_failed);
}

/* Our Pairing Request (Section 3.5.1, design D8). */
ATF_TC_WITHOUT_HEAD(pairing_request);
ATF_TC_BODY(pairing_request, tc)
{
	struct btsm_conn *c;
	struct pdu p;

	c = setup(BTSM_IO_NO_INPUT_NO_OUTPUT, 0);
	S.cfg.silent = 1;
	ATF_REQUIRE(btsm_pair(c) == 0);
	ATF_REQUIRE(pop(&S.to_periph, &p));
	ATF_REQUIRE_EQ(7, p.len);
	ATF_CHECK_EQ(BTSM_PAIRING_REQUEST, p.b[0]);
	ATF_CHECK_EQ(BTSM_IO_DISPLAY_ONLY, p.b[1]);
	ATF_CHECK_EQ(0, p.b[2]);
	ATF_CHECK_EQ(BTSM_AUTH_BONDING | BTSM_AUTH_MITM | BTSM_AUTH_SC |
	    BTSM_AUTH_CT2, p.b[3]);
	ATF_CHECK_EQ(16, p.b[4]);
	ATF_CHECK_EQ(0, p.b[5]);
	ATF_CHECK_EQ(BTSM_DIST_ENC_KEY | BTSM_DIST_ID_KEY, p.b[6]);
	ATF_CHECK(btsm_busy(c));
	ATF_CHECK(btsm_deadline(c) != 0);
	ATF_CHECK(btsm_pair(c) == -1);		/* already pairing */
	teardown(c);
}

ATF_TC_WITHOUT_HEAD(legacy_just_works);
ATF_TC_BODY(legacy_just_works, tc)
{
	struct btsm_conn *c;

	c = setup(BTSM_IO_NO_INPUT_NO_OUTPUT, 0);
	ATF_REQUIRE(btsm_pair(c) == 0);
	run(c);
	check_paired(0, 0);
	ATF_CHECK_EQ(0, S.npasskey);
	ATF_CHECK(!btsm_busy(c));
	ATF_CHECK_EQ(0, btsm_deadline(c));
	teardown(c);
}

/* Table 2.8: a keyboard gets Passkey Entry, unauthenticated in legacy. */
ATF_TC_WITHOUT_HEAD(legacy_passkey);
ATF_TC_BODY(legacy_passkey, tc)
{
	struct btsm_conn *c;

	c = setup(BTSM_IO_KEYBOARD_ONLY, 0);
	ATF_REQUIRE(btsm_pair(c) == 0);
	run(c);
	ATF_CHECK_EQ(1, S.npasskey);
	check_paired(0, 0);
	teardown(c);
}

ATF_TC_WITHOUT_HEAD(legacy_wrong_passkey);
ATF_TC_BODY(legacy_wrong_passkey, tc)
{
	struct btsm_conn *c;

	c = setup(BTSM_IO_KEYBOARD_DISPLAY, 0);
	S.cfg.wrong_passkey = 1;
	ATF_REQUIRE(btsm_pair(c) == 0);
	run(c);
	/*
	 * The responder checks first, on LP_RAND_I (Section 2.3.5.5), and
	 * sends Pairing Failed.
	 */
	check_failed(BTSM_FAIL_REMOTE, BTSM_ERR_CONFIRM_VALUE_FAILED);
	teardown(c);
}

ATF_TC_WITHOUT_HEAD(legacy_bad_confirm);
ATF_TC_BODY(legacy_bad_confirm, tc)
{
	struct btsm_conn *c;

	c = setup(BTSM_IO_NO_INPUT_NO_OUTPUT, 0);
	S.cfg.bad_confirm = 1;
	ATF_REQUIRE(btsm_pair(c) == 0);
	run(c);
	check_failed(BTSM_FAIL_LOCAL, BTSM_ERR_CONFIRM_VALUE_FAILED);
	teardown(c);
}

ATF_TC_WITHOUT_HEAD(sc_just_works);
ATF_TC_BODY(sc_just_works, tc)
{
	struct btsm_conn *c;

	c = setup(BTSM_IO_DISPLAY_YES_NO, 1);
	ATF_REQUIRE(btsm_pair(c) == 0);
	run(c);
	check_paired(1, 0);
	ATF_CHECK_EQ(0, S.npasskey);
	ATF_CHECK_EQ(0, S.keys.ediv);
	teardown(c);
}

/* Table 2.8: Secure Connections Passkey Entry is authenticated. */
ATF_TC_WITHOUT_HEAD(sc_passkey);
ATF_TC_BODY(sc_passkey, tc)
{
	struct btsm_conn *c;

	c = setup(BTSM_IO_KEYBOARD_ONLY, 1);
	ATF_REQUIRE(btsm_pair(c) == 0);
	run(c);
	ATF_CHECK_EQ(1, S.npasskey);
	ATF_CHECK_EQ(20, S.round);
	check_paired(1, 1);
	teardown(c);
}

ATF_TC_WITHOUT_HEAD(sc_wrong_passkey);
ATF_TC_BODY(sc_wrong_passkey, tc)
{
	struct btsm_conn *c;

	c = setup(BTSM_IO_KEYBOARD_DISPLAY, 1);
	S.cfg.wrong_passkey = 1;
	ATF_REQUIRE(btsm_pair(c) == 0);
	run(c);
	/* Whichever side meets the differing bit first fails it. */
	ATF_CHECK_EQ(0, S.paired);
	ATF_REQUIRE_EQ(1, S.failed);
	ATF_CHECK(S.how == BTSM_FAIL_LOCAL || S.how == BTSM_FAIL_REMOTE);
	ATF_CHECK_EQ(BTSM_ERR_CONFIRM_VALUE_FAILED, S.reason);
	teardown(c);
}

ATF_TC_WITHOUT_HEAD(sc_bad_confirm);
ATF_TC_BODY(sc_bad_confirm, tc)
{
	struct btsm_conn *c;

	c = setup(BTSM_IO_NO_INPUT_NO_OUTPUT, 1);
	S.cfg.bad_confirm = 1;
	ATF_REQUIRE(btsm_pair(c) == 0);
	run(c);
	check_failed(BTSM_FAIL_LOCAL, BTSM_ERR_CONFIRM_VALUE_FAILED);
	teardown(c);
}

ATF_TC_WITHOUT_HEAD(sc_bad_dhkey_check);
ATF_TC_BODY(sc_bad_dhkey_check, tc)
{
	struct btsm_conn *c;

	c = setup(BTSM_IO_NO_INPUT_NO_OUTPUT, 1);
	S.cfg.bad_check = 1;
	ATF_REQUIRE(btsm_pair(c) == 0);
	run(c);
	check_failed(BTSM_FAIL_LOCAL, BTSM_ERR_DHKEY_CHECK_FAILED);
	teardown(c);
}

/* Section 2.3.5.6.1 and 3.5.5: invalid key, DHKey Check Failed. */
ATF_TC_WITHOUT_HEAD(sc_invalid_public_key);
ATF_TC_BODY(sc_invalid_public_key, tc)
{
	struct btsm_conn *c;

	c = setup(BTSM_IO_NO_INPUT_NO_OUTPUT, 1);
	S.cfg.invalid_pk = 1;
	ATF_REQUIRE(btsm_pair(c) == 0);
	run(c);
	check_failed(BTSM_FAIL_LOCAL, BTSM_ERR_DHKEY_CHECK_FAILED);
	teardown(c);
}

/* Section 2.3.5.6.1: we are not in debug mode. */
ATF_TC_WITHOUT_HEAD(sc_debug_key_refused);
ATF_TC_BODY(sc_debug_key_refused, tc)
{
	struct btsm_conn *c;

	c = setup(BTSM_IO_NO_INPUT_NO_OUTPUT, 1);
	S.cfg.debug_pk = 1;
	ATF_REQUIRE(btsm_pair(c) == 0);
	run(c);
	check_failed(BTSM_FAIL_LOCAL, BTSM_ERR_INVALID_PARAMETERS);
	teardown(c);
}

/* Section 2.3.4 and D14: shorter keys are refused. */
ATF_TC_WITHOUT_HEAD(short_key_refused);
ATF_TC_BODY(short_key_refused, tc)
{
	struct btsm_conn *c;

	c = setup(BTSM_IO_NO_INPUT_NO_OUTPUT, 1);
	S.cfg.max_key = 7;
	ATF_REQUIRE(btsm_pair(c) == 0);
	run(c);
	check_failed(BTSM_FAIL_LOCAL, BTSM_ERR_ENCRYPTION_KEY_SIZE);
	teardown(c);
}

/* Section 3.6.1: the Peripheral may not add keys. */
ATF_TC_WITHOUT_HEAD(unrequested_keys_refused);
ATF_TC_BODY(unrequested_keys_refused, tc)
{
	struct btsm_conn *c;

	c = setup(BTSM_IO_NO_INPUT_NO_OUTPUT, 0);
	S.cfg.idist = BTSM_DIST_ENC_KEY;
	ATF_REQUIRE(btsm_pair(c) == 0);
	run(c);
	check_failed(BTSM_FAIL_LOCAL, BTSM_ERR_INVALID_PARAMETERS);
	teardown(c);
}

ATF_TC_WITHOUT_HEAD(bad_length);
ATF_TC_BODY(bad_length, tc)
{
	struct btsm_conn *c;

	c = setup(BTSM_IO_NO_INPUT_NO_OUTPUT, 0);
	S.cfg.short_pdu = 1;
	ATF_REQUIRE(btsm_pair(c) == 0);
	run(c);
	check_failed(BTSM_FAIL_LOCAL, BTSM_ERR_INVALID_PARAMETERS);
	teardown(c);
}

/* Keys that overtake the encryption event are kept, not refused. */
ATF_TC_WITHOUT_HEAD(early_keys);
ATF_TC_BODY(early_keys, tc)
{
	struct btsm_conn *c;

	c = setup(BTSM_IO_NO_INPUT_NO_OUTPUT, 0);
	S.cfg.early_keys = 1;
	ATF_REQUIRE(btsm_pair(c) == 0);
	run(c);
	check_paired(0, 0);
	teardown(c);
}

/* Section 3.6.1: with no keys requested back, pairing ends at once. */
ATF_TC_WITHOUT_HEAD(no_keys_distributed);
ATF_TC_BODY(no_keys_distributed, tc)
{
	struct btsm_conn *c;

	c = setup(BTSM_IO_NO_INPUT_NO_OUTPUT, 1);
	S.cfg.rdist = 0;
	ATF_REQUIRE(btsm_pair(c) == 0);
	run(c);
	ATF_REQUIRE_EQ(1, S.paired);
	ATF_CHECK_EQ(1, S.keys.have_ltk);	/* SC: our own LTK */
	ATF_CHECK_EQ(0, S.keys.have_irk);
	teardown(c);
}

ATF_TC_WITHOUT_HEAD(encryption_failure);
ATF_TC_BODY(encryption_failure, tc)
{
	struct btsm_conn *c;

	c = setup(BTSM_IO_NO_INPUT_NO_OUTPUT, 1);
	S.cfg.enc_status = 0x06;	/* PIN or Key Missing */
	ATF_REQUIRE(btsm_pair(c) == 0);
	run(c);
	check_failed(BTSM_FAIL_ENCRYPTION, 0x06);
	teardown(c);
}

ATF_TC_WITHOUT_HEAD(remote_failure);
ATF_TC_BODY(remote_failure, tc)
{
	struct btsm_conn *c;
	uint8_t f[2] = { BTSM_PAIRING_FAILED, BTSM_ERR_PAIRING_NOT_SUPPORTED };

	c = setup(BTSM_IO_NO_INPUT_NO_OUTPUT, 1);
	S.cfg.silent = 1;
	ATF_REQUIRE(btsm_pair(c) == 0);
	btsm_input(c, f, sizeof(f));
	check_failed(BTSM_FAIL_REMOTE, BTSM_ERR_PAIRING_NOT_SUPPORTED);
	ATF_CHECK(btsm_pair(c) == 0);		/* may pair again */
	teardown(c);
}

/* Section 3.4: after a timeout, nothing more on this link. */
ATF_TC_WITHOUT_HEAD(timeout);
ATF_TC_BODY(timeout, tc)
{
	struct btsm_conn *c;
	struct pdu p;

	c = setup(BTSM_IO_NO_INPUT_NO_OUTPUT, 1);
	S.cfg.silent = 1;
	ATF_REQUIRE(btsm_pair(c) == 0);
	run(c);
	btsm_timeout(c);
	check_failed(BTSM_FAIL_TIMEOUT, 0);
	ATF_CHECK_EQ(0, btsm_deadline(c));
	while (pop(&S.to_periph, &p))
		;
	ATF_CHECK(btsm_pair(c) == -1);
	ATF_CHECK(btsm_reject(c, BTSM_ERR_PAIRING_NOT_SUPPORTED) == -1);
	ATF_CHECK(!pop(&S.to_periph, &p));
	teardown(c);
}

/* Section 2.4.6: reported when idle, ignored while pairing. */
ATF_TC_WITHOUT_HEAD(security_request);
ATF_TC_BODY(security_request, tc)
{
	struct btsm_conn *c;
	uint8_t sr[2] = { BTSM_SECURITY_REQUEST,
	    BTSM_AUTH_BONDING | BTSM_AUTH_MITM };

	c = setup(BTSM_IO_NO_INPUT_NO_OUTPUT, 1);
	S.cfg.silent = 1;
	btsm_input(c, sr, sizeof(sr));
	ATF_CHECK_EQ(1, S.nsecreq);
	ATF_CHECK_EQ(BTSM_AUTH_BONDING | BTSM_AUTH_MITM, S.secreq_auth);
	ATF_REQUIRE(btsm_pair(c) == 0);
	btsm_input(c, sr, sizeof(sr));
	ATF_CHECK_EQ(1, S.nsecreq);
	ATF_CHECK_EQ(0, S.failed);
	teardown(c);
}

/* Section 3.3: reserved codes are ignored. */
ATF_TC_WITHOUT_HEAD(reserved_code_ignored);
ATF_TC_BODY(reserved_code_ignored, tc)
{
	struct btsm_conn *c;
	uint8_t x[3] = { 0x0a, 1, 2 };

	c = setup(BTSM_IO_NO_INPUT_NO_OUTPUT, 1);
	S.cfg.silent = 1;
	ATF_REQUIRE(btsm_pair(c) == 0);
	btsm_input(c, x, sizeof(x));
	x[0] = 0x7f;
	btsm_input(c, x, sizeof(x));
	ATF_CHECK_EQ(0, S.failed);
	ATF_CHECK(btsm_busy(c));
	teardown(c);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, pairing_request);
	ATF_TP_ADD_TC(tp, legacy_just_works);
	ATF_TP_ADD_TC(tp, legacy_passkey);
	ATF_TP_ADD_TC(tp, legacy_wrong_passkey);
	ATF_TP_ADD_TC(tp, legacy_bad_confirm);
	ATF_TP_ADD_TC(tp, sc_just_works);
	ATF_TP_ADD_TC(tp, sc_passkey);
	ATF_TP_ADD_TC(tp, sc_wrong_passkey);
	ATF_TP_ADD_TC(tp, sc_bad_confirm);
	ATF_TP_ADD_TC(tp, sc_bad_dhkey_check);
	ATF_TP_ADD_TC(tp, sc_invalid_public_key);
	ATF_TP_ADD_TC(tp, sc_debug_key_refused);
	ATF_TP_ADD_TC(tp, short_key_refused);
	ATF_TP_ADD_TC(tp, unrequested_keys_refused);
	ATF_TP_ADD_TC(tp, bad_length);
	ATF_TP_ADD_TC(tp, early_keys);
	ATF_TP_ADD_TC(tp, no_keys_distributed);
	ATF_TP_ADD_TC(tp, encryption_failure);
	ATF_TP_ADD_TC(tp, remote_failure);
	ATF_TP_ADD_TC(tp, timeout);
	ATF_TP_ADD_TC(tp, security_request);
	ATF_TP_ADD_TC(tp, reserved_code_ignored);

	return (atf_no_error());
}
