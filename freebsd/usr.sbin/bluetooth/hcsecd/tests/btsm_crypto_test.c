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
 * Tests for btsm_crypto.c against the specification's sample data
 * (Bluetooth Core v7.0, Vol 3, Part H, Section 2.2 and Appendix D; Vol 2,
 * Part G, Section 7.1.2).  The specification prints every value most
 * significant octet first; hex() turns that into the least significant
 * octet first order the functions take.
 */

#include <sys/param.h>

#include <ctype.h>
#include <stdint.h>
#include <string.h>

#include <atf-c.h>

#include "btsm_crypto.h"

/* Parse hex digits, ignoring spaces, into n octets, in reverse order. */
static void
hex(uint8_t *out, size_t n, const char *s)
{
	uint8_t be[64];
	size_t i;
	int c, v;

	ATF_REQUIRE(n <= sizeof(be));
	i = 0;
	v = -1;
	for (; *s != '\0'; s++) {
		if (isspace((unsigned char)*s))
			continue;
		c = digittoint((unsigned char)*s);
		ATF_REQUIRE(isxdigit((unsigned char)*s));
		if (v < 0)
			v = c;
		else {
			ATF_REQUIRE(i < n);
			be[i++] = v << 4 | c;
			v = -1;
		}
	}
	ATF_REQUIRE_EQ_MSG(n, i, "expected %zu octets, got %zu", n, i);
	ATF_REQUIRE(v < 0);
	for (i = 0; i < n; i++)
		out[i] = be[n - 1 - i];
}

/* The same, most significant octet first (an octet string). */
static void
hex_be(uint8_t *out, size_t n, const char *s)
{
	uint8_t le[64];
	size_t i;

	hex(le, n, s);
	for (i = 0; i < n; i++)
		out[i] = le[n - 1 - i];
}

#define	CHECK(got, want, n) do {					\
	uint8_t _w[64];							\
	hex(_w, (n), (want));						\
	ATF_CHECK_MSG(memcmp((got), _w, (n)) == 0, "%s != %s",		\
	    #got, (want));						\
} while (0)

/* Section 2.2.3: the c1 example */
ATF_TC_WITHOUT_HEAD(c1);
ATF_TC_BODY(c1, tc)
{
	uint8_t k[16], r[16], preq[7], pres[7], ia[6], ra[6], out[16];

	hex(k, 16, "00000000000000000000000000000000");
	hex(r, 16, "5783D52156AD6F0E6388274EC6702EE0");
	hex(preq, 7, "07071000000101");
	hex(pres, 7, "05000800000302");
	hex(ia, 6, "A1A2A3A4A5A6");
	hex(ra, 6, "B1B2B3B4B5B6");
	ATF_REQUIRE(btsm_c1(k, r, preq, pres, 1, ia, 0, ra, out) == 0);
	CHECK(out, "1E1E3FEF878988EAD2A74DC5BEF13B86", 16);
}

/* Section 2.2.4: the s1 example */
ATF_TC_WITHOUT_HEAD(s1);
ATF_TC_BODY(s1, tc)
{
	uint8_t k[16], r1[16], r2[16], out[16];

	hex(k, 16, "00000000000000000000000000000000");
	hex(r1, 16, "000F0E0D0C0B0A091122334455667788");
	hex(r2, 16, "010203040506070899AABBCCDDEEFF00");
	ATF_REQUIRE(btsm_s1(k, r1, r2, out) == 0);
	CHECK(out, "9a1fe1f0e8b0f49b5b4216ae796da062", 16);
}

/* Appendix D.1: AES-CMAC, the RFC 4493 vectors */
ATF_TC_WITHOUT_HEAD(aes_cmac);
ATF_TC_BODY(aes_cmac, tc)
{
	static const char *msg =
	    "6bc1bee2 2e409f96 e93d7e11 7393172a"
	    "ae2d8a57 1e03ac9c 9eb76fac 45af8e51"
	    "30c81c46 a35ce411 e5fbc119 1a0a52ef"
	    "f69f2445 df4f9b17 ad2b417b e66c3710";
	static const struct {
		size_t		 len;
		const char	*mac;
	} v[] = {
		{ 0,  "bb1d6929 e9593728 7fa37d12 9b756746" },
		{ 16, "070a16b4 6b4d4144 f79bdd9d d04a287c" },
		{ 40, "dfa66747 de9ae630 30ca3261 1497c827" },
		{ 64, "51f0bebf 7e3b9d92 fc497417 79363cfe" },
	};
	uint8_t k[16], m[64], mac[16], want[16];
	size_t i;

	hex_be(k, 16, "2b7e1516 28aed2a6 abf71588 09cf4f3c");
	hex_be(m, 64, msg);
	for (i = 0; i < nitems(v); i++) {
		ATF_REQUIRE(btsm_aes_cmac(k, m, v[i].len, mac) == 0);
		hex_be(want, 16, v[i].mac);
		ATF_CHECK_MSG(memcmp(mac, want, 16) == 0,
		    "AES-CMAC, %zu octets", v[i].len);
	}
}

