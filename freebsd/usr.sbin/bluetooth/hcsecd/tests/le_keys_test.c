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
 * Tests for le_keys.c: the LE key file and the waiting
 * interval after failed pairings (Core v7.0, Vol 3, Part H, 2.3.6).
 */

#include <sys/queue.h>
#include <sys/stat.h>
#define L2CAP_SOCKET_CHECKED
#include <bluetooth.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>

#include <atf-c.h>

#include "hcsecd.h"
#include "le.h"

/* hcsecd.conf, as far as le_keys.c sees it: these addresses have entries */
static bdaddr_t		configured[4];
static int		nconfigured;
static link_key_t	entry;
char			*config_file = NULL;

/* What le_keys.c logs goes to the test's output, not the system log */
void
syslog(int priority __unused, const char *fmt, ...)
{
	va_list	ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fputc('\n', stderr);
}

link_key_p
get_key(bdaddr_p bdaddr, int exact_match)
{
	int i;

	ATF_CHECK_EQ(1, exact_match);
	for (i = 0; i < nconfigured; i++)
		if (bdaddr_same(&configured[i], bdaddr))
			return (&entry);
	return (NULL);
}

static void
configure(const char *addr)
{

	ATF_REQUIRE(bt_aton(addr, &configured[nconfigured++]));
}

static bdaddr_t
addr(const char *s)
{
	bdaddr_t a;

	ATF_REQUIRE(bt_aton(s, &a));
	return (a);
}

static void
write_file(const char *text)
{
	FILE *f;

	ATF_REQUIRE((f = fopen(le_keys_file, "w")) != NULL);
	fputs(text, f);
	fclose(f);
}

static int
file_has(const char *text)
{
	char buf[4096];
	size_t n;
	FILE *f;

	ATF_REQUIRE((f = fopen(le_keys_file, "r")) != NULL);
	n = fread(buf, 1, sizeof(buf) - 1, f);
	buf[n] = '\0';
	fclose(f);
	return (strstr(buf, text) != NULL);
}

static struct btsm_keys
legacy_keys(void)
{
	struct btsm_keys k;
	int i;

	memset(&k, 0, sizeof(k));
	for (i = 0; i < 16; i++) {
		k.ltk[i] = i;
		k.irk[i] = 0xf0 + i;
	}
	for (i = 0; i < 8; i++)
		k.rand[i] = 0xa0 + i;
	k.ediv = 0xbeef;
	k.key_size = 16;
	k.have_ltk = 1;
	k.have_irk = 1;
	k.have_id_addr = 1;
	k.id_addr_type = 1;
	memcpy(k.id_addr, "\x01\x02\x03\x04\x05\xc6", 6);
	return (k);
}

ATF_TC_WITHOUT_HEAD(round_trip);
ATF_TC_BODY(round_trip, tc)
{
	struct btsm_keys k1, k2;
	bdaddr_t a = addr("c6:05:04:03:02:01"), b = addr("00:11:22:33:44:55");
	struct le_key *k;
	struct stat st;

	le_keys_file = "le.keys";
	configure("c6:05:04:03:02:01");
	configure("00:11:22:33:44:55");
	k1 = legacy_keys();
	k2 = legacy_keys();
	k2.sc = 1;
	k2.authenticated = 1;
	k2.ediv = 0;
	memset(k2.rand, 0, 8);
	k2.have_irk = 0;
	k2.have_id_addr = 0;
	k2.id_addr_type = 0;
	memset(k2.irk, 0, 16);
	memset(k2.id_addr, 0, 6);

	ATF_REQUIRE(le_key_set(&a, 1, &k1) == 0);
	ATF_REQUIRE(le_key_set(&b, 0, &k2) == 0);
	ATF_REQUIRE(stat(le_keys_file, &st) == 0);
	ATF_CHECK_EQ(0600, st.st_mode & 0777);
	ATF_CHECK(file_has("c6:05:04:03:02:01 random "
	    "ltk=000102030405060708090a0b0c0d0e0f ediv=efbe "
	    "rand=a0a1a2a3a4a5a6a7 size=16 auth=0 sc=0 "
	    "irk=f0f1f2f3f4f5f6f7f8f9fafbfcfdfeff "
	    "id=c6:05:04:03:02:01 idtype=static\n"));
	ATF_CHECK(file_has("00:11:22:33:44:55 public "
	    "ltk=000102030405060708090a0b0c0d0e0f size=16 auth=1 sc=1\n"));

	ATF_REQUIRE(le_read_keys() == 0);
	ATF_REQUIRE((k = le_key_get(&a, 1)) != NULL);
	ATF_CHECK(memcmp(&k->keys, &k1, sizeof(k1)) == 0);
	ATF_REQUIRE((k = le_key_get(&b, 0)) != NULL);
	ATF_CHECK(memcmp(&k->keys, &k2, sizeof(k2)) == 0);
	ATF_CHECK(le_key_get(&a, 0) == NULL);	/* type matters */
	le_clean_keys();
}

