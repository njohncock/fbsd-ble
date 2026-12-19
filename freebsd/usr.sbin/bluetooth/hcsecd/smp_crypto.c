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
 * LE Security Manager cryptographic functions on libcrypto.  See
 * smp_crypto.h for the byte order.  The specification's definitions are
 * in Bluetooth Core v7.0, Vol 3, Part H, Section 2.2; its sample data in
 * Appendix D and Vol 2, Part G, Section 7.1.2 are the tests.
 */

#include <sys/endian.h>

#include <stdlib.h>
#include <string.h>

#include <openssl/core_names.h>
#include <openssl/evp.h>
#include <openssl/param_build.h>

#include "smp_crypto.h"

struct smp_p256 {
	EVP_PKEY	*pkey;
};

/* f5's SALT (Section 2.2.7), most significant octet first */
static const uint8_t f5_salt[SMP_KEY_SIZE] = {
	0x6c, 0x88, 0x83, 0x91, 0xaa, 0xf5, 0xa5, 0x38,
	0x60, 0x37, 0x0b, 0xdb, 0x5a, 0x60, 0x83, 0xbe
};

/* Copy n octets, reversing their order. */
static void
swap_copy(uint8_t *dst, const uint8_t *src, size_t n)
{
	size_t i;

	for (i = 0; i < n; i++)
		dst[i] = src[n - 1 - i];
}

/*
 * AES-128 on one block, most significant octet first, as FIPS-197 and
 * the specification write it (Section 2.2.1).
 */
static int
aes128_be(const uint8_t k[SMP_KEY_SIZE], const uint8_t in[SMP_KEY_SIZE],
    uint8_t out[SMP_KEY_SIZE])
{
	EVP_CIPHER_CTX *ctx;
	int len, ret;

	if ((ctx = EVP_CIPHER_CTX_new()) == NULL)
		return (-1);
	ret = -1;
	if (EVP_EncryptInit_ex2(ctx, EVP_aes_128_ecb(), k, NULL, NULL) == 1 &&
	    EVP_CIPHER_CTX_set_padding(ctx, 0) == 1 &&
	    EVP_EncryptUpdate(ctx, out, &len, in, SMP_KEY_SIZE) == 1 &&
	    len == SMP_KEY_SIZE)
		ret = 0;
	EVP_CIPHER_CTX_free(ctx);

	return (ret);
}

/*
 * AES-CMAC with the key and the result most significant octet first, as
 * f4 to h7 use it (Section 2.2).
 */
int
smp_aes_cmac(const uint8_t k[SMP_KEY_SIZE], const uint8_t *m, size_t len,
    uint8_t mac[SMP_KEY_SIZE])
{
	EVP_MAC *cmac;
	EVP_MAC_CTX *ctx;
	OSSL_PARAM params[2];
	size_t maclen;
	int ret;

	if ((cmac = EVP_MAC_fetch(NULL, "CMAC", NULL)) == NULL)
		return (-1);
	if ((ctx = EVP_MAC_CTX_new(cmac)) == NULL) {
		EVP_MAC_free(cmac);
		return (-1);
	}
	params[0] = OSSL_PARAM_construct_utf8_string(OSSL_MAC_PARAM_CIPHER,
	    __DECONST(char *, "AES-128-CBC"), 0);
	params[1] = OSSL_PARAM_construct_end();

	ret = -1;
	if (EVP_MAC_init(ctx, k, SMP_KEY_SIZE, params) == 1 &&
	    EVP_MAC_update(ctx, m, len) == 1 &&
	    EVP_MAC_final(ctx, mac, &maclen, SMP_KEY_SIZE) == 1 &&
	    maclen == SMP_KEY_SIZE)
		ret = 0;
	EVP_MAC_CTX_free(ctx);
	EVP_MAC_free(cmac);

	return (ret);
}

/* AES-CMAC with the key and the result least significant octet first. */
static int
cmac_le(const uint8_t k[SMP_KEY_SIZE], const uint8_t *m, size_t len,
    uint8_t out[SMP_KEY_SIZE])
{
	uint8_t kb[SMP_KEY_SIZE], mac[SMP_KEY_SIZE];
	int ret;

	swap_copy(kb, k, SMP_KEY_SIZE);
	ret = smp_aes_cmac(kb, m, len, mac);
	if (ret == 0)
		swap_copy(out, mac, SMP_KEY_SIZE);
	explicit_bzero(kb, sizeof(kb));
	explicit_bzero(mac, sizeof(mac));

	return (ret);
}

