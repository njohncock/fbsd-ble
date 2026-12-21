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
 * LE connections in hcsecd.  For every LE connection
 * on which this host is Central, hcsecd opens a socket on the SMP fixed
 * channel and then:
 *
 *  - if it has keys for the device, starts encryption with them
 *    (HCI_LE_Enable_Encryption; Vol 3, Part H, Section 2.4.4.2);
 *  - else, if the device has its own entry in hcsecd.conf, pairs with it
 *    (btsm.c) and saves the keys;
 *  - else does nothing, and refuses the device's Security Request.
 *
 * The default entry (00:00:00:00:00:00) does not apply to LE devices:
 * with it, hcsecd would pair with any device that connects.  Links that
 * were already open when hcsecd started, or that it left alone before a
 * reload, are found in each node's connection list and handled the same
 * way (le_open_links()).  Section numbers
 * below are those of Bluetooth Core v7.0, Vol 3, Part H, unless another
 * part is named.
 */

#include <sys/param.h>
#include <sys/endian.h>
#include <sys/ioctl.h>
#include <sys/queue.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#define L2CAP_SOCKET_CHECKED
#include <bluetooth.h>
#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>
#include <time.h>
#include <unistd.h>

#include "hcsecd.h"
#include "le.h"

struct le_conn {
	struct sockaddr_hci	addr;		/* the HCI node */
	uint16_t		handle;
	bdaddr_t		peer;
	uint8_t			peer_type;	/* 0 public, 1 random */
	bdaddr_t		local;
	int			sock;		/* SMP channel, or -1 */
	int			connected;	/* sock is open */
	int			pair_pending;	/* pair once it is */
	int			enc_pending;	/* LE_Enable_Encryption sent */
	int			encrypted;
	int			listed;		/* found in the con list */
	int			has_passkey;	/* passkey waits for the user */
	uint32_t		passkey;
	struct btsm_conn	*sm;
	LIST_ENTRY(le_conn)	next;
};

static LIST_HEAD(, le_conn)	le_conns = LIST_HEAD_INITIALIZER(le_conns);
static int			le_hci_sock = -1;

/* The passkey socket, and the clients that listen on it */
#define	LE_CLIENTS	4
static int			le_listen_sock = -1;
static int			le_clients[LE_CLIENTS] = { -1, -1, -1, -1 };

static const struct btsm_ops le_btsm_ops;

static time_t
mono_now(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (ts.tv_sec);
}

static const char *
name_of(struct le_conn *c)
{
	link_key_p entry;

	if ((entry = get_key(&c->peer, 1)) != NULL && entry->name != NULL)
		return (entry->name);
	return ("No name");
}

static const char *
reason_name(uint8_t reason)
{
	static const char *names[] = {
		NULL,
		"Passkey Entry Failed",
		"OOB Not Available",
		"Authentication Requirements",
		"Confirm Value Failed",
		"Pairing Not Supported",
		"Encryption Key Size",
		"Command Not Supported",
		"Unspecified Reason",
		"Repeated Attempts",
		"Invalid Parameters",
		"DHKey Check Failed",
		"Numeric Comparison Failed",
		"BR/EDR pairing in progress",
		"Cross-transport Key Derivation/Generation not allowed",
		"Key Rejected",
		"Busy",
	};

	if (reason < nitems(names) && names[reason] != NULL)
		return (names[reason]);
	return ("Unknown reason");
}

/*
 * Why a link closed: the Reason of Disconnection Complete, a controller
 * error code (Vol 1, Part F, Section 1.3).  Only those that end links.
 */
static const char *
discon_reason_name(uint8_t reason)
{
	static const struct {
		uint8_t		code;
		const char	*name;
	} names[] = {
		{ 0x08, "Connection Timeout" },
		{ 0x13, "Remote User Terminated Connection" },
		{ 0x14, "Remote Device Terminated Connection due to Low " \
		    "Resources" },
		{ 0x15, "Remote Device Terminated Connection due to Power " \
		    "Off" },
		{ 0x16, "Connection Terminated by Local Host" },
		{ 0x1a, "Unsupported Remote Feature" },
		{ 0x1f, "Unspecified Error" },
		{ 0x22, "LL Response Timeout" },
		{ 0x28, "Instant Passed" },
		{ 0x3b, "Unacceptable Connection Parameters" },
		{ 0x3d, "Connection Terminated due to MIC Failure" },
		{ 0x3e, "Connection Failed to be Established" },
	};
	size_t i;

	for (i = 0; i < nitems(names); i++)
		if (names[i].code == reason)
			return (names[i].name);
	return ("Unknown reason");
}

