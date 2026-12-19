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
 * gattprobe: a test tool, not part of the FreeBSD patch set.
 *
 * Runs bthidd's GATT client (freebsd/usr.sbin/bluetooth/bthidd/gatt.c)
 * against a real LE device: connects to its ATT fixed channel through an
 * L2CAP socket, optionally exchanges the MTU, discovers every service,
 * characteristic and descriptor, with -v reads every readable value
 * (long ones in parts), and with -n enables notifications on every
 * characteristic that has them and counts what arrives.  With -e the
 * connect waits for an encrypted link (SO_L2CAP_ENCRYPTED, PROVENANCE.md
 * K14), which needs an hcsecd that can encrypt (M2).
 */

#include <sys/param.h>
#include <sys/socket.h>
#include <sys/endian.h>
#define L2CAP_SOCKET_CHECKED
#include <bluetooth.h>
#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "gatt.h"

#define	CONNECT_TIMEOUT_MS	40000
#define	MAXSVC			32
#define	MAXCHR			128

struct chr {
	uint16_t		decl, vh, end;
	uint8_t			props;
	struct gatt_uuid	uuid;
	uint16_t		cccd;
	int			notifications;
};

static int			 sock;
static struct gatt_client	*gc;
static bool			 finished;
static int			 result;
static uint16_t			 svc_start[MAXSVC], svc_end[MAXSVC];
static struct gatt_uuid		 svc_uuid[MAXSVC];
static int			 nsvc;
static struct chr		 chrs[MAXCHR];
static int			 nchr;
static struct chr		*cur;		/* descriptors being found */
static uint16_t			 descs[MAXCHR * 2];
static int			 ndesc;
static int			 total_values;

static const struct {
	uint16_t	 uuid;
	const char	*name;
} names[] = {
	{ 0x1800, "GAP" }, { 0x1801, "GATT" }, { 0x180a, "Device Information" },
	{ 0x180f, "Battery" }, { 0x1812, "Human Interface Device" },
	{ 0x1813, "Scan Parameters" }, { 0x2a00, "Device Name" },
	{ 0x2a01, "Appearance" },
	{ 0x2a04, "Peripheral Preferred Connection Parameters" },
	{ 0x2a05, "Service Changed" }, { 0x2a19, "Battery Level" },
	{ 0x2a29, "Manufacturer Name String" }, { 0x2a50, "PnP ID" },
	{ 0x2a4a, "HID Information" }, { 0x2a4b, "Report Map" },
	{ 0x2a4c, "HID Control Point" }, { 0x2a4d, "Report" },
	{ 0x2a4e, "Protocol Mode" }, { 0x2a22, "Boot Keyboard Input Report" },
	{ 0x2a32, "Boot Keyboard Output Report" },
	{ 0x2a33, "Boot Mouse Input Report" },
	{ 0x2902, "Client Characteristic Configuration" },
	{ 0x2908, "Report Reference" },
	{ 0x2907, "External Report Reference" },
};

static void
print_uuid(const struct gatt_uuid *u)
{
	uint16_t v;
	size_t i;
	int k;

	if (gatt_uuid_get16(u, &v)) {
		printf("0x%04x", v);
		for (i = 0; i < nitems(names); i++)
			if (names[i].uuid == v)
				printf(" %s", names[i].name);
		return;
	}
	/* 128-bit: most significant octet first, in the usual groups */
	for (k = 15; k >= 0; k--) {
		printf("%02x", u->b[k]);
		if (k == 12 || k == 10 || k == 8 || k == 6)
			printf("-");
	}
}

static void
print_hex(const uint8_t *v, size_t len)
{
	size_t i;

	for (i = 0; i < len; i++)
		printf("%s%02x", i % 16 == 0 ? "\n      " : " ", v[i]);
	printf("\n");
}

