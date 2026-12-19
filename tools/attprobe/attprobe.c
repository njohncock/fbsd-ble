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
 * attprobe: a test tool, not part of the FreeBSD patch set.
 *
 * Connects to an LE device's Attribute Protocol fixed channel through an
 * L2CAP socket, exchanges the ATT MTU, lists the device's primary
 * services and their characteristics, and with -v reads every readable
 * characteristic value (long ones in parts).  It checks that the kernel carries
 * ATT traffic over LE, before any security (pairing) is involved.  With
 * -w it first holds the connection open for that many seconds, so that
 * hcsecd can pair or encrypt before the values are read.
 *
 * Protocol references (PROVENANCE.md, S1): Core v7.0, Vol 3, Part F
 * (ATT) section 3.3.1 (little-endian fields), 3.4.1.1 (ATT_ERROR_RSP),
 * 3.4.2.1-2 (MTU exchange), 3.4.4.1-2 (Read By Type), 3.4.4.9-10 (Read By
 * Group Type), 3.4.4.3-6 (Read, Read Blob); Part G (GATT) section 3.3.1 (characteristic declaration),
 * 3.3.1.1 (properties), 5.2.1 (default LE ATT_MTU 23), 5.2.2 (fixed CID
 * 0x0004), 4.8.1 and 4.8.3 (reading values, long values).  UUIDs from S5b, Assigned Numbers.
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
#include <unistd.h>

#define	ATT_ERROR_RSP			0x01
#define	ATT_EXCHANGE_MTU_REQ		0x02
#define	ATT_EXCHANGE_MTU_RSP		0x03
#define	ATT_READ_BY_TYPE_REQ		0x08
#define	ATT_READ_BY_TYPE_RSP		0x09
#define	ATT_READ_REQ			0x0a
#define	ATT_READ_RSP			0x0b
#define	ATT_READ_BLOB_REQ		0x0c
#define	ATT_READ_BLOB_RSP		0x0d
#define	ATT_READ_BY_GROUP_TYPE_REQ	0x10
#define	ATT_READ_BY_GROUP_TYPE_RSP	0x11

#define	ATT_ERR_ATTRIBUTE_NOT_FOUND	0x0a
#define	ATT_ERR_ATTRIBUTE_NOT_LONG	0x0b

#define	ATT_DEFAULT_MTU		23	/* LE, Vol 3 Part G 5.2.1 */
#define	GATT_PRIMARY_SERVICE	0x2800
#define	GATT_CHARACTERISTIC	0x2803

#define	TIMEOUT_MS		10000
#define	MAX_CHARS		64
#define	MAX_VALUE		1024

/* The characteristics found, for reading their values afterwards. */
static struct characteristic {
	uint16_t	 value_handle;
	uint16_t	 uuid16;	/* 0 for a 128-bit UUID */
	uint8_t		 props;
} chars[MAX_CHARS];
static int nchars;

static int	 att_transact(int, const uint8_t *, size_t, uint8_t,
		    uint8_t *, size_t);
static int	 connect_att(const bdaddr_t *, uint8_t);
static const char *att_error_str(uint8_t);
static void	 print_uuid(const uint8_t *, size_t);
static const char *uuid16_name(uint16_t);
static void	 discover_characteristics(int, uint16_t, uint16_t);
static void	 read_value(int, const struct characteristic *);
static void	 usage(void) __dead2;

static const struct {
	uint16_t	 uuid;
	const char	*name;
} uuid_names[] = {
	{ 0x1800, "GAP" },
	{ 0x1801, "GATT" },
	{ 0x180a, "Device Information" },
	{ 0x180f, "Battery" },
	{ 0x1812, "Human Interface Device" },
	{ 0x1813, "Scan Parameters" },
	{ 0x2a00, "Device Name" },
	{ 0x2a01, "Appearance" },
	{ 0x2a04, "Peripheral Preferred Connection Parameters" },
	{ 0x2a05, "Service Changed" },
	{ 0x2a19, "Battery Level" },
	{ 0x2a29, "Manufacturer Name String" },
	{ 0x2a50, "PnP ID" },
	{ 0x2a4a, "HID Information" },
	{ 0x2a4b, "Report Map" },
	{ 0x2a4c, "HID Control Point" },
	{ 0x2a4d, "Report" },
	{ 0x2a4e, "Protocol Mode" },
	{ 0x2a22, "Boot Keyboard Input Report" },
	{ 0x2a32, "Boot Keyboard Output Report" },
	{ 0x2a33, "Boot Mouse Input Report" },
};