void
le_init(int hci_sock)
{
	struct sockaddr_un	sun;
	mode_t			mask;

	le_hci_sock = hci_sock;

	memset(&sun, 0, sizeof(sun));
	sun.sun_family = AF_LOCAL;
	sun.sun_len = sizeof(sun);
	strlcpy(sun.sun_path, HCSECD_PASSKEY_SOCKET, sizeof(sun.sun_path));

	le_listen_sock = socket(PF_LOCAL, SOCK_STREAM | SOCK_NONBLOCK |
	    SOCK_CLOEXEC, 0);
	if (le_listen_sock < 0)
		err(1, "Could not create %s", HCSECD_PASSKEY_SOCKET);
	unlink(HCSECD_PASSKEY_SOCKET);
	mask = umask(077);	/* passkeys are for root only */
	if (bind(le_listen_sock, (struct sockaddr *)&sun, sizeof(sun)) < 0)
		err(1, "Could not bind %s", HCSECD_PASSKEY_SOCKET);
	umask(mask);
	if (listen(le_listen_sock, LE_CLIENTS) < 0)
		err(1, "Could not listen on %s", HCSECD_PASSKEY_SOCKET);
}

/* Tell a client the passkey of c: "passkey <address> <passkey>" */
static void
client_send(int i, const struct le_conn *c)
{
	char	buf[64];
	int	n;

	n = snprintf(buf, sizeof(buf), "passkey %s %06u\n",
	    bt_ntoa(&c->peer, NULL), c->passkey);
	if (send(le_clients[i], buf, n, 0) != n) {
		close(le_clients[i]);
		le_clients[i] = -1;
	}
}

static void
client_accept(void)
{
	struct le_conn	*c;
	int		 s, i;

	if ((s = accept4(le_listen_sock, NULL, NULL,
	    SOCK_NONBLOCK | SOCK_CLOEXEC)) < 0)
		return;
	for (i = 0; i < LE_CLIENTS; i++)
		if (le_clients[i] < 0)
			break;
	if (i == LE_CLIENTS) {
		syslog(LOG_WARNING, "Too many clients on %s",
		    HCSECD_PASSKEY_SOCKET);
		close(s);
		return;
	}
	le_clients[i] = s;

	/* A pairing that started before the client came */
	LIST_FOREACH(c, &le_conns, next)
		if (c->has_passkey && le_clients[i] >= 0)
			client_send(i, c);
}

/* A client sends nothing: anything readable is its end */
static void
client_read(int i)
{
	char	buf[64];

	if (read(le_clients[i], buf, sizeof(buf)) <= 0) {
		close(le_clients[i]);
		le_clients[i] = -1;
	}
}

static struct le_conn *
conn_find(const char *node, uint16_t handle)
{
	struct le_conn *c;

	LIST_FOREACH(c, &le_conns, next)
		if (c->handle == handle &&
		    strncmp(c->addr.hci_node, node,
		    sizeof(c->addr.hci_node)) == 0)
			return (c);

	return (NULL);
}

static void
conn_close_socket(struct le_conn *c)
{

	if (c->sock >= 0)
		close(c->sock);
	c->sock = -1;
	c->connected = 0;
	c->pair_pending = 0;
}

static void
conn_free(struct le_conn *c)
{

	LIST_REMOVE(c, next);
	conn_close_socket(c);
	btsm_conn_free(c->sm);
	free(c);
}

/* Send an HCI command to the connection's node. */
static int
send_hci_cmd(struct le_conn *c, uint16_t ocf, const void *cp, size_t len)
{
	uint8_t buf[HCSECD_BUFFER_SIZE];
	ng_hci_cmd_pkt_t *cmd = (ng_hci_cmd_pkt_t *)buf;
	int ret;

	cmd->type = NG_HCI_CMD_PKT;
	cmd->opcode = htole16(NG_HCI_OPCODE(NG_HCI_OGF_LE, ocf));
	cmd->length = len;
	memcpy(cmd + 1, cp, len);
	do {
		ret = sendto(le_hci_sock, buf, sizeof(*cmd) + len, 0,
		    (struct sockaddr *)&c->addr, sizeof(c->addr));
	} while (ret < 0 && errno == EINTR);
	explicit_bzero(buf, sizeof(buf));
	if (ret < 0) {
		syslog(LOG_ERR, "Could not send HCI command to '%s'. %s (%d)",
		    c->addr.hci_node, strerror(errno), errno);
		return (-1);
	}

	return (0);
}