/* Like link keys, keys of devices without an entry are forgotten. */
ATF_TC_WITHOUT_HEAD(forget_without_entry);
ATF_TC_BODY(forget_without_entry, tc)
{
	bdaddr_t a = addr("c6:05:04:03:02:01");

	le_keys_file = "le.keys";
	write_file("# comment\n\n"
	    "c6:05:04:03:02:01 public ltk=000102030405060708090a0b0c0d0e0f "
	    "size=16 auth=0 sc=1\n"
	    "00:11:22:33:44:55 public ltk=000102030405060708090a0b0c0d0e0f "
	    "size=16 auth=0 sc=1\n");
	configure("c6:05:04:03:02:01");
	ATF_REQUIRE(le_read_keys() == 0);
	ATF_CHECK(le_key_get(&a, 0) != NULL);
	ATF_CHECK(!file_has("00:11:22:33:44:55"));	/* rewritten */
	ATF_CHECK(file_has("c6:05:04:03:02:01"));
	le_clean_keys();
}

ATF_TC_WITHOUT_HEAD(invalid_lines);
ATF_TC_BODY(invalid_lines, tc)
{
	bdaddr_t good = addr("00:00:00:00:00:07");

	le_keys_file = "le.keys";
	configure("00:00:00:00:00:01");
	configure("00:00:00:00:00:02");
	configure("00:00:00:00:00:03");
	configure("00:00:00:00:00:07");
	write_file(
	    /* LTK too short */
	    "00:00:00:00:00:01 public ltk=0001 size=16 auth=0 sc=1\n"
	    /* legacy LTK without EDIV and Rand */
	    "00:00:00:00:00:02 public ltk=000102030405060708090a0b0c0d0e0f "
	    "size=16 auth=0 sc=0\n"
	    /* bad address type */
	    "00:00:00:00:00:03 local ltk=000102030405060708090a0b0c0d0e0f "
	    "size=16 auth=0 sc=1\n"
	    "garbage\n"
	    /* valid, with an unknown field for a later version */
	    "00:00:00:00:00:07 public ltk=000102030405060708090a0b0c0d0e0f "
	    "size=16 auth=0 sc=1 future=yes\n");
	ATF_REQUIRE(le_read_keys() == 0);
	ATF_CHECK(le_key_get(&good, 0) != NULL);
	ATF_CHECK(!file_has("00:00:00:00:00:01"));
	ATF_CHECK(!file_has("00:00:00:00:00:02"));
	ATF_CHECK(!file_has("garbage"));
	le_clean_keys();
}

ATF_TC_WITHOUT_HEAD(no_file);
ATF_TC_BODY(no_file, tc)
{

	le_keys_file = "absent.keys";
	ATF_CHECK(le_read_keys() == 0);
}

ATF_TC_WITHOUT_HEAD(backoff);
ATF_TC_BODY(backoff, tc)
{
	bdaddr_t a = addr("00:11:22:33:44:55");
	time_t t = 1000;

	ATF_CHECK_EQ(0, le_backoff_wait(&a, 0, t));
	le_backoff_failed(&a, 0, t);
	ATF_CHECK_EQ(2, le_backoff_wait(&a, 0, t));
	ATF_CHECK_EQ(0, le_backoff_wait(&a, 1, t));	/* other type */
	ATF_CHECK_EQ(0, le_backoff_wait(&a, 0, t + 2));

	/* Exponential growth, up to the maximum */
	le_backoff_failed(&a, 0, t + 2);
	ATF_CHECK_EQ(4, le_backoff_wait(&a, 0, t + 2));
	le_backoff_failed(&a, 0, t + 6);
	ATF_CHECK_EQ(8, le_backoff_wait(&a, 0, t + 6));
	t += 6;
	for (int i = 0; i < 10; i++) {
		t += le_backoff_wait(&a, 0, t);
		le_backoff_failed(&a, 0, t);
	}
	ATF_CHECK_EQ(256, le_backoff_wait(&a, 0, t));

	/*
	 * Quiet periods halve the wait before the doubling: 256 after one
	 * 300 s period gives 128, doubled to 256 again; after three, 32
	 * doubled to 64.  Enough of them bring it down to the minimum.
	 */
	t += 256 + 300;
	le_backoff_failed(&a, 0, t);
	ATF_CHECK_EQ(256, le_backoff_wait(&a, 0, t));
	t += 256 + 3 * 300;
	le_backoff_failed(&a, 0, t);
	ATF_CHECK_EQ(64, le_backoff_wait(&a, 0, t));
	t += 64 + 299;			/* not quite a period: doubles */
	le_backoff_failed(&a, 0, t);
	ATF_CHECK_EQ(128, le_backoff_wait(&a, 0, t));
	t += 128 + 100 * 300;
	le_backoff_failed(&a, 0, t);
	ATF_CHECK_EQ(4, le_backoff_wait(&a, 0, t));	/* 2, then doubled */

	le_backoff_clear(&a, 0);
	ATF_CHECK_EQ(0, le_backoff_wait(&a, 0, t));
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, round_trip);
	ATF_TP_ADD_TC(tp, forget_without_entry);
	ATF_TP_ADD_TC(tp, invalid_lines);
	ATF_TP_ADD_TC(tp, no_file);
	ATF_TP_ADD_TC(tp, backoff);

	return (atf_no_error());
}