/* Security function e (Section 2.2.1), least significant octet first. */
int
smp_e(const uint8_t k[SMP_KEY_SIZE], const uint8_t in[SMP_KEY_SIZE],
    uint8_t out[SMP_KEY_SIZE])
{
	uint8_t kb[SMP_KEY_SIZE], ib[SMP_KEY_SIZE], ob[SMP_KEY_SIZE];
	int ret;

	swap_copy(kb, k, SMP_KEY_SIZE);
	swap_copy(ib, in, SMP_KEY_SIZE);
	ret = aes128_be(kb, ib, ob);
	if (ret == 0)
		swap_copy(out, ob, SMP_KEY_SIZE);
	explicit_bzero(kb, sizeof(kb));
	explicit_bzero(ib, sizeof(ib));
	explicit_bzero(ob, sizeof(ob));

	return (ret);
}

/*
 * ah(k, r) = e(k, r') mod 2^24, r' = padding || r (Section 2.2.2).  In
 * least significant octet first order r' is r followed by 13 zeros, and
 * the result is the first 3 octets.
 */
int
smp_ah(const uint8_t irk[SMP_KEY_SIZE], const uint8_t r[3], uint8_t hash[3])
{
	uint8_t rp[SMP_KEY_SIZE], out[SMP_KEY_SIZE];

	memset(rp, 0, sizeof(rp));
	memcpy(rp, r, 3);
	if (smp_e(irk, rp, out) != 0)
		return (-1);
	memcpy(hash, out, 3);

	return (0);
}

/*
 * c1(k, r, preq, pres, iat, rat, ia, ra) = e(k, e(k, r XOR p1) XOR p2)
 * (Section 2.2.3), with p1 = pres || preq || rat' || iat' and
 * p2 = padding || ia || ra.  In least significant octet first order p1 is
 * iat', rat', preq, pres and p2 is ra, ia, padding.
 */
int
smp_c1(const uint8_t k[SMP_KEY_SIZE], const uint8_t r[SMP_KEY_SIZE],
    const uint8_t preq[SMP_PAIRING_CMD_SIZE],
    const uint8_t pres[SMP_PAIRING_CMD_SIZE],
    uint8_t iat, const uint8_t ia[SMP_ADDR_SIZE],
    uint8_t rat, const uint8_t ra[SMP_ADDR_SIZE],
    uint8_t confirm[SMP_KEY_SIZE])
{
	uint8_t p[SMP_KEY_SIZE], t[SMP_KEY_SIZE];
	int i, ret;

	p[0] = iat & 1;
	p[1] = rat & 1;
	memcpy(&p[2], preq, SMP_PAIRING_CMD_SIZE);
	memcpy(&p[2 + SMP_PAIRING_CMD_SIZE], pres, SMP_PAIRING_CMD_SIZE);
	for (i = 0; i < SMP_KEY_SIZE; i++)
		p[i] ^= r[i];
	ret = -1;
	if (smp_e(k, p, t) != 0)
		goto out;

	memcpy(&p[0], ra, SMP_ADDR_SIZE);
	memcpy(&p[SMP_ADDR_SIZE], ia, SMP_ADDR_SIZE);
	memset(&p[2 * SMP_ADDR_SIZE], 0, SMP_KEY_SIZE - 2 * SMP_ADDR_SIZE);
	for (i = 0; i < SMP_KEY_SIZE; i++)
		p[i] ^= t[i];
	ret = smp_e(k, p, confirm);
out:
	explicit_bzero(p, sizeof(p));
	explicit_bzero(t, sizeof(t));

	return (ret);
}

/*
 * s1(k, r1, r2) = e(k, r1' || r2'), where r1' and r2' are the least
 * significant 64 bits of r1 and r2 (Section 2.2.4).  In least significant
 * octet first order the input is r2[0..7] followed by r1[0..7].
 */
int
smp_s1(const uint8_t k[SMP_KEY_SIZE], const uint8_t r1[SMP_KEY_SIZE],
    const uint8_t r2[SMP_KEY_SIZE], uint8_t stk[SMP_KEY_SIZE])
{
	uint8_t rp[SMP_KEY_SIZE];
	int ret;

	memcpy(&rp[0], r2, 8);
	memcpy(&rp[8], r1, 8);
	ret = smp_e(k, rp, stk);
	explicit_bzero(rp, sizeof(rp));

	return (ret);
}

/*
 * The functions below build the AES-CMAC message most significant octet
 * first, as Section 2.2 requires, by appending each argument reversed.
 */
static uint8_t *
put_rev(uint8_t *p, const uint8_t *v, size_t n)
{
	swap_copy(p, v, n);
	return (p + n);
}