/* HCI_LE_Enable_Encryption [v1] (Vol 4, Part E, Section 7.8.24) */
static int
start_encryption(struct le_conn *c, const uint8_t ltk[BTSM_KEY_SIZE],
    uint16_t ediv, const uint8_t rand[8])
{
	ng_hci_le_start_encryption_cp cp;
	int ret;

	cp.connection_handle = htole16(c->handle);
	memcpy(&cp.random_number, rand, sizeof(cp.random_number));
	cp.encrypted_diversifier = htole16(ediv);
	memcpy(cp.long_term_key, ltk, sizeof(cp.long_term_key));
	ret = send_hci_cmd(c, NG_HCI_OCF_LE_START_ENCRYPTION, &cp,
	    sizeof(cp));
	explicit_bzero(&cp, sizeof(cp));
	if (ret == 0)
		c->enc_pending = 1;

	return (ret);
}

static void
encrypt_with_stored_key(struct le_conn *c, const struct le_key *k)
{

	syslog(LOG_DEBUG, "Starting encryption with %s with its stored key",
	    bt_ntoa(&c->peer, NULL));
	start_encryption(c, k->keys.ltk, k->keys.ediv, k->keys.rand);
}

/* Pair now, or once the SMP channel is open, unless we must wait. */
static void
start_pairing(struct le_conn *c, int answer_request)
{
	time_t wait;

	if (btsm_busy(c->sm))
		return;
	wait = le_backoff_wait(&c->peer, c->peer_type, mono_now());
	if (wait > 0) {
		syslog(LOG_NOTICE, "Not pairing with '%s' (%s) for another " \
		    "%jd seconds after a failed attempt", name_of(c),
		    bt_ntoa(&c->peer, NULL), (intmax_t)wait);
		if (answer_request)
			btsm_reject(c->sm, BTSM_ERR_REPEATED_ATTEMPTS);
		return;
	}
	if (!c->connected) {
		c->pair_pending = 1;
		return;
	}
	syslog(LOG_INFO, "Pairing with '%s' (%s)", name_of(c),
	    bt_ntoa(&c->peer, NULL));
	btsm_pair(c->sm);
}

/* Open the SMP fixed channel on the connection, without blocking. */
static int
open_smp_socket(struct le_conn *c)
{
	struct sockaddr_l2cap sa;
	int s;

	if ((s = socket(PF_BLUETOOTH, SOCK_SEQPACKET,
	    BLUETOOTH_PROTO_L2CAP)) < 0)
		goto fail;
	c->sock = s;
	if (fcntl(s, F_SETFL, O_NONBLOCK) < 0)
		goto fail;

	memset(&sa, 0, sizeof(sa));
	sa.l2cap_len = sizeof(sa);
	sa.l2cap_family = AF_BLUETOOTH;
	bdaddr_copy(&sa.l2cap_bdaddr, &c->local);
	sa.l2cap_bdaddr_type = BDADDR_LE_PUBLIC;
	if (bind(s, (struct sockaddr *)&sa, sizeof(sa)) < 0)
		goto fail;

	memset(&sa, 0, sizeof(sa));
	sa.l2cap_len = sizeof(sa);
	sa.l2cap_family = AF_BLUETOOTH;
	bdaddr_copy(&sa.l2cap_bdaddr, &c->peer);
	sa.l2cap_cid = NG_L2CAP_SMP_CID;
	sa.l2cap_bdaddr_type = c->peer_type ? BDADDR_LE_RANDOM :
	    BDADDR_LE_PUBLIC;
	if (connect(s, (struct sockaddr *)&sa, sizeof(sa)) < 0) {
		if (errno != EINPROGRESS)
			goto fail;
	} else
		c->connected = 1;

	return (0);
fail:
	syslog(LOG_ERR, "Could not open the SMP channel to %s. %s (%d)",
	    bt_ntoa(&c->peer, NULL), strerror(errno), errno);
	conn_close_socket(c);
	return (-1);
}

