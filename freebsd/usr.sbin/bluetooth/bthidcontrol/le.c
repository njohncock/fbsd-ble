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
 * The "query" command for Bluetooth Low Energy HID devices (design D6,
 * D22): find the device advertising, connect to its ATT channel with an
 * encrypted link (hcsecd pairs it if needed), run bthidd's HOGP setup
 * with the Report Map read, and fill in a bthidd.conf entry.
 */

#include <sys/param.h>
#include <sys/endian.h>
#include <sys/ioctl.h>
#include <sys/queue.h>
#include <sys/select.h>
#include <sys/socket.h>
#define L2CAP_SOCKET_CHECKED
#include <bluetooth.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <usbhid.h>

#include "bthid_config.h"
#include "bthidcontrol.h"
#include "bthidd.h"
#include "gatt.h"
#include "hogp.h"

#define	SCAN_SECONDS		5	/* to find the device advertising */
#define	NAME_SECONDS		2	/* then to wait for its name */
#define	LIST_SECONDS		10	/* the scan command */
#define	CONNECT_SECONDS		30	/* to connect, pair and encrypt */
#define	SETUP_SECONDS		60	/* for the GATT procedures */
#define	MAX_LISTED		32

/* AD types and values, Assigned Numbers 2.3, 2.6.3, 3.4.2 */
#define	AD_UUID16_INCOMPLETE	0x02
#define	AD_UUID16_COMPLETE	0x03
#define	AD_SHORTENED_LOCAL_NAME	0x08
#define	AD_COMPLETE_LOCAL_NAME	0x09
#define	AD_APPEARANCE		0x19
#define	UUID_HID_SERVICE	0x1812
#define	APPEARANCE_HID_FIRST	0x03c0
#define	APPEARANCE_HID_LAST	0x03ff

#define	OGF_LE				0x08
#define	OCF_LE_CREATE_CONNECTION_CANCEL	0x000e

/* What advertising said about one device */
struct adv {
	bdaddr_t	 addr;
	uint8_t		 addr_type;	/* BDADDR_LE_PUBLIC or _RANDOM */
	char		 name[32];
	int		 complete_name;
	int		 hid_service;
	uint16_t	 appearance;
};

/* A scan: called for each report, it returns nonzero to stop early */
struct scan {
	int		(*report)(struct scan *, const bdaddr_t *, uint8_t,
			    const uint8_t *, size_t);
	time_t		 end;
	int		 error;		/* why a scan could not start */
	/* query: the device looked for */
	struct adv	 want;
	int		 seen;
	/* scan command: the HID devices seen */
	struct adv	 list[MAX_LISTED];
	int		 nlist;
};

/* The AD structures of Vol 3, Part C, Section 11: Length, AD type, data */
static void
parse_ad(struct adv *a, const uint8_t *d, size_t len)
{
	size_t	i, j, n;

	for (i = 0; i < len && d[i] != 0; i += 1 + d[i]) {
		n = d[i];
		if (i + 1 + n > len)
			break;
		switch (d[i + 1]) {
		case AD_COMPLETE_LOCAL_NAME:
		case AD_SHORTENED_LOCAL_NAME:
			if (n < 2 || (a->complete_name &&
			    d[i + 1] == AD_SHORTENED_LOCAL_NAME))
				break;
			j = MIN(n - 1, sizeof(a->name) - 1);
			memcpy(a->name, &d[i + 2], j);
			a->name[j] = '\0';
			a->complete_name = d[i + 1] == AD_COMPLETE_LOCAL_NAME;
			break;
		case AD_UUID16_INCOMPLETE:
		case AD_UUID16_COMPLETE:
			for (j = i + 2; j + 1 < i + 1 + n; j += 2)
				if (le16dec(&d[j]) == UUID_HID_SERVICE)
					a->hid_service = 1;
			break;
		case AD_APPEARANCE:
			if (n == 3)
				a->appearance = le16dec(&d[i + 2]);
			break;
		}
	}
}

