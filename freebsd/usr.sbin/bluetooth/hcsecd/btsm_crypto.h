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
 * Cryptographic functions of the LE Security Manager (Bluetooth Core
 * v7.0, Vol 3, Part H, Section 2.2), and P-256 Diffie-Hellman for LE
 * Secure Connections (Vol 3, Part H, Section 2.3.5.6.1).
 *
 * Byte order.  Every value is passed in the order it has in an SMP PDU
 * and in HCI commands: least significant octet first (Vol 3, Part H,
 * Section 3.3 and the PDU figures in Section 3.5).  The specification
 * writes the functions with the most significant octet first; the
 * conversion is done here, so callers copy PDU fields in and out as they
 * are.  In particular:
 *
 *  - preq and pres are the 7 octets of the Pairing Request and Pairing
 *    Response commands, code octet first, as sent (Section 2.2.3).
 *  - iocap is octets 1 to 3 of the Pairing Request or Response: IO
 *    Capability, OOB data flag, AuthReq (Section 2.2.8).
 *  - Addresses are 6 octets, least significant first, like bdaddr_t, with
 *    the address type separately (0 public, 1 random).
 *
 * btsm_aes_cmac() is the exception: it is AES-CMAC on an octet string,
 * which has no integer byte order (RFC 4493; Section 2.2.5).
 *
 * The functions return 0 on success and -1 if libcrypto fails.
 */

#ifndef _BTSM_CRYPTO_H_
#define _BTSM_CRYPTO_H_

#include <stddef.h>
#include <stdint.h>

#define	BTSM_KEY_SIZE		16	/* keys, nonces, confirm values */
#define	BTSM_P256_SIZE		32	/* a P-256 coordinate or DHKey */
#define	BTSM_ADDR_SIZE		6
#define	BTSM_PAIRING_CMD_SIZE	7	/* Pairing Request or Response */
#define	BTSM_IOCAP_SIZE		3

/* keyIDs for h6 (Vol 3, Part H, Sections 2.4.2.4 and 2.4.2.5) */
#define	BTSM_KEYID_TMP1		0x746d7031	/* "tmp1" */
#define	BTSM_KEYID_TMP2		0x746d7032	/* "tmp2" */
#define	BTSM_KEYID_LEBR		0x6c656272	/* "lebr" */
#define	BTSM_KEYID_BRLE		0x62726c65	/* "brle" */

struct btsm_p256;

/* AES-128 and AES-CMAC (Sections 2.2.1 and 2.2.5) */
int	btsm_e(const uint8_t k[BTSM_KEY_SIZE], const uint8_t in[BTSM_KEY_SIZE],
	    uint8_t out[BTSM_KEY_SIZE]);
int	btsm_aes_cmac(const uint8_t k[BTSM_KEY_SIZE], const uint8_t *m,
	    size_t len, uint8_t mac[BTSM_KEY_SIZE]);

/* Random address hash (Section 2.2.2) */
int	btsm_ah(const uint8_t irk[BTSM_KEY_SIZE], const uint8_t r[3],
	    uint8_t hash[3]);

/* LE legacy pairing (Sections 2.2.3 and 2.2.4) */
int	btsm_c1(const uint8_t k[BTSM_KEY_SIZE], const uint8_t r[BTSM_KEY_SIZE],
	    const uint8_t preq[BTSM_PAIRING_CMD_SIZE],
	    const uint8_t pres[BTSM_PAIRING_CMD_SIZE],
	    uint8_t iat, const uint8_t ia[BTSM_ADDR_SIZE],
	    uint8_t rat, const uint8_t ra[BTSM_ADDR_SIZE],
	    uint8_t confirm[BTSM_KEY_SIZE]);
int	btsm_s1(const uint8_t k[BTSM_KEY_SIZE], const uint8_t r1[BTSM_KEY_SIZE],
	    const uint8_t r2[BTSM_KEY_SIZE], uint8_t stk[BTSM_KEY_SIZE]);

/* LE Secure Connections (Sections 2.2.6 to 2.2.11) */
int	btsm_f4(const uint8_t u[BTSM_P256_SIZE],
	    const uint8_t v[BTSM_P256_SIZE], const uint8_t x[BTSM_KEY_SIZE],
	    uint8_t z,
	    uint8_t confirm[BTSM_KEY_SIZE]);
int	btsm_f5(const uint8_t w[BTSM_P256_SIZE],
	    const uint8_t n1[BTSM_KEY_SIZE], const uint8_t n2[BTSM_KEY_SIZE],
	    uint8_t a1t, const uint8_t a1[BTSM_ADDR_SIZE],
	    uint8_t a2t, const uint8_t a2[BTSM_ADDR_SIZE],
	    uint8_t mackey[BTSM_KEY_SIZE], uint8_t ltk[BTSM_KEY_SIZE]);
int	btsm_f6(const uint8_t w[BTSM_KEY_SIZE], const uint8_t n1[BTSM_KEY_SIZE],
	    const uint8_t n2[BTSM_KEY_SIZE], const uint8_t r[BTSM_KEY_SIZE],
	    const uint8_t iocap[BTSM_IOCAP_SIZE],
	    uint8_t a1t, const uint8_t a1[BTSM_ADDR_SIZE],
	    uint8_t a2t, const uint8_t a2[BTSM_ADDR_SIZE],
	    uint8_t check[BTSM_KEY_SIZE]);
int	btsm_g2(const uint8_t u[BTSM_P256_SIZE],
	    const uint8_t v[BTSM_P256_SIZE], const uint8_t x[BTSM_KEY_SIZE],
	    const uint8_t y[BTSM_KEY_SIZE],
	    uint32_t *value);
int	btsm_h6(const uint8_t w[BTSM_KEY_SIZE], uint32_t keyid,
	    uint8_t out[BTSM_KEY_SIZE]);
int	btsm_h7(const uint8_t salt[BTSM_KEY_SIZE],
	    const uint8_t w[BTSM_KEY_SIZE],
	    uint8_t out[BTSM_KEY_SIZE]);

/*
 * P-256 key pairs (Section 2.3.5.6.1).  Coordinates and the DHKey are
 * least significant octet first, as in the Pairing Public Key command
 * (Section 3.5.6).  btsm_p256_dhkey() fails if the peer's key is not a
 * valid point on the curve, which the specification requires the
 * receiver to check (Section 2.3.5.6.1).
 */
struct btsm_p256	*btsm_p256_generate(void);
struct btsm_p256	*btsm_p256_import(const uint8_t priv[BTSM_P256_SIZE],
		    const uint8_t x[BTSM_P256_SIZE],
		    const uint8_t y[BTSM_P256_SIZE]);
void		 btsm_p256_free(struct btsm_p256 *key);
int		 btsm_p256_public(const struct btsm_p256 *key,
		    uint8_t x[BTSM_P256_SIZE], uint8_t y[BTSM_P256_SIZE]);
int		 btsm_p256_dhkey(const struct btsm_p256 *key,
		    const uint8_t px[BTSM_P256_SIZE],
		    const uint8_t py[BTSM_P256_SIZE],
		    uint8_t dhkey[BTSM_P256_SIZE]);

#endif /* !_BTSM_CRYPTO_H_ */