#define	U	"20b003d2 f297be2c 5e2c83a7 e9f9a5b9" \
		"eff49111 acf4fddb cc030148 0e359de6"
#define	V	"55188b3d 32f6bb9a 900afcfb eed4e72a" \
		"59cb9ac2 f19d7cfb 6b4fdd49 f47fc5fd"
#define	X	"d5cb8454 d177733e ffffb2ec 712baeab"
#define	DHKEY	"ec0234a3 57c8ad05 341010a6 0a397d9b" \
		"99796b13 b4f866f1 868d34f3 73bfa698"
#define	N1	"d5cb8454 d177733e ffffb2ec 712baeab"
#define	N2	"a6e8e7cc 25a75f6e 216583f7 ff3dc4cf"
#define	A1	"561237 37bfce"
#define	A2	"a71370 2dcfc1"
#define	MACKEY	"2965f176 a1084a02 fd3f6a20 ce636e20"

/* Appendix D.2 */
ATF_TC_WITHOUT_HEAD(f4);
ATF_TC_BODY(f4, tc)
{
	uint8_t u[32], v[32], x[16], out[16];

	hex(u, 32, U);
	hex(v, 32, V);
	hex(x, 16, X);
	ATF_REQUIRE(btsm_f4(u, v, x, 0, out) == 0);
	CHECK(out, "f2c916f1 07a9bd1c f1eda1be a974872d", 16);
}

/* Appendix D.3 */
ATF_TC_WITHOUT_HEAD(f5);
ATF_TC_BODY(f5, tc)
{
	uint8_t w[32], n1[16], n2[16], a1[6], a2[6], mackey[16], ltk[16];

	hex(w, 32, DHKEY);
	hex(n1, 16, N1);
	hex(n2, 16, N2);
	hex(a1, 6, A1);
	hex(a2, 6, A2);
	ATF_REQUIRE(btsm_f5(w, n1, n2, 0, a1, 0, a2, mackey, ltk) == 0);
	CHECK(mackey, MACKEY, 16);
	CHECK(ltk, "69867911 69d7cd23 980522b5 94750a38", 16);
}

/* Appendix D.4 */
ATF_TC_WITHOUT_HEAD(f6);
ATF_TC_BODY(f6, tc)
{
	uint8_t w[16], n1[16], n2[16], r[16], iocap[3], a1[6], a2[6];
	uint8_t out[16];

	hex(w, 16, MACKEY);
	hex(n1, 16, N1);
	hex(n2, 16, N2);
	hex(r, 16, "12a3343b b453bb54 08da42d2 0c2d0fc8");
	hex(iocap, 3, "010102");
	hex(a1, 6, A1);
	hex(a2, 6, A2);
	ATF_REQUIRE(btsm_f6(w, n1, n2, r, iocap, 0, a1, 0, a2, out) == 0);
	CHECK(out, "e3c47398 9cd0e8c5 d26c0b09 da958f61", 16);
}

/* Appendix D.5, and the display value example in Section 2.2.9 */
ATF_TC_WITHOUT_HEAD(g2);
ATF_TC_BODY(g2, tc)
{
	uint8_t u[32], v[32], x[16], y[16];
	uint32_t value;

	hex(u, 32, U);
	hex(v, 32, V);
	hex(x, 16, X);
	hex(y, 16, "a6e8e7cc 25a75f6e 216583f7 ff3dc4cf");
	ATF_REQUIRE(btsm_g2(u, v, x, y, &value) == 0);
	ATF_CHECK_EQ(0x2f9ed5ba, value);
	ATF_CHECK_EQ(838762, 0x012eb72a % 1000000);
}

/* Appendix D.6 and D.8 */
ATF_TC_WITHOUT_HEAD(h6_h7);
ATF_TC_BODY(h6_h7, tc)
{
	uint8_t w[16], salt[16], out[16];

	hex(w, 16, "ec0234a3 57c8ad05 341010a6 0a397d9b");
	ATF_REQUIRE(btsm_h6(w, BTSM_KEYID_LEBR, out) == 0);
	CHECK(out, "2d9ae102 e76dc91c e8d3a9e2 80b16399", 16);

	hex(salt, 16, "00000000 00000000 00000000 746D7031");
	ATF_REQUIRE(btsm_h7(salt, w, out) == 0);
	CHECK(out, "fb173597 c6a3c0ec d2998c2a 75a57011", 16);
}

/*
 * Appendix D.9 to D.12: key conversion between the transports, as
 * Sections 2.4.2.4 and 2.4.2.5 define it.
 */