/*
 * HCI_LE_Advertising_Report, Core v7.0, Vol 4, Part E, Section 7.7.65.2:
 * after the Subevent_Code, Num_Reports, then each parameter as an array
 * over the reports: Event_Type[], Address_Type[], Address[],
 * Data_Length[], Data[] (all reports' data in turn), RSSI[].
 */
static int
parse_reports(struct scan *sc, const uint8_t *p, size_t len)
{
	const uint8_t	*type, *atype, *addr, *dlen, *data;
	size_t		 i, nr, total;
	bdaddr_t	 a;

	if (len < 2 || p[0] != NG_HCI_LEEV_ADVREP)
		return (0);
	nr = p[1];
	p += 2;
	len -= 2;
	if (len < nr * 9)
		return (0);
	type = p;
	atype = type + nr;
	addr = atype + nr;
	dlen = addr + 6 * nr;
	data = dlen + nr;
	for (i = 0, total = 0; i < nr; i++)
		total += dlen[i];
	if (len < nr * 9 + total + nr)
		return (0);
	for (i = 0; i < nr; data += dlen[i], i++) {
		/* Only advertising one may connect to, or a scan response */
		if (type[i] != 0x00 && type[i] != 0x01 && type[i] != 0x04)
			continue;
		memcpy(&a, addr + 6 * i, sizeof(a));
		/* 0, 2: public (identity); 1, 3: random (identity) */
		if (sc->report(sc, &a, (atype[i] & 1) ? BDADDR_LE_RANDOM :
		    BDADDR_LE_PUBLIC, data, dlen[i]))
			return (1);
	}
	return (0);
}

static int
scan_enable(int s, int enable)
{
	ng_hci_le_set_scan_enable_cp	cp;
	struct bt_devreq		r;
	uint8_t				status;

	memset(&cp, 0, sizeof(cp));
	cp.le_scan_enable = enable;
	cp.filter_duplicates = 0;
	memset(&r, 0, sizeof(r));
	r.opcode = NG_HCI_OPCODE(NG_HCI_OGF_LE, NG_HCI_OCF_LE_SET_SCAN_ENABLE);
	r.cparam = &cp;
	r.clen = sizeof(cp);
	r.rparam = &status;
	r.rlen = sizeof(status);
	if (bt_devreq(s, &r, 5) < 0)
		return (-1);
	if (status != 0) {
		errno = EIO;
		return (-1);
	}
	return (0);
}

/*
 * Scan on one adapter until sc->end or the report callback stops it: an
 * active scan (Vol 4, Part E, Sections 7.8.10-11), so scan responses,
 * which often carry the name, come too.
 */
static void
scan_on(const char *devname, struct scan *sc)
{
	ng_hci_le_set_scan_parameters_cp	 cp;
	struct bt_devfilter			 filter;
	struct bt_devreq			 r;
	uint8_t					 status, b[512];
	ng_hci_event_pkt_t			*e = (ng_hci_event_pkt_t *) b;
	ssize_t					 n;
	int					 s;

	if ((s = bt_devopen(devname)) < 0) {
		sc->error = errno;
		return;
	}

	memset(&cp, 0, sizeof(cp));
	cp.le_scan_type = 1;				/* active */
	cp.le_scan_interval = htole16(160);		/* 100 ms */
	cp.le_scan_window = htole16(80);		/* 50 ms */
	cp.own_address_type = 0;			/* public */
	cp.scanning_filter_policy = 0;			/* all */
	memset(&r, 0, sizeof(r));
	r.opcode = NG_HCI_OPCODE(NG_HCI_OGF_LE,
	    NG_HCI_OCF_LE_SET_SCAN_PARAMETERS);
	r.cparam = &cp;
	r.clen = sizeof(cp);
	r.rparam = &status;
	r.rlen = sizeof(status);
	if (bt_devreq(s, &r, 5) < 0)
		goto fail;
	if (status != 0) {
		errno = EIO;
		goto fail;
	}

	memset(&filter, 0, sizeof(filter));
	bt_devfilter_pkt_set(&filter, NG_HCI_EVENT_PKT);
	bt_devfilter_evt_set(&filter, NG_HCI_EVENT_LE);
	if (bt_devfilter(s, &filter, NULL) < 0)
		goto fail;
	if (scan_enable(s, 1) < 0)
		goto fail;

	while (time(NULL) < sc->end) {
		n = bt_devrecv(s, b, sizeof(b), 1);
		if (n < 0) {
			if (errno == ETIMEDOUT)
				continue;
			break;
		}
		if ((size_t) n < sizeof(*e) || e->event != NG_HCI_EVENT_LE)
			continue;
		if (parse_reports(sc, b + sizeof(*e), n - sizeof(*e)))
			break;
	}

	scan_enable(s, 0);
	bt_devclose(s);
	return;
fail:
	sc->error = errno;
	bt_devclose(s);
}