/* An address with its type octet in front (A1, A2 in f5 and f6). */
static uint8_t *
put_addr(uint8_t *p, uint8_t type, const uint8_t addr[SMP_ADDR_SIZE])
{
	*p++ = type & 1;
	return (put_rev(p, addr, SMP_ADDR_SIZE));
}

/* f4(U, V, X, Z) = AES-CMAC_X(U || V || Z) (Section 2.2.6) */
int
smp_f4(const uint8_t u[SMP_P256_SIZE], const uint8_t v[SMP_P256_SIZE],
    const uint8_t x[SMP_KEY_SIZE], uint8_t z, uint8_t confirm[SMP_KEY_SIZE])
{
	uint8_t m[2 * SMP_P256_SIZE + 1], *p;

	p = put_rev(m, u, SMP_P256_SIZE);
	p = put_rev(p, v, SMP_P256_SIZE);
	*p++ = z;

	return (cmac_le(x, m, p - m, confirm));
}

/*
 * f5(W, N1, N2, A1, A2) (Section 2.2.7):
 *	T = AES-CMAC_SALT(W)
 *	MacKey = AES-CMAC_T(0 || "btle" || N1 || N2 || A1 || A2 || 256)
 *	LTK    = AES-CMAC_T(1 || "btle" || N1 || N2 || A1 || A2 || 256)
 */
int
smp_f5(const uint8_t w[SMP_P256_SIZE], const uint8_t n1[SMP_KEY_SIZE],
    const uint8_t n2[SMP_KEY_SIZE],
    uint8_t a1t, const uint8_t a1[SMP_ADDR_SIZE],
    uint8_t a2t, const uint8_t a2[SMP_ADDR_SIZE],
    uint8_t mackey[SMP_KEY_SIZE], uint8_t ltk[SMP_KEY_SIZE])
{
	uint8_t m[1 + 4 + 2 * SMP_KEY_SIZE + 2 * (1 + SMP_ADDR_SIZE) + 2];
	uint8_t wb[SMP_P256_SIZE], t[SMP_KEY_SIZE], out[SMP_KEY_SIZE];
	uint8_t *p;
	int ret;

	ret = -1;
	swap_copy(wb, w, SMP_P256_SIZE);
	if (smp_aes_cmac(f5_salt, wb, sizeof(wb), t) != 0)
		goto out;

	p = m;
	*p++ = 0;			/* Counter */
	be32enc(p, 0x62746c65);		/* keyID "btle" */
	p += 4;
	p = put_rev(p, n1, SMP_KEY_SIZE);
	p = put_rev(p, n2, SMP_KEY_SIZE);
	p = put_addr(p, a1t, a1);
	p = put_addr(p, a2t, a2);
	be16enc(p, 256);		/* Length */

	if (smp_aes_cmac(t, m, sizeof(m), out) != 0)
		goto out;
	swap_copy(mackey, out, SMP_KEY_SIZE);
	m[0] = 1;
	if (smp_aes_cmac(t, m, sizeof(m), out) != 0)
		goto out;
	swap_copy(ltk, out, SMP_KEY_SIZE);
	ret = 0;
out:
	explicit_bzero(wb, sizeof(wb));
	explicit_bzero(t, sizeof(t));
	explicit_bzero(out, sizeof(out));
	explicit_bzero(m, sizeof(m));

	return (ret);
}

/*
 * f6(W, N1, N2, R, IOcap, A1, A2) =
 *	AES-CMAC_W(N1 || N2 || R || IOcap || A1 || A2) (Section 2.2.8)
 */
int
smp_f6(const uint8_t w[SMP_KEY_SIZE], const uint8_t n1[SMP_KEY_SIZE],
    const uint8_t n2[SMP_KEY_SIZE], const uint8_t r[SMP_KEY_SIZE],
    const uint8_t iocap[SMP_IOCAP_SIZE],
    uint8_t a1t, const uint8_t a1[SMP_ADDR_SIZE],
    uint8_t a2t, const uint8_t a2[SMP_ADDR_SIZE],
    uint8_t check[SMP_KEY_SIZE])
{
	uint8_t m[3 * SMP_KEY_SIZE + SMP_IOCAP_SIZE + 2 * (1 + SMP_ADDR_SIZE)];
	uint8_t *p;

	p = put_rev(m, n1, SMP_KEY_SIZE);
	p = put_rev(p, n2, SMP_KEY_SIZE);
	p = put_rev(p, r, SMP_KEY_SIZE);
	p = put_rev(p, iocap, SMP_IOCAP_SIZE);
	p = put_addr(p, a1t, a1);
	p = put_addr(p, a2t, a2);

	return (cmac_le(w, m, sizeof(m), check));
}

