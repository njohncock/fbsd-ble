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
#include <sys/ioctl.h>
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

/* HCI_Disconnect Reason (Core v7.0, Vol 4, Part E, 7.1.6) */
#define	REASON_REMOTE_USER_TERMINATED	0x13

/*
 * How long a session waits for hcsecd to encrypt an open link.  It takes
 * about a second; the kernel's own limit is the L2CAP ERTX timeout, five
 * minutes, with the device unusable meanwhile.
 */
#define	LE_ENCRYPT_WAIT			30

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
cancel_one(int sock, struct bt_devinfo const *di, void *arg __unused)
{
	struct ng_btsocket_hci_raw_node_le_autoconnect	a;
	struct bt_devreq	r;
	uint8_t			status;
	int			s;

	/*
	 * A node that answers for LE auto-connect cancels a stuck LE Create
	 * Connection itself (K8): a cancel from here could end its
	 * background connection, or another program's.
	 */
	memset(&a, 0, sizeof(a));
	if (ioctl(sock, SIOC_HCI_RAW_NODE_GET_LE_AUTOCONNECT, &a,
	    sizeof(a)) == 0)
		return (0);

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
 * K8).  A kernel without fbsd-ble's ng_hci does not cancel it itself, so
 * do it here, on each adapter whose node is such a kernel's: where none
 * is pending the controller answers Command Disallowed.
 */
void
le_cancel_connect(void)
{

	bt_devenum(cancel_one, NULL);
}

/*
 * LE auto-connect (design D11): with a kernel that keeps a background
 * connection on the Filter Accept List (which hcsecd fills with the bonded
 * devices), bthidd leaves no connect pending; it opens a device's session
 * once the device is connected.
 */

static int
autoconnect_one(int s, struct bt_devinfo const *di __unused, void *arg)
{
	struct ng_btsocket_hci_raw_node_le_autoconnect	a;

	memset(&a, 0, sizeof(a));
	if (ioctl(s, SIOC_HCI_RAW_NODE_GET_LE_AUTOCONNECT, &a, sizeof(a)) < 0)
		return (0);	/* not in this kernel */
	if (a.le_autoconnect) {
		*(int *)arg = 1;
		return (1);
	}
	return (0);
}

/* Whether an adapter auto-connects LE devices. */
int32_t
le_autoconnect(void)
{
	int	on = 0;

	bt_devenum(autoconnect_one, &on);
	return (on);
}

#define	LE_CON_MAX	32

struct find_con {
	bdaddr_p	bdaddr;
	int		found;
};

static int
connected_one(int s, struct bt_devinfo const *di __unused, void *arg)
{
	struct ng_btsocket_hci_raw_con_list	r;
	ng_hci_node_con_ep			c[LE_CON_MAX];
	struct find_con				*f = arg;
	uint32_t				i;

	memset(&r, 0, sizeof(r));
	r.num_connections = LE_CON_MAX;
	r.connections = c;
	if (ioctl(s, SIOC_HCI_RAW_NODE_GET_CON_LIST, &r, sizeof(r)) < 0)
		return (0);
	for (i = 0; i < r.num_connections && i < LE_CON_MAX; i++)
		if ((c[i].link_type == NG_HCI_LINK_LE_PUBLIC ||
		    c[i].link_type == NG_HCI_LINK_LE_RANDOM) &&
		    c[i].state == NG_HCI_CON_OPEN &&
		    bdaddr_same(&c[i].bdaddr, f->bdaddr)) {
			f->found = 1;
			return (1);
		}
	return (0);
}

/* Whether an adapter has an open LE connection to bdaddr. */
int32_t
le_device_connected(bdaddr_p bdaddr)
{

	struct find_con	f = { bdaddr, 0 };

	bt_devenum(connected_one, &f);
	return (f.found);
}

struct drop_con {
	bdaddr_p	bdaddr;
	int		dropped;
};

static int
disconnect_one(int sock, struct bt_devinfo const *di, void *arg)
{
	struct ng_btsocket_hci_raw_con_list	r;
	ng_hci_node_con_ep			c[LE_CON_MAX];
	ng_hci_discon_cp			cp;
	ng_hci_command_status_ep		st;
	struct bt_devreq			req;
	struct drop_con				*f = arg;
	uint32_t				i;
	int					s;

	memset(&r, 0, sizeof(r));
	r.num_connections = LE_CON_MAX;
	r.connections = c;
	if (ioctl(sock, SIOC_HCI_RAW_NODE_GET_CON_LIST, &r, sizeof(r)) < 0)
		return (0);
	for (i = 0; i < r.num_connections && i < LE_CON_MAX; i++) {
		if ((c[i].link_type != NG_HCI_LINK_LE_PUBLIC &&
		    c[i].link_type != NG_HCI_LINK_LE_RANDOM) ||
		    !bdaddr_same(&c[i].bdaddr, f->bdaddr))
			continue;
		/* On a socket of its own, as cancel_one() */
		if ((s = bt_devopen(di->devname)) < 0)
			return (0);
		memset(&cp, 0, sizeof(cp));
		cp.con_handle = htole16(c[i].con_handle);
		cp.reason = REASON_REMOTE_USER_TERMINATED;
		memset(&req, 0, sizeof(req));
		req.opcode = NG_HCI_OPCODE(NG_HCI_OGF_LINK_CONTROL,
		    NG_HCI_OCF_DISCON);
		req.cparam = &cp;
		req.clen = sizeof(cp);
		req.event = NG_HCI_EVENT_COMMAND_STATUS;
		req.rparam = &st;
		req.rlen = sizeof(st);
		if (bt_devreq(s, &req, 5) == 0 && st.status == 0x00)
			f->dropped = 1;
		bt_devclose(s);
		return (1);
	}
	return (0);
}