static int
scan_cb(int sock __unused, struct bt_devinfo const *di, void *arg)
{
	struct scan	*sc = arg;

	scan_on(di->devname, sc);
	return (sc->seen);	/* the query stops at the first adapter */
}

/* Query: watch for the one device, and wait a little for its name */
static int
want_report(struct scan *sc, const bdaddr_t *a, uint8_t atype,
    const uint8_t *d, size_t len)
{

	if (memcmp(a, &sc->want.addr, sizeof(*a)) != 0)
		return (0);
	sc->want.addr_type = atype;
	parse_ad(&sc->want, d, len);
	if (!sc->seen) {
		sc->seen = 1;
		sc->end = MIN(sc->end, time(NULL) + NAME_SECONDS);
	}
	return (sc->want.complete_name);
}

/* Scan command: gather the devices that advertise as HID devices */
static int
list_report(struct scan *sc, const bdaddr_t *a, uint8_t atype,
    const uint8_t *d, size_t len)
{
	struct adv	*v = NULL;
	int		 i;

	for (i = 0; i < sc->nlist; i++)
		if (memcmp(a, &sc->list[i].addr, sizeof(*a)) == 0)
			v = &sc->list[i];
	if (v == NULL) {
		if (sc->nlist == MAX_LISTED)
			return (0);
		v = &sc->list[sc->nlist++];
		memset(v, 0, sizeof(*v));
		memcpy(&v->addr, a, sizeof(*a));
	}
	v->addr_type = atype;
	parse_ad(v, d, len);
	return (0);
}

static const char *
kind(const struct adv *v)
{

	/* Assigned Numbers 2.6.3, category 0x00F */
	switch (v->appearance) {
	case 0x03c1:	return ("keyboard");
	case 0x03c2:	return ("mouse");
	case 0x03c3:	return ("joystick");
	case 0x03c4:	return ("gamepad");
	case 0x03c5:	return ("digitizer tablet");
	case 0x03c7:	return ("digital pen");
	case 0x03c9:	return ("touchpad");
	case 0x03ca:	return ("presentation remote");
	default:	return ("HID device");
	}
}

/* The "scan" command: list Low Energy HID devices nearby */
int
hid_le_scan(void)
{
	struct scan	 sc;
	struct adv	*v;
	int		 i, n = 0;

	memset(&sc, 0, sizeof(sc));
	sc.report = list_report;
	sc.end = time(NULL) + LIST_SECONDS;
	fprintf(stderr, "Looking for Bluetooth Low Energy HID devices for " \
	    "%d seconds.\nWake the device, or put it in pairing mode...\n",
	    LIST_SECONDS);
	bt_devenum(scan_cb, &sc);
	if (sc.nlist == 0 && sc.error != 0) {
		fprintf(stderr, "Could not scan. %s (%d)\n",
		    strerror(sc.error), sc.error);
		return (-1);
	}
	for (i = 0; i < sc.nlist; i++) {
		v = &sc.list[i];
		if (!v->hid_service && (v->appearance < APPEARANCE_HID_FIRST ||
		    v->appearance > APPEARANCE_HID_LAST))
			continue;
		printf("%s  %-6s  %-12s  %s\n", bt_ntoa(&v->addr, NULL),
		    v->addr_type == BDADDR_LE_RANDOM ? "random" : "public",
		    kind(v), v->name[0] != '\0' ? v->name : "(no name)");
		n++;
	}
	if (n == 0)
		fprintf(stderr, "No Low Energy HID devices found.\n");
	return (0);
}

