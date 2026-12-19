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
 * The LE key file (design D9) and the waiting interval after failed
 * pairings (Bluetooth Core v7.0, Vol 3, Part H, Section 2.3.6).
 *
 * One line per bonded device, written by hcsecd whenever a key is added:
 *
 *	bdaddr public|random [ltk=hex ediv=hex rand=hex] size=n auth=0|1
 *	    sc=0|1 [irk=hex id=bdaddr idtype=public|static]
 *
 * Keys are written in the order they travel in SMP and HCI, least
 * significant octet first, as /var/db/hcsecd.keys writes link keys.  As
 * for link keys, only devices with an entry in hcsecd.conf keep their
 * keys: removing the entry and sending SIGHUP forgets the device.
 * Unknown fields are ignored, so later versions can add some.
 */

#include <sys/endian.h>
#include <sys/queue.h>
#define L2CAP_SOCKET_CHECKED
#include <bluetooth.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>
#include <unistd.h>

#include "hcsecd.h"
#include "le.h"

#define	LE_BACKOFF_MIN		2	/* seconds */
#define	LE_BACKOFF_MAX		256
#define	LE_BACKOFF_QUIET	300	/* each quiet period halves the wait */

struct le_backoff {
	bdaddr_t		bdaddr;
	uint8_t			addr_type;
	time_t			last;		/* last failure */
	time_t			interval;
	LIST_ENTRY(le_backoff)	next;
};

const char			*le_keys_file = HCSECD_LEKEYSFILE;
static LIST_HEAD(, le_key)	 le_keys = LIST_HEAD_INITIALIZER(le_keys);
static LIST_HEAD(, le_backoff)	 le_backoffs =
				    LIST_HEAD_INITIALIZER(le_backoffs);

struct le_key *
le_key_get(const bdaddr_t *bdaddr, uint8_t addr_type)
{
	struct le_key *k;

	LIST_FOREACH(k, &le_keys, next)
		if (bdaddr_same(&k->bdaddr, bdaddr) &&
		    k->addr_type == addr_type)
			return (k);

	return (NULL);
}

/* Add or replace a device's keys, and save the file at once. */
int
le_key_set(const bdaddr_t *bdaddr, uint8_t addr_type,
    const struct btsm_keys *keys)
{
	struct le_key *k;

	if ((k = le_key_get(bdaddr, addr_type)) == NULL) {
		if ((k = calloc(1, sizeof(*k))) == NULL) {
			syslog(LOG_ERR, "Could not allocate LE key");
			return (-1);
		}
		bdaddr_copy(&k->bdaddr, bdaddr);
		k->addr_type = addr_type;
		LIST_INSERT_HEAD(&le_keys, k, next);
	}
	k->keys = *keys;

	return (le_dump_keys());
}

static void
free_key(struct le_key *k)
{

	LIST_REMOVE(k, next);
	explicit_bzero(k, sizeof(*k));
	free(k);
}

void
le_key_foreach(void (*cb)(const struct le_key *, void *), void *arg)
{
	struct le_key *k;

	LIST_FOREACH(k, &le_keys, next)
		(*cb)(k, arg);
}

void
le_clean_keys(void)
{

	while (!LIST_EMPTY(&le_keys))
		free_key(LIST_FIRST(&le_keys));
}

/* Parse exactly n octets of hex digits. */
static int
parse_hex(const char *s, uint8_t *out, size_t n)
{
	size_t i;
	int hi, lo;

	if (strlen(s) != 2 * n)
		return (-1);
	for (i = 0; i < n; i++) {
		if (!isxdigit((unsigned char)s[2 * i]) ||
		    !isxdigit((unsigned char)s[2 * i + 1]))
			return (-1);
		hi = digittoint((unsigned char)s[2 * i]);
		lo = digittoint((unsigned char)s[2 * i + 1]);
		out[i] = hi << 4 | lo;
	}

	return (0);
}

static int
parse_bool(const char *s, uint8_t *v)
{

	if (strcmp(s, "0") == 0)
		*v = 0;
	else if (strcmp(s, "1") == 0)
		*v = 1;
	else
		return (-1);

	return (0);
}