/*
 * Start tracking an LE connection on which we are Central, and open its
 * SMP channel.  local is the node's address, or NULL to look it up.
 */
static struct le_conn *
conn_new(const struct sockaddr_hci *addr, uint16_t handle,
    uint8_t peer_type, const bdaddr_t *peer, const bdaddr_t *local)
{
	struct bt_devinfo di;
	struct le_conn *c;

	if ((c = conn_find(addr->hci_node, handle)) != NULL)
		conn_free(c);		/* a stale one */
	if ((c = calloc(1, sizeof(*c))) == NULL) {
		syslog(LOG_ERR, "Could not allocate LE connection");
		return (NULL);
	}
	c->addr = *addr;
	c->handle = handle;
	c->peer_type = peer_type & 1;
	bdaddr_copy(&c->peer, peer);
	c->sock = -1;

	if (local == NULL) {
		memset(&di, 0, sizeof(di));
		strlcpy(di.devname, addr->hci_node, sizeof(di.devname));
		if (bt_devinfo(&di) < 0) {
			syslog(LOG_ERR, "Could not get the address of '%s'. " \
			    "%s (%d)", addr->hci_node, strerror(errno), errno);
			free(c);
			return (NULL);
		}
		local = &di.bdaddr;
	}
	bdaddr_copy(&c->local, local);

	/* The kernel connects from the public address (own type 0). */
	if ((c->sm = btsm_conn_new(&le_btsm_ops, c, 0, c->local.b,
	    c->peer_type, c->peer.b)) == NULL) {
		syslog(LOG_ERR, "Could not allocate SMP state");
		free(c);
		return (NULL);
	}
	LIST_INSERT_HEAD(&le_conns, c, next);
	open_smp_socket(c);

	return (c);
}

/*
 * Encrypt the link with the device's stored key, or pair with it, if it
 * has its own entry in the configuration.
 */
static void
conn_secure(struct le_conn *c)
{
	struct le_key *k;

	if (get_key(&c->peer, 1) == NULL)
		return;			/* not ours to pair */
	if ((k = le_key_get(&c->peer, c->peer_type)) != NULL &&
	    k->keys.have_ltk)
		encrypt_with_stored_key(c, k);
	else
		start_pairing(c, 0);
}

/* LE Connection Complete (Vol 4, Part E, Section 7.7.65.1) */
static void
le_connection_complete(struct sockaddr_hci *addr, const uint8_t *p,
    size_t len)
{
	struct le_conn *c;
	bdaddr_t peer;
	uint16_t handle;

	/* Status, Handle, Role, Peer_Address_Type, Peer_Address */
	if (len < 1 + 2 + 1 + 1 + 6 || p[0] != 0)
		return;
	handle = le16dec(&p[1]) & 0x0fff;
	if (p[3] != NG_HCI_ROLE_MASTER)
		return;			/* we only act as Central */
	memcpy(&peer, &p[5], sizeof(peer));

	/*
	 * le_open_links() may have found this connection in the node's list
	 * before its event reached us: it is the same one, already handled.
	 */
	if ((c = conn_find(addr->hci_node, handle)) != NULL && c->listed &&
	    bdaddr_same(&c->peer, &peer) && c->peer_type == (p[4] & 1)) {
		c->listed = 0;
		return;
	}

	if ((c = conn_new(addr, handle, p[4], &peer, NULL)) == NULL)
		return;
	syslog(LOG_DEBUG, "LE connection to %s (%s), handle %d, on '%s'",
	    bt_ntoa(&c->peer, NULL), c->peer_type ? "random" : "public",
	    handle, addr->hci_node);
	conn_secure(c);
}

/*
 * The LE links open on one node (NGM_HCI_NODE_GET_CON_LIST).  A link we
 * do not know yet opened before hcsecd started, or while it was not
 * reading events; one we know but left alone may belong to a device that
 * a reload has just added to the configuration.  Either way, if we are
 * Central and it is not encrypted, secure it now: until then nothing
 * else will, and bthidd waits for encryption.  The connection list's
 * role is reliable only with an ng_hci that records it from the LE
 * Connection Complete event; an older one reports every LE link as
 * Central, and for a Peripheral link the
 * controller refuses LE_Enable_Encryption, which is only logged.
 */