ATF_TC_WITHOUT_HEAD(key_conversion);
ATF_TC_BODY(key_conversion, tc)
{
	uint8_t ltk[16], lk[16], salt[16], ik[16], out[16];

	hex(ltk, 16, "368df9bc e3264b58 bd066c33 334fbf64");
	hex(salt, 16, "00000000 00000000 00000000 746D7031");
	ATF_REQUIRE(btsm_h7(salt, ltk, ik) == 0);		/* CT2 = 1 */
	ATF_REQUIRE(btsm_h6(ik, BTSM_KEYID_LEBR, out) == 0);
	CHECK(out, "287ad379 dca40253 0a39f1f4 3047b835", 16);
	ATF_REQUIRE(btsm_h6(ltk, BTSM_KEYID_TMP1, ik) == 0);	/* CT2 = 0 */
	ATF_REQUIRE(btsm_h6(ik, BTSM_KEYID_LEBR, out) == 0);
	CHECK(out, "bc1ca4ef 633fc1bd 0d8230af ee388fb0", 16);

	hex(lk, 16, "05040302 01000908 07060504 03020100");
	hex(salt, 16, "00000000 00000000 00000000 746D7032");
	/* CT2 = 1 */
	ATF_REQUIRE(btsm_h7(salt, lk, ik) == 0);
	ATF_REQUIRE(btsm_h6(ik, BTSM_KEYID_BRLE, out) == 0);
	CHECK(out, "e85e09eb 5eccb3e2 69418a13 3211bc79", 16);
	ATF_REQUIRE(btsm_h6(lk, BTSM_KEYID_TMP2, ik) == 0);	/* CT2 = 0 */
	ATF_REQUIRE(btsm_h6(ik, BTSM_KEYID_BRLE, out) == 0);
	CHECK(out, "a813fb72 f1a3dfa1 8a2c9a43 f10d0a30", 16);
}

/* Appendix D.7 */
ATF_TC_WITHOUT_HEAD(ah);
ATF_TC_BODY(ah, tc)
{
	uint8_t irk[16], r[3], out[3];

	hex(irk, 16, "ec0234a3 57c8ad05 341010a6 0a397d9b");
	hex(r, 3, "708194");
	ATF_REQUIRE(btsm_ah(irk, r, out) == 0);
	CHECK(out, "0dfbaa", 3);
}

/* Vol 2, Part G, Section 7.1.2: the P-256 sample data sets */
static const struct {
	const char	*priv_a, *priv_b;
	const char	*ax, *ay, *bx, *by;
	const char	*dhkey;
} p256_sets[] = {
	{
	"3f49f6d4 a3c55f38 74c9b3e3 d2103f50 "
	    "4aff607b eb40b799 5899b8a6 cd3c1abd",
	"55188b3d 32f6bb9a 900afcfb eed4e72a "
	    "59cb9ac2 f19d7cfb 6b4fdd49 f47fc5fd",
	"20b003d2 f297be2c 5e2c83a7 e9f9a5b9 "
	    "eff49111 acf4fddb cc030148 0e359de6",
	"dc809c49 652aeb6d 63329abf 5a52155c "
	    "766345c2 8fed3024 741c8ed0 1589d28b",
	"1ea1f0f0 1faf1d96 09592284 f19e4c00 "
	    "47b58afd 8615a69f 559077b2 2faaa190",
	"4c55f33e 429dad37 7356703a 9ab85160 "
	    "472d1130 e28e3676 5f89aff9 15b1214a",
	"ec0234a3 57c8ad05 341010a6 0a397d9b "
	    "99796b13 b4f866f1 868d34f3 73bfa698",
	},
	{
	"06a51669 3c9aa31a 6084545d 0c5db641 "
	    "b48572b9 7203ddff b7ac73f7 d0457663",
	"529aa067 0d72cd64 97502ed4 73502b03 "
	    "7e8803b5 c60829a5 a3caa219 505530ba",
	"2c31a47b 5779809e f44cb5ea af5c3e43 "
	    "d5f8faad 4a8794cb 987e9b03 745c78dd",
	"91951218 3898dfbe cd52e240 8e43871f "
	    "d0211091 17bd3ed4 eaf84377 43715d4f",
	"f465e43f f23d3f1b 9dc7dfc0 4da87581 "
	    "84dbc966 204796ec cf0d6cf5 e16500cc",
	"0201d048 bcbbd899 eeefc424 164e33c2 "
	    "01c2b010 ca6b4d43 a8a155ca d8ecb279",
	"ab85843a 2f6d883f 62e5684b 38e30733 "
	    "5fe6e194 5ecd1960 4105c6f2 3221eb69",
	},
};

