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
 * LE auto-connect (design D11): the controller's Filter Accept List holds
 * the bonded LE devices that hcsecd.conf lists, and the HCI node keeps a
 * background LE Create Connection on that list
 * (NGM_HCI_NODE_SET_LE_AUTOCONNECT), so a device reconnects whenever it
 * advertises.  Checked at start, after a pairing or a reload, and every
 * LE_ACCEPT_EVERY seconds, which also catches an adapter that was reset (the
 * node then reports auto-connect off, and the controller has an empty list).
 *
 * A kernel without the setting answers the ioctl with an error: nothing is
 * done, and LE devices reconnect only when a program connects to them.
 */

#include <sys/types.h>
#include <sys/ioctl.h>

#define L2CAP_SOCKET_CHECKED
#include <bluetooth.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>
#include <time.h>
#include <unistd.h>

#include "hcsecd.h"
#include "le.h"

#define	LE_ACCEPT_MAX		32	/* entries we program */
#define	LE_ACCEPT_NODES		8
#define	LE_ACCEPT_TRIES		20	/* Command Disallowed: retry */
#define	LE_ACCEPT_RETRY_US	50000

struct accept_entry {
	uint8_t		type;		/* 0 public, 1 random */
	bdaddr_t	bdaddr;
};

struct accept_set {
	int			n;
	struct accept_entry	e[LE_ACCEPT_MAX];
};

/* What each node was last given. */
static struct {
	char			node[HCI_DEVNAME_SIZE];
	struct accept_set	set;
} programmed[LE_ACCEPT_NODES];

static int	unsupported_logged;
static time_t	next_check;		/* monotonic */

static time_t
mono_seconds(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (ts.tv_sec);
}

static int
entry_cmp(const void *a, const void *b)
{

	return (memcmp(a, b, sizeof(struct accept_entry)));
}

static void
add_key(const struct le_key *k, void *arg)
{
	struct accept_set *set = arg;
	bdaddr_t bdaddr;

	if (!k->keys.have_ltk || set->n == LE_ACCEPT_MAX)
		return;
	bdaddr_copy(&bdaddr, &k->bdaddr);
	if (get_key(&bdaddr, 1) == NULL)
		return;			/* no longer in hcsecd.conf (D8) */
	memset(&set->e[set->n], 0, sizeof(set->e[set->n]));
	set->e[set->n].type = k->addr_type;
	bdaddr_copy(&set->e[set->n].bdaddr, &k->bdaddr);
	set->n++;
}

/*
 * An LE command that only returns a status, retried while disallowed.
 * Returns 0, -1 if the controller refused it, or -2 if it did not answer
 * (then the caller stops: the next check tries again).
 */
static int
le_cmd(int s, const char *node, uint16_t ocf, void *cp, size_t clen)
{
	struct bt_devreq r;
	uint8_t status;
	int i;

	for (i = 0; i < LE_ACCEPT_TRIES; i++) {
		memset(&r, 0, sizeof(r));
		r.opcode = NG_HCI_OPCODE(NG_HCI_OGF_LE, ocf);
		r.cparam = cp;
		r.clen = clen;
		r.rparam = &status;
		r.rlen = sizeof(status);
		if (bt_devreq(s, &r, 2) < 0) {
			syslog(LOG_ERR, "Could not send LE command %#x to " \
			    "'%s'. %s (%d)", ocf, node, strerror(errno), errno);
			return (-2);
		}
		/*
		 * Command Disallowed (0x0c) while the background connection
		 * that was just cancelled winds down (Vol 4, Part E, 7.8.13).
		 */
		if (status != 0x0c)
			break;
		usleep(LE_ACCEPT_RETRY_US);
	}
	if (status != 0) {
		syslog(LOG_ERR, "LE command %#x failed on '%s', status %#x",
		    ocf, node, status);
		return (-1);
	}

	return (0);
}

static int
set_autoconnect(int s, int on)
{
	struct ng_btsocket_hci_raw_node_le_autoconnect a;

	memset(&a, 0, sizeof(a));
	a.le_autoconnect = on;
	if (ioctl(s, SIOC_HCI_RAW_NODE_SET_LE_AUTOCONNECT, &a,
	    sizeof(a)) < 0)
		return (-1);
	/* SET is not answered: GET waits until the node has done it. */
	return (ioctl(s, SIOC_HCI_RAW_NODE_GET_LE_AUTOCONNECT, &a,
	    sizeof(a)));
}

/*
 * bt_devenum(3) moves one socket from node to node with bind(2) and
 * connect(2). The second connect(2) disconnects it first, and the raw
 * HCI disconnect marks the socket unable to send or receive: a write
 * then fails with EPIPE. The ioctls still work, but commands need a
 * socket of their own.
 */