static int
cancel_cb(int sock __unused, struct bt_devinfo const *di,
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
	bt_devreq(s, &r, 5);
	bt_devclose(s);
	return (0);
}

/*
 * An open LE link to the device, on any adapter.  A connected device does
 * not advertise, so a scan would not find it (PROVENANCE.md, K48).  The
 * link type gives the address type (NG_HCI_LINK_LE_PUBLIC or _RANDOM).
 */
struct le_link {
	bdaddr_t	addr;
	uint8_t		addr_type;
	int		found;
};

static int
link_cb(int sock __unused, struct bt_devinfo const *di, void *arg)
{
	struct le_link				*lk = arg;
	struct ng_btsocket_hci_raw_con_list	 r;
	ng_hci_node_con_ep			*c;
	uint32_t				 i;
	int					 s;

	if ((s = bt_devopen(di->devname)) < 0)
		return (0);
	memset(&r, 0, sizeof(r));
	r.num_connections = NG_HCI_MAX_CON_NUM;
	r.connections = calloc(NG_HCI_MAX_CON_NUM, sizeof(*c));
	if (r.connections != NULL &&
	    ioctl(s, SIOC_HCI_RAW_NODE_GET_CON_LIST, &r) == 0) {
		for (i = 0; i < r.num_connections; i++) {
			c = &r.connections[i];
			if ((c->link_type == NG_HCI_LINK_LE_PUBLIC ||
			    c->link_type == NG_HCI_LINK_LE_RANDOM) &&
			    c->state == NG_HCI_CON_OPEN &&
			    memcmp(&c->bdaddr, &lk->addr,
			    sizeof(lk->addr)) == 0) {
				lk->addr_type =
				    c->link_type == NG_HCI_LINK_LE_RANDOM ?
				    BDADDR_LE_RANDOM : BDADDR_LE_PUBLIC;
				lk->found = 1;
				break;
			}
		}
	}
	free(r.connections);
	bt_devclose(s);
	return (lk->found);
}

/*
 * Whether bthidd has the device: it is in the configuration file and
 * bthidd is running.  The kernel tells ATT sockets apart only by link
 * (ng_btsocket_l2cap_pcb_by_cid()), so a second one on that link would
 * take answers meant for bthidd's.
 */
static int
bthidd_has(const bdaddr_t *addr)
{
	FILE	*f;
	int	 pid = 0, configured = 0;

	if (read_config_file() == 0) {
		configured = get_hid_device((bdaddr_p)addr) != NULL;
		clean_config();
	}
	if (!configured || (f = fopen(BTHIDD_PIDFILE, "r")) == NULL)
		return (0);
	if (fscanf(f, "%d", &pid) != 1)
		pid = 0;
	fclose(f);
	return (pid > 0 && (kill(pid, 0) == 0 || errno == EPERM));
}