/*
 * g2(U, V, X, Y) = AES-CMAC_X(U || V || Y) mod 2^32 (Section 2.2.9).  The
 * caller takes the value mod 10^6 for display.
 */
int
smp_g2(const uint8_t u[SMP_P256_SIZE], const uint8_t v[SMP_P256_SIZE],
    const uint8_t x[SMP_KEY_SIZE], const uint8_t y[SMP_KEY_SIZE],
    uint32_t *value)
{
	uint8_t m[2 * SMP_P256_SIZE + SMP_KEY_SIZE], out[SMP_KEY_SIZE];
	uint8_t *p;

	p = put_rev(m, u, SMP_P256_SIZE);
	p = put_rev(p, v, SMP_P256_SIZE);
	put_rev(p, y, SMP_KEY_SIZE);
	if (cmac_le(x, m, sizeof(m), out) != 0)
		return (-1);
	*value = le32dec(out);

	return (0);
}

/* h6(W, keyID) = AES-CMAC_W(keyID) (Section 2.2.10) */
int
smp_h6(const uint8_t w[SMP_KEY_SIZE], uint32_t keyid,
    uint8_t out[SMP_KEY_SIZE])
{
	uint8_t m[4];

	be32enc(m, keyid);

	return (cmac_le(w, m, sizeof(m), out));
}

/* h7(SALT, W) = AES-CMAC_SALT(W) (Section 2.2.11) */
int
smp_h7(const uint8_t salt[SMP_KEY_SIZE], const uint8_t w[SMP_KEY_SIZE],
    uint8_t out[SMP_KEY_SIZE])
{
	uint8_t m[SMP_KEY_SIZE];
	int ret;

	swap_copy(m, w, SMP_KEY_SIZE);
	ret = cmac_le(salt, m, sizeof(m), out);
	explicit_bzero(m, sizeof(m));

	return (ret);
}

/*
 * P-256.  A public key travels as X then Y, each least significant octet
 * first (Section 3.5.6); libcrypto takes the SEC 1 uncompressed encoding,
 * 0x04 || X || Y with each coordinate most significant octet first.
 */
#define	P256_ENCODED_SIZE	(1 + 2 * SMP_P256_SIZE)

static void
p256_encode(uint8_t enc[P256_ENCODED_SIZE], const uint8_t x[SMP_P256_SIZE],
    const uint8_t y[SMP_P256_SIZE])
{
	enc[0] = 0x04;
	swap_copy(&enc[1], x, SMP_P256_SIZE);
	swap_copy(&enc[1 + SMP_P256_SIZE], y, SMP_P256_SIZE);
}

/*
 * Build a P-256 key from its public point and, if priv is not NULL, its
 * private value.
 */
static EVP_PKEY *
p256_fromdata(const uint8_t *priv, const uint8_t x[SMP_P256_SIZE],
    const uint8_t y[SMP_P256_SIZE])
{
	uint8_t enc[P256_ENCODED_SIZE];
	OSSL_PARAM_BLD *bld;
	OSSL_PARAM *params;
	EVP_PKEY_CTX *ctx;
	EVP_PKEY *pkey;
	BIGNUM *bn;

	pkey = NULL;
	params = NULL;
	bn = NULL;
	ctx = NULL;
	p256_encode(enc, x, y);
	if ((bld = OSSL_PARAM_BLD_new()) == NULL)
		return (NULL);
	if (OSSL_PARAM_BLD_push_utf8_string(bld, OSSL_PKEY_PARAM_GROUP_NAME,
	    "P-256", 0) != 1 ||
	    OSSL_PARAM_BLD_push_octet_string(bld, OSSL_PKEY_PARAM_PUB_KEY,
	    enc, sizeof(enc)) != 1)
		goto out;
	if (priv != NULL) {
		if ((bn = BN_secure_new()) == NULL ||
		    BN_lebin2bn(priv, SMP_P256_SIZE, bn) == NULL ||
		    OSSL_PARAM_BLD_push_BN(bld, OSSL_PKEY_PARAM_PRIV_KEY,
		    bn) != 1)
			goto out;
	}
	if ((params = OSSL_PARAM_BLD_to_param(bld)) == NULL ||
	    (ctx = EVP_PKEY_CTX_new_from_name(NULL, "EC", NULL)) == NULL ||
	    EVP_PKEY_fromdata_init(ctx) != 1 ||
	    EVP_PKEY_fromdata(ctx, &pkey, priv != NULL ? EVP_PKEY_KEYPAIR :
	    EVP_PKEY_PUBLIC_KEY, params) != 1)
		pkey = NULL;
out:
	EVP_PKEY_CTX_free(ctx);
	OSSL_PARAM_free(params);
	BN_clear_free(bn);
	OSSL_PARAM_BLD_free(bld);

	return (pkey);
}