static int
on_own_socket(struct bt_devinfo const *di, void *arg,
    int (*fn)(int, struct bt_devinfo const *, void *))
{
	int s;

	s = bt_devopen(di->devname);
	if (s < 0) {
		syslog(LOG_ERR, "Could not open '%s'. %s (%d)",
		    di->devname, strerror(errno), errno);
		return (0);
	}
	(void)(*fn)(s, di, arg);
	bt_devclose(s);

	return (0);
}

static int
sync_node(int s, struct bt_devinfo const *di, void *arg)
{
	struct ng_btsocket_hci_raw_node_le_autoconnect a;
	const struct accept_set *want = arg;
	ng_hci_le_add_device_to_white_list_cp cp;
	int i, slot = -1, added = 0;

	memset(&a, 0, sizeof(a));
	if (ioctl(s, SIOC_HCI_RAW_NODE_GET_LE_AUTOCONNECT, &a,
	    sizeof(a)) < 0) {
		if (!unsupported_logged)
			syslog(LOG_INFO, "'%s': no LE auto-connect in this " \
			    "kernel; LE devices reconnect only when a " \
			    "program connects to them", di->devname);
		unsupported_logged = 1;
		return (0);
	}

	for (i = 0; i < LE_ACCEPT_NODES; i++)
		if (strcmp(programmed[i].node, di->devname) == 0) {
			slot = i;
			break;
		} else if (slot < 0 && programmed[i].node[0] == '\0')
			slot = i;
	if (slot < 0)
		return (0);

	if (strcmp(programmed[slot].node, di->devname) == 0 &&
	    programmed[slot].set.n == want->n &&
	    memcmp(programmed[slot].set.e, want->e,
	    want->n * sizeof(want->e[0])) == 0 &&
	    (a.le_autoconnect != 0) == (want->n > 0))
		return (0);		/* as it should be */

	/* The list cannot change while the node initiates on it (7.8.16). */
	if (set_autoconnect(s, 0) < 0) {
		syslog(LOG_ERR, "Could not switch off LE auto-connect on " \
		    "'%s'. %s (%d)", di->devname, strerror(errno), errno);
		return (0);
	}
	programmed[slot].node[0] = '\0';
	if (le_cmd(s, di->devname, NG_HCI_OCF_LE_CLEAR_WHITE_LIST,
	    NULL, 0) < 0)
		return (0);
	for (i = 0; i < want->n; i++) {
		memset(&cp, 0, sizeof(cp));
		cp.address_type = want->e[i].type;
		bdaddr_copy(&cp.address, &want->e[i].bdaddr);
		switch (le_cmd(s, di->devname,
		    NG_HCI_OCF_LE_ADD_DEVICE_TO_WHITE_LIST, &cp, sizeof(cp))) {
		case 0:
			added++;
			break;
		case -2:
			return (0);	/* no answer: leave it off */
		}
	}
	if (added > 0 && set_autoconnect(s, 1) < 0) {
		syslog(LOG_ERR, "Could not switch on LE auto-connect on " \
		    "'%s'. %s (%d)", di->devname, strerror(errno), errno);
		return (0);
	}

	strlcpy(programmed[slot].node, di->devname,
	    sizeof(programmed[slot].node));
	programmed[slot].set = *want;
	syslog(LOG_NOTICE, "LE auto-connect on '%s': %d device(s)",
	    di->devname, added);

	return (0);
}

static int
sync_node_cb(int s __unused, struct bt_devinfo const *di, void *arg)
{

	return (on_own_socket(di, arg, sync_node));
}

/* Bring every node's Filter Accept List and auto-connect up to date. */
void
le_accept_sync(void)
{
	struct accept_set want;

	memset(&want, 0, sizeof(want));
	le_key_foreach(add_key, &want);
	qsort(want.e, want.n, sizeof(want.e[0]), entry_cmp);
	bt_devenum(sync_node_cb, &want);
	next_check = mono_seconds() + LE_ACCEPT_EVERY;
}

static int
off_node(int s, struct bt_devinfo const *di, void *arg __unused)
{
	int i;

	for (i = 0; i < LE_ACCEPT_NODES; i++)
		if (strcmp(programmed[i].node, di->devname) == 0) {
			(void)set_autoconnect(s, 0);
			programmed[i].node[0] = '\0';
		}

	return (0);
}

static int
off_node_cb(int s __unused, struct bt_devinfo const *di, void *arg)
{

	return (on_own_socket(di, arg, off_node));
}

/* hcsecd stops: no background connections it could not encrypt. */
void
le_accept_off(void)
{

	bt_devenum(off_node_cb, NULL);
}

/* Seconds until the next periodic check. */
int
le_accept_due(void)
{
	time_t now = mono_seconds();

	return (next_check <= now ? 0 : (int)(next_check - now));
}