#define	LE_OPEN_MAX	32
static int
open_links_node(int s, struct bt_devinfo const *di, void *arg __unused)
{
	struct ng_btsocket_hci_raw_con_list r;
	ng_hci_node_con_ep list[LE_OPEN_MAX], *e;
	struct sockaddr_hci addr;
	struct le_conn *c;
	uint32_t i;

	memset(&r, 0, sizeof(r));
	r.num_connections = nitems(list);
	r.connections = list;
	if (ioctl(s, SIOC_HCI_RAW_NODE_GET_CON_LIST, &r, sizeof(r)) < 0) {
		syslog(LOG_ERR, "Could not get the connection list of '%s'. " \
		    "%s (%d)", di->devname, strerror(errno), errno);
		return (0);
	}

	memset(&addr, 0, sizeof(addr));
	addr.hci_len = sizeof(addr);
	addr.hci_family = AF_BLUETOOTH;
	strlcpy(addr.hci_node, di->devname, sizeof(addr.hci_node));

	for (i = 0; i < r.num_connections && i < nitems(list); i++) {
		e = &list[i];
		if ((e->link_type != NG_HCI_LINK_LE_PUBLIC &&
		    e->link_type != NG_HCI_LINK_LE_RANDOM) ||
		    e->state != NG_HCI_CON_OPEN ||
		    e->role != NG_HCI_ROLE_MASTER)
			continue;

		c = conn_find(di->devname, e->con_handle);
		if (c == NULL || !bdaddr_same(&c->peer, &e->bdaddr)) {
			c = conn_new(&addr, e->con_handle,
			    e->link_type == NG_HCI_LINK_LE_RANDOM,
			    &e->bdaddr, &di->bdaddr);
			if (c == NULL)
				continue;
			c->listed = 1;
			c->encrypted = e->encryption_mode !=
			    NG_HCI_ENCRYPTION_MODE_NONE;
			syslog(LOG_DEBUG, "LE connection to %s (%s), handle " \
			    "%d, on '%s', was already open%s",
			    bt_ntoa(&c->peer, NULL),
			    c->peer_type ? "random" : "public", c->handle,
			    di->devname, c->encrypted ? " and encrypted" : "");
		}
		if (c->encrypted || c->enc_pending || c->pair_pending ||
		    btsm_busy(c->sm) || get_key(&c->peer, 1) == NULL)
			continue;
		syslog(LOG_NOTICE, "Securing the LE link to '%s' (%s), which " \
		    "opened before " HCSECD_IDENT " could see it", name_of(c),
		    bt_ntoa(&c->peer, NULL));
		conn_secure(c);
	}

	return (0);
}

/* Secure the LE links that are open now (at start and after a reload). */
void
le_open_links(void)
{

	bt_devenum(open_links_node, NULL);
}

/* Encryption Change or Encryption Key Refresh Complete */
static void
encryption_result(struct le_conn *c, uint8_t status, int enabled)
{

	if (status == 0)
		c->encrypted = enabled;
	if (!c->enc_pending)
		return;
	c->enc_pending = 0;

	if (btsm_busy(c->sm)) {
		btsm_encrypted(c->sm, status);
		return;
	}
	if (status == 0) {
		syslog(LOG_INFO, "Link to '%s' (%s) encrypted with its " \
		    "stored key", name_of(c), bt_ntoa(&c->peer, NULL));
		return;
	}
	/*
	 * Table 2.9: for a bonded device, tell the user and do not pair
	 * again by ourselves.  0x06 is PIN or Key Missing (Vol 1, Part F).
	 */
	syslog(LOG_ERR, "Could not encrypt the link to '%s' (%s) with its " \
	    "stored key, HCI status %#x.%s", name_of(c),
	    bt_ntoa(&c->peer, NULL), status,
	    status == 0x06 ? " The device has lost its pairing: to pair " \
	    "again, remove its line from " HCSECD_LEKEYSFILE " and send " \
	    HCSECD_IDENT " SIGHUP." : "");
}