/* Parse one line into k.  Return 0, or -1 if it is not a valid entry. */
static int
parse_line(char *line, struct le_key *k)
{
	struct btsm_keys *kk = &k->keys;
	char *tok, *val, *end;
	unsigned long n;
	uint8_t ediv[2];
	int have_ediv = 0, have_rand = 0, have_size = 0;

	memset(k, 0, sizeof(*k));
	if ((tok = strsep(&line, " \t")) == NULL || !bt_aton(tok, &k->bdaddr))
		return (-1);
	if ((tok = strsep(&line, " \t")) == NULL)
		return (-1);
	if (strcmp(tok, "public") == 0)
		k->addr_type = 0;
	else if (strcmp(tok, "random") == 0)
		k->addr_type = 1;
	else
		return (-1);

	while ((tok = strsep(&line, " \t")) != NULL) {
		if (*tok == '\0')
			continue;
		if ((val = strchr(tok, '=')) == NULL)
			return (-1);
		*val++ = '\0';
		if (strcmp(tok, "ltk") == 0) {
			if (parse_hex(val, kk->ltk, sizeof(kk->ltk)) != 0)
				return (-1);
			kk->have_ltk = 1;
		} else if (strcmp(tok, "ediv") == 0) {
			if (parse_hex(val, ediv, sizeof(ediv)) != 0)
				return (-1);
			kk->ediv = le16dec(ediv);
			have_ediv = 1;
		} else if (strcmp(tok, "rand") == 0) {
			if (parse_hex(val, kk->rand, sizeof(kk->rand)) != 0)
				return (-1);
			have_rand = 1;
		} else if (strcmp(tok, "size") == 0) {
			errno = 0;
			n = strtoul(val, &end, 10);
			if (errno != 0 || *end != '\0' || n < 7 || n > 16)
				return (-1);
			kk->key_size = n;
			have_size = 1;
		} else if (strcmp(tok, "auth") == 0) {
			if (parse_bool(val, &kk->authenticated) != 0)
				return (-1);
		} else if (strcmp(tok, "sc") == 0) {
			if (parse_bool(val, &kk->sc) != 0)
				return (-1);
		} else if (strcmp(tok, "irk") == 0) {
			if (parse_hex(val, kk->irk, sizeof(kk->irk)) != 0)
				return (-1);
			kk->have_irk = 1;
		} else if (strcmp(tok, "id") == 0) {
			bdaddr_t id;

			if (!bt_aton(val, &id))
				return (-1);
			memcpy(kk->id_addr, &id, sizeof(kk->id_addr));
			kk->have_id_addr = 1;
		} else if (strcmp(tok, "idtype") == 0) {
			if (strcmp(val, "public") == 0)
				kk->id_addr_type = 0;
			else if (strcmp(val, "static") == 0)
				kk->id_addr_type = 1;
			else
				return (-1);
		}
		/* Unknown fields are ignored. */
	}

	/* An LTK needs its size, and in legacy pairing EDIV and Rand. */
	if (kk->have_ltk && (!have_size ||
	    (!kk->sc && (!have_ediv || !have_rand))))
		return (-1);
	if (!kk->have_ltk && !kk->have_irk)
		return (-1);

	return (0);
}

/*
 * Read the file.  Keys of devices without a hcsecd.conf entry are
 * dropped, and the file is rewritten without them.
 */
int
le_read_keys(void)
{
	struct le_key k, *nk;
	char buf[HCSECD_BUFFER_SIZE], *p;
	FILE *f;
	int dropped = 0, lineno = 0;

	le_clean_keys();
	if ((f = fopen(le_keys_file, "r")) == NULL) {
		if (errno == ENOENT)
			return (0);
		syslog(LOG_ERR, "Could not open LE keys file %s. %s (%d)",
		    le_keys_file, strerror(errno), errno);
		return (-1);
	}

	while (fgets(buf, sizeof(buf), f) != NULL) {
		lineno++;
		buf[strcspn(buf, "\n")] = '\0';
		for (p = buf; *p == ' ' || *p == '\t'; p++)
			;
		if (*p == '#' || *p == '\0')
			continue;
		if (parse_line(p, &k) != 0) {
			syslog(LOG_ERR, "Ignoring invalid line %d in %s",
			    lineno, le_keys_file);
			dropped = 1;
			continue;
		}
		if (get_key(&k.bdaddr, 1) == NULL) {
			syslog(LOG_DEBUG, "Dropping LE keys for %s, which " \
			    "has no entry in the configuration",
			    bt_ntoa(&k.bdaddr, NULL));
			dropped = 1;
			continue;
		}
		if (le_key_get(&k.bdaddr, k.addr_type) != NULL)
			continue;
		if ((nk = malloc(sizeof(*nk))) == NULL) {
			syslog(LOG_ERR, "Could not allocate LE key");
			break;
		}
		*nk = k;
		LIST_INSERT_HEAD(&le_keys, nk, next);
		syslog(LOG_DEBUG, "Restored LE keys for %s",
		    bt_ntoa(&nk->bdaddr, NULL));
	}
	explicit_bzero(&k, sizeof(k));
	explicit_bzero(buf, sizeof(buf));
	fclose(f);

	return (dropped ? le_dump_keys() : 0);
}

static void
put_hex(FILE *f, const char *name, const uint8_t *v, size_t n)
{
	size_t i;

	fprintf(f, " %s=", name);
	for (i = 0; i < n; i++)
		fprintf(f, "%02x", v[i]);
}