static const char *
error_str(int e)
{
	static char buf[32];

	switch (e) {
	case GATT_ERR_TIMEOUT:
		return ("timed out");
	case GATT_ERR_PROTOCOL:
		return ("invalid response");
	case GATT_ERR_CLOSED:
		return ("bearer closed");
	case 0x02:
		return ("Read Not Permitted (0x02)");
	case 0x03:
		return ("Write Not Permitted (0x03)");
	case 0x05:
		return ("Insufficient Authentication (0x05)");
	case 0x08:
		return ("Insufficient Authorization (0x08)");
	case 0x0f:
		return ("Insufficient Encryption (0x0f)");
	}
	snprintf(buf, sizeof(buf), "ATT error 0x%02x", e);
	return (buf);
}

/* --- Callbacks --- */

static int
cb_send(void *arg __unused, const uint8_t *pdu, size_t len)
{

	if (send(sock, pdu, len, 0) != (ssize_t)len) {
		warn("send");
		return (-1);
	}
	return (0);
}

static void
cb_value(void *arg __unused, uint16_t handle, const uint8_t *v __unused,
    size_t len __unused, int indication)
{
	int i;

	total_values++;
	for (i = 0; i < nchr; i++)
		if (chrs[i].vh == handle)
			chrs[i].notifications++;
	if (indication)
		printf("  indication on 0x%04x\n", handle);
}

static const struct gatt_ops ops = { cb_send, cb_value };

static void
on_done(void *arg __unused, int error)
{

	finished = true;
	result = error;
}

static void
on_service(void *arg __unused, uint16_t s, uint16_t e,
    const struct gatt_uuid *u)
{

	if (nsvc == MAXSVC)
		return;
	svc_start[nsvc] = s;
	svc_end[nsvc] = e;
	svc_uuid[nsvc] = *u;
	nsvc++;
}

static void
on_char(void *arg, uint16_t decl, uint8_t props, uint16_t vh,
    const struct gatt_uuid *u)
{
	uint16_t end = *(uint16_t *)arg;

	if (nchr == MAXCHR)
		return;
	/* The previous characteristic ends before this declaration */
	if (nchr > 0 && chrs[nchr - 1].end == end)
		chrs[nchr - 1].end = decl - 1;
	chrs[nchr] = (struct chr){ decl, vh, end, props, *u, 0, 0 };
	nchr++;
}

static void
on_desc(void *arg __unused, uint16_t h, const struct gatt_uuid *u)
{

	printf("      0x%04x  ", h);
	print_uuid(u);
	printf("\n");
	if (gatt_uuid_is16(u, GATT_UUID_CCC))
		cur->cccd = h;
	if (ndesc < (int)nitems(descs))
		descs[ndesc++] = h;
}

static void
on_read(void *arg, int error, const uint8_t *v, size_t len)
{
	uint16_t h = *(uint16_t *)arg;

	finished = true;
	result = error;
	printf("  0x%04x ", h);
	if (error != 0)
		printf("%s\n", error_str(error));
	else {
		printf("%zu octets", len);
		print_hex(v, len);
	}
}

/* --- Driving the client --- */

static time_t
mono_now(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (ts.tv_sec);
}

/* Feed the client until the current procedure ends, or for secs. */
static void
pump(int secs)
{
	uint8_t pdu[600];
	struct pollfd pfd;
	time_t until, d, now;
	ssize_t n;
	int ms;

	until = secs > 0 ? mono_now() + secs : 0;
	while (secs > 0 ? mono_now() < until : !finished) {
		now = mono_now();
		ms = 1000;
		if ((d = gatt_deadline(gc)) != 0 && d <= now) {
			gatt_timeout(gc);
			continue;
		}
		pfd.fd = sock;
		pfd.events = POLLIN;
		if (poll(&pfd, 1, ms) < 0) {
			if (errno == EINTR)
				continue;
			err(1, "poll");
		}
		if ((pfd.revents & (POLLIN | POLLHUP | POLLERR)) == 0)
			continue;
		n = recv(sock, pdu, sizeof(pdu), 0);
		if (n < 0)
			err(1, "recv");
		if (n == 0)
			errx(1, "the device closed the channel");
		gatt_input(gc, pdu, n);
	}
}