/* Command Status for HCI_LE_Enable_Encryption: it failed at once. */
static void
command_status(struct sockaddr_hci *addr, const uint8_t *p, size_t len)
{
	struct le_conn *c, *found = NULL;
	int n = 0;

	/* Status, Num_HCI_Command_Packets, Command_Opcode */
	if (len < 4 || p[0] == 0 || le16dec(&p[2]) !=
	    NG_HCI_OPCODE(NG_HCI_OGF_LE, NG_HCI_OCF_LE_START_ENCRYPTION))
		return;
	LIST_FOREACH(c, &le_conns, next)
		if (c->enc_pending && strncmp(c->addr.hci_node,
		    addr->hci_node, sizeof(c->addr.hci_node)) == 0) {
			found = c;
			n++;
		}
	if (n == 1)
		encryption_result(found, p[0], 0);
}

/* An HCI event from the raw socket, for LE connections. */
void
le_hci_event(struct sockaddr_hci *addr, const uint8_t *pkt, size_t len)
{
	const ng_hci_event_pkt_t *ev = (const ng_hci_event_pkt_t *)pkt;
	const uint8_t *p;
	struct le_conn *c;

	if (len < sizeof(*ev) || len < sizeof(*ev) + ev->length)
		return;
	p = pkt + sizeof(*ev);
	len = ev->length;

	switch (ev->event) {
	case NG_HCI_EVENT_LE:
		if (len >= 1 && p[0] == NG_HCI_LEEV_CON_COMPL)
			le_connection_complete(addr, p + 1, len - 1);
		break;
	case NG_HCI_EVENT_ENCRYPTION_CHANGE:
		/* Status, Connection_Handle, Encryption_Enabled */
		if (len >= 4 && (c = conn_find(addr->hci_node,
		    le16dec(&p[1]) & 0x0fff)) != NULL)
			encryption_result(c, p[0], p[3] != 0);
		break;
	case NG_HCI_EVENT_ENC_KEY_REFRESH_COMPL:
		/* Status, Connection_Handle (Vol 4, Part E, 7.7.39) */
		if (len >= 3 && (c = conn_find(addr->hci_node,
		    le16dec(&p[1]) & 0x0fff)) != NULL)
			encryption_result(c, p[0], 1);
		break;
	case NG_HCI_EVENT_DISCON_COMPL:
		/* Status, Connection_Handle, Reason (Vol 4, Part E, 7.7.5) */
		if (len >= 4 && p[0] == 0 && (c = conn_find(addr->hci_node,
		    le16dec(&p[1]) & 0x0fff)) != NULL) {
			syslog(LOG_NOTICE, "LE link to '%s' (%s) closed: %s " \
			    "(%#04x)", name_of(c), bt_ntoa(&c->peer, NULL),
			    discon_reason_name(p[3]), p[3]);
			conn_free(c);
		}
		break;
	case NG_HCI_EVENT_COMMAND_STATUS:
		command_status(addr, p, len);
		break;
	}
}

/* --- The Security Manager's callbacks (btsm.h) --- */

static int
cb_send(void *arg, const uint8_t *pdu, size_t len)
{
	struct le_conn *c = arg;
	ssize_t n;

	if (!c->connected)
		return (-1);
	do {
		n = send(c->sock, pdu, len, 0);
	} while (n < 0 && errno == EINTR);
	if (n != (ssize_t)len) {
		syslog(LOG_ERR, "Could not send on the SMP channel to %s. " \
		    "%s (%d)", bt_ntoa(&c->peer, NULL), strerror(errno),
		    errno);
		return (-1);
	}

	return (0);
}

static int
cb_encrypt(void *arg, const uint8_t ltk[BTSM_KEY_SIZE], uint16_t ediv,
    const uint8_t rand[8])
{

	return (start_encryption(arg, ltk, ediv, rand));
}

/*
 * The passkey goes to the clients of the passkey socket only: it is a
 * secret until the pairing ends, so it is not logged.
 */
static void
cb_passkey(void *arg, uint32_t passkey)
{
	struct le_conn *c = arg;
	int i, n = 0;

	c->passkey = passkey;
	c->has_passkey = 1;
	for (i = 0; i < LE_CLIENTS; i++)
		if (le_clients[i] >= 0) {
			client_send(i, c);
			n++;
		}
	if (n == 0)
		syslog(LOG_WARNING, "Pairing with '%s' (%s) needs a passkey, " \
		    "but no client listens on %s", name_of(c),
		    bt_ntoa(&c->peer, NULL), HCSECD_PASSKEY_SOCKET);
	else
		syslog(LOG_NOTICE, "Pairing with '%s' (%s): passkey sent to " \
		    "%d client(s)", name_of(c), bt_ntoa(&c->peer, NULL), n);
}

