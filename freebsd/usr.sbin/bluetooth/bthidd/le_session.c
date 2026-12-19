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
 * LE sessions (design D6, D21): a HID device reached over the ATT fixed
 * channel, with the HOGP Report Host of hogp.c on the GATT client of
 * gatt.c.  The ATT socket stands in for the classic interrupt channel
 * (s->intr; s->ctrl stays -1), and Input Reports reach hid_interrupt()
 * as classic DATA packets, so the rest of bthidd does not change.
 */

#include <sys/param.h>
#include <sys/queue.h>
#include <sys/socket.h>
#include <sys/time.h>
#define L2CAP_SOCKET_CHECKED
#include <bluetooth.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>
#include <time.h>
#include <unistd.h>
#include <usbhid.h>

#include "bthid_config.h"
#include "bthidd.h"
#include "gatt.h"
#include "hogp.h"

#define	OGF_LE				0x08
#define	OCF_LE_CREATE_CONNECTION_CANCEL	0x000e

static int	le_send(void *arg, const uint8_t *pdu, size_t len);
static void	le_value(void *arg, uint16_t handle, const uint8_t *value,
		    size_t len, int indication);
static void	le_ready(void *arg, int error);
static void	le_report(void *arg, const uint8_t *packet, size_t len);

static const struct gatt_ops	gatt_ops = { le_send, le_value };
static const struct hogp_ops	hogp_ops = { le_ready, le_report };

/*
 * Open the ATT channel.  The connect completes only once hcsecd has
 * encrypted the link (SO_L2CAP_ENCRYPTED, PROVENANCE.md K14, K29): HOGP
 * requires an encrypted link for the HID Service (D7).
 */
int32_t
le_connect(bthid_session_p s, hid_device_p const d)
{
	struct sockaddr_l2cap	sa;
	int			fd, on = 1;

	fd = socket(PF_BLUETOOTH, SOCK_SEQPACKET, BLUETOOTH_PROTO_L2CAP);
	if (fd < 0)
		return (-1);
	if (setsockopt(fd, SOL_L2CAP, SO_L2CAP_ENCRYPTED, &on,
	    sizeof(on)) < 0)
		goto fail;

	memset(&sa, 0, sizeof(sa));
	sa.l2cap_len = sizeof(sa);
	sa.l2cap_family = AF_BLUETOOTH;
	memcpy(&sa.l2cap_bdaddr, &s->srv->bdaddr, sizeof(sa.l2cap_bdaddr));
	sa.l2cap_bdaddr_type = BDADDR_LE_PUBLIC;
	if (bind(fd, (struct sockaddr *) &sa, sizeof(sa)) < 0)
		goto fail;

	if (fcntl(fd, F_SETFL, O_NONBLOCK) < 0)
		goto fail;

	memset(&sa, 0, sizeof(sa));
	sa.l2cap_len = sizeof(sa);
	sa.l2cap_family = AF_BLUETOOTH;
	memcpy(&sa.l2cap_bdaddr, &d->bdaddr, sizeof(sa.l2cap_bdaddr));
	sa.l2cap_cid = NG_L2CAP_ATT_CID;
	sa.l2cap_bdaddr_type = d->random_address ?
	    BDADDR_LE_RANDOM : BDADDR_LE_PUBLIC;
	if (connect(fd, (struct sockaddr *) &sa, sizeof(sa)) < 0 &&
	    errno != EINPROGRESS)
		goto fail;

	s->le = 1;
	s->intr = fd;
	return (0);
fail:
	close(fd);
	return (-1);
}

static int
cancel_one(int sock __unused, struct bt_devinfo const *di,
    void *arg __unused)
{
	struct bt_devreq	r;
	uint8_t			status;
	int			s;

	if ((s = bt_devopen(di->devname)) < 0)
		return (0);
	memset(&r, 0, sizeof(r));
	r.opcode = NG_HCI_OPCODE(OGF_LE, OCF_LE_CREATE_CONNECTION_CANCEL);
	r.rparam = &status;
	r.rlen = sizeof(status);
	if (bt_devreq(s, &r, 5) == 0 && status == 0x00)
		syslog(LOG_NOTICE, "Cancelled a pending LE connection on %s",
		    di->devname);
	bt_devclose(s);
	return (0);
}