static void
connect_att(const bdaddr_t *addr, uint8_t addr_type, bool encrypted)
{
	struct sockaddr_l2cap sa;
	struct pollfd pfd;
	socklen_t len;
	int error, on = 1;

	if ((sock = socket(PF_BLUETOOTH, SOCK_SEQPACKET,
	    BLUETOOTH_PROTO_L2CAP)) < 0)
		err(1, "socket");
	if (encrypted && setsockopt(sock, SOL_L2CAP, SO_L2CAP_ENCRYPTED, &on,
	    sizeof(on)) < 0)
		err(1, "setsockopt SO_L2CAP_ENCRYPTED");

	memset(&sa, 0, sizeof(sa));
	sa.l2cap_len = sizeof(sa);
	sa.l2cap_family = AF_BLUETOOTH;
	memcpy(&sa.l2cap_bdaddr, NG_HCI_BDADDR_ANY, sizeof(sa.l2cap_bdaddr));
	sa.l2cap_bdaddr_type = BDADDR_LE_PUBLIC;
	if (bind(sock, (struct sockaddr *)&sa, sizeof(sa)) < 0)
		err(1, "bind");

	memset(&sa, 0, sizeof(sa));
	sa.l2cap_len = sizeof(sa);
	sa.l2cap_family = AF_BLUETOOTH;
	memcpy(&sa.l2cap_bdaddr, addr, sizeof(sa.l2cap_bdaddr));
	sa.l2cap_cid = NG_L2CAP_ATT_CID;
	sa.l2cap_bdaddr_type = addr_type;

	if (fcntl(sock, F_SETFL, O_NONBLOCK) < 0)
		err(1, "fcntl");
	if (connect(sock, (struct sockaddr *)&sa, sizeof(sa)) < 0 &&
	    errno != EINPROGRESS)
		err(1, "connect");
	pfd.fd = sock;
	pfd.events = POLLOUT;
	if (poll(&pfd, 1, CONNECT_TIMEOUT_MS) <= 0)
		errx(1, "connect: timed out");
	len = sizeof(error);
	if (getsockopt(sock, SOL_SOCKET, SO_ERROR, &error, &len) < 0)
		err(1, "getsockopt");
	if (error != 0) {
		errno = error;
		err(1, "connect");
	}
}

static void
usage(void)
{

	fprintf(stderr, "usage: gattprobe [-erv] [-m mtu] [-n seconds] "
	    "address\n");
	exit(1);
}