/*
 * Section 2.4.6 and Figure 2.7.  With a stored key, encrypt with it.  We
 * do not pair again because the device asks for MITM protection that the
 * stored key lacks: we always ask for MITM ourselves, so a new pairing
 * would give the same kind of key and the request would repeat.
 */
static void
cb_security_request(void *arg, uint8_t auth_req)
{
	struct le_conn *c = arg;
	struct le_key *k;

	if (get_key(&c->peer, 1) == NULL) {
		syslog(LOG_DEBUG, "Refusing Security Request from %s, which " \
		    "has no entry in the configuration",
		    bt_ntoa(&c->peer, NULL));
		btsm_reject(c->sm, BTSM_ERR_PAIRING_NOT_SUPPORTED);
		return;
	}
	if ((k = le_key_get(&c->peer, c->peer_type)) != NULL &&
	    k->keys.have_ltk) {
		if ((auth_req & BTSM_AUTH_MITM) && !k->keys.authenticated)
			syslog(LOG_DEBUG, "%s asks for MITM protection; its " \
			    "stored key has none", bt_ntoa(&c->peer, NULL));
		if (!c->encrypted && !c->enc_pending)
			encrypt_with_stored_key(c, k);
		return;
	}
	if (!c->enc_pending)
		start_pairing(c, 1);
}

static void
cb_paired(void *arg, const struct btsm_keys *keys)
{
	struct le_conn *c = arg;

	c->has_passkey = 0;
	le_backoff_clear(&c->peer, c->peer_type);
	syslog(LOG_NOTICE, "Paired with '%s' (%s): %s, %s, %u-octet key",
	    name_of(c), bt_ntoa(&c->peer, NULL),
	    keys->sc ? "LE Secure Connections" : "LE legacy pairing",
	    keys->authenticated ? "authenticated" : "unauthenticated",
	    keys->key_size);
	if (!keys->have_ltk) {
		syslog(LOG_WARNING, "'%s' (%s) gave no key: it will have to " \
		    "pair on every connection", name_of(c),
		    bt_ntoa(&c->peer, NULL));
		return;
	}
	le_key_set(&c->peer, c->peer_type, keys);
	le_accept_sync();
}

static void
cb_failed(void *arg, int how, uint8_t reason)
{
	struct le_conn *c = arg;
	const char *name = name_of(c), *addr = bt_ntoa(&c->peer, NULL);

	c->enc_pending = 0;
	c->pair_pending = 0;
	c->has_passkey = 0;
	le_backoff_failed(&c->peer, c->peer_type, mono_now());

	switch (how) {
	case BTSM_FAIL_LOCAL:
		syslog(LOG_ERR, "Pairing with '%s' (%s) failed: %s", name,
		    addr, reason_name(reason));
		break;
	case BTSM_FAIL_REMOTE:
		syslog(LOG_ERR, "'%s' (%s) stopped pairing: %s", name, addr,
		    reason_name(reason));
		break;
	case BTSM_FAIL_TIMEOUT:
		syslog(LOG_ERR, "Pairing with '%s' (%s) timed out", name,
		    addr);
		break;
	case BTSM_FAIL_ENCRYPTION:
		syslog(LOG_ERR, "Pairing with '%s' (%s) failed: could not " \
		    "encrypt the link, HCI status %#x", name, addr, reason);
		break;
	default:
		syslog(LOG_ERR, "Pairing with '%s' (%s) failed: could not " \
		    "send", name, addr);
		break;
	}
}

static const struct btsm_ops le_btsm_ops = {
	.send = cb_send,
	.encrypt = cb_encrypt,
	.passkey = cb_passkey,
	.security_request = cb_security_request,
	.paired = cb_paired,
	.failed = cb_failed,
};

/* --- The main loop's side --- */

int
le_nfds(void)
{
	struct le_conn *c;
	int i, n = 0;

	LIST_FOREACH(c, &le_conns, next)
		if (c->sock >= 0)
			n++;
	if (le_listen_sock >= 0)
		n++;
	for (i = 0; i < LE_CLIENTS; i++)
		if (le_clients[i] >= 0)
			n++;

	return (n);
}