/* The ATT channel, encrypted (SO_L2CAP_ENCRYPTED, PROVENANCE.md K14) */
static int
connect_att(const bdaddr_t *addr, uint8_t addr_type)
{
	struct sockaddr_l2cap	sa;
	struct pollfd		pfd;
	socklen_t		len;
	int			s, error, on = 1;

	if ((s = socket(PF_BLUETOOTH, SOCK_SEQPACKET,
	    BLUETOOTH_PROTO_L2CAP)) < 0)
		return (-1);
	if (setsockopt(s, SOL_L2CAP, SO_L2CAP_ENCRYPTED, &on,
	    sizeof(on)) < 0)
		goto fail;

	memset(&sa, 0, sizeof(sa));
	sa.l2cap_len = sizeof(sa);
	sa.l2cap_family = AF_BLUETOOTH;
	memcpy(&sa.l2cap_bdaddr, NG_HCI_BDADDR_ANY, sizeof(sa.l2cap_bdaddr));
	sa.l2cap_bdaddr_type = BDADDR_LE_PUBLIC;
	if (bind(s, (struct sockaddr *) &sa, sizeof(sa)) < 0)
		goto fail;

	memset(&sa, 0, sizeof(sa));
	sa.l2cap_len = sizeof(sa);
	sa.l2cap_family = AF_BLUETOOTH;
	memcpy(&sa.l2cap_bdaddr, addr, sizeof(sa.l2cap_bdaddr));
	sa.l2cap_cid = NG_L2CAP_ATT_CID;
	sa.l2cap_bdaddr_type = addr_type;
	if (fcntl(s, F_SETFL, O_NONBLOCK) < 0)
		goto fail;
	if (connect(s, (struct sockaddr *) &sa, sizeof(sa)) < 0 &&
	    errno != EINPROGRESS)
		goto fail;

	pfd.fd = s;
	pfd.events = POLLOUT;
	if (poll(&pfd, 1, CONNECT_SECONDS * 1000) <= 0) {
		/* A connect still pending in the controller (K8) */
		close(s);
		bt_devenum(cancel_cb, NULL);
		errno = ETIMEDOUT;
		return (-1);
	}
	len = sizeof(error);
	if (getsockopt(s, SOL_SOCKET, SO_ERROR, &error, &len) < 0)
		goto fail;
	if (error != 0) {
		close(s);
		errno = error;
		return (-1);
	}
	return (s);
fail:
	error = errno;
	close(s);
	errno = error;
	return (-1);
}

struct link {
	int		 s;
	int		 ready;
	int		 error;
};

static int
link_send(void *arg, const uint8_t *pdu, size_t len)
{
	struct link	*l = arg;

	return (send(l->s, pdu, len, 0) == (ssize_t) len ? 0 : -1);
}

static void
link_value(void *arg __unused, uint16_t handle __unused,
    const uint8_t *value __unused, size_t len __unused,
    int indication __unused)
{
}

static void
link_ready(void *arg, int error)
{
	struct link	*l = arg;

	l->ready = 1;
	l->error = error;
}

static void
link_report(void *arg __unused, const uint8_t *packet __unused,
    size_t len __unused)
{
}

static const struct gatt_ops	gops = { link_send, link_value };
static const struct hogp_ops	hops = { link_ready, link_report };

/*
 * Query a Low Energy HID device, over its open LE link if it has one, or
 * else by finding it advertising and connecting.  Returns 0 with hd
 * filled in, 1 if it has no LE link and was not seen advertising (it may
 * be a classic one), or -1 with a message printed.
 */