/*
 * A failed LE connect may leave HCI_LE_Create_Connection pending in the
 * controller, which then refuses every other LE connection (PROVENANCE.md
 * K8).  Until the kernel cancels it itself, do it here, on every adapter:
 * where none is pending the controller answers Command Disallowed.
 */
void
le_cancel_connect(void)
{

	bt_devenum(cancel_one, NULL);
}

/* The ATT channel is open: start the GATT client and HOGP. */
int32_t
le_connected(bthid_session_p s)
{
	char	host[MAXHOSTNAMELEN];

	if (gethostname(host, sizeof(host)) < 0)
		strlcpy(host, "FreeBSD", sizeof(host));
	s->gatt = gatt_new(&gatt_ops, s, GATT_DEFAULT_MTU, host, 0x0000);
	if (s->gatt == NULL)
		return (-1);
	s->hogp = hogp_new(s->gatt, &hogp_ops, s, 0);
	if (s->hogp == NULL)
		return (-1);
	if (hogp_start(s->hogp) < 0 || s->le_error)
		return (-1);
	return (0);
}

/* An ATT PDU from the device.  Closes the session on failure. */
int32_t
le_input(bthid_session_p s, uint8_t *data, int32_t len)
{

	gatt_input(s->gatt, data, len);
	if (s->le_error || gatt_dead(s->gatt)) {
		session_close(s);
		return (-1);
	}
	return (0);
}

/* The ATT transaction timer (Core v7.0, Vol 3, Part F, Section 3.3.3) */
void
le_timers(bthid_server_p srv)
{
	bthid_session_p	s, next;
	struct timespec	now;
	time_t		deadline;

	clock_gettime(CLOCK_MONOTONIC, &now);
	LIST_FOREACH_SAFE(s, &srv->sessions, next, next) {
		if (!s->le || s->gatt == NULL)
			continue;
		deadline = gatt_deadline(s->gatt);
		if (deadline == 0 || now.tv_sec < deadline)
			continue;
		syslog(LOG_ERR, "ATT transaction with %s timed out",
		    bt_ntoa(&s->bdaddr, NULL));
		gatt_timeout(s->gatt);
		session_close(s);
	}
}

/* A classic output DATA packet (0xa2, Report ID, report) */
int32_t
le_output(bthid_session_p s, const uint8_t *data, size_t len)
{

	if (s->hogp == NULL)
		return (-1);
	return (hogp_output(s->hogp, data, len));
}

void
le_free(bthid_session_p s)
{

	hogp_free(s->hogp);
	gatt_free(s->gatt);
	s->hogp = NULL;
	s->gatt = NULL;
}

static int
le_send(void *arg, const uint8_t *pdu, size_t len)
{
	bthid_session_p	s = arg;
	ssize_t		n;

	do {
		n = send(s->intr, pdu, len, 0);
	} while (n < 0 && errno == EINTR);
	if (n != (ssize_t) len) {
		syslog(LOG_ERR, "Could not send to %s. %s (%d)",
		    bt_ntoa(&s->bdaddr, NULL), strerror(errno), errno);
		s->le_error = 1;
		return (-1);
	}
	return (0);
}

static void
le_value(void *arg, uint16_t handle, const uint8_t *value, size_t len,
    int indication __unused)
{
	bthid_session_p	s = arg;

	if (s->hogp != NULL)
		hogp_value(s->hogp, handle, value, len);
}

static void
le_ready(void *arg, int error)
{
	bthid_session_p		 s = arg;
	const struct hogp_info	*i;

	if (error != 0) {
		syslog(LOG_ERR, "Could not set up HID over GATT with %s, " \
		    "error %d", bt_ntoa(&s->bdaddr, NULL), error);
		s->le_error = 1;
		return;
	}
	i = hogp_info(s->hogp);
	syslog(LOG_NOTICE, "HID over GATT ready with %s: %d input, " \
	    "%d output reports, vendor 0x%04x product 0x%04x",
	    bt_ntoa(&s->bdaddr, NULL), i->ninput, i->noutput,
	    i->vendor_id, i->product_id);
}

static void
le_report(void *arg, const uint8_t *packet, size_t len)
{
	uint8_t	buf[2 + GATT_MAX_VALUE];

	if (len > sizeof(buf))
		return;
	memcpy(buf, packet, len);
	hid_interrupt(arg, buf, len);
}