int
le_fill_pollfds(struct pollfd *fds, int nfds)
{
	struct le_conn *c;
	int i, n = 0;

	LIST_FOREACH(c, &le_conns, next) {
		if (c->sock < 0 || n == nfds)
			continue;
		fds[n].fd = c->sock;
		fds[n].events = c->connected ? POLLIN : POLLOUT;
		fds[n].revents = 0;
		n++;
	}
	if (le_listen_sock >= 0 && n < nfds) {
		fds[n].fd = le_listen_sock;
		fds[n].events = POLLIN;
		fds[n].revents = 0;
		n++;
	}
	for (i = 0; i < LE_CLIENTS && n < nfds; i++) {
		if (le_clients[i] < 0)
			continue;
		fds[n].fd = le_clients[i];
		fds[n].events = POLLIN;
		fds[n].revents = 0;
		n++;
	}

	return (n);
}

static void
smp_socket_ready(struct le_conn *c, short revents)
{
	uint8_t pdu[BTSM_MAX_PDU + 1];
	socklen_t sl;
	ssize_t n;
	int error;

	if (!c->connected) {
		error = 0;
		sl = sizeof(error);
		if (getsockopt(c->sock, SOL_SOCKET, SO_ERROR, &error,
		    &sl) < 0 || error != 0 ||
		    (revents & (POLLERR | POLLHUP))) {
			syslog(LOG_ERR, "Could not open the SMP channel to " \
			    "%s. %s", bt_ntoa(&c->peer, NULL),
			    strerror(error));
			conn_close_socket(c);
			return;
		}
		c->connected = 1;
		if (c->pair_pending) {
			c->pair_pending = 0;
			start_pairing(c, 0);
		}
		return;
	}

	if (revents & POLLIN) {
		n = recv(c->sock, pdu, sizeof(pdu), 0);
		if (n > 0) {
			btsm_input(c->sm, pdu, n);
			explicit_bzero(pdu, sizeof(pdu));
			return;
		}
		if (n < 0 && (errno == EAGAIN || errno == EINTR))
			return;
	}
	if (revents & (POLLIN | POLLERR | POLLHUP)) {
		syslog(LOG_DEBUG, "SMP channel to %s closed",
		    bt_ntoa(&c->peer, NULL));
		conn_close_socket(c);
	}
}

void
le_pollfds(const struct pollfd *fds, int nfds)
{
	struct le_conn *c;
	int i, j;

	for (i = 0; i < nfds; i++) {
		if (fds[i].revents == 0)
			continue;
		if (fds[i].fd == le_listen_sock) {
			client_accept();
			continue;
		}
		for (j = 0; j < LE_CLIENTS; j++)
			if (le_clients[j] == fds[i].fd)
				break;
		if (j < LE_CLIENTS) {
			client_read(j);
			continue;
		}
		LIST_FOREACH(c, &le_conns, next)
			if (c->sock == fds[i].fd)
				break;
		if (c != NULL)
			smp_socket_ready(c, fds[i].revents);
	}
}

/* Milliseconds until the next SMP timer expires, or -1 (INFTIM). */
int
le_poll_timeout(void)
{
	struct le_conn *c;
	time_t now, d, next = 0;

	LIST_FOREACH(c, &le_conns, next)
		if ((d = btsm_deadline(c->sm)) != 0 &&
		    (next == 0 || d < next))
			next = d;
	now = mono_now();
	/* The periodic auto-connect check, at most LE_ACCEPT_EVERY away. */
	d = now + le_accept_due();
	if (next == 0 || d < next)
		next = d;

	return (next <= now ? 0 : (int)(next - now) * 1000);
}

void
le_timers(void)
{
	struct le_conn *c;
	time_t now, d;

	now = mono_now();
	LIST_FOREACH(c, &le_conns, next)
		if ((d = btsm_deadline(c->sm)) != 0 && d <= now)
			btsm_timeout(c->sm);
	if (le_accept_due() == 0)
		le_accept_sync();
}

void
le_shutdown(void)
{
	int i;

	while (!LIST_EMPTY(&le_conns))
		conn_free(LIST_FIRST(&le_conns));
	le_accept_off();
	le_clean_keys();

	for (i = 0; i < LE_CLIENTS; i++)
		if (le_clients[i] >= 0)
			close(le_clients[i]);
	if (le_listen_sock >= 0) {
		close(le_listen_sock);
		unlink(HCSECD_PASSKEY_SOCKET);
	}
}