ATF_TC_WITHOUT_HEAD(p256_sample_data);
ATF_TC_BODY(p256_sample_data, tc)
{
	uint8_t pa[32], pb[32], ax[32], ay[32], bx[32], by[32];
	uint8_t x[32], y[32], dhkey[32];
	struct btsm_p256 *a, *b;
	size_t i;

	for (i = 0; i < nitems(p256_sets); i++) {
		hex(pa, 32, p256_sets[i].priv_a);
		hex(pb, 32, p256_sets[i].priv_b);
		hex(ax, 32, p256_sets[i].ax);
		hex(ay, 32, p256_sets[i].ay);
		hex(bx, 32, p256_sets[i].bx);
		hex(by, 32, p256_sets[i].by);
		ATF_REQUIRE((a = btsm_p256_import(pa, ax, ay)) != NULL);
		ATF_REQUIRE((b = btsm_p256_import(pb, bx, by)) != NULL);

		ATF_REQUIRE(btsm_p256_public(a, x, y) == 0);
		ATF_CHECK(memcmp(x, ax, 32) == 0 && memcmp(y, ay, 32) == 0);

		ATF_REQUIRE(btsm_p256_dhkey(a, bx, by, dhkey) == 0);
		CHECK(dhkey, p256_sets[i].dhkey, 32);
		ATF_REQUIRE(btsm_p256_dhkey(b, ax, ay, dhkey) == 0);
		CHECK(dhkey, p256_sets[i].dhkey, 32);

		/* A public key that does not match the private one. */
		ATF_CHECK(btsm_p256_import(pa, bx, by) == NULL);

		btsm_p256_free(a);
		btsm_p256_free(b);
	}
}

/* Section 2.3.5.6.1: an invalid public key must be refused. */
ATF_TC_WITHOUT_HEAD(p256_invalid_key);
ATF_TC_BODY(p256_invalid_key, tc)
{
	uint8_t x[32], y[32], dhkey[32];
	struct btsm_p256 *a;

	ATF_REQUIRE((a = btsm_p256_generate()) != NULL);

	/* Not on the curve: data set 1's B with one bit of y changed. */
	hex(x, 32, p256_sets[0].bx);
	hex(y, 32, p256_sets[0].by);
	y[0] ^= 1;
	ATF_CHECK(btsm_p256_dhkey(a, x, y, dhkey) == -1);

	/* The point at infinity has no affine encoding: all zeros. */
	memset(x, 0, sizeof(x));
	memset(y, 0, sizeof(y));
	ATF_CHECK(btsm_p256_dhkey(a, x, y, dhkey) == -1);

	/* x = p, out of range (Vol 2, Part H, Section 7.6). */
	hex(x, 32, "ffffffff 00000001 00000000 00000000"
	    "00000000 ffffffff ffffffff ffffffff");
	hex(y, 32, p256_sets[0].by);
	ATF_CHECK(btsm_p256_dhkey(a, x, y, dhkey) == -1);

	btsm_p256_free(a);
}

/* Two generated key pairs agree on the DHKey. */
ATF_TC_WITHOUT_HEAD(p256_generate);
ATF_TC_BODY(p256_generate, tc)
{
	uint8_t ax[32], ay[32], bx[32], by[32], k1[32], k2[32];
	struct btsm_p256 *a, *b;

	ATF_REQUIRE((a = btsm_p256_generate()) != NULL);
	ATF_REQUIRE((b = btsm_p256_generate()) != NULL);
	ATF_REQUIRE(btsm_p256_public(a, ax, ay) == 0);
	ATF_REQUIRE(btsm_p256_public(b, bx, by) == 0);
	ATF_CHECK(memcmp(ax, bx, 32) != 0);
	ATF_REQUIRE(btsm_p256_dhkey(a, bx, by, k1) == 0);
	ATF_REQUIRE(btsm_p256_dhkey(b, ax, ay, k2) == 0);
	ATF_CHECK(memcmp(k1, k2, 32) == 0);
	btsm_p256_free(a);
	btsm_p256_free(b);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, c1);
	ATF_TP_ADD_TC(tp, s1);
	ATF_TP_ADD_TC(tp, aes_cmac);
	ATF_TP_ADD_TC(tp, f4);
	ATF_TP_ADD_TC(tp, f5);
	ATF_TP_ADD_TC(tp, f6);
	ATF_TP_ADD_TC(tp, g2);
	ATF_TP_ADD_TC(tp, h6_h7);
	ATF_TP_ADD_TC(tp, key_conversion);
	ATF_TP_ADD_TC(tp, ah);
	ATF_TP_ADD_TC(tp, p256_sample_data);
	ATF_TP_ADD_TC(tp, p256_invalid_key);
	ATF_TP_ADD_TC(tp, p256_generate);

	return (atf_no_error());
}