/* Generate a new key pair (Section 2.3.5.6.1). */
struct smp_p256 *
smp_p256_generate(void)
{
	struct smp_p256 *key;

	if ((key = malloc(sizeof(*key))) == NULL)
		return (NULL);
	if ((key->pkey = EVP_PKEY_Q_keygen(NULL, NULL, "EC", "P-256")) ==
	    NULL) {
		free(key);
		return (NULL);
	}

	return (key);
}

/*
 * Use a known key pair, such as the debug key (Section 2.3.5.6.1) or
 * sample data.  The pair must be consistent.
 */
struct smp_p256 *
smp_p256_import(const uint8_t priv[SMP_P256_SIZE],
    const uint8_t x[SMP_P256_SIZE], const uint8_t y[SMP_P256_SIZE])
{
	struct smp_p256 *key;
	EVP_PKEY_CTX *ctx;
	int ok;

	if ((key = malloc(sizeof(*key))) == NULL)
		return (NULL);
	if ((key->pkey = p256_fromdata(priv, x, y)) == NULL) {
		free(key);
		return (NULL);
	}
	ok = 0;
	if ((ctx = EVP_PKEY_CTX_new_from_pkey(NULL, key->pkey, NULL)) != NULL)
		ok = EVP_PKEY_pairwise_check(ctx) == 1;
	EVP_PKEY_CTX_free(ctx);
	if (!ok) {
		smp_p256_free(key);
		return (NULL);
	}

	return (key);
}

void
smp_p256_free(struct smp_p256 *key)
{

	if (key == NULL)
		return;
	EVP_PKEY_free(key->pkey);
	free(key);
}

/* The public key, for the Pairing Public Key command. */
int
smp_p256_public(const struct smp_p256 *key, uint8_t x[SMP_P256_SIZE],
    uint8_t y[SMP_P256_SIZE])
{
	uint8_t enc[P256_ENCODED_SIZE];
	size_t len;

	if (EVP_PKEY_get_octet_string_param(key->pkey, OSSL_PKEY_PARAM_PUB_KEY,
	    enc, sizeof(enc), &len) != 1 || len != sizeof(enc) ||
	    enc[0] != 0x04)
		return (-1);
	swap_copy(x, &enc[1], SMP_P256_SIZE);
	swap_copy(y, &enc[1 + SMP_P256_SIZE], SMP_P256_SIZE);

	return (0);
}

/*
 * DHKey = P256(SK, PK), the x-coordinate of the shared point (Vol 2,
 * Part H, Section 7.6; Vol 3, Part H, Section 2.3.5.6.1).  The peer's key
 * is checked to be a valid point on the curve first, as Section
 * 2.3.5.6.1 requires: libcrypto's full public key validation
 * (EVP_PKEY_public_check(3)) checks that the coordinates are in range and
 * satisfy the curve equation.
 */
int
smp_p256_dhkey(const struct smp_p256 *key, const uint8_t px[SMP_P256_SIZE],
    const uint8_t py[SMP_P256_SIZE], uint8_t dhkey[SMP_P256_SIZE])
{
	uint8_t secret[SMP_P256_SIZE];
	EVP_PKEY_CTX *ctx;
	EVP_PKEY *peer;
	size_t len;
	int ret;

	if ((peer = p256_fromdata(NULL, px, py)) == NULL)
		return (-1);
	ret = -1;
	if ((ctx = EVP_PKEY_CTX_new_from_pkey(NULL, peer, NULL)) == NULL ||
	    EVP_PKEY_public_check(ctx) != 1)
		goto out;
	EVP_PKEY_CTX_free(ctx);

	len = sizeof(secret);
	if ((ctx = EVP_PKEY_CTX_new_from_pkey(NULL, key->pkey, NULL)) ==
	    NULL ||
	    EVP_PKEY_derive_init(ctx) != 1 ||
	    EVP_PKEY_derive_set_peer_ex(ctx, peer, 1) != 1 ||
	    EVP_PKEY_derive(ctx, secret, &len) != 1 ||
	    len != sizeof(secret))
		goto out;
	swap_copy(dhkey, secret, SMP_P256_SIZE);
	ret = 0;
out:
	explicit_bzero(secret, sizeof(secret));
	EVP_PKEY_CTX_free(ctx);
	EVP_PKEY_free(peer);

	return (ret);
}