/*
 * Drop the LE link to bdaddr.  With LE auto-connect the controller makes
 * a new one when the device advertises again, and hcsecd encrypts that.
 */
void
le_disconnect(bdaddr_p bdaddr)
{
	struct drop_con	f = { bdaddr, 0 };

	bt_devenum(disconnect_one, &f);
	if (f.dropped)
		syslog(LOG_NOTICE, "Disconnected %s", bt_ntoa(bdaddr, NULL));
}

/* A raw HCI socket for LE Connection Complete events, on every adapter. */
int32_t
le_events_open(void)
{
	struct ng_btsocket_hci_raw_filter	filter;
	int					fd;

	fd = socket(PF_BLUETOOTH, SOCK_RAW, BLUETOOTH_PROTO_HCI);
	if (fd < 0)
		return (-1);
	memset(&filter, 0, sizeof(filter));
	bit_set(filter.packet_mask, NG_HCI_EVENT_PKT - 1);
	bit_set(filter.event_mask, NG_HCI_EVENT_LE - 1);
	if (setsockopt(fd, SOL_HCI_RAW, SO_HCI_RAW_FILTER, &filter,
	    sizeof(filter)) < 0 || fcntl(fd, F_SETFL, O_NONBLOCK) < 0) {
		close(fd);
		return (-1);
	}
	return (fd);
}

/*
 * LE Connection Complete (Vol 4, Part E, 7.7.65.1): Subevent_Code, Status,
 * Connection_Handle, Role, Peer_Address_Type, Peer_Address, ... Once a
 * configured LE device is connected (by auto-connect, or by anyone),
 * open its session: the socket's connect finds the connection there.
 */
void
le_events_read(bthid_server_p srv)
{
	uint8_t			 buf[sizeof(ng_hci_event_pkt_t) +
				     NG_HCI_EVENT_PKT_SIZE];
	ng_hci_event_pkt_t	*ev = (ng_hci_event_pkt_t *)buf;
	const uint8_t		*p = buf + sizeof(*ev);
	bdaddr_t		 bdaddr;
	hid_device_p		 d;
	ssize_t			 n;

	while ((n = recv(srv->le_events, buf, sizeof(buf), 0)) > 0) {
		if ((size_t)n < sizeof(*ev) + 1 + 1 + 2 + 1 + 1 + 6 ||
		    ev->type != NG_HCI_EVENT_PKT ||
		    ev->event != NG_HCI_EVENT_LE ||
		    p[0] != NG_HCI_LEEV_CON_COMPL || p[1] != 0 ||
		    p[4] != NG_HCI_ROLE_MASTER)
			continue;
		memcpy(&bdaddr, &p[6], sizeof(bdaddr));
		d = get_hid_device(&bdaddr);
		if (d == NULL || !d->le ||
		    session_by_bdaddr(srv, &bdaddr) != NULL)
			continue;
		syslog(LOG_INFO, "%s connected", bt_ntoa(&bdaddr, NULL));
		client_open(srv, d);
	}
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

/*
 * The ATT socket of a session in W4INTR connects once the link is open
 * and encrypted.  If the link opens but is not encrypted (hcsecd was not
 * running when it opened, so never encrypted it), give up on the session
 * and drop the link, so the next one starts clean.  A device being paired
 * is left to the kernel's timeout: pairing may wait for the user.
 */
static void
le_encrypt_timer(bthid_session_p s, time_t now)
{
	hid_device_p	d;

	if (!le_device_connected(&s->bdaddr)) {
		s->le_link = 0;
		return;
	}
	if (s->le_link == 0) {
		s->le_link = now;
		return;
	}
	d = get_hid_device(&s->bdaddr);
	if (now - s->le_link < LE_ENCRYPT_WAIT || d == NULL || d->new_device)
		return;
	syslog(LOG_ERR, "Link to %s was not encrypted in %d seconds; " \
	    "dropping it", bt_ntoa(&s->bdaddr, NULL), LE_ENCRYPT_WAIT);
	client_abandon(s);
	le_disconnect(&s->bdaddr);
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
		if (s->le && s->state == W4INTR) {
			le_encrypt_timer(s, now.tv_sec);
			continue;
		}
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
