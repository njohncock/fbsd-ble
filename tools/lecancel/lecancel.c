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
 * lecancel: a test tool, not part of the FreeBSD patch set.
 *
 * Sends HCI_LE_Create_Connection_Cancel (Core v7.0, Vol 4, Part E, 7.8.13;
 * PROVENANCE.md, S1) to an adapter.  The kernel's LE connection timeout
 * forgets a pending connection without cancelling it in the controller
 * (PROVENANCE.md, K8), which then refuses further LE connections with
 * Command Disallowed until this is sent or the controller is reset.
 */

#include <sys/types.h>

#define L2CAP_SOCKET_CHECKED
#include <bluetooth.h>
#include <err.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define	OGF_LE				0x08
#define	OCF_LE_CREATE_CONNECTION_CANCEL	0x000e

int
main(int argc, char *argv[])
{
	struct bt_devreq r;
	uint8_t status;
	int s;

	if (argc != 2) {
		fprintf(stderr, "usage: lecancel device (e.g. ubt0hci)\n");
		exit(1);
	}
	if ((s = bt_devopen(argv[1])) < 0)
		err(1, "%s", argv[1]);

	r.opcode = NG_HCI_OPCODE(OGF_LE, OCF_LE_CREATE_CONNECTION_CANCEL);
	r.event = 0;
	r.cparam = NULL;
	r.clen = 0;
	r.rparam = &status;
	r.rlen = sizeof(status);
	if (bt_devreq(s, &r, 5) < 0)
		err(1, "LE_Create_Connection_Cancel");
	bt_devclose(s);

	/* 0x0c, Command Disallowed: no connection was pending. */
	printf("LE_Create_Connection_Cancel: status 0x%02x%s\n", status,
	    status == 0x00 ? " (cancelled)" :
	    status == 0x0c ? " (none pending)" : "");
	return (status == 0x00 || status == 0x0c ? 0 : 1);
}