int
main(int argc, char *argv[])
{
	bdaddr_t addr;
	uint8_t addr_type = BDADDR_LE_PUBLIC, ccc[2];
	uint16_t h;
	bool encrypted = false, values = false;
	int ch, i, j, mtu = 0, listen = 0;
	char *end;

	while ((ch = getopt(argc, argv, "em:n:rv")) != -1) {
		switch (ch) {
		case 'e':
			encrypted = true;
			break;
		case 'm':
			mtu = strtol(optarg, &end, 10);
			if (*end != '\0' || mtu < 23 || mtu > 517)
				errx(1, "%s: MTU must be 23 to 517", optarg);
			break;
		case 'n':
			listen = strtol(optarg, &end, 10);
			if (*end != '\0' || listen < 1 || listen > 3600)
				errx(1, "%s: not a number of seconds", optarg);
			break;
		case 'r':
			addr_type = BDADDR_LE_RANDOM;
			break;
		case 'v':
			values = true;
			break;
		default:
			usage();
		}
	}
	argc -= optind;
	argv += optind;
	if (argc != 1)
		usage();
	if (!bt_aton(argv[0], &addr))
		errx(1, "%s: not a Bluetooth address", argv[0]);

	connect_att(&addr, addr_type, encrypted);
	printf("Connected to the ATT channel of %s%s\n", bt_ntoa(&addr, NULL),
	    encrypted ? ", encrypted" : "");
	if ((gc = gatt_new(&ops, NULL, mtu > 0 ? mtu : GATT_DEFAULT_MTU,
	    "gattprobe", 0)) == NULL)
		err(1, "gatt_new");

	if (mtu > 0) {
		finished = false;
		if (gatt_exchange_mtu(gc, on_done, NULL) < 0)
			err(1, "gatt_exchange_mtu");
		pump(0);
		printf("MTU exchange: %s, ATT_MTU %u\n",
		    result == 0 ? "done" : error_str(result), gatt_mtu(gc));
	}

	finished = false;
	if (gatt_discover_services(gc, on_service, on_done, NULL) < 0)
		err(1, "gatt_discover_services");
	pump(0);
	if (result != 0)
		errx(1, "service discovery: %s", error_str(result));

	for (i = 0; i < nsvc; i++) {
		printf("0x%04x-0x%04x  ", svc_start[i], svc_end[i]);
		print_uuid(&svc_uuid[i]);
		printf("\n");
		j = nchr;
		finished = false;
		if (gatt_discover_characteristics(gc, svc_start[i],
		    svc_end[i], on_char, on_done, &svc_end[i]) < 0)
			err(1, "gatt_discover_characteristics");
		pump(0);
		if (result != 0)
			printf("  characteristics: %s\n", error_str(result));
		for (; j < nchr; j++) {
			cur = &chrs[j];
			printf("    0x%04x  ", cur->vh);
			print_uuid(&cur->uuid);
			printf("  [%s%s%s%s%s]\n",
			    cur->props & GATT_PROP_READ ? " read" : "",
			    cur->props & GATT_PROP_WRITE ? " write" : "",
			    cur->props & GATT_PROP_WRITE_NO_RSP ?
			    " write-no-rsp" : "",
			    cur->props & GATT_PROP_NOTIFY ? " notify" : "",
			    cur->props & GATT_PROP_INDICATE ? " indicate" : "");
			finished = false;
			if (gatt_discover_descriptors(gc, cur->vh + 1, cur->end,
			    on_desc, on_done, NULL) < 0)
				err(1, "gatt_discover_descriptors");
			pump(0);
			if (result != 0)
				printf("      descriptors: %s\n",
				    error_str(result));
		}
	}

	if (values) {
		printf("Values:\n");
		for (i = 0; i < nchr; i++) {
			if ((chrs[i].props & GATT_PROP_READ) == 0)
				continue;
			h = chrs[i].vh;
			finished = false;
			if (gatt_read(gc, h, on_read, &h) < 0)
				err(1, "gatt_read");
			pump(0);
		}
		printf("Descriptor values:\n");
		for (i = 0; i < ndesc; i++) {
			h = descs[i];
			finished = false;
			if (gatt_read(gc, h, on_read, &h) < 0)
				err(1, "gatt_read");
			pump(0);
		}
	}

	if (listen > 0) {
		printf("Enabling notifications:\n");
		le16enc(ccc, GATT_CCC_NOTIFY);
		for (i = 0; i < nchr; i++) {
			if ((chrs[i].props & GATT_PROP_NOTIFY) == 0 ||
			    chrs[i].cccd == 0)
				continue;
			finished = false;
			if (gatt_write(gc, chrs[i].cccd, ccc, 2, on_done,
			    NULL) < 0)
				err(1, "gatt_write");
			pump(0);
			printf("  0x%04x: %s\n", chrs[i].cccd,
			    result == 0 ? "enabled" : error_str(result));
		}
		printf("Listening for %d seconds\n", listen);
		fflush(stdout);
		pump(listen);
		printf("%d notifications and indications:\n", total_values);
		for (i = 0; i < nchr; i++)
			if (chrs[i].notifications > 0)
				printf("  0x%04x: %d\n", chrs[i].vh,
				    chrs[i].notifications);
	}

	gatt_free(gc);
	close(sock);
	return (0);
}