int
main(int argc, char *argv[])
{
	bdaddr_t addr;
	uint8_t req[7], rsp[ATT_DEFAULT_MTU];
	uint8_t addr_type;
	uint16_t start, group_end;
	int ch, n, s, len, i, wait;
	bool values;
	char *end;

	addr_type = BDADDR_LE_PUBLIC;
	values = false;
	wait = 0;
	while ((ch = getopt(argc, argv, "rvw:")) != -1) {
		switch (ch) {
		case 'r':
			addr_type = BDADDR_LE_RANDOM;
			break;
		case 'v':
			values = true;
			break;
		case 'w':
			wait = strtol(optarg, &end, 10);
			if (*optarg == '\0' || *end != '\0' || wait < 0 ||
			    wait > 3600)
				errx(1, "%s: not a number of seconds", optarg);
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

	s = connect_att(&addr, addr_type);
	printf("Connected to the ATT channel of %s\n", bt_ntoa(&addr, NULL));
	if (wait > 0) {
		printf("Holding the connection for %d seconds\n", wait);
		fflush(stdout);
		sleep(wait);
	}

	/* MTU exchange: offer the default, so no PDU exceeds it. */
	req[0] = ATT_EXCHANGE_MTU_REQ;
	le16enc(&req[1], ATT_DEFAULT_MTU);
	n = att_transact(s, req, 3, ATT_EXCHANGE_MTU_RSP, rsp, sizeof(rsp));
	if (n == 3)
		printf("Server Rx MTU: %u\n", le16dec(&rsp[1]));

	/* Primary services: Read By Group Type over all handles. */
	printf("Primary services:\n");
	start = 0x0001;
	while (start != 0) {
		req[0] = ATT_READ_BY_GROUP_TYPE_REQ;
		le16enc(&req[1], start);
		le16enc(&req[3], 0xffff);
		le16enc(&req[5], GATT_PRIMARY_SERVICE);
		n = att_transact(s, req, 7, ATT_READ_BY_GROUP_TYPE_RSP, rsp,
		    sizeof(rsp));
		if (n < 2)
			break;
		len = rsp[1];
		if (len < 6)
			errx(1, "Read By Group Type: bad length %d", len);
		group_end = 0xffff;
		for (i = 2; i + len <= n; i += len) {
			start = le16dec(&rsp[i]);
			group_end = le16dec(&rsp[i + 2]);
			printf("  0x%04x-0x%04x  ", start, group_end);
			print_uuid(&rsp[i + 4], len - 4);
			printf("\n");
			discover_characteristics(s, start, group_end);
		}
		start = (group_end == 0xffff) ? 0 : group_end + 1;
	}

	if (values) {
		printf("Values:\n");
		for (i = 0; i < nchars; i++)
			if (chars[i].props & 0x02)
				read_value(s, &chars[i]);
	}

	close(s);
	return (0);
}

/*
 * Read a characteristic value: ATT_READ_REQ, then ATT_READ_BLOB_REQ while
 * the parts fill the MTU (Vol 3 Part G 4.8.3), and print it in hex.
 */
static void
read_value(int s, const struct characteristic *c)
{
	uint8_t req[5], rsp[ATT_DEFAULT_MTU], value[MAX_VALUE];
	const char *name;
	size_t len;
	int n, i;

	req[0] = ATT_READ_REQ;
	le16enc(&req[1], c->value_handle);
	n = att_transact(s, req, 3, ATT_READ_RSP, rsp, sizeof(rsp));
	name = (c->uuid16 != 0) ? uuid16_name(c->uuid16) : NULL;
	printf("  0x%04x %-28s ", c->value_handle,
	    name != NULL ? name : "");
	if (n < 1) {
		printf("(not read)\n");
		return;
	}
	len = n - 1;
	memcpy(value, &rsp[1], len);
	while (n == ATT_DEFAULT_MTU && len + ATT_DEFAULT_MTU - 1 <= MAX_VALUE) {
		req[0] = ATT_READ_BLOB_REQ;
		le16enc(&req[1], c->value_handle);
		le16enc(&req[3], len);
		n = att_transact(s, req, 5, ATT_READ_BLOB_RSP, rsp, sizeof(rsp));
		if (n < 1)
			break;
		memcpy(&value[len], &rsp[1], n - 1);
		len += n - 1;
	}
	printf("%zu octets", len);
	for (i = 0; i < (int)len; i++)
		printf("%s%02x", (i % 16 == 0) ? "\n      " : " ", value[i]);
	printf("\n");
}

/*
 * Characteristic declarations in one service: Read By Type of
 * <<Characteristic>> over its handle range.
 */
static void
discover_characteristics(int s, uint16_t start, uint16_t end)
{
	uint8_t req[7], rsp[ATT_DEFAULT_MTU];
	uint16_t handle;
	uint8_t props;
	int n, len, i;

	while (start <= end && start != 0) {
		req[0] = ATT_READ_BY_TYPE_REQ;
		le16enc(&req[1], start);
		le16enc(&req[3], end);
		le16enc(&req[5], GATT_CHARACTERISTIC);
		n = att_transact(s, req, 7, ATT_READ_BY_TYPE_RSP, rsp,
		    sizeof(rsp));
		if (n < 2)
			return;
		len = rsp[1];
		if (len < 7)
			errx(1, "Read By Type: bad length %d", len);
		handle = start;
		for (i = 2; i + len <= n; i += len) {
			handle = le16dec(&rsp[i]);
			props = rsp[i + 2];
			if (nchars < MAX_CHARS) {
				chars[nchars].value_handle =
				    le16dec(&rsp[i + 3]);
				chars[nchars].uuid16 = (len - 5 == 2) ?
				    le16dec(&rsp[i + 5]) : 0;
				chars[nchars].props = props;
				nchars++;
			}
			printf("      0x%04x value 0x%04x  ", handle,
			    le16dec(&rsp[i + 3]));
			print_uuid(&rsp[i + 5], len - 5);
			printf("  [%s%s%s%s%s%s]\n",
			    (props & 0x02) ? " read" : "",
			    (props & 0x04) ? " write-no-rsp" : "",
			    (props & 0x08) ? " write" : "",
			    (props & 0x10) ? " notify" : "",
			    (props & 0x20) ? " indicate" : "",
			    (props & ~0x3e) ? " other" : "");
		}
		if (handle == 0xffff)
			return;
		start = handle + 1;
	}
}

/*
 * Open an L2CAP socket to the ATT fixed channel (CID 0x0004).  The kernel
 * makes the LE connection when there is none.
 */
static int
connect_att(const bdaddr_t *addr, uint8_t addr_type)
{
	struct sockaddr_l2cap sa;
	struct pollfd pfd;
	socklen_t len;
	int s, error;

	s = socket(PF_BLUETOOTH, SOCK_SEQPACKET, BLUETOOTH_PROTO_L2CAP);
	if (s < 0)
		err(1, "socket");

	memset(&sa, 0, sizeof(sa));
	sa.l2cap_len = sizeof(sa);
	sa.l2cap_family = AF_BLUETOOTH;
	memcpy(&sa.l2cap_bdaddr, NG_HCI_BDADDR_ANY, sizeof(sa.l2cap_bdaddr));
	sa.l2cap_bdaddr_type = BDADDR_LE_PUBLIC;
	if (bind(s, (struct sockaddr *)&sa, sizeof(sa)) < 0)
		err(1, "bind");

	memset(&sa, 0, sizeof(sa));
	sa.l2cap_len = sizeof(sa);
	sa.l2cap_family = AF_BLUETOOTH;
	memcpy(&sa.l2cap_bdaddr, addr, sizeof(sa.l2cap_bdaddr));
	sa.l2cap_cid = NG_L2CAP_ATT_CID;
	sa.l2cap_bdaddr_type = addr_type;

	if (fcntl(s, F_SETFL, O_NONBLOCK) < 0)
		err(1, "fcntl");
	if (connect(s, (struct sockaddr *)&sa, sizeof(sa)) < 0 &&
	    errno != EINPROGRESS)
		err(1, "connect");
	pfd.fd = s;
	pfd.events = POLLOUT;
	if (poll(&pfd, 1, TIMEOUT_MS) <= 0)
		errx(1, "connect: timed out");
	len = sizeof(error);
	if (getsockopt(s, SOL_SOCKET, SO_ERROR, &error, &len) < 0)
		err(1, "getsockopt");
	if (error != 0) {
		errno = error;
		err(1, "connect");
	}
	if (fcntl(s, F_SETFL, 0) < 0)
		err(1, "fcntl");
	return (s);
}

/*
 * Send a request and wait for its response.  Returns the response's
 * length, or 0 after an ATT_ERROR_RSP for Attribute Not Found (the end of a
 * discovery).  Other PDUs (notifications) are skipped.
 */
static int
att_transact(int s, const uint8_t *req, size_t reqlen, uint8_t want,
    uint8_t *rsp, size_t rsplen)
{
	struct pollfd pfd;
	ssize_t n;

	if (send(s, req, reqlen, 0) != (ssize_t)reqlen)
		err(1, "send");
	for (;;) {
		pfd.fd = s;
		pfd.events = POLLIN;
		if (poll(&pfd, 1, TIMEOUT_MS) <= 0)
			errx(1, "no response to request 0x%02x", req[0]);
		n = recv(s, rsp, rsplen, 0);
		if (n < 0)
			err(1, "recv");
		if (n == 0)
			errx(1, "the device closed the channel");
		if (rsp[0] == want)
			return (n);
		if (rsp[0] == ATT_ERROR_RSP && n >= 5 && rsp[1] == req[0]) {
			if (rsp[4] == ATT_ERR_ATTRIBUTE_NOT_FOUND ||
			    rsp[4] == ATT_ERR_ATTRIBUTE_NOT_LONG)
				return (0);
			warnx("request 0x%02x, handle 0x%04x: %s (0x%02x)",
			    req[0], le16dec(&rsp[2]), att_error_str(rsp[4]),
			    rsp[4]);
			return (-1);
		}
		printf("  (skipped PDU 0x%02x, %zd octets)\n", rsp[0], n);
	}
}

/* Vol 3 Part F 3.4.1.1, Table 3.4 (the codes this tool may meet). */
static const char *
att_error_str(uint8_t code)
{
	switch (code) {
	case 0x01: return ("Invalid Handle");
	case 0x02: return ("Read Not Permitted");
	case 0x05: return ("Insufficient Authentication");
	case 0x06: return ("Request Not Supported");
	case 0x08: return ("Insufficient Authorization");
	case 0x0a: return ("Attribute Not Found");
	case 0x0c: return ("Encryption Key Size Too Short");
	case 0x0f: return ("Insufficient Encryption");
	}
	return ("error");
}

static const char *
uuid16_name(uint16_t uuid)
{
	size_t i;

	for (i = 0; i < nitems(uuid_names); i++)
		if (uuid_names[i].uuid == uuid)
			return (uuid_names[i].name);
	return (NULL);
}

/* A 16-bit UUID with its name, or a 128-bit one; both little-endian. */
static void
print_uuid(const uint8_t *p, size_t len)
{
	const char *name;
	int i;

	if (len == 2) {
		printf("0x%04x", le16dec(p));
		if ((name = uuid16_name(le16dec(p))) != NULL)
			printf(" %s", name);
	} else if (len == 16) {
		for (i = 15; i >= 0; i--) {
			printf("%02x", p[i]);
			if (i == 12 || i == 10 || i == 8 || i == 6)
				printf("-");
		}
	} else
		printf("(UUID of %zu octets)", len);
}

static void
usage(void)
{
	fprintf(stderr, "usage: attprobe [-rv] [-w seconds] address\n");
	exit(1);
}