/* Write the file: a new file, synced, then renamed over the old one. */
int
le_dump_keys(void)
{
	char tmp[PATH_MAX];
	struct le_key *k;
	struct btsm_keys *kk;
	uint8_t ediv[2];
	bdaddr_t id;
	FILE *f;
	int fd, error;

	snprintf(tmp, sizeof(tmp), "%s.tmp", le_keys_file);
	unlink(tmp);
	if ((fd = open(tmp, O_WRONLY | O_CREAT | O_EXCL, 0600)) < 0 ||
	    (f = fdopen(fd, "w")) == NULL) {
		syslog(LOG_ERR, "Could not create %s. %s (%d)", tmp,
		    strerror(errno), errno);
		if (fd >= 0)
			close(fd);
		return (-1);
	}

	fprintf(f, "# LE keys, written by %s. "
	    "See hcsecd(8) before editing.\n", HCSECD_IDENT);
	LIST_FOREACH(k, &le_keys, next) {
		kk = &k->keys;
		fprintf(f, "%s %s", bt_ntoa(&k->bdaddr, NULL),
		    k->addr_type ? "random" : "public");
		if (kk->have_ltk) {
			put_hex(f, "ltk", kk->ltk, sizeof(kk->ltk));
			if (!kk->sc) {
				le16enc(ediv, kk->ediv);
				put_hex(f, "ediv", ediv, sizeof(ediv));
				put_hex(f, "rand", kk->rand, sizeof(kk->rand));
			}
		}
		fprintf(f, " size=%u auth=%u sc=%u", kk->key_size,
		    kk->authenticated, kk->sc);
		if (kk->have_irk)
			put_hex(f, "irk", kk->irk, sizeof(kk->irk));
		if (kk->have_id_addr) {
			memcpy(&id, kk->id_addr, sizeof(id));
			fprintf(f, " id=%s idtype=%s", bt_ntoa(&id, NULL),
			    kk->id_addr_type ? "static" : "public");
		}
		fprintf(f, "\n");
	}

	error = ferror(f) || fflush(f) != 0 || fsync(fileno(f)) != 0;
	if (fclose(f) != 0)
		error = 1;
	if (error) {
		syslog(LOG_ERR, "Could not write %s. %s (%d)", tmp,
		    strerror(errno), errno);
		unlink(tmp);
		return (-1);
	}
	if (rename(tmp, le_keys_file) < 0) {
		syslog(LOG_ERR, "Could not rename(%s, %s). %s (%d)", tmp,
		    le_keys_file, strerror(errno), errno);
		unlink(tmp);
		return (-1);
	}

	return (0);
}

static struct le_backoff *
backoff_get(const bdaddr_t *bdaddr, uint8_t addr_type)
{
	struct le_backoff *b;

	LIST_FOREACH(b, &le_backoffs, next)
		if (bdaddr_same(&b->bdaddr, bdaddr) &&
		    b->addr_type == addr_type)
			return (b);

	return (NULL);
}

/* Seconds to wait before pairing with this device again, or 0. */
time_t
le_backoff_wait(const bdaddr_t *bdaddr, uint8_t addr_type, time_t now)
{
	struct le_backoff *b;

	if ((b = backoff_get(bdaddr, addr_type)) == NULL ||
	    now >= b->last + b->interval)
		return (0);

	return (b->last + b->interval - now);
}

/*
 * A pairing failed: double the wait, up to a maximum.  Section 2.3.6
 * also requires the wait to "exponentially decrease to a minimum when no
 * new failed attempts are made": every LE_BACKOFF_QUIET seconds without a
 * failure, counted from the end of the last wait, halve it first.
 */
void
le_backoff_failed(const bdaddr_t *bdaddr, uint8_t addr_type, time_t now)
{
	struct le_backoff *b;
	time_t quiet;

	if ((b = backoff_get(bdaddr, addr_type)) == NULL) {
		if ((b = calloc(1, sizeof(*b))) == NULL)
			return;
		bdaddr_copy(&b->bdaddr, bdaddr);
		b->addr_type = addr_type;
		LIST_INSERT_HEAD(&le_backoffs, b, next);
	}
	if (b->interval == 0)
		b->interval = LE_BACKOFF_MIN;
	else {
		quiet = now - (b->last + b->interval);
		for (; quiet >= LE_BACKOFF_QUIET &&
		    b->interval > LE_BACKOFF_MIN; quiet -= LE_BACKOFF_QUIET)
			b->interval /= 2;
		if (b->interval < LE_BACKOFF_MAX)
			b->interval *= 2;
	}
	b->last = now;
}

void
le_backoff_clear(const bdaddr_t *bdaddr, uint8_t addr_type)
{
	struct le_backoff *b;

	if ((b = backoff_get(bdaddr, addr_type)) != NULL) {
		LIST_REMOVE(b, next);
		free(b);
	}
}