int
hid_le_query(struct hid_device *hd)
{
	struct scan		 sc;
	struct adv		*f;
	struct le_link		 lk;
	struct link		 l;
	struct gatt_client	*gc = NULL;
	struct hogp		*hp = NULL;
	const struct hogp_info	*info;
	struct pollfd		 pfd;
	uint8_t			 pdu[GATT_DEFAULT_MTU], *map;
	time_t			 end;
	ssize_t			 n;
	int			 ret = -1;

	memset(&sc, 0, sizeof(sc));
	sc.report = want_report;
	memcpy(&sc.want.addr, &hd->bdaddr, sizeof(sc.want.addr));
	f = &sc.want;

	memset(&lk, 0, sizeof(lk));
	memcpy(&lk.addr, &hd->bdaddr, sizeof(lk.addr));
	bt_devenum(link_cb, &lk);
	if (lk.found) {
		if (bthidd_has(&hd->bdaddr)) {
			fprintf(stderr, "%s is connected and in use by " \
			    "bthidd, which has it in %s.\nTo query it " \
			    "again, stop bthidd first.\n",
			    bt_ntoa(&hd->bdaddr, NULL), config_file);
			return (-1);
		}
		f->addr_type = lk.addr_type;
		fprintf(stderr, "%s is already connected over Bluetooth " \
		    "Low Energy (%s address); querying it over that " \
		    "link...\n", bt_ntoa(&hd->bdaddr, NULL),
		    f->addr_type == BDADDR_LE_RANDOM ? "random" : "public");
		goto connect;
	}

	sc.end = time(NULL) + SCAN_SECONDS;
	fprintf(stderr, "Looking for %s over Bluetooth Low Energy...\n",
	    bt_ntoa(&hd->bdaddr, NULL));
	bt_devenum(scan_cb, &sc);
	if (!sc.seen) {
		if (sc.error == EPERM || sc.error == EACCES)
			fprintf(stderr, "Could not scan for Low Energy " \
			    "devices: this needs root.\n");
		else if (sc.error != 0)
			fprintf(stderr, "Could not scan for Low Energy " \
			    "devices. %s (%d)\n", strerror(sc.error),
			    sc.error);
		return (1);
	}
	fprintf(stderr, "Found \"%s\" (%s address). Connecting; if it is " \
	    "not paired yet, hcsecd pairs it now...\n",
	    f->name[0] != '\0' ? f->name : "no name",
	    f->addr_type == BDADDR_LE_RANDOM ? "random" : "public");

connect:
	memset(&l, 0, sizeof(l));
	if ((l.s = connect_att(&hd->bdaddr, f->addr_type)) < 0) {
		fprintf(stderr, "Could not connect to %s with an encrypted " \
		    "link. %s (%d)\nCheck that the device has an entry in " \
		    "/etc/bluetooth/hcsecd.conf, that hcsecd has been " \
		    "restarted since, and that the device is in pairing " \
		    "mode if it was never paired.\n",
		    bt_ntoa(&hd->bdaddr, NULL), strerror(errno), errno);
		return (-1);
	}

	if ((gc = gatt_new(&gops, &l, GATT_DEFAULT_MTU, "FreeBSD", 0)) ==
	    NULL || (hp = hogp_new(gc, &hops, &l, 1)) == NULL ||
	    hogp_start(hp) < 0)
		goto out;

	end = time(NULL) + SETUP_SECONDS;
	pfd.fd = l.s;
	pfd.events = POLLIN;
	while (!l.ready && !gatt_dead(gc) && time(NULL) < end) {
		if (poll(&pfd, 1, 1000) <= 0)
			continue;
		if ((n = recv(l.s, pdu, sizeof(pdu), 0)) <= 0)
			break;
		gatt_input(gc, pdu, n);
	}
	if (!l.ready) {
		fprintf(stderr, "No answer from %s.\n",
		    bt_ntoa(&hd->bdaddr, NULL));
		goto out;
	}
	if (l.error != 0) {
		fprintf(stderr, "%s did not answer as a HID device should " \
		    "(error %d).\n", bt_ntoa(&hd->bdaddr, NULL), l.error);
		goto out;
	}

	info = hogp_info(hp);
	if (info->report_map == NULL) {
		fprintf(stderr, "Could not read the Report Map of %s.\n",
		    bt_ntoa(&hd->bdaddr, NULL));
		goto out;
	}
	if ((map = malloc(info->report_map_len)) == NULL)
		goto out;
	memcpy(map, info->report_map, info->report_map_len);
	hd->desc = hid_use_report_desc(map, info->report_map_len);
	free(map);
	if (hd->desc == NULL)
		goto out;
	/* Over an open link there is no advertising, so no name */
	hd->name = f->name[0] != '\0' ? strdup(f->name) : NULL;
	if (hd->name == NULL)
		fprintf(stderr, "The device's name is not known: edit the " \
		    "name line of the entry.\n");
	hd->vendor_id = info->vendor_id;
	hd->product_id = info->product_id;
	hd->version = info->version;
	hd->le = 1;
	hd->random_address = f->addr_type == BDADDR_LE_RANDOM;
	hd->reconnect_initiate = 0;
	hd->battery_power = info->have_battery;
	hd->normally_connectable =
	    (info->flags & HOGP_FLAG_NORMALLY_CONNECTABLE) != 0;
	ret = 0;
out:
	hogp_free(hp);
	gatt_free(gc);
	close(l.s);
	return (ret);
}
